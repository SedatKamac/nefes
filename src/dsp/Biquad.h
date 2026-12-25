// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Second-order filter and its designs. Frequencies are in Hz, gains in dB.
//
//     Biquad f;
//     f.setCoeffs(design::highpass(180.0, 0.707, sampleRate));   // cheap, no allocation
//     y = f.process(x);                                          // per sample
//     f.flush();                                                 // once per block
#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace nefes {

// Normalised so that a0 = 1.
struct BiquadCoeffs {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

class Biquad {
public:
    void setCoeffs(const BiquadCoeffs& c) noexcept { c_ = c; }   // keeps the state
    void reset() noexcept { x1_ = x2_ = y1_ = y2_ = 0.0; }

    // Direct form I: its state is plain signal history, so gliding coefficients do
    // not make the output jump as they do in the transposed forms.
    double process(double x) noexcept
    {
        const double y = c_.b0 * x + c_.b1 * x1_ + c_.b2 * x2_ - c_.a1 * y1_ - c_.a2 * y2_;
        x2_ = x1_;
        x1_ = x;
        y2_ = y1_;
        y1_ = y;
        return y;
    }

    // Drops an inaudible tail, so silence never runs on slow denormal numbers.
    void flush() noexcept
    {
        if (std::abs(x1_) + std::abs(x2_) + std::abs(y1_) + std::abs(y2_) < 1.0e-20) reset();
    }

private:
    BiquadCoeffs c_;
    double x1_ = 0.0, x2_ = 0.0, y1_ = 0.0, y2_ = 0.0;
};

namespace design {

inline double clampHz(double hz, double fs) noexcept { return std::clamp(hz, 1.0, 0.49 * fs); }

// --- Bilinear designs (R. Bristow-Johnson, Audio EQ Cookbook) ----------------
// Two cascaded lowpass plus two cascaded highpass at Q = 0.7071 and the same
// frequency form a Linkwitz-Riley split whose sum is exactly allpass.

inline BiquadCoeffs lowpass(double hz, double q, double fs) noexcept
{
    const double w = 2.0 * std::numbers::pi * clampHz(hz, fs) / fs;
    const double c = std::cos(w), alpha = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + alpha);
    return {0.5 * (1.0 - c) * n, (1.0 - c) * n, 0.5 * (1.0 - c) * n, -2.0 * c * n, (1.0 - alpha) * n};
}

inline BiquadCoeffs highpass(double hz, double q, double fs) noexcept
{
    const double w = 2.0 * std::numbers::pi * clampHz(hz, fs) / fs;
    const double c = std::cos(w), alpha = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + alpha);
    return {0.5 * (1.0 + c) * n, -(1.0 + c) * n, 0.5 * (1.0 + c) * n, -2.0 * c * n, (1.0 - alpha) * n};
}

// Unity gain at the centre.
inline BiquadCoeffs bandpass(double hz, double q, double fs) noexcept
{
    const double w = 2.0 * std::numbers::pi * clampHz(hz, fs) / fs;
    const double c = std::cos(w), alpha = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + alpha);
    return {alpha * n, 0.0, -alpha * n, -2.0 * c * n, (1.0 - alpha) * n};
}

// First order, 6 dB per octave.
inline BiquadCoeffs lowpass1(double hz, double fs) noexcept
{
    const double k = std::tan(std::numbers::pi * clampHz(hz, fs) / fs), n = 1.0 / (1.0 + k);
    return {k * n, k * n, 0.0, (k - 1.0) * n, 0.0};
}

inline BiquadCoeffs highpass1(double hz, double fs) noexcept
{
    const double k = std::tan(std::numbers::pi * clampHz(hz, fs) / fs), n = 1.0 / (1.0 + k);
    return {n, -n, 0.0, (k - 1.0) * n, 0.0};
}

// --- Matched designs ---------------------------------------------------------
// These follow the analogue curve up to the top octave, where bilinear filters
// are squeezed. Method: M. Vicanek, "Matched Second Order Digital Filters"
// (2016): exact poles, numerator fitted to the magnitude at DC, a middle
// frequency and Nyquist.

namespace detail {
// Analogue prototype (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0), s = j f / f0.
struct Analogue {
    double n2, n1, n0, d2, d1, d0;
    double power(double ratio) const noexcept
    {
        const double r2 = ratio * ratio;
        const double nr = n0 - n2 * r2, dr = d0 - d2 * r2;
        return (nr * nr + n1 * n1 * r2) / (dr * dr + d1 * d1 * r2);
    }
};

inline BiquadCoeffs match(const Analogue& h, double hz, double fs) noexcept
{
    const double f0 = clampHz(hz, fs), w0 = 2.0 * std::numbers::pi * f0 / fs;
    const double wp = w0 * std::sqrt(h.d0 / h.d2), sigma = 0.5 * w0 * h.d1 / h.d2;
    const double disc = wp * wp - sigma * sigma, e = std::exp(-sigma);
    const double a1 = -2.0 * e * (disc >= 0.0 ? std::cos(std::sqrt(disc)) : std::cosh(std::sqrt(-disc)));
    const double a2 = e * e;

    // Fit at f0, or lower when f0 is so close to Nyquist that both fits coincide.
    const double fit = std::min(f0, 0.3 * fs);
    const double p1 = std::pow(std::sin(std::numbers::pi * fit / fs), 2.0), p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;
    const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2), A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2);
    const double B0 = A0 * h.power(0.0), B1 = A1 * h.power(0.5 * fs / f0);
    const double atFit = h.power(fit / f0) * (A0 * p0 + A1 * p1 - 4.0 * a2 * p2);
    const double B2 = (atFit - B0 * p0 - B1 * p1) / p2;

    const double r0 = std::sqrt(B0), r1 = std::sqrt(B1), W = 0.5 * (r0 + r1);
    const double b0 = 0.5 * (W + std::sqrt(std::max(0.0, W * W + B2)));
    return {b0, 0.5 * (r0 - r1), -B2 / (4.0 * b0), a1, a2};
}
} // namespace detail

inline BiquadCoeffs lowpassMatched(double hz, double q, double fs) noexcept
{
    return detail::match({0.0, 0.0, 1.0, 1.0, 1.0 / q, 1.0}, hz, fs);
}

inline BiquadCoeffs bell(double hz, double q, double gainDb, double fs) noexcept
{
    // A cut is the exact inverse of the boost: fitting its broad poles directly is
    // less accurate at high frequencies.
    const double A = std::pow(10.0, std::abs(gainDb) / 40.0);
    const BiquadCoeffs c = detail::match({1.0, A / q, 1.0, 1.0, 1.0 / (A * q), 1.0}, hz, fs);
    if (gainDb >= 0.0) return c;
    return {1.0 / c.b0, c.a1 / c.b0, c.a2 / c.b0, c.b1 / c.b0, c.b2 / c.b0};
}

// The gain at `hz` is half of gainDb.
inline BiquadCoeffs lowShelf(double hz, double q, double gainDb, double fs) noexcept
{
    const double A = std::pow(10.0, gainDb / 40.0), m = std::sqrt(A) / q;
    return detail::match({A, A * m, A * A, A, m, 1.0}, hz, fs);
}

inline BiquadCoeffs highShelf(double hz, double q, double gainDb, double fs) noexcept
{
    const double A = std::pow(10.0, gainDb / 40.0), m = std::sqrt(A) / q;
    return detail::match({A * A, A * m, A, 1.0, m, A}, hz, fs);
}

} // namespace design
} // namespace nefes
