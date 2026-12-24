// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Private to Reverb: the two recirculating networks.
//
// Decay follows J.-M. Jot and A. Chaigne, "Digital delay networks for designing artificial
// reverberators" (AES 1991): in a lossless network, attenuating every delay in proportion to
// its length gives every mode the same decay time. The attenuation is a gentle low-pass, so
// 8 kHz decays twice as fast as 1 kHz. It is applied to the delays inside the allpasses too,
// which would otherwise ring on their own when the decay is short.
#pragma once

#include "SpaceUtil.h"

namespace nefes::space {

// Values that are redesigned at a tick and glide linearly to the next one.
template <std::size_t N>
struct Glide {
    std::array<float, N> now {}, goal {}, step {};
    void aim() noexcept { for (std::size_t i = 0; i < N; ++i) step[i] = (goal[i] - now[i]) * (1.0f / kTick); }
    void land() noexcept { now = goal; step.fill(0.0f); }
    void advance() noexcept { for (std::size_t i = 0; i < N; ++i) now[i] += step[i]; }
};

struct DecaySpec {
    double sampleRate = 48000.0, seconds = 1.6;
    double cos1k = 0.0, cos8k = 0.0;
    const PinkGrid* grid = nullptr;
    BandPower sendPower {};

    void prepare(double fs, const PinkGrid& g) noexcept
    {
        sampleRate = fs;
        grid = &g;
        cos1k = std::cos(2.0 * std::numbers::pi * 1000.0 / fs);
        cos8k = std::cos(2.0 * std::numbers::pi * 8000.0 / fs);
    }
    double gain(double samples) const noexcept
    {
        return std::exp(-6.907755 * samples / (seconds * sampleRate));   // -60 dB after `seconds`
    }
};

// Two equal one-pole low-passes per delay, y = b x + p y1, each doing half of the work. One
// alone is not steep enough for long lines with a short decay.
template <std::size_t N>
struct Absorbers {
    Glide<N> b, p;
    std::array<float, N> state {}, state2 {};

    // Solves |H(1 kHz)| = g and |H(8 kHz)| = g^2 / interpolationGain for one line.
    void design(std::size_t i, double samples, double interpolationGain, const DecaySpec& d) noexcept
    {
        const double g = d.gain(0.5 * samples);
        const double ratio = std::min(0.99999, g / std::sqrt(interpolationGain)), r = ratio * ratio;
        // The lower bound keeps the corner above the voice's body; it only matters for long
        // lines with a very short decay.
        const double q = std::max((d.cos1k - r * d.cos8k) / (1.0 - r), 1.0 + 4.0 * (1.0 - d.cos1k));
        const double pole = 1.0 / (q + std::sqrt(q * q - 1.0));
        const double b0 = g * std::sqrt(1.0 + pole * pole - 2.0 * pole * d.cos1k);
        p.goal[i] = static_cast<float>(pole);
        b.goal[i] = static_cast<float>(std::min(b0, 0.99999 * (1.0 - pole)));
    }
    double power(std::size_t i, double cosine) const noexcept
    {
        const double pole = p.goal[i], b0 = b.goal[i];
        const double one = b0 * b0 / (1.0 + pole * pole - 2.0 * pole * cosine);
        return one * one;
    }
    float process(std::size_t i, float x) noexcept
    {
        state[i] = b.now[i] * x + p.now[i] * state[i];
        return state2[i] = b.now[i] * state[i] + p.now[i] * state2[i];
    }
    void clear() noexcept { state.fill(0.0f); state2.fill(0.0f); }
    void aim() noexcept { b.aim(); p.aim(); }
    void land() noexcept { b.land(); p.land(); }
    void advance() noexcept { b.advance(); p.advance(); }
};

// Slow sines, 0.3 to 0.8 Hz, one per line, as an offset between 0 and 2 * depth samples.
template <std::size_t N>
class LfoBank {
public:
    void prepare(double sampleRate) noexcept
    {
        for (std::size_t i = 0; i < N; ++i) {
            // Golden-ratio spacing: no two lines share a rate or a phase.
            const double u = std::fmod(0.618034 * static_cast<double>(i + 1), 1.0);
            const double w = 2.0 * std::numbers::pi * (0.3 + 0.5 * u) * kTick / sampleRate;
            turnC_[i] = std::cos(w);
            turnS_[i] = std::sin(w);
        }
    }
    void reset(float depthSamples) noexcept
    {
        depth_ = depthSamples;
        for (std::size_t i = 0; i < N; ++i) {
            const double phase = 2.399963 * static_cast<double>(i);
            c_[i] = std::cos(phase);
            s_[i] = std::sin(phase);
        }
        tick();
        offset.land();
        tick();
    }
    void tick() noexcept
    {
        offset.land();
        for (std::size_t i = 0; i < N; ++i) {
            const double c = c_[i] * turnC_[i] - s_[i] * turnS_[i], s = s_[i] * turnC_[i] + c_[i] * turnS_[i];
            const double fix = 1.5 - 0.5 * (c * c + s * s);   // keeps the radius at one
            c_[i] = c * fix;
            s_[i] = s * fix;
            offset.goal[i] = depth_ * (1.0f + 0.999f * static_cast<float>(s_[i]));
        }
        offset.aim();
    }
    Glide<N> offset;

private:
    float depth_ = 0.0f;
    std::array<double, N> c_ {}, s_ {}, turnC_ {}, turnS_ {};
};

// Schroeder allpass whose inner delay is attenuated like every other delay.
struct Diffuser {
    DelayLine line;
    int length = 1;
    float g = 0.5f, loss = 1.0f;

