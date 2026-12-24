// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Doubler.h"

namespace nefes {

namespace {
constexpr double kDelayMs[] = { 17.0, 26.0 };
constexpr double kCents[] = { -7.0, 7.0 };
constexpr double kDriftCents = 2.0;
constexpr double kWindowMs = 5.0;                        // furthest a head moves from its centre
constexpr double kSpliceMinMs = 5.0, kSpliceMaxMs = 12.5; // covers one period down to 80 Hz
constexpr double kSpliceFadeMs = 15.0;
constexpr float kVoiceGain = 0.5f;                       // -6 dB at 100 %
constexpr std::uint32_t kSeed = 0x9e3779b9u;
} // namespace

void Doubler::prepare(double sampleRate, int)
{
    sampleRate_ = sampleRate;
    line_.prepare(static_cast<int>(0.07 * sampleRate));
    driftCoeff_ = onePole(350.0, sampleRate / space::kTick);
    fadeStep_ = static_cast<float>(1000.0 / (kSpliceFadeMs * sampleRate));
    on_.prepare(sampleRate, 10.0);
    amount_.prepare(sampleRate, 20.0);
    width_.prepare(sampleRate, 20.0);
    for (auto& v : voices_) v.highpass.setCoeffs(design::highpass(180.0, 0.70710678, sampleRate));
    reset();
}

void Doubler::reset() noexcept
{
    line_.clear();
    seed_ = kSeed;
    tick_ = 0;
    for (std::size_t k = 0; k < voices_.size(); ++k) {
        Voice& v = voices_[k];
        v.centre = v.delay = v.oldDelay = kDelayMs[k] * 0.001 * sampleRate_;
        v.cents = kCents[k];
        v.speed = v.driftTarget = v.driftSlow = v.drift = 0.0;
        v.fade = 1.0f;
        v.driftTicks = 0;
        v.highpass.reset();
    }
    on_.reset();
    amount_.reset();
    width_.reset();
}

void Doubler::setParams(const ParamValues& p) noexcept
{
    on_.setTarget(p.on(P::doublerOn) ? 1.0f : 0.0f);
    amount_.setTarget(p.get(P::doublerAmount) * 0.01f);
    width_.setTarget(p.get(P::doublerWidth) * 0.01f);
}

float Doubler::random() noexcept
{
    seed_ ^= seed_ << 13;   // xorshift32, G. Marsaglia 2003
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return static_cast<float>(static_cast<double>(seed_) * (2.0 / 4294967296.0) - 1.0);
}

void Doubler::tick(Voice& v) noexcept
{
    if (--v.driftTicks <= 0) {
        v.driftTarget = kDriftCents * random();
        v.driftTicks = static_cast<int>((1.0 + 0.4 * random()) * sampleRate_ / space::kTick);
    }
    v.driftSlow += driftCoeff_ * (v.driftTarget - v.driftSlow);
    v.drift += driftCoeff_ * (v.driftSlow - v.drift);
    v.speed = 1.0 - std::exp2((v.cents + v.drift) / 1200.0);   // change of delay per sample

    const double offset = v.delay - v.centre, window = kWindowMs * 0.001 * sampleRate_;
    if (v.fade >= 1.0f && std::abs(offset) > window && offset * v.speed > 0.0) {
        v.oldDelay = v.delay;
        v.delay = findSplice(v, offset > 0.0 ? -1.0 : 1.0);
        v.fade = 0.0f;
    }
}

// Waveform-similarity splice (after Verhelst & Roelants, WSOLA, 1993): the new position is
// the one whose recent past resembles the current one most.
double Doubler::findSplice(const Voice& v, double direction) const noexcept
{
    const double scale = sampleRate_ / 48000.0;
    const int stride = std::max(1, static_cast<int>(std::lround(4.0 * scale)));
    const int from = static_cast<int>(v.delay);
    const auto similarity = [&](int lag) {
        const int to = from + static_cast<int>(direction) * lag;
        float dot = 0.0f, energy = 1.0e-9f;
        for (int k = 0; k < 120; ++k) {
            const float a = line_.at(from + k * stride), b = line_.at(to + k * stride);
            dot += a * b;
            energy += b * b;
        }
        return dot / std::sqrt(energy);
    };
    const int first = static_cast<int>(kSpliceMinMs * 0.001 * sampleRate_);
    const int last = static_cast<int>(kSpliceMaxMs * 0.001 * sampleRate_);
    int best = (first + last) / 2;
    float bestScore = similarity(best);
    const auto consider = [&](int lag) {
        if (const float s = similarity(lag); s > bestScore) { bestScore = s; best = lag; }
    };
    for (int lag = first; lag <= last; lag += stride) consider(lag);
    const int centre = best;
    for (int lag = centre - stride + 1; lag < centre + stride; ++lag) consider(lag);
    return v.delay + direction * best;
}

float Doubler::render(Voice& v) noexcept
{
    const auto read = [this](double d) {
        const int whole = static_cast<int>(d);
        return line_.at(whole, static_cast<float>(d - whole));
    };
    v.delay += v.speed;
    float x = read(v.delay);
    if (v.fade < 1.0f) {
        v.oldDelay += v.speed;
        x = v.fade * x + (1.0f - v.fade) * read(v.oldDelay);
        v.fade = std::min(1.0f, v.fade + fadeStep_);
    }
    return static_cast<float>(v.highpass.process(x));
}

void Doubler::process(float* l, float* r, int n) noexcept
{
    const space::FlushDenormals guard;
    for (int i = 0; i < n; ++i) {
        const float inL = sanitize(l[i]), inR = sanitize(r[i]);
        line_.push(0.5f * (inL + inR));
        const float amount = amount_.next(), width = width_.next();
        const float gain = kVoiceGain * amount * on_.next();
        if (tick_ == 0) {
            tick_ = space::kTick;
            for (auto& v : voices_) tick(v);
        }
        --tick_;
        l[i] = inL;
        r[i] = inR;
        // The heads keep moving while the doubler is off, so switching on never jumps.
        const float left = render(voices_[0]), right = render(voices_[1]);
        // Linear panning keeps the mono sum of the voices the same at every width.
        const float near = gain * 0.5f * (1.0f + width), far = gain * 0.5f * (1.0f - width);
        if (gain <= 0.0f) continue;
        l[i] += near * left + far * right;
        r[i] += near * right + far * left;
    }
}

} // namespace nefes
