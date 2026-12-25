// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Saturator.h"

#include <utility>

namespace nefes {

namespace {
constexpr int kUpdateEvery = 16;
constexpr double kDcBlockHz = 7.0;
constexpr double kToneHz = 10000.0, kToneQ = 0.6;
constexpr float kTopLossDb = 3.0f;       // Tape at full drive
constexpr float kTubeBias = 0.46211716f;   // tanh(0.5): the resting point on the curve
constexpr float kWorkingDb = -18.0f;           // phrase level the curves are tuned for
constexpr double kReferenceRms = 0.12589254;   // the same as a gain

// What is driven. Below: a strong fundamental would modulate the formants, which is heard as mud.
// Above: sibilants would leave difference tones among the words.
constexpr double kBandLowHz = 250.0, kBandHighHz = 4500.0, kBandHighQ = 0.6;
// Takes the fizz off what the curve adds. The voice itself does not pass this filter.
constexpr double kSmoothHz = 8000.0, kSmoothQ = 0.6;

// A take that is 10 dB quieter is driven 8 dB more: nearly the same sound at any input level, while
// singing louder still pushes harder. Within a phrase the dynamics act on the curve in full.
constexpr float kFollow = 0.8f, kMostUp = 15.0f, kMostDown = -9.0f;

// The table below knows a typical voice. A slow comparison of input and output corrects the rest for
// the real one; it listens only while somebody sings and is far too slow to pump.
constexpr double kListenMs = 700.0;
constexpr float kSingingDb = -16.0f, kMostTrimDb = 6.0f;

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

// Input gains solved for the THD table in docs/design/MIX.md at these settings.
constexpr std::size_t kPoints = 4;
constexpr float kPercent[kPoints] = {15.0f, 30.0f, 50.0f, 100.0f}, kNearlyClean = 0.05f;
constexpr float kDrive[3][kPoints] = {
    {3.125f, 4.89f, 6.968f, 12.65f}, {1.106f, 2.14f, 3.71f, 12.39f}, {4.406f, 6.496f, 9.357f, 18.02f}};

float driveFor(std::size_t type, float percent) noexcept
{
    const float* d = kDrive[type];
    if (percent <= kPercent[0]) return kNearlyClean + (d[0] - kNearlyClean) * percent / kPercent[0];
    std::size_t i = 1;
    while (i + 1 < kPoints && percent > kPercent[i]) ++i;
    return d[i - 1] * std::pow(d[i] / d[i - 1], (percent - kPercent[i - 1]) / (kPercent[i] - kPercent[i - 1]));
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
    for (auto* line : {&dry_, &band_}) line->assign(static_cast<std::size_t>(std::max(1, latencySamples())), 0.0f);
    bandLow_.setCoeffs(design::highpass1(kBandLowHz, fs_));
    bandHigh_.setCoeffs(design::lowpass(kBandHighHz, kBandHighQ, fs_));
    smooth_.setCoeffs(design::lowpass(kSmoothHz, kSmoothQ, fs_));
    level_.prepare(fs_, kWorkingDb);
    listen_ = onePole(kListenMs, fs_);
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
    for (Biquad* f : {&tone_, &dcBlock_, &bandLow_, &bandHigh_, &smooth_}) f->reset();
    level_.reset();
    reach_ = 1.0f;
    trim_ = 1.0f;
    reachStep_ = trimStep_ = 0.0f;
    inPower_ = outPower_ = kReferenceRms * kReferenceRms;
    for (auto* line : {&dry_, &band_}) std::fill(line->begin(), line->end(), 0.0f);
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

void Saturator::followPhrase() noexcept
{
    const float gain = dbToGain(std::clamp(kFollow * (kWorkingDb - level_.phraseDb()), kMostDown, kMostUp));
    reachStep_ = (gain - reach_) / static_cast<float>(PhraseLevel::kPeriod);
}

void Saturator::matchLoudness() noexcept
{
    const float gain = dbToGain(std::clamp(powerToDb(inPower_) - powerToDb(outPower_), -kMostTrimDb, kMostTrimDb));
    trimStep_ = (gain - trim_) / static_cast<float>(PhraseLevel::kPeriod);
}

float Saturator::pushDelayed(std::vector<float>& line, float x) const noexcept
{
    return latencySamples() > 0 ? std::exchange(line[dryPos_], x) : x;
}

void Saturator::process(float* mono, int n) noexcept
{
    const auto factor = static_cast<std::size_t>(oversampler_.factor());
    Setting now = lookup(tables_[type_], drive_.current()), before = lookup(tables_[previousType_], drive_.current());

    for (int i = 0; i < n; ++i) {
        if (untilUpdate_ == 0) {
            if (topLoss_.isMoving()) updateTone();
            untilUpdate_ = kUpdateEvery;
        }
        --untilUpdate_;

        const float x = sanitize(mono[i]);
        const auto band = static_cast<float>(bandHigh_.process(bandLow_.process(x)));
        const float dry = pushDelayed(dry_, x), dryBand = pushDelayed(band_, band);
        if (++dryPos_ == dry_.size()) dryPos_ = 0;

        reach_ += reachStep_;
        trim_ += trimStep_;
        if (level_.push(x)) {
            followPhrase();
            matchLoudness();
        }
        if (drive_.isMoving()) {
            const float percent = drive_.next();
            now = lookup(tables_[type_], percent);
            before = lookup(tables_[previousType_], percent);
        }

        std::array<float, Oversampler::maxFactor> high {};
        oversampler_.up(reach_ * band, high.data());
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

        const double driven = oversampler_.down(high.data()) / reach_;
        const double added = smooth_.process(dcBlock_.process(driven - dryBand));
        const double raw = tone_.process(dry + added), wet = trim_ * raw;
        if (level_.aboveDb() > kSingingDb) {
            inPower_ += listen_ * (static_cast<double>(dry) * dry - inPower_);
            outPower_ += listen_ * (raw * raw - outPower_);
        }
        const float mix = wet_.next();
        mono[i] = mix <= 0.0f ? dry : static_cast<float>(dry + mix * (wet - dry));
    }
    for (Biquad* f : {&tone_, &dcBlock_, &bandLow_, &bandHigh_, &smooth_}) f->flush();
}

} // namespace nefes
