// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Reverb.h"

namespace nefes {

namespace {
constexpr double kLowCutHz = 200.0;
constexpr double kButterworthQ = 0.70710678;
// Ducking: the whole tail, and more of it between 1 and 6 kHz, where words are understood.
constexpr double kDuckDb = 13.0, kDuckPresenceDb = 6.0, kPresenceHz = 2500.0, kPresenceQ = 0.6;
constexpr double kTypeFadeMs = 120.0;
constexpr int kPlate = 0, kHall = 1, kRoom = 2;
// Below about 0.6 s a full-size plate or hall is longer than its own decay, so a smaller one
// takes over. Two thresholds keep the size from flickering.
constexpr double kGrowSeconds = 0.75, kShrinkSeconds = 0.6;

// A short tail must be uncovered quickly or nothing of it is left; a long one opens at leisure.
double duckReleaseMs(double decaySeconds) noexcept { return std::clamp(50.0 * decaySeconds, 60.0, 150.0); }

double toneHz(float tone) noexcept { return 3000.0 * std::pow(14.0 / 3.0, static_cast<double>(tone)); }
} // namespace

void Reverb::prepare(double sampleRate, int)
{
    sampleRate_ = sampleRate;
    grid_.prepare(sampleRate);
    spec_.prepare(sampleRate, grid_);
    for (auto& e : engines_) {
        e.plate.prepare(sampleRate);
        e.network.prepare(sampleRate);
    }
    const int longest = static_cast<int>(0.2 * sampleRate) + 2;
    preL_.prepare(longest);
    preR_.prepare(longest);
    preTap_.prepare(sampleRate, 50.0);
    ducker_.prepare(sampleRate, kDuckDb, kDuckPresenceDb, duckReleaseMs(1.0));
    fadeStep_ = static_cast<float>(1000.0 / (kTypeFadeMs * sampleRate));
    decayCoeff_ = onePole(60.0, sampleRate / space::kTick);
    const auto highpass = design::highpass(kLowCutHz, kButterworthQ, sampleRate);
    highpassL_.setCoeffs(highpass);
    highpassR_.setCoeffs(highpass);
    const auto presence = design::bandpass(kPresenceHz, kPresenceQ, sampleRate);
    presenceL_.setCoeffs(presence);
    presenceR_.setCoeffs(presence);
    on_.prepare(sampleRate, 10.0);
    tone_.prepare(sampleRate, 50.0);
    primed_ = false;
    setParams(defaultValues());
    // The first setParams() of the host must jump, not glide away from the defaults.
    on_.prepare(sampleRate, 10.0);
    tone_.prepare(sampleRate, 50.0);
    primed_ = false;
}

void Reverb::reset() noexcept
{
    on_.reset();
    clearTails();
}

void Reverb::clearTails() noexcept
{
    preL_.clear();
    preR_.clear();
    preTap_.reset();
    ducker_.reset();
    for (Biquad* f : { &highpassL_, &highpassR_, &lowpassL_, &lowpassR_, &presenceL_, &presenceR_ }) f->reset();
    tone_.reset();
    logDecay_ = logDecayTarget_;
    updateSendFilter();
    fade_ = 1.0f;
    tick_ = 0;
    startEngine(engines_[active_]);
}

void Reverb::setParams(const ParamValues& p) noexcept
{
    on_.setTarget(p.on(P::reverbOn) ? 1.0f : 0.0f);
    tone_.setTarget(p.get(P::reverbTone) * 0.01f);
    logDecayTarget_ = std::log(std::clamp(static_cast<double>(p.get(P::reverbDecay)), 0.2, 10.0));
    type_ = std::clamp(p.index(P::reverbType), 0, 2);
    preTap_.setTarget(1 + static_cast<int>(p.get(P::reverbPreDelay) * 0.001 * sampleRate_));
    ducker_.setRelease(duckReleaseMs(p.get(P::reverbDecay)));
    ducker_.setAmount(p.get(P::reverbDuck) * 0.01f);
    if (!primed_) {
        primed_ = true;
        clearTails();
    }
}

void Reverb::updateSendFilter() noexcept
{
    const double hz = toneHz(tone_.current());
    const auto c = design::lowpass(hz, kButterworthQ, sampleRate_);
    lowpassL_.setCoeffs(c);
    lowpassR_.setCoeffs(c);
    spec_.seconds = std::exp(logDecay_);
    spec_.sendPower = grid_.bandpass(kLowCutHz, hz, sampleRate_);
}

bool Reverb::wantsCompact(bool isCompact) const noexcept
{
    return type_ != kRoom && logDecayTarget_ < std::log(isCompact ? kGrowSeconds : kShrinkSeconds);
}

void Reverb::startEngine(Engine& e) noexcept
{
    e.type = type_;
    e.compact = wantsCompact(false);
    using Tank = space::NetworkTank;
    if (type_ == kPlate) e.plate.start(e.compact);
    else e.network.start(type_ == kRoom ? Tank::room : e.compact ? Tank::compactHall : Tank::hall);
    designEngine(e, false);
}

void Reverb::designEngine(Engine& e, bool glide) noexcept
{
    const auto apply = [&](auto& tank) {
        tank.design(spec_);
        if (glide) tank.aim();
        else tank.land();
    };
    if (e.type == kPlate) apply(e.plate);
    else apply(e.network);
}

void Reverb::tick() noexcept
{
    const bool toneMoves = tone_.isMoving(), decayMoves = logDecay_ != logDecayTarget_;
    if (toneMoves) tone_.skip(space::kTick);
    if (decayMoves) {
        logDecay_ += decayCoeff_ * (logDecayTarget_ - logDecay_);
        if (std::abs(logDecay_ - logDecayTarget_) < 1.0e-4) logDecay_ = logDecayTarget_;
    }
    if (toneMoves || decayMoves) updateSendFilter();

    for (std::size_t k = 0; k < engines_.size(); ++k) {
        if (k != active_ && fade_ >= 1.0f) continue;
        Engine& e = engines_[k];
        if (e.type == kPlate) { e.plate.land(); e.plate.tick(); }
        else { e.network.land(); e.network.tick(); }
        if (toneMoves || decayMoves) designEngine(e, true);
    }
    const Engine& current = engines_[active_];
    if (fade_ >= 1.0f && (current.type != type_ || current.compact != wantsCompact(current.compact))) {
        active_ ^= 1u;
        startEngine(engines_[active_]);
        fade_ = 0.0f;
    }
}

void Reverb::renderEngine(Engine& e, float inL, float inR, float& outL, float& outR) noexcept
{
    if (e.type == kPlate) e.plate.process(inL, inR, outL, outR);
    else e.network.process(inL, inR, outL, outR);
}

void Reverb::process(float* l, float* r, const float* dryKey, int n) noexcept
{
    if (on_.current() <= 0.0f && !on_.isMoving()) {
        if (!idle_) clearTails();
        idle_ = true;
        std::fill_n(l, n, 0.0f);
        std::fill_n(r, n, 0.0f);
        return;
    }
    if (idle_) clearTails();   // parameters may have changed while it was off
    idle_ = false;
    const space::FlushDenormals guard;

    for (int i = 0; i < n; ++i) {
        if (tick_ == 0) {
            tick_ = space::kTick;
            tick();
        }
        --tick_;

        const float duck = ducker_.next(dryKey != nullptr ? sanitize(dryKey[i]) : 0.0f);
        const float on = on_.next();   // also at the input, so no cut edge enters the tail
        preL_.push(static_cast<float>(lowpassL_.process(highpassL_.process(on * sanitize(l[i])))));
        preR_.push(static_cast<float>(lowpassR_.process(highpassR_.process(on * sanitize(r[i])))));
        preTap_.advance();
        const float inL = preTap_.read(preL_), inR = preTap_.read(preR_);

        float wetL = 0.0f, wetR = 0.0f;
        // A new engine starts empty: let the input in gently, or its first echo is a click.
        const float open = std::min(1.0f, 4.0f * fade_), soft = open * open * (3.0f - 2.0f * open);
        renderEngine(engines_[active_], soft * inL, soft * inR, wetL, wetR);
        if (fade_ < 1.0f) {
            float oldL = 0.0f, oldR = 0.0f;
            renderEngine(engines_[active_ ^ 1u], inL, inR, oldL, oldR);
            // Smooth curves with nearly constant power: the two tails are unrelated signals.
            const float in = fade_ * (2.0f - fade_), out = 1.0f - fade_ * fade_;
            const float inS = in * in * (3.0f - 2.0f * in), outS = out * out * (3.0f - 2.0f * out);
            wetL = inS * wetL + outS * oldL;
            wetR = inS * wetR + outS * oldR;
            fade_ = std::min(1.0f, fade_ + fadeStep_);
        }
        const float level = duck * on, dip = ducker_.presence();
        wetL -= dip * static_cast<float>(presenceL_.process(wetL));
        wetR -= dip * static_cast<float>(presenceR_.process(wetR));
        l[i] = wetL * level;
        r[i] = wetR * level;
    }
}

} // namespace nefes
