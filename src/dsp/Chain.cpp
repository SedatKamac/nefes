// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Chain.h"

#include <algorithm>
#include <cmath>

namespace nefes {

namespace {
constexpr double kGainRampMs = 20.0;
constexpr double kSideRampMs = 50.0;
constexpr double kBypassRampMs = 10.0;
constexpr double kPeakDecayDbPerSecond = 24.0;
constexpr float kSilentSideRatio = 0.001f;   // 60 dB below the other side counts as unused
constexpr float kSilence = 1.0e-6f;

float peakOf(const float* x, int n) noexcept
{
    float peak = 0.0f;
    for (int i = 0; i < n; ++i) peak = std::max(peak, std::abs(x[i]));
    return peak;
}
}

void Chain::prepare(double sampleRate, int maxBlock, bool live, int voiceRange)
{
    sampleRate_ = sampleRate;
    maxBlock_ = std::max(1, maxBlock);

    gate_.prepare(sampleRate, maxBlock_);
    tuner_.prepare(sampleRate, maxBlock_, live, voiceRange);
    eq_.prepare(sampleRate, maxBlock_);
    deEsser_.prepare(sampleRate, maxBlock_);
    dynamics_.prepare(sampleRate, maxBlock_);
    saturator_.prepare(sampleRate, maxBlock_);
    doubler_.prepare(sampleRate, maxBlock_);
    delay_.prepare(sampleRate, maxBlock_);
    reverb_.prepare(sampleRate, maxBlock_);
    limiter_.prepare(sampleRate, maxBlock_);
    analyzer_.prepare(sampleRate);

    latency_ = gate_.latencySamples() + tuner_.latencySamples() + eq_.latencySamples() + deEsser_.latencySamples()
             + dynamics_.latencySamples() + saturator_.latencySamples() + doubler_.latencySamples()
             + limiter_.latencySamples();

    for (Smoother* s : {&inputGain_, &outputGain_, &delayMix_, &reverbMix_}) s->prepare(sampleRate, kGainRampMs);
    for (Smoother* s : {&sideL_, &sideR_}) s->prepare(sampleRate, kSideRampMs);
    active_.prepare(sampleRate, kBypassRampMs);
    active_.setTarget(1.0f);

    const auto block = static_cast<std::size_t>(maxBlock_);
    for (auto* b : {&mono_, &left_, &right_, &delayL_, &delayR_, &reverbL_, &reverbR_}) b->assign(block, 0.0f);
    dryL_.assign(static_cast<std::size_t>(latency_) + 1, 0.0f);
    dryR_.assign(dryL_.size(), 0.0f);
    reset();
}

void Chain::reset() noexcept
{
    gate_.reset();
    tuner_.reset();
    eq_.reset();
    deEsser_.reset();
    dynamics_.reset();
    saturator_.reset();
    doubler_.reset();
    delay_.reset();
    reverb_.reset();
    limiter_.reset();
    for (Smoother* s : {&inputGain_, &outputGain_, &delayMix_, &reverbMix_, &sideL_, &sideR_, &active_}) s->reset();
    std::fill(dryL_.begin(), dryL_.end(), 0.0f);
    std::fill(dryR_.begin(), dryR_.end(), 0.0f);
    dryPos_ = 0;
    envL_ = envR_ = 0.0f;
    inputPeak_.store(0.0f, std::memory_order_relaxed);
    outputPeak_.store(0.0f, std::memory_order_relaxed);
}

void Chain::setParams(const ParamValues& p) noexcept
{
    inputGain_.setTarget(dbToGain(p.get(P::inputGain)));
    outputGain_.setTarget(dbToGain(p.get(P::outputGain)));
    delayMix_.setTarget(p.get(P::delayMix) * 0.01f);
    reverbMix_.setTarget(p.get(P::reverbMix) * 0.01f);

    gate_.setParams(p);
    tuner_.setParams(p);
    eq_.setParams(p);
    deEsser_.setParams(p);
    dynamics_.setParams(p);
    saturator_.setParams(p);
    doubler_.setParams(p);
    delay_.setParams(p);
    reverb_.setParams(p);
    limiter_.setParams(p);
}

void Chain::process(const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
{
    for (int done = 0; done < n;) {
        const int m = std::min(maxBlock_, n - done);
        processChunk(inL + done, inR ? inR + done : nullptr, outL + done, outR ? outR + done : nullptr, m);
        done += m;
    }
}

float Chain::decayPeak(float held, float peak, int n) const noexcept
{
    const auto decay = static_cast<float>(-kPeakDecayDbPerSecond * n / sampleRate_);
    return std::max(peak, held * dbToGain(decay));
}

// Copies the input to left_/right_ and builds the mono vocal. A take recorded on
// one side only is used at unity instead of losing 6 dB.
void Chain::takeInput(const float* inL, const float* inR, int n) noexcept
{
    for (int i = 0; i < n; ++i) left_[i] = sanitize(inL[i]);
    if (inR) for (int i = 0; i < n; ++i) right_[i] = sanitize(inR[i]);
    else std::copy_n(left_.data(), n, right_.data());

    envL_ = decayPeak(envL_, peakOf(left_.data(), n), n);
    envR_ = decayPeak(envR_, peakOf(right_.data(), n), n);
    const bool onlyL = envL_ > kSilence && envR_ < envL_ * kSilentSideRatio;
    const bool onlyR = envR_ > kSilence && envL_ < envR_ * kSilentSideRatio;
    sideL_.setTarget(onlyL ? 1.0f : onlyR ? 0.0f : 0.5f);
    sideR_.setTarget(onlyR ? 1.0f : onlyL ? 0.0f : 0.5f);

    for (int i = 0; i < n; ++i) mono_[i] = sideL_.next() * left_[i] + sideR_.next() * right_[i];
}

// Echoes enter the reverb at the level they are heard, so they sit in the same room.
void Chain::addSpace(int n) noexcept
{
    std::copy_n(left_.data(), n, delayL_.data());
    std::copy_n(right_.data(), n, delayR_.data());
    delay_.process(delayL_.data(), delayR_.data(), mono_.data(), n);

    for (int i = 0; i < n; ++i) {
        const float g = delayMix_.next();
        delayL_[i] *= g;
        delayR_[i] *= g;
        reverbL_[i] = left_[i] + delayL_[i];
        reverbR_[i] = right_[i] + delayR_[i];
    }
    reverb_.process(reverbL_.data(), reverbR_.data(), mono_.data(), n);

    for (int i = 0; i < n; ++i) {
        const float g = reverbMix_.next();
        left_[i] += delayL_[i] + g * reverbL_[i];
        right_[i] += delayR_[i] + g * reverbR_[i];
    }
}

void Chain::processChunk(const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
{
    takeInput(inL, inR, n);
    analyzer_.process(mono_.data(), n);

    // Swap the input into the bypass line and take out what went in `latency_` samples ago.
    const int size = static_cast<int>(dryL_.size());
    int write = dryPos_;
    for (int i = 0; i < n; ++i) {
        dryL_[write] = left_[i];
        dryR_[write] = right_[i];
        write = write + 1 == size ? 0 : write + 1;
        left_[i] = dryL_[write];
        right_[i] = dryR_[write];
    }
    dryPos_ = write;
    // The delayed dry signal goes out first; the processed one is blended over it below.
    // outL may alias inL, which is no longer needed.
    if (outR) {
        std::copy_n(left_.data(), n, outL);
        std::copy_n(right_.data(), n, outR);
    } else {
        for (int i = 0; i < n; ++i) outL[i] = 0.5f * (left_[i] + right_[i]);
    }

    for (int i = 0; i < n; ++i) mono_[i] *= inputGain_.next();
    inputPeak_.store(decayPeak(inputPeak_.load(std::memory_order_relaxed), peakOf(mono_.data(), n), n),
                     std::memory_order_relaxed);

    gate_.process(mono_.data(), n);
    tuner_.process(mono_.data(), n);
    eq_.process(mono_.data(), n);
    deEsser_.process(mono_.data(), n);
    dynamics_.process(mono_.data(), n);
    saturator_.process(mono_.data(), n);

    std::copy_n(mono_.data(), n, left_.data());
    std::copy_n(mono_.data(), n, right_.data());
    doubler_.process(left_.data(), right_.data(), n);
    addSpace(n);

    for (int i = 0; i < n; ++i) {
        const float g = outputGain_.next();
        left_[i] *= g;
        right_[i] *= g;
    }
    if (!outR)
        for (int i = 0; i < n; ++i) left_[i] = 0.5f * (left_[i] + right_[i]);
    limiter_.process(left_.data(), outR ? right_.data() : nullptr, n);

    for (int i = 0; i < n; ++i) {
        const float g = active_.next();
        outL[i] += g * (sanitize(left_[i]) - outL[i]);
        if (outR) outR[i] += g * (sanitize(right_[i]) - outR[i]);
    }
    const float peak = std::max(peakOf(outL, n), outR ? peakOf(outR, n) : 0.0f);
    outputPeak_.store(decayPeak(outputPeak_.load(std::memory_order_relaxed), peak, n), std::memory_order_relaxed);
}

} // namespace nefes
