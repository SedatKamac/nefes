// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Linear-phase oversampling for the saturator and inter-sample peak reading for
// the limiter. Kaiser-windowed sinc filters (J. F. Kaiser, 1974); half-band
// polyphase structure as in Crochiere and Rabiner, "Multirate DSP" (1983).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace nefes {

namespace detail {
inline double besselI0(double x) noexcept
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 40; ++k) {
        term *= (0.5 * x / k) * (0.5 * x / k);
        sum += term;
    }
    return sum;
}

// position runs from -1 to 1 across the window.
inline double kaiser(double position, double beta) noexcept
{
    const double r = 1.0 - position * position;
    return r <= 0.0 ? 0.0 : besselI0(beta * std::sqrt(r)) / besselI0(beta);
}

inline double sinc(double x) noexcept
{
    return std::abs(x) < 1.0e-9 ? 1.0 : std::sin(std::numbers::pi * x) / (std::numbers::pi * x);
}
} // namespace detail

// The last N samples in one contiguous run: data()[0] is the newest.
template <std::size_t N>
class History {
public:
    void reset() noexcept { buffer_.fill(0.0f); pos_ = 0; }
    const float* push(float x) noexcept
    {
        pos_ = pos_ == 0 ? N - 1 : pos_ - 1;
        buffer_[pos_] = buffer_[pos_ + N] = x;
        return data();
    }
    const float* data() const noexcept { return &buffer_[pos_]; }

private:
    std::array<float, 2 * N> buffer_ {};
    std::size_t pos_ = 0;
};

// One 2x step up and down. Each direction delays by 2K-1 samples at the high rate.
template <std::size_t K>
class HalfBand {
public:
    HalfBand() noexcept
    {
        double sum = 0.0;
        std::array<double, K> h {};
        for (std::size_t i = 0; i < K; ++i) {
            const double offset = static_cast<double>(2 * K - 1 - 2 * i);
            h[i] = detail::sinc(0.5 * offset) * detail::kaiser(offset / static_cast<double>(2 * K), 8.96);
            sum += 2.0 * h[i];
        }
        for (std::size_t i = 0; i < K; ++i) taps_[i] = static_cast<float>(0.5 * h[i] / sum);
    }

    void reset() noexcept { up_.reset(); even_.reset(); odd_.reset(); }

    void up(float x, float* out) noexcept
    {
        const float* h = up_.push(x);
        out[0] = 2.0f * fir(h);
        out[1] = h[K - 1];
    }

    float down(const float* in) noexcept
    {
        const float centre = odd_.data()[K - 1];   // read before the push: K samples old
        odd_.push(in[1]);
        return fir(even_.push(in[0])) + 0.5f * centre;
    }

private:
    float fir(const float* h) const noexcept
    {
        float sum = 0.0f;
        for (std::size_t i = 0; i < K; ++i) sum += taps_[i] * (h[i] + h[2 * K - 1 - i]);
        return sum;
    }

    std::array<float, K> taps_ {};
    History<2 * K> up_, even_;
    History<K> odd_;
};

// 4x at 44.1/48 kHz, 2x at 88.2/96 kHz, none above. Flat to about 19 kHz at 44.1 kHz.
class Oversampler {
public:
    static constexpr int maxFactor = 4;

    void prepare(double sampleRate) noexcept
    {
        factor_ = sampleRate < 80000.0 ? 4 : sampleRate < 150000.0 ? 2 : 1;
        reset();
    }
    void reset() noexcept { outer_.reset(); inner_.reset(); held_ = 0.0f; }

    int factor() const noexcept { return factor_; }

    // Round trip up + down, a whole number of samples at the base rate.
    int latencySamples() const noexcept { return factor_ == 4 ? kOuter + (kInner + 1) / 2 : factor_ == 2 ? kOuter : 0; }

    // Writes factor() samples.
    void up(float x, float* out) noexcept
    {
        if (factor_ == 1) { out[0] = x; return; }
        if (factor_ == 2) { outer_.up(x, out); return; }
        float mid[2];
        outer_.up(x, mid);
        inner_.up(mid[0], out);
        inner_.up(mid[1], out + 2);
    }

    float down(const float* in) noexcept
    {
        if (factor_ == 1) return in[0];
        if (factor_ == 2) return outer_.down(in);
        const float a = inner_.down(in), b = inner_.down(in + 2);
        const float mid[2] = {held_, a};   // one sample at 2x makes the total delay whole
        held_ = b;
        return outer_.down(mid);
    }

private:
    static constexpr int kOuter = 47, kInner = 11;
    HalfBand<24> outer_;
    HalfBand<6> inner_;
    float held_ = 0.0f;
    int factor_ = 1;
};

// Largest magnitude between two neighbouring samples, read at four points
// (the approach of ITU-R BS.1770 Annex 2, with a longer filter).
class TruePeakReader {
public:
    static constexpr int delay = 24;

    TruePeakReader() noexcept
    {
        for (std::size_t p = 0; p < 3; ++p) {
            double sum = 0.0;
            std::array<double, kTaps> h {};
            for (std::size_t i = 0; i < kTaps; ++i) {
                const double t = static_cast<double>(i) - delay + 0.25 * static_cast<double>(p + 1);
                h[i] = detail::sinc(t) * detail::kaiser(t / (0.5 * kTaps + 0.75), 2.0);
                sum += h[i];
            }
            for (std::size_t i = 0; i < kTaps; ++i) taps_[p][i] = static_cast<float>(h[i] / sum);
        }
    }
    void reset() noexcept { history_.reset(); }

    // Returns the peak belonging to the sample pushed `delay` calls ago.
    float push(float x) noexcept
    {
        const float* h = history_.push(x);
        float peak = std::abs(h[delay]);
        for (const auto& phase : taps_) {
            float sum = 0.0f;
            for (std::size_t i = 0; i < kTaps; ++i) sum += phase[i] * h[i];
            peak = std::max(peak, std::abs(sum));
        }
        return peak;
    }

private:
    static constexpr std::size_t kTaps = 48;
    std::array<std::array<float, kTaps>, 3> taps_ {};
    History<kTaps> history_;
};

} // namespace nefes
