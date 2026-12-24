// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "ModuleGraph.h"

#include <cmath>

namespace nefes::ui {
namespace {

constexpr float kEqRangeDb = 15.0f, kEqLowHz = 20.0f, kEqHighHz = 20000.0f;
constexpr float kMaxReduction = 20.0f;

// Analogue magnitudes in dB at r = f / f0, with the corner values of dsp/Eq.cpp.
struct Shape { double n2, n1, n0, d2, d1, d0; };

double magnitudeDb(const Shape& s, double r)
{
    const double r2 = r * r, nr = s.n0 - s.n2 * r2, dr = s.d0 - s.d2 * r2;
    return 10.0 * std::log10((nr * nr + s.n1 * s.n1 * r2) / (dr * dr + s.d1 * s.d1 * r2));
}

double bellDb(double hz, double f0, double q, double gainDb)
{
    const double a = std::pow(10.0, gainDb / 40.0);
    return magnitudeDb({1.0, a / q, 1.0, 1.0, 1.0 / (a * q), 1.0}, hz / f0);
}

double lowShelfDb(double hz, double f0, double q, double gainDb)
{
    const double a = std::pow(10.0, gainDb / 40.0), m = std::sqrt(a) / q;
    return magnitudeDb({a, a * m, a * a, a, m, 1.0}, hz / f0);
}

double highShelfDb(double hz, double f0, double q, double gainDb)
{
    const double a = std::pow(10.0, gainDb / 40.0), m = std::sqrt(a) / q;
    return magnitudeDb({a * a, a * m, a, 1.0, m, a}, hz / f0);
}

// The three curves and drive points of dsp/Saturator.cpp, scaled so that full level stays full level.
float saturate(int type, float u)
{
    constexpr float bias = 0.46211716f;   // tanh(0.5)
    if (type == 2) return std::erf(u);
    const float t = std::tanh(u);
    return type == 0 ? t : t * (1.0f - bias * bias) / (1.0f + t * bias);
}

float driveGain(int type, float percent)
{
    static constexpr std::array<std::array<float, 3>, 3> kPoints {{{1.386f, 3.53f, 7.35f}, {0.243f, 1.236f, 4.427f}, {1.961f, 6.754f, 18.31f}}};
    const auto& d = kPoints[static_cast<std::size_t>(type)];
    if (percent <= 15.0f) return 0.05f + (d[0] - 0.05f) * percent / 15.0f;
    if (percent <= 50.0f) return d[0] * std::pow(d[1] / d[0], (percent - 15.0f) / 35.0f);
    return d[1] * std::pow(d[2] / d[1], (percent - 50.0f) / 50.0f);
}

void baseline(juce::Graphics& g, juce::Rectangle<float> area, float y)
{
    g.setColour(colour::line);
    g.fillRect(area.getX(), y - 0.5f, area.getWidth(), 1.0f);
}

void caption(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification where)
{
    drawText(g, text, area.toNearestInt().reduced(6, 3), colour::soft, size::axis, where);
}

} // namespace

float eqResponseDb(const ParamValues& v, float hz)
{
    const double f = static_cast<double>(hz);
    const auto get = [&v](ParamId id) { return static_cast<double>(v.get(id)); };
    double db = lowShelfDb(f, 180.0, 0.7, get(ParamId::eqBodyGain))
              + bellDb(f, get(ParamId::eqMudFreq), 1.2, get(ParamId::eqMudGain))
              + bellDb(f, get(ParamId::eqPresenceFreq), 0.8, get(ParamId::eqPresenceGain))
              + highShelfDb(f, 10000.0, 0.6, get(ParamId::eqAirGain));
    if (get(ParamId::eqLowCut) > 20.5)      // third order Butterworth
        db -= 10.0 * std::log10(1.0 + std::pow(get(ParamId::eqLowCut) / f, 6.0));
    if (get(ParamId::eqHighCut) < 19995.0)  // second order Butterworth
        db -= 10.0 * std::log10(1.0 + std::pow(f / get(ParamId::eqHighCut), 4.0));
    return static_cast<float>(db);
}

ModuleGraph::ModuleGraph(const ModuleSpec& spec) : spec_(spec)
{
    setOpaque(true);
    switch (spec.graph) {
    case GraphKind::reduction: setTitle(tr("Kısma geçmişi")); setTooltip(tr("Son 6 saniyede sesin ne kadar kısıldığı. Mercan ne kadar aşağı inerse o kadar çok kısılmış demektir.")); break;
    case GraphKind::eq: setTitle(tr("EQ eğrisi")); setTooltip(tr("Soldan sağa kalından tize; çizginin üstü artan, altı azalan bölgeler.")); break;
    case GraphKind::saturation: setTitle(tr("Doygunluk eğrisi")); setTooltip(tr("İnce çizgi temiz ses. Kalın çizgi ondan ne kadar ayrılıp yatıklaşırsa ses o kadar doygun olur.")); break;
    case GraphKind::doubler: setTitle(tr("Doubler yerleşimi")); setTooltip(tr("Ortadaki ana ses, yanlardakiler eklenen kopyalar.")); break;
    case GraphKind::delay: setTitle(tr("Yankı tekrarları")); setTooltip(tr("Her çubuk bir tekrar; yüksekliği seviyesi, yönü sağ veya sol taraf.")); break;
    case GraphKind::reverb: setTitle(tr("Reverb kuyruğu")); setTooltip(tr("Baştaki boşluk Pre-Delay, sonrası mekânın sönmesi.")); break;
    case GraphKind::none: break;
    }
}

void ModuleGraph::refresh(const ParamValues& values, const Meters& meters)
{
    if (spec_.graph == GraphKind::reduction && spec_.reduction != nullptr) {
        const float now = meters.*spec_.reduction;
        newest_ = (newest_ + 1) % reduction_.size();
        reduction_[newest_] = now;
        const bool quiet = std::all_of(reduction_.begin(), reduction_.end(), [](float r) { return r < 0.05f; });
        if (! quiet || ! quiet_) repaint();
        quiet_ = quiet;
        return;
    }
    if (values.v != values_.v) {
        values_ = values;
        repaint();
    }
}

void ModuleGraph::paint(juce::Graphics& g)
{
    g.fillAll(colour::ground);
    const auto area = getLocalBounds().toFloat();
    switch (spec_.graph) {
    case GraphKind::reduction: paintReduction(g, area); break;
    case GraphKind::eq: paintEq(g, area); break;
    case GraphKind::saturation: paintSaturation(g, area); break;
    case GraphKind::doubler: paintDoubler(g, area); break;
    case GraphKind::delay: paintDelay(g, area); break;
    case GraphKind::reverb: paintReverb(g, area); break;
    case GraphKind::none: break;
    }
}

void ModuleGraph::paintReduction(juce::Graphics& g, juce::Rectangle<float> area) const
{
    for (const float db : {6.0f, 12.0f}) {
        const float y = area.getY() + db / kMaxReduction * area.getHeight();
        baseline(g, area, y);
        drawText(g, juce::String(-juce::roundToInt(db)), {6, juce::roundToInt(y) - 13, 30, 12}, colour::soft, size::axis);
    }
    juce::Path shape;
    shape.startNewSubPath(area.getTopLeft());
    const std::size_t n = reduction_.size();
    for (std::size_t i = 0; i < n; ++i) {
        const float db = juce::jlimit(0.0f, kMaxReduction, reduction_[(newest_ + 1 + i) % n]);
        shape.lineTo(area.getX() + area.getWidth() * static_cast<float>(i) / static_cast<float>(n - 1),
                     area.getY() + area.getHeight() * db / kMaxReduction);
    }
    shape.lineTo(area.getTopRight());
    shape.closeSubPath();
    g.setColour(colour::coral);
    g.fillPath(shape);
    caption(g, quiet_ ? tr("Şu an kısma yok") : tr("Son 6 saniye, dB"), area, juce::Justification::bottomRight);
}

void ModuleGraph::paintEq(juce::Graphics& g, juce::Rectangle<float> area) const
{
    const auto xOf = [&](float hz) {
        return area.getX() + area.getWidth() * std::log(hz / kEqLowHz) / std::log(kEqHighHz / kEqLowHz);
    };
    const auto yOf = [&](float db) {
        return area.getCentreY() - juce::jlimit(-kEqRangeDb * 1.2f, kEqRangeDb * 1.2f, db) / kEqRangeDb * area.getHeight() * 0.5f;
    };
    struct Mark { float hz; const char* name; };
    for (const auto& m : {Mark {100.0f, "100"}, Mark {300.0f, "300"}, Mark {1000.0f, "1k"}, Mark {3000.0f, "3k"}, Mark {10000.0f, "10k"}}) {
        g.setColour(colour::line);
        g.fillRect(xOf(m.hz), area.getY(), 1.0f, area.getHeight());
        drawText(g, m.name, {juce::roundToInt(xOf(m.hz)) + 4, juce::roundToInt(area.getBottom()) - 15, 30, 12}, colour::soft, size::axis);
    }
    baseline(g, area, area.getCentreY());

    juce::Path curve;
    for (float x = 0.0f; x <= area.getWidth(); x += 2.0f) {
        const float hz = kEqLowHz * std::pow(kEqHighHz / kEqLowHz, x / area.getWidth());
        const juce::Point<float> p(area.getX() + x, yOf(eqResponseDb(values_, hz)));
        if (x > 0.0f) curve.lineTo(p); else curve.startNewSubPath(p);
    }
    auto fill = curve;
    fill.lineTo(area.getRight(), area.getCentreY());
    fill.lineTo(area.getX(), area.getCentreY());
    fill.closeSubPath();
    const auto tint = values_.on(ParamId::eqOn) ? spec_.colour : colour::soft;
    g.setColour(tint.withAlpha(0.18f));
    g.fillPath(fill);
    g.setColour(tint);
    g.strokePath(curve, juce::PathStrokeType(2.2f));
}

void ModuleGraph::paintSaturation(juce::Graphics& g, juce::Rectangle<float> area) const
{
    const int type = juce::jlimit(0, 2, values_.index(ParamId::satType));
    const float gain = driveGain(type, values_.get(ParamId::satDrive)), mix = values_.get(ParamId::satMix) / 100.0f;
    const float peak = juce::jmax(saturate(type, gain), -saturate(type, -gain));
    const float halfWidth = area.getWidth() * 0.5f, halfHeight = area.getHeight() * 0.5f - 6.0f;
    const auto point = [&](float in, float out) {
        return juce::Point<float>(area.getCentreX() + in * halfWidth, area.getCentreY() - out * halfHeight);
    };
    baseline(g, area, area.getCentreY());
    g.setColour(colour::line);
    g.fillRect(area.getCentreX() - 0.5f, area.getY(), 1.0f, area.getHeight());
    g.setColour(colour::soft);
    g.drawLine({point(-1.0f, -1.0f), point(1.0f, 1.0f)}, 1.0f);

    juce::Path curve;
    constexpr int steps = 120;
    for (int i = 0; i <= steps; ++i) {
        const float in = 2.0f * static_cast<float>(i) / steps - 1.0f;
        const auto p = point(in, in + mix * (saturate(type, gain * in) / peak - in));
        if (i > 0) curve.lineTo(p); else curve.startNewSubPath(p);
    }
    g.setColour(values_.on(ParamId::satOn) ? spec_.colour : colour::soft);
    g.strokePath(curve, juce::PathStrokeType(2.2f));
    caption(g, tr("Giren"), area, juce::Justification::bottomRight);
    caption(g, tr("Çıkan"), area, juce::Justification::topLeft);
}

void ModuleGraph::paintDoubler(juce::Graphics& g, juce::Rectangle<float> area) const
{
    const float base = area.getBottom() - 20.0f, full = base - area.getY() - 8.0f;
    const float reach = area.getWidth() * 0.42f * values_.get(ParamId::doublerWidth) / 100.0f;
    const float level = 0.5f * values_.get(ParamId::doublerAmount) / 100.0f;
    baseline(g, area, base);
    const auto bar = [&](float x, float height, float width, juce::Colour c) {
        g.setColour(c);
        g.fillRect(juce::Rectangle<float>(width, height).withCentre({x, base - height * 0.5f}));
    };
    const auto tint = values_.on(ParamId::doublerOn) ? spec_.colour : colour::soft;
    bar(area.getCentreX(), full, 10.0f, colour::text);
    bar(area.getCentreX() - reach - 11.0f, full * level, 8.0f, tint);
    bar(area.getCentreX() + reach + 11.0f, full * level, 8.0f, tint);
    caption(g, "L", area, juce::Justification::bottomLeft);
    caption(g, tr("Ana ses"), area, juce::Justification::centredBottom);
    caption(g, "R", area, juce::Justification::bottomRight);
}

void ModuleGraph::paintDelay(juce::Graphics& g, juce::Rectangle<float> area) const
{
    // Beats per entry of kNoteNames.
    static constexpr std::array<float, 8> kBeats {0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 2.0f / 3.0f, 1.0f, 1.5f, 2.0f};
    const bool sync = values_.on(ParamId::delaySync);
    const float step = sync ? kBeats[static_cast<std::size_t>(juce::jlimit(0, 7, values_.index(ParamId::delayNote)))]
                            : values_.get(ParamId::delayTime) / 1000.0f;
    const float span = 4.0f;                                   // beats, or seconds
    const float feedback = values_.get(ParamId::delayFeedback) / 100.0f;
    const float side = values_.get(ParamId::delayPingPong) / 100.0f;
    const float half = area.getHeight() * 0.5f - 6.0f, centreY = area.getCentreY();

    for (int beat = 1; beat < 4; ++beat) {
        g.setColour(colour::line);
        g.fillRect(area.getX() + area.getWidth() * static_cast<float>(beat) / span, area.getY(), 1.0f, area.getHeight());
    }
    baseline(g, area, centreY);
    g.setColour(colour::text);
    g.fillRect(area.getX() + 2.0f, centreY - half, 4.0f, half * 2.0f);

    g.setColour(values_.on(ParamId::delayOn) ? spec_.colour : colour::soft);
    float level = 1.0f;
    for (int i = 1; static_cast<float>(i) * step <= span && level > 0.02f; ++i, level *= feedback) {
        const float x = area.getX() + area.getWidth() * static_cast<float>(i) * step / span;
        const float weak = level * (1.0f - side), up = i % 2 == 1 ? level : weak, down = i % 2 == 1 ? weak : level;
        g.fillRect(x, centreY - half * up, 4.0f, half * (up + down));
    }
    caption(g, "L", area.withTrimmedLeft(4.0f), juce::Justification::topLeft);
    caption(g, "R", area.withTrimmedLeft(4.0f), juce::Justification::bottomLeft);
    caption(g, sync ? tr("4 vuruş") : tr("4 saniye"), area, juce::Justification::bottomRight);
}

void ModuleGraph::paintReverb(juce::Graphics& g, juce::Rectangle<float> area) const
{
    const float decay = values_.get(ParamId::reverbDecay), pre = values_.get(ParamId::reverbPreDelay) / 1000.0f;
    const float span = decay <= 1.8f ? 2.0f : decay <= 4.5f ? 5.0f : 11.0f;   // seconds
    const float base = area.getBottom() - 18.0f, full = base - area.getY() - 6.0f;
    const auto xOf = [&](float s) { return area.getX() + area.getWidth() * s / span; };
    baseline(g, area, base);

    juce::Path tail;
    tail.startNewSubPath(xOf(pre), base);
    for (int i = 0; i <= 60; ++i) {
        const float t = static_cast<float>(i) / 60.0f;         // level in dB falls evenly to -60 dB
        tail.lineTo(xOf(pre + t * decay), base - full * (1.0f - t));
    }
    tail.closeSubPath();
    const auto tint = values_.on(ParamId::reverbOn) ? spec_.colour : colour::soft;
    g.setColour(tint.withAlpha(0.35f));
    g.fillPath(tail);
    g.setColour(tint);
    g.strokePath(tail, juce::PathStrokeType(1.8f));
    g.setColour(colour::text);
    g.fillRect(area.getX() + 2.0f, base - full, 4.0f, full);
    caption(g, tr("Söz"), area, juce::Justification::bottomLeft);
    caption(g, juce::String(juce::roundToInt(span)) + " s", area, juce::Justification::bottomRight);
}

} // namespace nefes::ui
