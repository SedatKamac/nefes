// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "ReverbTanks.h"

namespace nefes::space {

namespace {

// The delay and tap times below were refined by a random search that scored how far spectral
// peaks of the late tail rise above those of decaying noise, echo density and onset.

// Half the swing of the modulation. 0.2 ms at 0.5 Hz bends the pitch by about one cent; the
// room has many more passes per second, so it gets less.
constexpr double kPlateModulationMs = 0.20, kNetworkModulationMs[] = { 0.12, 0.20 };

// ---- Plate geometry, milliseconds. Per half: allpass, delay, allpass, delay.
constexpr std::array<double, 8> kPlateMs { 12.61, 164.85, 59.87, 109.63, 17.67, 108.79, 79.81, 84.03 };
constexpr float kPlateG1 = 0.7f, kPlateG2 = 0.5f;
constexpr double kPlateDiffuserMs[2][4] = { { 4.00, 2.94, 8.87, 6.61 }, { 4.33, 2.65, 8.31, 6.17 } };
constexpr float kPlateDiffuserG[] = { 0.75f, 0.75f, 0.625f, 0.625f };

// Taps read all along the loop, about every 20 ms and alternating between the halves, so the
// tail has neither holes nor repeats. Two extra early ones per side make it speak at once.
struct Tap { std::size_t line; double ms; float gain; };
constexpr double kCompact = 0.5;   // size of the compact plate and hall
constexpr std::array<Tap, 36> kPlateTaps { {
    { 5, 4.7, 1.0f }, { 5, 56.7, -1.0f }, { 5, 103.3, 1.0f }, { 5, 88.5, -1.0f }, { 6, 17.6, 1.0f }, { 7, 12.7, 1.0f },
    { 7, 50.6, -1.0f }, { 7, 71.7, 1.0f }, { 1, 15.3, -1.0f }, { 1, 68.8, 1.0f }, { 1, 85.5, 1.0f }, { 1, 124.4, -1.0f },
    { 2, 36.3, -1.0f }, { 3, 28.0, -1.0f }, { 3, 97.7, 1.0f }, { 3, 109.5, 1.0f }, { 1, 9.0, 0.8f }, { 5, 21.0, 0.8f },
    { 1, 2.2, 1.0f }, { 1, 56.9, -1.0f }, { 1, 141.8, 1.0f }, { 1, 95.0, 1.0f }, { 2, 17.5, -1.0f }, { 3, 8.4, 1.0f },
    { 3, 42.6, 1.0f }, { 3, 85.2, -1.0f }, { 5, 26.3, -1.0f }, { 5, 63.8, 1.0f }, { 5, 93.8, -1.0f }, { 5, 108.7, 1.0f },
    { 6, 63.8, 1.0f }, { 7, 32.2, -1.0f }, { 7, 64.8, 1.0f }, { 7, 83.9, -1.0f }, { 5, 9.6, 0.8f }, { 1, 16.1, 0.8f },
} };
// Taps far down a line are darker, as if they had been absorbed on the way.
constexpr double kGroupMs[] = { 0.0, 40.0, 80.0, 120.0 };
constexpr std::size_t groupOf(double ms) { return ms < 22.0 ? 0 : ms < 60.0 ? 1 : ms < 100.0 ? 2 : 3; }

// ---- Network geometry, milliseconds. Index 0 is the room, 1 the hall.
constexpr double kLineMs[2][16] = {
    { 10.97, 12.95, 14.06, 16.12, 19.17, 19.45, 20.61, 21.48,
      23.85, 25.17, 26.61, 31.28, 30.97, 39.05, 33.35, 39.12 },
    { 31.87, 41.02, 40.81, 41.39, 55.88, 45.91, 61.02, 54.19,
      66.96, 58.99, 78.96, 87.88, 70.63, 79.85, 73.14, 95.53 },
};
constexpr double kEchoMs[2][20] = {
    { 5.3, 7.9, 10.1, 13.7, 16.3, 19.9, 23.3, 26.9, 30.1, 34.3,
      6.1, 8.7, 11.9, 14.3, 18.1, 21.1, 24.7, 28.3, 31.9, 35.0 },
    { 20.3, 26.9, 33.1, 38.7, 44.9, 51.2, 57.3, 64.1, 70.9, 78.3,
      21.7, 25.1, 31.3, 40.3, 46.1, 53.9, 59.9, 66.7, 73.1, 79.7 },
};
constexpr float kEchoSign[] = { 1, -1, 1, 1, -1, 1, -1, -1, 1, -1, 1, 1, -1, 1, -1, -1, 1, -1, 1, 1 };
constexpr double kNetworkDiffuserMs[2][6] = { { 2.3, 4.1, 7.3, 2.9, 3.7, 6.7 }, { 5.3, 9.7, 17.3, 6.1, 11.3, 15.1 } };
constexpr double kSmearMs[2][6] = { { 0.47, 0.71, 1.13, 0.53, 0.83, 1.03 }, { 0.89, 1.61, 3.37, 1.03, 1.91, 2.99 } };
// Reflection gain over distance: a room fades, a hall swells into its tail.
constexpr double kEchoStart[] = { 1.0, 0.45 }, kEchoSlope[] = { -0.06, 0.06 };
constexpr double kEchoShare[] = { 0.30, 0.18 };   // part of the wet power in the early reflections

// Sign patterns with zero sum and zero cross product: left and right are decorrelated.
constexpr float kInSign[] = { 1, 1, -1, 1, 1, -1, -1, -1, 1, -1, -1, 1, -1, 1, 1, -1 };
constexpr float kLeft[] = { 1, -1, -1, 1, 1, 1, -1, -1, 1, -1, 1, -1, -1, 1, -1, 1 };
constexpr float kRight[] = { 1, -1, 1, 1, -1, -1, -1, 1, -1, -1, 1, 1, -1, -1, 1, 1 };

bool isPrime(int n) noexcept
{
    if (n < 4) return n > 1;
    if (n % 2 == 0) return false;
    for (int d = 3; d * d <= n; d += 2)
        if (n % d == 0) return false;
    return true;
}

double mean(const BandPower& p) noexcept
{
    double s = 0.0;
    for (double v : p) s += v;
    return s / kBands;
}

// Orthogonal 16 x 16 Hadamard transform.
void hadamard(std::array<float, 16>& x) noexcept
{
    for (std::size_t half = 8; half > 0; half /= 2) {
        std::array<float, 16> y;
        for (std::size_t i = 0; i < 8; ++i) {   // constant geometry, so it vectorises
            y[2 * i] = x[i] + x[i + 8];
            y[2 * i + 1] = x[i] - x[i + 8];
        }
        x = y;
    }
    for (float& v : x) v *= 0.25f;
}

} // namespace

int primeLength(double ms, double sampleRate) noexcept
{
    int n = std::max(2, static_cast<int>(std::lround(ms * 0.001 * sampleRate)));
    while (!isPrime(n)) ++n;
    return n;
}

double interpolationGain(double sampleRate) noexcept
{
    // Response of the six-point read, measured with a unit impulse at every position.
    const double w = 2.0 * std::numbers::pi * 8000.0 / sampleRate;
    double logSum = 0.0;
    constexpr int kSteps = 32;
    for (int s = 0; s < kSteps; ++s) {
        const double x = (s + 0.5) / kSteps;
        double re = 0.0, im = 0.0;
        for (int j = -2; j <= 3; ++j) {
            double c = 1.0;
            for (int m = -2; m <= 3; ++m)
                if (m != j) c *= (x - m) / (j - m);
            re += c * std::cos(w * j);
            im += c * std::sin(w * j);
        }
        logSum += 0.5 * std::log(re * re + im * im);
    }
    return std::exp(logSum / kSteps);
}

// ------------------------------------------------------------------ PlateTank

void PlateTank::prepare(double sampleRate)
{
    interpolation_ = interpolationGain(sampleRate);
    const double depth = kPlateModulationMs * 0.001 * sampleRate;
    depth_ = static_cast<float>(depth);
    lfo_.prepare(sampleRate);
    for (std::size_t g = 0; g < 2; ++g) {
        Geometry& plate = geometries_[g];
        const double size = g == 0 ? 1.0 : kCompact, samples = size * 0.001 * sampleRate;
        for (std::size_t i = 0; i < 8; ++i) {
            plate.lines[i] = primeLength(size * kPlateMs[i], sampleRate);
            plate.diffusers[i] = primeLength(size * kPlateDiffuserMs[i / 4][i % 4], sampleRate);
        }
        for (std::size_t i = 0; i < 2 * kTaps; ++i) {
            tapGroups_[i] = i / kTaps * kGroups + groupOf(kPlateTaps[i].ms);
            plate.taps[i] = std::clamp(static_cast<int>(kPlateTaps[i].ms * samples), 1, plate.lines[kPlateTaps[i].line]);
        }
        for (std::size_t i = 0; i < kGroups; ++i) plate.groups[i] = kGroupMs[i] * samples;
    }
    for (std::size_t i = 0; i < 8; ++i) {
        lines_[i].prepare(geometries_[0].lines[i] + static_cast<int>(2.0 * depth) + 8);
        diffusers_[i / 4][i % 4].line.prepare(geometries_[0].diffusers[i]);
    }
    start(false);
}

void PlateTank::start(bool compact) noexcept
{
    plate_ = &geometries_[compact ? 1 : 0];
    for (std::size_t i = 0; i < 8; ++i) {
        Diffuser& d = diffusers_[i / 4][i % 4];
        d.line.clear();
        d.length = plate_->diffusers[i];
        d.g = kPlateDiffuserG[i % 4];
    }
    for (auto& line : lines_) line.clear();
    absorb_.clear();
    tapAbsorb_.clear();
    lfo_.reset(depth_);
}

void PlateTank::design(const DecaySpec& d) noexcept
{
    for (std::size_t i = 0; i < 8; ++i)
        absorb_.design(i, plate_->lines[i] + static_cast<double>(depth_), interpolation_, d);
    for (std::size_t i = 0; i < 2 * kGroups; ++i)
        tapAbsorb_.design(i, std::max(1.0, plate_->groups[i % kGroups]), 1.0, d);
    double spread = 0.0;
    for (auto& side : diffusers_) {
        double power = 0.5;
        for (auto& a : side) {
            a.loss = static_cast<float>(d.gain(a.length));
            power *= a.power();
        }
        spread += power;
    }
    for (std::size_t i = 0; i < 2 * kTaps; ++i)
        taps_.goal[i] = kPlateTaps[i].gain
                      * static_cast<float>(d.gain(plate_->taps[i] - plate_->groups[tapGroups_[i] % kGroups]));

    // Follow noise power once around the loop to find what the taps deliver.
    BandPower wet;
    for (std::size_t k = 0; k < wet.size(); ++k) {
        std::array<double, 8> a, node {};
        for (std::size_t i = 0; i < 8; ++i) a[i] = absorb_.power(i, d.grid->cosine[k]);
        double through[2];
        for (std::size_t h = 0; h < 2; ++h) {
            const std::size_t o = 4 * h;
            node[o] = 1.0;
            node[o + 1] = Diffuser::allpassPower(kPlateG1, a[o]);
            node[o + 2] = node[o + 1] * a[o + 1] / (1.0 - kPlateG2 * kPlateG2 * a[o + 2]);
            node[o + 3] = node[o + 1] * a[o + 1] * Diffuser::allpassPower(kPlateG2, a[o + 2]);
            through[h] = node[o + 3] * a[o + 3];
        }
        const double closed = 1.0 / (1.0 - through[0] * through[1]);
        const double enter[] = { closed * (1.0 + through[1]), closed * (1.0 + through[0]) };
        double sum = 0.0;
        for (std::size_t i = 0; i < 2 * kTaps; ++i) {
            const std::size_t n = kPlateTaps[i].line;
            sum += 0.5 * enter[n / 4] * node[n] * static_cast<double>(taps_.goal[i]) * taps_.goal[i]
                 * tapAbsorb_.power(tapGroups_[i], d.grid->cosine[k]);
        }
        wet[k] = sum * spread * d.sendPower[k];
    }
    send_.goal[0] = static_cast<float>(1.0 / std::sqrt(mean(wet)));
}

void PlateTank::process(float inL, float inR, float& outL, float& outR) noexcept
{
    absorb_.advance();
    tapAbsorb_.advance();
    taps_.advance();
    send_.advance();
    lfo_.offset.advance();
    const float gain = send_.now[0];
    float in[] = { gain * inL, gain * inR };
    for (std::size_t c = 0; c < 2; ++c)
        for (auto& d : diffusers_[c]) in[c] = d.process(in[c]);

    const auto read = [this](std::size_t line) {
        const float offset = lfo_.offset.now[line];
        const int whole = static_cast<int>(offset);
        return absorb_.process(line, lines_[line].at(plate_->lines[line] + whole, offset - static_cast<float>(whole)));
    };
    const float endA = read(3), endB = read(7);
    for (std::size_t h = 0; h < 2; ++h) {
        const std::size_t o = 4 * h;
        const float w1 = read(o), v1 = in[h] + (h == 0 ? endB : endA) - kPlateG1 * w1;
        const float middle = read(o + 1), w2 = read(o + 2), v2 = middle + kPlateG2 * w2;
        lines_[o].push(v1);
        lines_[o + 1].push(w1 + kPlateG1 * v1);
        lines_[o + 2].push(v2);
        lines_[o + 3].push(w2 - kPlateG2 * v2);
    }
    std::array<float, 2 * kGroups> group {};
    for (std::size_t i = 0; i < 2 * kTaps; ++i)
        group[tapGroups_[i]] += taps_.now[i] * lines_[kPlateTaps[i].line].at(plate_->taps[i]);
    for (std::size_t i = 0; i < group.size(); ++i) group[i] = tapAbsorb_.process(i, group[i]);
    outL = group[0] + group[1] + group[2] + group[3];
    outR = group[4] + group[5] + group[6] + group[7];
}

// ---------------------------------------------------------------- NetworkTank

void NetworkTank::prepare(double sampleRate)
{
    interpolation_ = interpolationGain(sampleRate);
    lfo_.prepare(sampleRate);
    for (std::size_t shape = 0; shape < geometries_.size(); ++shape) {
        const std::size_t g = shape == Shape::room ? 0 : 1;
        const double size = shape == compactHall ? kCompact : 1.0;
        Geometry& room = geometries_[shape];
        room = {};
        for (std::size_t i = 0; i < kLines; ++i) room.lines[i] = primeLength(size * kLineMs[g][i], sampleRate);
        // The compact hall keeps the first reflection of the hall and pulls in the later ones.
        for (std::size_t i = 0; i < 2 * kEchoes; ++i)
            room.echoes[i] = primeLength(kEchoMs[g][0] + size * (kEchoMs[g][i] - kEchoMs[g][0]), sampleRate);
        for (std::size_t i = 0; i < 2 * kDiffusers; ++i) {
            room.diffusers[i] = primeLength(size * kNetworkDiffuserMs[g][i], sampleRate);
            room.smear[i] = primeLength(size * kSmearMs[g][i], sampleRate);
        }
        for (std::size_t i = 0; i < 2 * kEchoes; ++i)
            room.echoCentre[i % kEchoes / 5] += 0.1 * room.echoes[i];
        room.depth = static_cast<float>(kNetworkModulationMs[g] * 0.001 * sampleRate);
        room.echoShare = kEchoShare[g];
        room.echoStart = kEchoStart[g];
        room.echoSlope = kEchoSlope[g];
    }
    const Geometry& largest = geometries_[hall];   // longer everywhere, so it sizes the buffers
    for (std::size_t i = 0; i < kLines; ++i)
        lines_[i].prepare(largest.lines[i] + static_cast<int>(2.0f * largest.depth) + 8);
    for (auto& line : echoLines_) line.prepare(static_cast<int>(0.085 * sampleRate));
    for (std::size_t i = 0; i < 2 * kDiffusers; ++i) {
        diffusers_[i / kDiffusers][i % kDiffusers].line.prepare(largest.diffusers[i]);
        smear_[i / kDiffusers][i % kDiffusers].line.prepare(largest.smear[i]);
    }
    start(hall);
}

void NetworkTank::start(Shape shape) noexcept
{
    room_ = &geometries_[shape];
    for (auto& line : lines_) line.clear();
    for (auto& line : echoLines_) line.clear();
    for (std::size_t i = 0; i < 2 * kDiffusers; ++i) {
        Diffuser &d = diffusers_[i / kDiffusers][i % kDiffusers], &s = smear_[i / kDiffusers][i % kDiffusers];
        d.line.clear();
        s.line.clear();
        d.length = room_->diffusers[i];
        s.length = room_->smear[i];
        d.g = 0.6f;
        s.g = 0.5f;
    }
    absorb_.clear();
    echoAbsorb_.clear();
    lfo_.reset(room_->depth);
}

void NetworkTank::design(const DecaySpec& d) noexcept
{
    for (std::size_t i = 0; i < kLines; ++i)
        absorb_.design(i, room_->lines[i] + static_cast<double>(room_->depth), interpolation_, d);
    double spread = 0.0, smeared = 0.0;
    for (std::size_t c = 0; c < 2; ++c) {
        double power = 0.5, echo = 0.5;
        for (std::size_t i = 0; i < kDiffusers; ++i) {
            Diffuser &a = diffusers_[c][i], &s = smear_[c][i];
            a.loss = static_cast<float>(d.gain(a.length));
            s.loss = static_cast<float>(d.gain(s.length));
            power *= a.power();
            echo *= s.power();
        }
        spread += power;
        smeared += echo;
    }

    // Reflections also lose level and highs with the distance they travelled.
    BandPower echoPower {};
    for (std::size_t i = 0; i < 4; ++i) echoAbsorb_.design(i, room_->echoCentre[i % 2], 1.0, d);
    std::array<double, 2 * kEchoes> pattern;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const std::size_t order = i % kEchoes;
        pattern[i] = kEchoSign[i] * (room_->echoStart + room_->echoSlope * static_cast<double>(order))
                   * d.gain(room_->echoes[i] - room_->echoCentre[order / 5]);
        for (std::size_t k = 0; k < echoPower.size(); ++k)
            echoPower[k] += 0.5 * pattern[i] * pattern[i] * d.sendPower[k]
                          * echoAbsorb_.power(order / 5, d.grid->cosine[k]);
    }
    const double echoGain = std::sqrt(room_->echoShare / (smeared * mean(echoPower)));
    for (std::size_t i = 0; i < pattern.size(); ++i) echoes_.goal[i] = static_cast<float>(echoGain * pattern[i]);

