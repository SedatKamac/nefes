// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Private helpers of Doubler, Delay and Reverb: delay lines, crossfaded taps,
// the ducker and the pink-noise grid used to normalise wet levels.
#pragma once

#include "Smoother.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#if defined(__SSE2__) || defined(_M_X64)
#include <immintrin.h>
#endif

namespace nefes::space {

// Coefficients are redesigned at most once per tick and ramped in between. Ticks are
// counted in samples, so the result does not depend on the host's block size.
inline constexpr int kTick = 32;

// Long tails end in denormal numbers, which are very slow on x86.
class FlushDenormals {
public:
#if defined(__SSE2__) || defined(_M_X64)
    FlushDenormals() noexcept : saved_(_mm_getcsr()) { _mm_setcsr(saved_ | 0x8040u); }
    ~FlushDenormals() { _mm_setcsr(saved_); }
#else
    FlushDenormals() noexcept {}
#endif
    FlushDenormals(const FlushDenormals&) = delete;
    FlushDenormals& operator=(const FlushDenormals&) = delete;

private:
    [[maybe_unused]] unsigned saved_ = 0;
};

// Power-of-two ring buffer. clear() is O(1): unwritten history reads as zero.
class DelayLine {
public:
    void prepare(int maxDelay)
    {
        std::size_t size = 16;
        while (size < static_cast<std::size_t>(maxDelay) + 8) size *= 2;
        buffer_.assign(size, 0.0f);
        mask_ = static_cast<std::uint32_t>(size - 1);
        clear();
    }

    void clear() noexcept { position_ = 0; filled_ = 0; }

    void push(float x) noexcept
    {
        buffer_[position_ & mask_] = x;
        ++position_;
        filled_ += filled_ <= mask_ ? 1u : 0u;
    }

    // d = 1 is the most recently pushed sample.
    float at(int d) const noexcept
    {
        const auto u = static_cast<std::uint32_t>(d);
        return u <= filled_ ? buffer_[(position_ - u) & mask_] : 0.0f;
    }

    // Six-point Lagrange interpolation at d + frac, d >= 3, 0 <= frac < 1. Its loss at
    // 8 kHz is below 0.06 dB, so modulated lines keep their high-frequency decay.
    float at(int d, float x) const noexcept
    {
        const float a = x + 2.0f, b = x + 1.0f, e = x - 1.0f, f = x - 2.0f, g = x - 3.0f;
        const float ab = a * b, fg = f * g, xe = x * e;
        return at(d - 2) * (b * xe * fg * (-1.0f / 120.0f)) + at(d - 1) * (a * xe * fg * (1.0f / 24.0f))
             + at(d) * (ab * e * fg * (-1.0f / 12.0f)) + at(d + 1) * (ab * x * fg * (1.0f / 12.0f))
             + at(d + 2) * (ab * xe * g * (-1.0f / 24.0f)) + at(d + 3) * (ab * xe * f * (1.0f / 120.0f));
    }

private:
    std::vector<float> buffer_ = std::vector<float>(16, 0.0f);
    std::uint32_t mask_ = 15, position_ = 0, filled_ = 0;
};

// An integer delay time that crossfades to a new value. The gains sum to one, so a
// feedback loop around the tap never gains energy from the fade.
class FadeTap {
public:
    void prepare(double sampleRate, double fadeMs) noexcept
    {
        step_ = static_cast<float>(1000.0 / (fadeMs * sampleRate));
    }
    void reset() noexcept { from_ = to_ = target_; fade_ = 1.0f; }
    void setTarget(int samples) noexcept { target_ = samples; }

    void advance() noexcept
    {
        if (fade_ < 1.0f) {
            fade_ = std::min(1.0f, fade_ + step_);
        } else if (target_ != to_) {
            from_ = to_;
            to_ = target_;
            fade_ = 0.0f;
        }
    }

    float read(const DelayLine& line) const noexcept
    {
        const float now = line.at(to_);
        return fade_ >= 1.0f ? now : line.at(from_) + fade_ * (now - line.at(from_));
    }

private:
    int from_ = 1, to_ = 1, target_ = 1;
    float fade_ = 1.0f, step_ = 1.0f;
};

// Lowers the wet signal while the singer sings. Full depth above -20 dBFS peak,
// nothing below -45 dBFS, smoothed in dB.
class Ducker {
public:
    void prepare(double sampleRate, double maxDb, double attackMs, double releaseMs) noexcept
    {
        maxDb_ = static_cast<float>(maxDb);
        hold_ = static_cast<float>(1.0 - onePole(12.0, sampleRate));
        attack_ = static_cast<float>(onePole(attackMs, sampleRate / kPeriod));
        release_ = static_cast<float>(onePole(releaseMs, sampleRate / kPeriod));
        reset();
    }

    void reset() noexcept { envelope_ = depth_ = step_ = 0.0f; gain_ = 1.0f; count_ = 0; }
    void setAmount(float zeroToOne) noexcept { amount_ = zeroToOne; }

    float next(float key) noexcept
    {
        envelope_ = std::max(std::abs(key), envelope_ * hold_);
        if (count_ == 0) {
            count_ = kPeriod;
            const float x = std::clamp((gainToDb(envelope_) + 45.0f) / 25.0f, 0.0f, 1.0f);
            const float target = maxDb_ * amount_ * x * x * (3.0f - 2.0f * x);
            depth_ += (target > depth_ ? attack_ : release_) * (target - depth_);
            step_ = (dbToGain(-depth_) - gain_) / static_cast<float>(kPeriod);
        }
        --count_;
        return gain_ += step_;
    }

private:
    static constexpr int kPeriod = 16;
    float maxDb_ = 0.0f, amount_ = 0.0f, hold_ = 0.0f, attack_ = 1.0f, release_ = 1.0f;
    float envelope_ = 0.0f, depth_ = 0.0f, gain_ = 1.0f, step_ = 0.0f;
    int count_ = 0;
};

// Pink noise from 20 Hz to 20 kHz carries the same power in each of these
// logarithmically spaced bands, so a mean over them is a pink-noise level.
inline constexpr int kBands = 24;
using BandPower = std::array<double, kBands>;

struct PinkGrid {
    BandPower tangent {}, cosine {};   // tan(pi f / fs) and cos(2 pi f / fs)

    void prepare(double sampleRate) noexcept
    {
        for (int k = 0; k < kBands; ++k) {
            const double f = 20.0 * std::pow(1000.0, (k + 0.5) / kBands);
            const auto i = static_cast<std::size_t>(k);
            tangent[i] = std::tan(std::numbers::pi * f / sampleRate);
            cosine[i] = std::cos(2.0 * std::numbers::pi * f / sampleRate);
        }
    }

    // Power response of the bilinear Butterworth high-pass and low-pass in series.
    BandPower bandpass(double lowHz, double highHz, double sampleRate) const noexcept
    {
        const double lo = std::tan(std::numbers::pi * lowHz / sampleRate);
        const double hi = std::tan(std::numbers::pi * highHz / sampleRate);
        BandPower p;
        for (std::size_t k = 0; k < p.size(); ++k) {
            const double a = std::pow(tangent[k] / lo, 4.0), b = std::pow(tangent[k] / hi, 4.0);
            p[k] = a / (1.0 + a) / (1.0 + b);
        }
        return p;
    }
};

} // namespace nefes::space
