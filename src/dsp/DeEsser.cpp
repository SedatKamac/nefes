// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "DeEsser.h"

namespace nefes {

namespace {
constexpr int kUpdateEvery = 16;
constexpr double kDetectorMs = 2.0, kAttackMs = 1.0, kReleaseMs = 60.0;
constexpr float kMaxReductionDb = 12.0f;
// High band relative to the full signal: vowels sit near -20 dB, an "s" near -2 dB.
constexpr float kStartDb = -12.0f, kFullDb = -3.0f;
// Below the floor there is only room noise; reduction fades in over 5 dB above it.
constexpr float kFloorDb = -55.0f, kFloorFadeDb = 5.0f;
constexpr double kButterworthQ = 0.70710678118654752;
}

void DeEsser::prepare(double sampleRate, int)
{
    fs_ = sampleRate;
    rmsCoeff_ = onePole(kDetectorMs, fs_);
    attackCoeff_ = onePole(kAttackMs, fs_);
    releaseCoeff_ = onePole(kReleaseMs, fs_);
    freq_.prepare(fs_, 30.0);
    amount_.prepare(fs_, 10.0);
    updateCrossover();
    reset();
}

void DeEsser::reset() noexcept
{
    for (auto& f : low_) f.reset();
    for (auto& f : high_) f.reset();
    highPower_ = fullPower_ = reductionDb_ = 0.0;
    freq_.reset();
    amount_.reset();
    untilUpdate_ = 0;
    if (freq_.current() > 0.0f) updateCrossover();
    meter_.store(0.0f, std::memory_order_relaxed);
}

void DeEsser::setParams(const ParamValues& v) noexcept
{
    const bool first = freq_.current() <= 0.0f;
    freq_.setTarget(std::log2(v.get(P::deessFreq)));
    if (first) updateCrossover();
    amount_.setTarget(v.on(P::deessOn) ? v.get(P::deessAmount) * 0.01f : 0.0f);
}

void DeEsser::updateCrossover() noexcept
{
    const double hz = std::exp2(static_cast<double>(freq_.skip(kUpdateEvery)));
    for (auto& f : low_) f.setCoeffs(design::lowpass(hz, kButterworthQ, fs_));
    for (auto& f : high_) f.setCoeffs(design::highpass(hz, kButterworthQ, fs_));
}

void DeEsser::process(float* mono, int n) noexcept
{
    float deepest = 0.0f;
    for (int i = 0; i < n; ++i) {
        if (untilUpdate_ == 0) {
            if (freq_.isMoving()) updateCrossover();
            untilUpdate_ = kUpdateEvery;
        }
        --untilUpdate_;

        const double x = sanitize(mono[i]);
        const double low = low_[1].process(low_[0].process(x));
        const double high = high_[1].process(high_[0].process(x));
        highPower_ += rmsCoeff_ * (high * high + 1.0e-20 - highPower_);
        fullPower_ += rmsCoeff_ * (x * x + 1.0e-20 - fullPower_);

        const float fullDb = powerToDb(fullPower_);
        const float share = std::clamp((powerToDb(highPower_) - fullDb - kStartDb) / (kFullDb - kStartDb), 0.0f, 1.0f);
        const float audible = std::clamp((fullDb - kFloorDb) / kFloorFadeDb, 0.0f, 1.0f);
        const double target = kMaxReductionDb * share * audible;
        reductionDb_ += (target > reductionDb_ ? attackCoeff_ : releaseCoeff_) * (target - reductionDb_);

        const float db = static_cast<float>(reductionDb_) * amount_.next();
        deepest = std::max(deepest, db);
        mono[i] = static_cast<float>(low + (db > 1.0e-4f ? high * dbToGain(-db) : high));
    }
    for (auto& f : low_) f.flush();
    for (auto& f : high_) f.flush();
    meter_.store(deepest, std::memory_order_relaxed);
}

} // namespace nefes