    float process(float x) noexcept
    {
        const float delayed = loss * line.at(length), v = x + g * delayed;
        line.push(v);
        return delayed - g * v;
    }
    double power() const noexcept { return allpassPower(g, static_cast<double>(loss) * loss); }

    // Power gain of (-g + a z^-M) / (1 - g a z^-M) for a noise-like input; `a2` is a squared.
    static double allpassPower(double g, double a2) noexcept
    {
        const double g2 = g * g;
        return g2 + (1.0 - g2) * (1.0 - g2) * a2 / (1.0 - g2 * a2);
    }
};

// Nearest prime at or above the length, so no two delays share a common period.
int primeLength(double ms, double sampleRate) noexcept;

// Mean gain at 8 kHz of the interpolated read, over all fractional positions.
double interpolationGain(double sampleRate) noexcept;

// Plate: the two-half recirculating tank of J. Dattorro, "Effect Design, Part 1" (JAES 1997),
// with our own delays, taps, stereo input and per-delay absorption.
class PlateTank {
public:
    void prepare(double sampleRate);
    void start(bool compact) noexcept;   // clears the tails; the compact plate suits short decays
    void design(const DecaySpec& d) noexcept;
    void land() noexcept { absorb_.land(); tapAbsorb_.land(); taps_.land(); send_.land(); }
    void aim() noexcept { absorb_.aim(); tapAbsorb_.aim(); taps_.aim(); send_.aim(); }
    void tick() noexcept { lfo_.tick(); }
    void process(float inL, float inR, float& outL, float& outR) noexcept;

private:
    static constexpr std::size_t kGroups = 4, kTaps = 18;   // per side
    double interpolation_ = 1.0;
    float depth_ = 0.0f;
    struct Geometry {
        std::array<int, 8> lines {}, diffusers {};
        std::array<int, 2 * kTaps> taps {};
        std::array<double, kGroups> groups {};   // travel that each group's absorber stands for
    };
    std::array<Geometry, 2> geometries_;         // full, compact
    const Geometry* plate_ = nullptr;
    std::array<std::array<Diffuser, 4>, 2> diffusers_;
    std::array<DelayLine, 8> lines_;   // per half: allpass, delay, allpass, delay
    Absorbers<8> absorb_;
    Absorbers<2 * kGroups> tapAbsorb_;   // later taps are darker, as if they had travelled
    Glide<2 * kTaps> taps_;
    std::array<std::size_t, 2 * kTaps> tapGroups_ {};
    Glide<1> send_;
    LfoBank<8> lfo_;
};

// Hall and Room: a sixteen-line feedback delay network with a Hadamard matrix, three diffusers
// per input and a separate pattern of early reflections.
class NetworkTank {
public:
    static constexpr std::size_t kLines = 16, kEchoes = 10, kDiffusers = 3;
    void prepare(double sampleRate);
    enum Shape : std::size_t { room, hall, compactHall };
    void start(Shape shape) noexcept;   // clears the tails
    void design(const DecaySpec& d) noexcept;
    void land() noexcept { absorb_.land(); echoAbsorb_.land(); echoes_.land(); send_.land(); }
    void aim() noexcept { absorb_.aim(); echoAbsorb_.aim(); echoes_.aim(); send_.aim(); }
    void tick() noexcept { lfo_.tick(); }
    void process(float inL, float inR, float& outL, float& outR) noexcept;

private:
    struct Geometry {
        std::array<int, kLines> lines {};
        std::array<int, 2 * kEchoes> echoes {};
        std::array<int, 2 * kDiffusers> diffusers {}, smear {};
        std::array<double, 2> echoCentre {};   // mean travel of the near and the far reflections
        float depth = 0.0f;                    // modulation, samples
        double echoShare = 0.0, echoStart = 1.0, echoSlope = 0.0;
    };
    double interpolation_ = 1.0;
    std::array<Geometry, 3> geometries_;   // by Shape
    const Geometry* room_ = nullptr;
    std::array<DelayLine, kLines> lines_;
    std::array<DelayLine, 2> echoLines_;
    std::array<std::array<Diffuser, kDiffusers>, 2> diffusers_, smear_;
    Absorbers<kLines> absorb_;
    Absorbers<4> echoAbsorb_;
    Glide<2 * kEchoes> echoes_;
    Glide<1> send_;
    LfoBank<kLines> lfo_;
};

} // namespace nefes::space
