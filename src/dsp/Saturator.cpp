// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Saturator.h"

namespace nefes {

namespace {
constexpr int kUpdateEvery = 16;
constexpr double kDcBlockHz = 7.0;
constexpr double kToneHz = 10000.0, kToneQ = 0.6;
constexpr float kTopLossDb = 3.0f;       // Tape at full drive
constexpr float kTubeBias = 0.46211716f;   // tanh(0.5): the resting point on the curve
constexpr double kReferenceRms = 0.12589254;   // -18 dBFS

enum : std::size_t { tape, tube, hard };

// Unit-gain curves; the drive goes into u.
float shape(std::size_t type, float u) noexcept
{
    if (type != hard) {
        const float t = std::tanh(u);
        if (type == tape) return t;
        // tanh(u + 0.5) - tanh(0.5) by the addition theorem: exactly zero at rest.
        return t * (1.0f - kTubeBias * kTubeBias) / (1.0f + t * kTubeBias);
    }
    // A tight knee whose harmonics still die out fast, unlike u / (1 + u^4)^(1/4).
    return std::erf(u);
}

// Input gains solved for the THD table in docs/design/MIX.md at 15, 50 and 100%.
constexpr float kNearlyClean = 0.05f;
constexpr float kDrive[3][3] = {{1.386f, 3.53f, 7.35f}, {0.243f, 1.236f, 4.427f}, {1.961f, 6.754f, 18.31f}};

float driveFor(std::size_t type, float percent) noexcept
{
    const float* d = kDrive[type];
    if (percent <= 15.0f) return kNearlyClean + (d[0] - kNearlyClean) * percent / 15.0f;
    if (percent <= 50.0f) return d[0] * std::pow(d[1] / d[0], (percent - 15.0f) / 35.0f);
    return d[1] * std::pow(d[2] / d[1], (percent - 50.0f) / 50.0f);
}

// Output gain that keeps the RMS of a voice at -18 dBFS. Speech amplitudes are
// close to a Laplace distribution, so integrate the curve over that.
float compensationFor(std::size_t type, float drive) noexcept
{
    constexpr int points = 300;
    constexpr double b = kReferenceRms / std::numbers::sqrt2, top = 12.0 * b;
    double weight = 0.0, mean = 0.0, power = 0.0, inPower = 0.0;
    for (int i = 0; i < points; ++i) {
        const double x = (i + 0.5) * top / points, w = std::exp(-x / b);
        for (const double s : {x, -x}) {
            const double y = shape(type, drive * static_cast<float>(s));
            weight += w;
            mean += w * y;
            power += w * y * y;
            inPower += w * s * s;
        }
    }
    mean /= weight;
    return static_cast<float>(std::sqrt(inPower / weight / (power / weight - mean * mean)));
}
}

void Saturator::prepare(double sampleRate, int)
{
    fs_ = sampleRate;
    for (std::size_t t = 0; t < kTypes; ++t)
        for (std::size_t i = 0; i < kSteps; ++i) {
            const float drive = driveFor(t, static_cast<float>(i));
            tables_[t][i] = {drive, compensationFor(t, drive)};
        }
    oversampler_.prepare(fs_);
    dry_.assign(static_cast<std::size_t>(std::max(1, latencySamples())), 0.0f);
    dcBlock_.setCoeffs(design::highpass1(kDcBlockHz, fs_));
    typeFadeStep_ = static_cast<float>(1.0 / (0.010 * fs_));
    drive_.prepare(fs_, 20.0);
    topLoss_.prepare(fs_, 20.0);
    wet_.prepare(fs_, 10.0);
    typeSet_ = false;
    reset();
}

void Saturator::reset() noexcept
{
    oversampler_.reset();
    tone_.reset();
    dcBlock_.reset();
    std::fill(dry_.begin(), dry_.end(), 0.0f);
    dryPos_ = 0;
    untilUpdate_ = 0;
    previousType_ = type_;
    typeFade_ = 1.0f;
    drive_.reset();
    wet_.reset();
    topLoss_.reset();
    updateTone();
}

void Saturator::setParams(const ParamValues& v) noexcept
{
    const auto type = static_cast<std::size_t>(std::clamp(v.index(P::satType), 0, static_cast<int>(kTypes) - 1));
    const bool first = !typeSet_;
    if (first) {
        typeSet_ = true;
        type_ = previousType_ = type;
    } else if (type != type_ && typeFade_ >= 1.0f) {   // a change during a fade waits for its end
        previousType_ = type_;
        type_ = type;
        typeFade_ = 0.0f;
    }
    const float drive = v.get(P::satDrive);
    drive_.setTarget(drive);
    topLoss_.setTarget(type_ == tape ? -kTopLossDb * drive * 0.01f : 0.0f);
    wet_.setTarget(v.on(P::satOn) ? v.get(P::satMix) * 0.01f : 0.0f);
    if (first) updateTone();
}

Saturator::Setting Saturator::lookup(const Table& table, float percent) noexcept
{
    const float p = std::clamp(percent, 0.0f, static_cast<float>(kSteps - 1));
    const auto i = std::min(static_cast<std::size_t>(p), kSteps - 2);
    const float f = p - static_cast<float>(i);
    const Setting &a = table[i], &b = table[i + 1];
    return {a.drive + f * (b.drive - a.drive), a.gain + f * (b.gain - a.gain)};
}

void Saturator::updateTone() noexcept
{
    tone_.setCoeffs(design::highShelf(kToneHz, kToneQ, topLoss_.skip(kUpdateEvery), fs_));
}

void Saturator::process(float* mono, int n) noexcept
{
    const auto factor = static_cast<std::size_t>(oversampler_.factor());
    const bool delayed = latencySamples() > 0;
    Setting now = lookup(tables_[type_], drive_.current()), before = lookup(tables_[previousType_], drive_.current());

    for (int i = 0; i < n; ++i) {
        if (untilUpdate_ == 0) {
            if (topLoss_.isMoving()) updateTone();
            untilUpdate_ = kUpdateEvery;
        }
        --untilUpdate_;

        const float x = sanitize(mono[i]);
        float dry = x;
        if (delayed) {
            dry = dry_[dryPos_];
            dry_[dryPos_] = x;
            if (++dryPos_ == dry_.size()) dryPos_ = 0;
        }

        if (drive_.isMoving()) {
            const float percent = drive_.next();
            now = lookup(tables_[type_], percent);
            before = lookup(tables_[previousType_], percent);
        }

        std::array<float, Oversampler::maxFactor> high {};
        oversampler_.up(x, high.data());
        for (std::size_t k = 0; k < factor; ++k) {
            const float in = high[k];
            float y = now.gain * shape(type_, now.drive * in);
            if (typeFade_ < 1.0f) {
                const float old = before.gain * shape(previousType_, before.drive * in);
                y = old + typeFade_ * (y - old);
            }
            high[k] = y;
        }
        if (typeFade_ < 1.0f) typeFade_ = std::min(1.0f, typeFade_ + typeFadeStep_);

        const double wet = tone_.process(dcBlock_.process(oversampler_.down(high.data())));
        const float mix = wet_.next();
        mono[i] = mix <= 0.0f ? dry : static_cast<float>(dry + mix * (wet - dry));
    }
    tone_.flush();
    dcBlock_.flush();
}

} // namespace nefes
