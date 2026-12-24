// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Pitch and formant measurement that shares nothing with the plugin's own
// detector: Hann-windowed Fourier projections on a harmonic comb. Test only.
#pragma once

#include "SyntheticVoice.h"

#include <algorithm>
#include <complex>
#include <vector>

namespace measure {

using voice::kPi;

inline double cents(double a, double b) { return 1200.0 * std::log2(a / b); }

inline double percentile(std::vector<double> v, double p)
{
    if (v.empty()) return 1e9;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, static_cast<std::size_t>(p * static_cast<double>(v.size())))];
}

// Amplitude of one frequency in x[start, start + len), Hann window.
inline double amplitudeAt(const std::vector<float>& x, int start, int len, double hz, double fs)
{
    const auto turn = std::polar(1.0, -2 * kPi * hz / fs);
    const auto windowTurn = std::polar(1.0, 2 * kPi / len);
    std::complex<double> osc = 1.0, win = 1.0, sum = 0.0;
    for (int i = 0; i < len; ++i) {
        const int k = start + i;
        if (k >= 0 && k < static_cast<int>(x.size()))
            sum += osc * (static_cast<double>(x[static_cast<std::size_t>(k)]) * 0.5 * (1 - win.real()));
        osc *= turn;
        win *= windowTurn;
    }
    return std::abs(sum) * 4.0 / len;
}

inline double combPower(const std::vector<float>& x, int start, int len, double hz, double fs, int harmonics)
{
    double sum = 0;
    for (int k = 1; k <= harmonics && k * hz < 0.45 * fs; ++k) {
        const double a = amplitudeAt(x, start, len, k * hz, fs);
        sum += a * a;
    }
    return sum;
}

// Best harmonic fit within +-span cents of the expected pitch, centred on time `centre`.
inline double pitchNear(const std::vector<float>& x, int centre, double seconds, double expected, double fs,
                        double span = 120, int harmonics = 6)
{
    const int len = static_cast<int>(seconds * fs), start = centre - len / 2;
    auto power = [&](double c) { return combPower(x, start, len, expected * std::exp2(c / 1200), fs, harmonics); };
    double best = 0, top = -1;
    for (double c = -span; c <= span; c += 10) {
        const double p = power(c);
        if (p > top) { top = p; best = c; }
    }
    for (double step = 5; step > 0.05; step *= 0.5) {
        const double lo = power(best - step), hi = power(best + step);
        if (lo > top) { top = lo; best -= step; }
        else if (hi > top) { top = hi; best += step; }
    }
    return expected * std::exp2(best / 1200);
}

// Scale factor of the whole formant pattern relative to the synthetic vowel.
// Free gain and tilt, harmonics up to 4.2 kHz.
inline double formantScale(const std::vector<float>& x, int start, int len, double f0, const voice::Vowel& v, double fs)
{
    std::vector<double> freq, db;
    for (int k = 1; k * f0 < 4200; ++k) {
        freq.push_back(k * f0);
        db.push_back(20 * std::log10(amplitudeAt(x, start, len, k * f0, fs) + 1e-12));
    }
    double best = 1, lowest = 1e30;
    for (double scale = 0.6; scale <= 1.7; scale *= 1.002) {
        // Least squares for residual = gain + tilt * log2(f).
        double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0;
        for (std::size_t i = 0; i < freq.size(); ++i) {
            const double lx = std::log2(freq[i] / 1000), r = db[i] - voice::envelopeDb(v, freq[i] / scale, fs);
            n += 1; sx += lx; sy += r; sxx += lx * lx; sxy += lx * r; syy += r * r;
        }
        const double tilt = (n * sxy - sx * sy) / (n * sxx - sx * sx), gain = (sy - tilt * sx) / n;
        const double error = syy - gain * sy - tilt * sxy;
        if (error < lowest) { lowest = error; best = scale; }
    }
    return best;
}

inline double rms(const std::vector<float>& x, int a, int b)
{
    double sum = 0;
    for (int i = a; i < b; ++i) sum += static_cast<double>(x[static_cast<std::size_t>(i)]) * x[static_cast<std::size_t>(i)];
    return std::sqrt(sum / std::max(1, b - a));
}

inline double peakSecondDifference(const std::vector<float>& x, int a, int b)
{
    double top = 0;
    for (int i = std::max(a, 2); i < b; ++i) {
        const auto k = static_cast<std::size_t>(i);
        top = std::max(top, std::abs(static_cast<double>(x[k]) - 2.0 * x[k - 1] + x[k - 2]));
    }
    return top;
}

} // namespace measure
