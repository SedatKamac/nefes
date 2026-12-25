// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The complete signal path. See docs/design/ARCHITECTURE.md for the order.
#pragma once

#include "DeEsser.h"
#include "Delay.h"
#include "Doubler.h"
#include "Dynamics.h"
#include "Eq.h"
#include "Gate.h"
#include "Limiter.h"
#include "Params.h"
#include "Reverb.h"
#include "Saturator.h"
#include "Smoother.h"
#include "Tuner.h"
#include "VocalAnalyzer.h"

#include <atomic>
#include <vector>

namespace nefes {

class Chain {
public:
    // May allocate. Never call while process() runs.
    void prepare(double sampleRate, int maxBlock, bool live, int voiceRange);
    void reset() noexcept;

    // Once per block, before process().
    void setParams(const ParamValues&) noexcept;
    void setTempo(double bpm) noexcept { delay_.setTempo(bpm); }
    void setBypassed(bool bypassed) noexcept { active_.setTarget(bypassed ? 0.0f : 1.0f); }

    // Any n, in place or not. inR and outR may be nullptr for mono.
    void process(const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;

    int latencySamples() const noexcept { return latency_; }
    VocalAnalyzer& analyzer() noexcept { return analyzer_; }
    void forgetKey() noexcept { tuner_.forgetKey(); }   // any thread

    // Meters, any thread.
    float inputPeak() const noexcept { return inputPeak_.load(std::memory_order_relaxed); }
    float outputPeak() const noexcept { return outputPeak_.load(std::memory_order_relaxed); }
    const Gate& gate() const noexcept { return gate_; }
    const Tuner& tuner() const noexcept { return tuner_; }
    const DeEsser& deEsser() const noexcept { return deEsser_; }
    const Dynamics& dynamics() const noexcept { return dynamics_; }
    const Limiter& limiter() const noexcept { return limiter_; }

private:
    void processChunk(const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;
    void takeInput(const float* inL, const float* inR, int n) noexcept;
    void addSpace(int n) noexcept;
    float decayPeak(float held, float peak, int n) const noexcept;

    Gate gate_;
    Tuner tuner_;
    Eq eq_;
    DeEsser deEsser_;
    Dynamics dynamics_;
    Saturator saturator_;
    Doubler doubler_;
    Delay delay_;
    Reverb reverb_;
    Limiter limiter_;
    VocalAnalyzer analyzer_;

    Smoother inputGain_, outputGain_, delayMix_, reverbMix_, sideL_, sideR_, active_;

    // Unprocessed input, delayed by the total latency for a click-free bypass.
    std::vector<float> dryL_, dryR_;
    int dryPos_ = 0;

    std::vector<float> mono_, left_, right_, delayL_, delayR_, reverbL_, reverbR_;
    float envL_ = 0.0f, envR_ = 0.0f;
    double sampleRate_ = 48000.0;
    int maxBlock_ = 0, latency_ = 0;
    std::atomic<float> inputPeak_ {0.0f}, outputPeak_ {0.0f};
};

} // namespace nefes
