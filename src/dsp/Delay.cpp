// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Delay.h"

#include <numbers>

namespace nefes {

namespace {
constexpr double kMaxSeconds = 4.0;
constexpr double kLowCutHz = 200.0;
constexpr double kButterworthQ = 0.70710678;
constexpr double kDuckDb = 12.0, kDuckReleaseMs = 100.0;
constexpr double kBeats[] = { 0.25, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0 };   // kNoteNames

double toneHz(float tone) noexcept { return 2000.0 * std::pow(6.0, static_cast<double>(tone)); }
} // namespace

void Delay::prepare(double sampleRate, int)
{
    sampleRate_ = sampleRate;
    const int longest = static_cast<int>(kMaxSeconds * sampleRate) + 1;
    lineL_.prepare(longest);
    lineR_.prepare(longest);
    tap_.prepare(sampleRate, 50.0);
    ducker_.prepare(sampleRate, kDuckDb, 0.0, kDuckReleaseMs);
    grid_.prepare(sampleRate);
    on_.prepare(sampleRate, 10.0);
    for (Smoother* s : { &feedback_, &sendGain_, &tone_, &midL_, &midR_, &side_ }) s->prepare(sampleRate, 50.0);
    const auto highpass = design::highpass(kLowCutHz, kButterworthQ, sampleRate);
    highpassL_.setCoeffs(highpass);
    highpassR_.setCoeffs(highpass);
    feedbackTarget_ = toneTarget_ = -1.0f;
    setParams(defaultValues());
    reset();
    // The first setParams() of the host must jump, not glide away from the defaults.
    on_.prepare(sampleRate, 10.0);
    for (Smoother* s : { &feedback_, &sendGain_, &tone_, &midL_, &midR_, &side_ }) s->prepare(sampleRate, 50.0);
    feedbackTarget_ = toneTarget_ = -1.0f;
}

void Delay::reset() noexcept
{
    on_.reset();
    clearTails();
}

void Delay::clearTails() noexcept
{
    lineL_.clear();
    lineR_.clear();
    tap_.reset();
    ducker_.reset();
    for (Biquad* f : { &highpassL_, &highpassR_, &lowpassL_, &lowpassR_ }) f->reset();
    for (Smoother* s : { &feedback_, &sendGain_, &tone_, &midL_, &midR_, &side_ }) s->reset();
    updateTone();
    tick_ = 0;
}

void Delay::updateTone() noexcept
{
    const auto c = design::lowpass(toneHz(tone_.current()), kButterworthQ, sampleRate_);
    lowpassL_.setCoeffs(c);
    lowpassR_.setCoeffs(c);
}

void Delay::setTempo(double bpm) noexcept
{
    bpm_ = std::isfinite(bpm) && bpm > 0.0 ? bpm : 120.0;
    updateTime();
}

void Delay::updateTime() noexcept
{
    double seconds = synced_ ? kBeats[std::clamp(note_, 0, 7)] * 60.0 / std::max(bpm_, 1.0) : freeMs_ * 0.001;
    while (seconds > kMaxSeconds) seconds *= 0.5;   // still on the beat, an octave shorter
    tap_.setTarget(std::max(1, static_cast<int>(std::lround(seconds * sampleRate_))));
}

void Delay::setParams(const ParamValues& p) noexcept
{
    on_.setTarget(p.on(P::delayOn) ? 1.0f : 0.0f);
    synced_ = p.on(P::delaySync);
    note_ = p.index(P::delayNote);
    freeMs_ = p.get(P::delayTime);
    updateTime();
    ducker_.setAmount(p.get(P::delayDuck) * 0.01f);

    // Mono input is panned towards the left by the ping-pong amount, at constant power.
    // The feedback path always swaps sides, so every echo mirrors the one before it.
    const float pong = p.get(P::delayPingPong) * 0.01f;
    const float angle = std::numbers::pi_v<float> * 0.25f * (1.0f - pong);
    midL_.setTarget(std::numbers::sqrt2_v<float> * std::cos(angle));
    midR_.setTarget(pong >= 1.0f ? 0.0f : std::numbers::sqrt2_v<float> * std::sin(angle));
    side_.setTarget(1.0f - pong);

    const float feedback = std::clamp(p.get(P::delayFeedback) * 0.01f, 0.0f, 0.9f);
    const float tone = p.get(P::delayTone) * 0.01f;
    if (feedback == feedbackTarget_ && tone == toneTarget_) return;
    feedbackTarget_ = feedback;
    toneTarget_ = tone;
    feedback_.setTarget(feedback);
    tone_.setTarget(tone);
    if (!tone_.isMoving()) updateTone();   // first call after prepare()

    // Echoes of noise add in power: |F|^2 (1 + b^2 |F|^2 + b^4 |F|^4 + ...). The level is
    // corrected at the input, so echoes that already sound keep their level.
    const auto power = grid_.bandpass(kLowCutHz, toneHz(tone), sampleRate_);
    double sum = 0.0;
    for (double f : power) sum += f / (1.0 - static_cast<double>(feedback) * feedback * f);
    sendGain_.setTarget(static_cast<float>(1.0 / std::sqrt(sum / space::kBands)));
}

void Delay::process(float* l, float* r, const float* dryKey, int n) noexcept
{
    if (on_.current() <= 0.0f && !on_.isMoving()) {
        if (!idle_) clearTails();
        idle_ = true;
        std::fill_n(l, n, 0.0f);
        std::fill_n(r, n, 0.0f);
        return;
    }
    idle_ = false;
    const space::FlushDenormals guard;

    for (int i = 0; i < n; ++i) {
        if (tick_ == 0) {
            tick_ = space::kTick;
            if (tone_.isMoving()) {
                tone_.skip(space::kTick);
                updateTone();
            }
        }
        --tick_;

        const float duck = ducker_.next(dryKey != nullptr ? sanitize(dryKey[i]) : 0.0f);
        const float on = on_.next();   // also at the input, so no cut edge is ever repeated
        const float inL = on * sanitize(l[i]), inR = on * sanitize(r[i]);
        const float gain = sendGain_.next(), mid = 0.5f * (inL + inR), side = 0.5f * (inL - inR) * side_.next();

        tap_.advance();
        const float wetL = static_cast<float>(lowpassL_.process(highpassL_.process(tap_.read(lineL_))));
        const float wetR = static_cast<float>(lowpassR_.process(highpassR_.process(tap_.read(lineR_))));

        const float feedback = feedback_.next();
        lineL_.push(gain * (midL_.next() * mid + side) + feedback * wetR);
        lineR_.push(gain * (midR_.next() * mid - side) + feedback * wetL);

        const float level = duck * on;
        l[i] = wetL * level;
        r[i] = wetR * level;
    }
}

} // namespace nefes
