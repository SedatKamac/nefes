// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "PitchDisplay.h"

#include "Scales.h"
#include "Texts.h"

namespace nefes::ui {
namespace {

constexpr float kLane = 12.0f;            // pixels per semitone: enough for two neighbouring labels
constexpr int kLegendHeight = 22;         // the view keeps the voice below the legend
constexpr float kGlide = 0.12f;
constexpr int kKeysWidth = 40;
constexpr float kMaxStep = 2.5f;          // semitones per frame; larger jumps start a new line

juce::String noteName(int note)
{
    static const auto names = juce::StringArray::fromTokens(kKeyNames, "|", "");
    return names[((note % 12) + 12) % 12] + juce::String(note / 12 - 1);
}

} // namespace

PitchDisplay::PitchDisplay()
{
    setTitle(tr("Nota ekranı"));
    setTooltip(tr("Mercan çizgi söylediğin nota, turkuaz çizgi düzeltilmiş nota. Arası ne kadar doluysa autotune o kadar çok çekiyor."));
    setOpaque(true);
}

const PitchDisplay::Point& PitchDisplay::at(int age) const
{
    return history_[static_cast<std::size_t>((newest_ - age + kPoints) % kPoints)];
}

juce::Rectangle<int> PitchDisplay::plotArea() const { return getLocalBounds().withTrimmedLeft(kKeysWidth); }

float PitchDisplay::xFor(int age) const
{
    const auto plot = plotArea().toFloat();
    return plot.getRight() - 6.0f - static_cast<float>(age) * (plot.getWidth() - 6.0f) / static_cast<float>(kPoints - 1);
}

float PitchDisplay::yFor(float note) const
{
    return static_cast<float>(getHeight() + kLegendHeight) * 0.5f - (note - centre_) * kLane;
}

bool PitchDisplay::followVoice(float note)
{
    // The view follows once the voice comes within a semitone of the edge.
    const float inner = static_cast<float>(getHeight() - kLegendHeight) * 0.5f / kLane - 1.0f;
    if (note > 0.0f && std::abs(note - goal_) > inner)
        goal_ = std::round(note - std::copysign(inner * 0.5f, note - goal_));
    const float distance = goal_ - centre_;
    if (juce::exactlyEqual(distance, 0.0f)) return false;
    centre_ = std::abs(distance) < 0.05f ? goal_ : centre_ + distance * kGlide;
    return true;
}

void PitchDisplay::refresh(const Meters& m, const Setup& setup)
{
    const bool setupChanged = ! (setup == setup_);
    setup_ = setup;

    Point p;
    p.sung = hzToNote(m.detectedHz, setup.referenceHz);
    if (p.sung > 0.0f && setup.tuneOn) p.corrected = p.sung + m.correctionCents / 100.0f;

    const bool hadVoice = voicedInHistory_ > 0;
    const int oldest = (newest_ + 1) % kPoints;
    voicedInHistory_ += (p.sung > 0.0f ? 1 : 0) - (history_[static_cast<std::size_t>(oldest)].sung > 0.0f ? 1 : 0);
    history_[static_cast<std::size_t>(oldest)] = p;
    newest_ = oldest;

    int target = p.sung > 0.0f && setup.tuneOn && m.targetHz > 0.0f
        ? juce::roundToInt(hzToNote(m.targetHz, setup.referenceHz) - setup.transpose) : -1;
    if (target >= 0 && ! isInScale(setup.key, setup.scale, target)) target = -1;   // still gliding: no lane to light up
    const bool targetChanged = target != targetNote_;
    targetNote_ = target;

    const bool moved = followVoice(p.sung);
    if (setupChanged || moved || targetChanged) repaint();
    else if (hadVoice || voicedInHistory_ > 0) repaint(plotArea());   // silent and empty: nothing to do
}

PitchDisplay::NoteSpan PitchDisplay::visibleNotes() const
{
    const float top = centre_ + yFor(centre_) / kLane;
    return {juce::roundToInt(std::floor(top - static_cast<float>(getHeight()) / kLane)), juce::roundToInt(std::ceil(top))};
}

void PitchDisplay::paint(juce::Graphics& g)
{
    g.fillAll(colour::ground);
    paintLanes(g);
    paintLegend(g);   // under the voice, so it never hides a note
    if (voicedInHistory_ > 0) {
        juce::Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(plotArea());
        paintVoice(g);
    } else {
        paintEmpty(g);
    }
    if (g.getClipBounds().getX() < kKeysWidth) paintKeys(g);
}

void PitchDisplay::paintLanes(juce::Graphics& g) const
{
    const auto plot = plotArea().toFloat();
    const auto [low, high] = visibleNotes();

    for (int note = low; note <= high; ++note) {
        const float y = yFor(static_cast<float>(note));
        if (! isInScale(setup_.key, setup_.scale, note)) continue;
        if (note == targetNote_) {
            g.setColour(colour::turquoise.withAlpha(0.22f));
            g.fillRect(plot.getX(), y - kLane * 0.5f, plot.getWidth(), kLane);
        }
        const bool root = setup_.scale != kChromatic && isInScale(setup_.key, setup_.scale, note)
                       && ((note - setup_.key) % 12 + 12) % 12 == 0;
        g.setColour(root ? colour::saffron.withAlpha(0.6f) : colour::line);
        g.fillRect(plot.getX(), y - 0.5f, plot.getWidth(), 1.0f);
    }
}

void PitchDisplay::paintKeys(juce::Graphics& g) const
{
    const auto [low, high] = visibleNotes();
    g.setColour(colour::plane);
    g.fillRect(0, 0, kKeysWidth, getHeight());

    for (int note = low; note <= high; ++note) {
        const bool used = isInScale(setup_.key, setup_.scale, note);
        const auto key = juce::Rectangle<float>(0.0f, yFor(static_cast<float>(note)) - kLane * 0.5f,
                                                static_cast<float>(kKeysWidth), kLane);
        // A label cut by the edge is worse than none.
        if (key.getY() < 0.0f || key.getBottom() > static_cast<float>(getHeight())) continue;
        const bool target = note == targetNote_;
        if (target) {
            g.setColour(colour::turquoise);
            g.fillRect(key);
        }
        // In Chromatic every lane is allowed; naming only the white keys keeps it readable.
        if (used && (setup_.scale != kChromatic || ! isSharp(note) || target))
            drawText(g, noteName(note), key.toNearestInt().withTrimmedLeft(8),
                     target ? colour::ink : colour::soft, size::axis, juce::Justification::centredLeft, target);
    }
}

void PitchDisplay::paintVoice(juce::Graphics& g) const
{
    juce::Path sung, corrected, gap;
    int runStart = -1;   // age of the oldest point of the current run

    const auto closeRun = [&](int endAge) {
        if (runStart < 0) return;
        const auto sungStart = juce::Point<float>(xFor(runStart), yFor(at(runStart).sung));
        sung.startNewSubPath(sungStart);
        for (int a = runStart - 1; a >= endAge; --a) sung.lineTo(xFor(a), yFor(at(a).sung));
        if (runStart == endAge) sung.lineTo(sungStart.translated(1.0f, 0.0f));

        // Autotune may have been switched on or off in the middle of a note.
        for (int a = runStart; a >= endAge; --a) {
            if (! (at(a).corrected > 0.0f)) continue;
            const int first = a;
            corrected.startNewSubPath(xFor(a), yFor(at(a).corrected));
            gap.startNewSubPath(xFor(a), yFor(at(a).corrected));
            while (a - 1 >= endAge && at(a - 1).corrected > 0.0f) {
                --a;
                corrected.lineTo(xFor(a), yFor(at(a).corrected));
                gap.lineTo(xFor(a), yFor(at(a).corrected));
            }
            for (int b = a; b <= first; ++b) gap.lineTo(xFor(b), yFor(at(b).sung));
            gap.closeSubPath();
        }
        runStart = -1;
    };

    for (int age = kPoints - 1; age >= 0; --age) {
        const bool voiced = at(age).sung > 0.0f;
        const bool jump = voiced && runStart >= 0 && std::abs(at(age).sung - at(age + 1).sung) > kMaxStep;
        if (! voiced || jump) closeRun(age + 1);
        if (voiced && runStart < 0) runStart = age;
    }
    closeRun(0);

    g.setColour(colour::coral.withAlpha(0.28f));
    g.fillPath(gap);
    g.setColour(colour::coral);
    g.strokePath(sung, juce::PathStrokeType(1.6f));
    g.setColour(colour::turquoise);
    g.strokePath(corrected, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void PitchDisplay::paintLegend(juce::Graphics& g) const
{
    auto area = plotArea().removeFromTop(kLegendHeight).reduced(8, 3);
    const auto entry = [&](const char* name, juce::Colour c) {
        const auto cell = area.removeFromLeft(27 + juce::GlyphArrangement::getStringWidthInt(font(size::label), tr(name)));
        g.setColour(colour::ground);
        g.fillRect(cell);
        g.setColour(c);
        g.fillRect(cell.getX() + 2, cell.getCentreY() - 1, 14, 3);
        drawText(g, tr(name), cell.withTrimmedLeft(21), colour::text, size::label);
    };
    entry("Söylediğin", colour::coral);
    if (setup_.tuneOn) entry("Düzeltilen", colour::turquoise);

    const auto& now = at(0);
    if (! (now.sung > 0.0f)) return;
    juce::String text = noteName(juce::roundToInt(now.sung));
    if (now.corrected > 0.0f && showsCents_) {
        const int cents = juce::roundToInt((now.corrected - now.sung) * 100.0f);
        text << "   " << (cents > 0 ? "+" : "") << cents << " cent";
    }
    const auto cell = area.removeFromRight(6 + juce::GlyphArrangement::getStringWidthInt(font(size::section, true), text));
    g.setColour(colour::ground);
    g.fillRect(cell);
    drawText(g, text, cell, colour::text, size::section, juce::Justification::centredRight, true);
}

void PitchDisplay::paintEmpty(juce::Graphics& g) const
{
    const auto band = plotArea().withSizeKeepingCentre(470, 26);
    g.setColour(colour::ground);
    g.fillRect(band);
    drawText(g, tr("Şarkı söyle veya kaydı çal, notaların burada görünsün."), band, colour::text, size::section,
             juce::Justification::centred);
}

} // namespace nefes::ui
