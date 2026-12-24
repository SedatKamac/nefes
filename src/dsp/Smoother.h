// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Click-free parameter ramps and the few level helpers every module needs.
#pragma once

#include <algorithm>
#include <cmath>

namespace nefes {

inline float dbToGain(float db) noexcept { return std::exp(db * 0.11512925465f); }

// Floor of -200 dB, so silence never becomes -inf.
inline float gainToDb(float gain) noexcept { return 8.6858896381f * std::log(std::max(gain, 1.0e-10f)); }
inline float powerToDb(double power) noexcept
{
    return 4.3429448190f * std::log(static_cast<float>(std::max(power, 1.0e-20)));
}

// Replaces NaN, infinity and absurd values by silence, so one bad host sample
// cannot poison a filter state. Do not compile with -ffast-math.
inline float sanitize(float x) noexcept { return std::abs(x) <= 1.0e4f ? x : 0.0f; }

// y += onePole(ms, fs) * (x - y) covers 63% of a step in `ms`.
inline double onePole(double ms, double sampleRate) noexcept
{
    return 1.0 - std::exp(-1000.0 / (std::max(ms, 1.0e-3) * sampleRate));
}

// Linear ramp. The first setTarget() after prepare() jumps, later ones glide.
//
//     s.prepare(sampleRate, 20.0);   // in prepare()
//     s.setTarget(value);            // in setParams(), any time
//     gain = s.next();               // once per sample
class Smoother {
public:
    void prepare(double sampleRate, double rampMs) noexcept
    {
        length_ = std::max(1, static_cast<int>(sampleRate * rampMs * 0.001));
        left_ = 0;
        primed_ = false;
    }

    // Finishes a running ramp at once. The target is kept.
    void reset() noexcept { value_ = target_; left_ = 0; }

    void setTarget(float target) noexcept
    {
        if (!primed_) {
            primed_ = true;
            target_ = target;
            reset();
        } else if (target != target_) {
            target_ = target;
            left_ = length_;
            step_ = (target_ - value_) / static_cast<float>(length_);
        }
    }

    float next() noexcept
    {
        if (left_ > 0) value_ = --left_ == 0 ? target_ : value_ + step_;
        return value_;
    }

    // Same as calling next() n times.
    float skip(int n) noexcept
    {
        if (left_ > 0) {
            const int steps = std::min(n, left_);
            left_ -= steps;
            value_ = left_ == 0 ? target_ : value_ + step_ * static_cast<float>(steps);
        }
        return value_;
    }

    float current() const noexcept { return value_; }
    float target() const noexcept { return target_; }
    bool isMoving() const noexcept { return left_ > 0; }

private:
    float value_ = 0.0f, target_ = 0.0f, step_ = 0.0f;
    int length_ = 1, left_ = 0;
    bool primed_ = false;
};

} // namespace nefes
