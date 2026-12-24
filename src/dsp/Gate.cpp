// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Gate.h"

namespace nefes {

namespace {
constexpr double kHysteresisDb = 4.0;
constexpr double kHoldMs = 60.0;
constexpr double kAttackMs = 0.6;      // time constant: 90% open after about 1.4 ms
constexpr double kDetectorMs = 5.0;    // one-pole equivalent of a 10 ms window
constexpr double kSidechainHz = 100.0; // rumble must not open the gate
constexpr double kTimesTo90 = 2.3026;  // gateRelease is the time to 90% closed
}

void Gate::prepare(double sampleRate, int)
{
    fs_ = sampleRate;
    sidechain_.setCoeffs(design::highpass(kSidechainHz, 0.7071, fs_));
    rmsCoeff_ = onePole(kDetectorMs, fs_);
    attackCoeff_ = onePole(kAttackMs, fs_);
    holdLength_ = static_cast<int>(kHoldMs * 0.001 * fs_);
    range_.prepare(fs_, 20.0);
    enabled_.prepare(fs_, 10.0);
    reset();
}

void Gate::reset() noexcept
{
    sidechain_.reset();
    power_ = attenuationDb_ = 0.0;
    holdLeft_ = 0;
    open_ = false;
    range_.reset();
    enabled_.reset();
    meter_.store(0.0f, std::memory_order_relaxed);
}

void Gate::setParams(const ParamValues& v) noexcept
{
    const double threshold = v.get(P::gateThreshold);
    openPower_ = std::pow(10.0, threshold / 10.0);
    closePower_ = std::pow(10.0, (threshold - kHysteresisDb) / 10.0);
    releaseCoeff_ = onePole(v.get(P::gateRelease) / kTimesTo90, fs_);
    range_.setTarget(v.get(P::gateRange));
    enabled_.setTarget(v.on(P::gateOn) ? 1.0f : 0.0f);
}

void Gate::process(float* mono, int n) noexcept
{
    float deepest = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float x = sanitize(mono[i]);
        const double s = sidechain_.process(x);
        power_ += rmsCoeff_ * (s * s + 1.0e-20 - power_);

        if (power_ >= openPower_) open_ = true;
        if (power_ >= closePower_) holdLeft_ = holdLength_;
        else if (holdLeft_ > 0) --holdLeft_;
        else open_ = false;

        const double target = open_ ? 0.0 : range_.next();
        attenuationDb_ += (target < attenuationDb_ ? attackCoeff_ : releaseCoeff_) * (target - attenuationDb_);

        const float db = static_cast<float>(attenuationDb_) * enabled_.next();
        deepest = std::max(deepest, db);
        mono[i] = db > 1.0e-4f ? x * dbToGain(-db) : x;
    }
    sidechain_.flush();
    meter_.store(deepest, std::memory_order_relaxed);
}

} // namespace nefes
