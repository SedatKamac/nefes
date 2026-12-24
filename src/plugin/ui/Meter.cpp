// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Meter.h"

namespace nefes::ui {
namespace {

constexpr float kFloorDb = -60.0f;
constexpr float kFallPerFrame = 26.0f / kFramesPerSecond;           // dB
constexpr float kMaxReduction = 20.0f;
constexpr float kReductionFallPerFrame = 40.0f / kFramesPerSecond;  // dB
constexpr int kClipHeight = 6, kScaleWidth = 20, kNumberWidth = 26;

} // namespace

LevelMeter::LevelMeter(const juce::String& title, juce::Colour c) : colour_(c)
{
    setTitle(title);
    setTooltip(title + tr(": en yüksek noktalar -12 ile -6 dB arasında olsun. Kırmızı işaret bozulma demektir, tıklayınca silinir."));
}

juce::Rectangle<int> LevelMeter::barArea() const
{
    return getLocalBounds().withTrimmedTop(kClipHeight + 3).withTrimmedRight(kScaleWidth).reduced(0, 4);
}

int LevelMeter::yFor(float db) const
{
    const auto bar = barArea();
    return bar.getBottom() - juce::roundToInt(juce::jmap(juce::jlimit(kFloorDb, 0.0f, db), kFloorDb, 0.0f, 0.0f,
                                                         static_cast<float>(bar.getHeight())));
}

void LevelMeter::setLevel(float db)
{
    const int before = yFor(shown_);
    shown_ = juce::jmax(kFloorDb, db, shown_ - kFallPerFrame);
    const int after = yFor(shown_);
    if (after != before)
        repaint(barArea().withTop(juce::jmin(before, after)).withBottom(juce::jmax(before, after)));
    if (db >= -0.05f && ! clipped_) {
        clipped_ = true;
        repaint(getLocalBounds().removeFromTop(kClipHeight + 1));
    }
}

void LevelMeter::mouseDown(const juce::MouseEvent&)
{
    clipped_ = false;
    repaint();
}

void LevelMeter::paint(juce::Graphics& g)
{
    const auto bar = barArea();
    g.setColour(clipped_ ? colour::alarm : colour::raised);
    g.fillRect(getLocalBounds().removeFromTop(kClipHeight).withWidth(bar.getWidth()));

    g.setColour(colour::raised);
    g.fillRect(bar);
    g.setColour(colour_);
    g.fillRect(bar.withTop(yFor(shown_)));

    for (const int db : {0, -12, -24, -48}) {
        const int y = yFor(static_cast<float>(db));
        g.setColour(colour::ground);
        g.fillRect(bar.getX(), y, bar.getWidth(), 1);
        drawText(g, juce::String(db), {bar.getRight() + 3, y - 6, kScaleWidth - 3, 12}, colour::soft, size::axis);
    }
}

ReductionMeter::ReductionMeter()
{
    setTitle(tr("Kısma miktarı"));
    setTooltip(tr("Modülün sesi o anda kaç dB kıstığı."));
}

void ReductionMeter::setReduction(float db)
{
    const float next = juce::jmax(0.0f, db, shown_ - kReductionFallPerFrame);
    if (juce::roundToInt(next * 10.0f) == juce::roundToInt(shown_ * 10.0f)) return;
    shown_ = next;
    repaint();
}

void ReductionMeter::paint(juce::Graphics& g)
{
    auto area = getLocalBounds();
    const auto number = area.removeFromRight(kNumberWidth);
    const auto bar = area.withSizeKeepingCentre(area.getWidth(), 6);
    g.setColour(colour::track);
    g.fillRect(bar);
    g.setColour(colour::coral);
    g.fillRect(bar.withWidth(juce::roundToInt(static_cast<float>(bar.getWidth()) * juce::jmin(1.0f, shown_ / kMaxReduction))));
    const bool idle = shown_ < 0.05f;
    drawText(g, idle ? juce::String("0") : juce::String(-shown_, 1), number, idle ? colour::soft : colour::text,
             size::axis, juce::Justification::centredRight);
}

} // namespace nefes::ui
