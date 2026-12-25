// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Synthetic singing voice with an exactly known pitch: band-limited glottal
// pulses at fractional sample times, a glottal low-pass, lip radiation and a
// cascade of formant resonators (Klatt 1980, "Software for a cascade/parallel
// formant synthesizer"). Test code only.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <functional>
#include <numbers>
#include <random>
#include <vector>

namespace voice {

inline constexpr double kPi = std::numbers::pi;

struct Formant { double hz, bandwidth; };
using Vowel = std::array<Formant, 5>;

inline constexpr Vowel kAh {{{700, 90}, {1220, 110}, {2600, 160}, {3500, 250}, {4500, 300}}};
inline constexpr Vowel kEe {{{300, 60}, {2250, 120}, {3000, 180}, {3600, 250}, {4500, 300}}};
inline constexpr Vowel kOo {{{340, 70}, {870, 100}, {2250, 150}, {3400, 250}, {4500, 300}}};

// Singers open the jaw so that the first formant never falls below the pitch
// (Sundberg 1975, "Formant technique in a professional female singer"). Without
// this, a fixed F1 under the pitch rings on every jittered pulse and the signal
// itself stops being periodic.
inline Vowel sungAt(Vowel v, double hz)
{
    v[0].hz = std::max(v[0].hz, hz);
    v[1].hz = std::max(v[1].hz, 1.25 * v[0].hz);
    return v;
}

inline constexpr double kGlottalHz = 220.0;

struct Resonator {
    double a = 1, b = 0, c = 0, y1 = 0, y2 = 0;
    void set(double hz, double bw, double fs)
    {
        c = -std::exp(-2 * kPi * bw / fs);
        b = 2 * std::exp(-kPi * bw / fs) * std::cos(2 * kPi * hz / fs);
        a = 1 - b - c;
    }
    double tick(double x)
    {
        const double y = a * x + b * y1 + c * y2;
        y2 = y1;
        y1 = y;
        return y;
    }
    std::complex<double> response(double hz, double fs) const
    {
        const auto z = std::polar(1.0, -2 * kPi * hz / fs);
        return a / (1.0 - b * z - c * z * z);
    }
};

struct Options {
    double fs = 48000;
    double seconds = 1;
    std::function<double(double)> hz = [](double) { return 220.0; };      // pitch at time t
    std::function<double(double)> gain = [](double) { return 1.0; };      // amplitude at time t
    std::function<Vowel(double)> vowel = [](double) { return kAh; };
    double jitter = 0.0;      // relative period jitter, standard deviation
    double shimmer = 0.0;     // relative pulse amplitude jitter
    double breath = 0.0;      // aspiration noise relative to the pulse source
    unsigned seed = 1;
    double peak = 0.5;        // 0 leaves the level alone
    std::function<double(double)> rough = {};       // multiplies jitter and shimmer at time t; empty = 1
};

inline void normalise(std::vector<float>& x, double peak)
{
    double top = 1e-12;
    for (float v : x) top = std::max(top, std::abs(static_cast<double>(v)));
    for (float& v : x) v = static_cast<float>(v * peak / top);
}

inline std::vector<float> sing(const Options& o)
{
    const int n = static_cast<int>(o.seconds * o.fs);
    std::vector<double> source(static_cast<std::size_t>(n) + 64, 0.0);
    std::mt19937 rng(o.seed);
    std::normal_distribution<double> gauss;

    // Integrate the phase per sample; place a windowed-sinc pulse at each wrap.
    double phase = 0.5, period = 1.0;
    constexpr int half = 24;
    for (int i = 0; i < n; ++i) {
        const double t = i / o.fs;
        const double step = o.hz(t) / o.fs * period;
        phase += step;
        if (phase < 1.0) continue;
        phase -= 1.0;
        const double at = i + 1 - phase / step;
        const double rough = o.rough ? o.rough(t) : 1.0;
        const double amp = o.gain(t) * (1.0 + rough * o.shimmer * gauss(rng)) * (o.fs / 48000.0);
        period = 1.0 / std::max(0.5, 1.0 + rough * o.jitter * gauss(rng));
        for (int k = static_cast<int>(std::ceil(at)) - half; k < at + half; ++k) {
            if (k < 0 || k >= static_cast<int>(source.size())) continue;
            const double d = k - at;
            const double sinc = std::abs(d) < 1e-9 ? 1.0 : std::sin(0.92 * kPi * d) / (0.92 * kPi * d);
            source[static_cast<std::size_t>(k)] += amp * sinc * 0.5 * (1 + std::cos(kPi * d / half));
        }
    }

    Resonator glottal;
    std::array<Resonator, 5> formants;
    std::vector<float> out(static_cast<std::size_t>(n));
    double previous = 0;
    for (int i = 0; i < n; ++i) {
        const double t = i / o.fs;
        if (i % 32 == 0) {
            glottal.set(kGlottalHz * 0.5, kGlottalHz, o.fs);
            const Vowel v = o.vowel(t);
            for (std::size_t f = 0; f < 5; ++f) formants[f].set(v[f].hz, v[f].bandwidth, o.fs);
        }
        double s = glottal.tick(source[static_cast<std::size_t>(i)]);
        const double radiated = (s - previous) * o.fs / 3000.0;
        previous = s;
        s = radiated + o.breath * 0.02 * gauss(rng) * o.gain(t);
        for (auto& f : formants) s = f.tick(s);
        out[static_cast<std::size_t>(i)] = static_cast<float>(s);
    }
    if (o.peak > 0) normalise(out, o.peak);
    return out;
}

// Magnitude in dB of the vocal tract and source at one frequency.
inline double envelopeDb(const Vowel& v, double hz, double fs)
{
    Resonator r;
    r.set(kGlottalHz * 0.5, kGlottalHz, fs);
    std::complex<double> h = r.response(hz, fs) * (1.0 - std::polar(1.0, -2 * kPi * hz / fs));
    for (const auto& f : v) {
        r.set(f.hz, f.bandwidth, fs);
        h *= r.response(hz, fs);
    }
    return 20 * std::log10(std::abs(h) + 1e-30);
}

inline std::vector<float> noise(int n, double rms, unsigned seed = 7)
{
    std::mt19937 rng(seed);
    std::normal_distribution<double> gauss(0.0, rms);
    std::vector<float> out(static_cast<std::size_t>(n));
    for (float& v : out) v = static_cast<float>(gauss(rng));
    return out;
}

// High-passed noise, like an "s".
inline std::vector<float> hiss(int n, double rms, unsigned seed = 9)
{
    auto x = noise(n, rms, seed);
    float a = 0, b = 0;
    for (float& v : x) {
        const float in = v;
        v = 0.5f * (in - 2 * a + b) * 0.8f;
        b = a;
        a = in;
    }
    return x;
}

} // namespace voice