    // An orthogonal matrix spreads power evenly, so noise of power 1 per line settles at
    // a / (1 - a), where a is the mean power gain of the lines.
    BandPower wet;
    for (std::size_t k = 0; k < wet.size(); ++k) {
        double a = 0.0;
        for (std::size_t i = 0; i < kLines; ++i) a += absorb_.power(i, d.grid->cosine[k]);
        a /= static_cast<double>(kLines);
        wet[k] = d.sendPower[k] * a / (1.0 - a);
    }
    send_.goal[0] = static_cast<float>(std::sqrt((1.0 - room_->echoShare) / (spread * mean(wet))));
}

void NetworkTank::process(float inL, float inR, float& outL, float& outR) noexcept
{
    absorb_.advance();
    echoAbsorb_.advance();
    echoes_.advance();
    send_.advance();
    lfo_.offset.advance();

    std::array<float, kLines> x;
    for (std::size_t i = 0; i < kLines; ++i) {
        const float offset = lfo_.offset.now[i];
        const int whole = static_cast<int>(offset);
        x[i] = lines_[i].at(room_->lines[i] + whole, offset - static_cast<float>(whole));
    }
    float left = 0.0f, right = 0.0f;
    for (std::size_t i = 0; i < kLines; ++i) x[i] = absorb_.process(i, x[i]);
    for (std::size_t i = 0; i < kLines; ++i) {
        left += kLeft[i] * x[i];
        right += kRight[i] * x[i];
    }

    float in[] = { send_.now[0] * inL, send_.now[0] * inR };
    for (std::size_t c = 0; c < 2; ++c)
        for (auto& d : diffusers_[c]) in[c] = d.process(in[c]);
    hadamard(x);
    for (std::size_t i = 0; i < kLines; ++i) lines_[i].push(x[i] + kInSign[i] * in[i % 2]);

    // Every second reflection comes from the opposite side.
    echoLines_[0].push(inL);
    echoLines_[1].push(inR);
    std::array<float, 4> group {};
    for (std::size_t i = 0; i < 2 * kEchoes; ++i)
        group[i / 5] += echoes_.now[i] * echoLines_[(i / kEchoes + i) % 2].at(room_->echoes[i]);
    for (std::size_t i = 0; i < 4; ++i) group[i] = echoAbsorb_.process(i, group[i]);
    float early[] = { group[0] + group[1], group[2] + group[3] };
    for (std::size_t c = 0; c < 2; ++c)
        for (auto& s : smear_[c]) early[c] = s.process(early[c]);

    outL = early[0] + 0.25f * left;
    outR = early[1] + 0.25f * right;
}

} // namespace nefes::space
