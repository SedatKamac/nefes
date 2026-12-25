// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Vocal tuner: detector -> corrector -> pitch-synchronous shifter, with a constant
// latency chosen in prepare(). See docs/design/TUNE.md.
#pragma once

#include "dsp/KeyFinder.h"
#include "dsp/Params.h"
#include "dsp/PitchCorrector.h"
#include "dsp/PitchDetector.h"
#include "dsp/PsolaShifter.h"

#include <atomic>

namespace nefes {

class Tuner {
public:
    // voiceRange: index into kRangeNames. Studio latency ignores the range.
    void prepare(double sampleRate, int maxBlock, bool live, int voiceRange);
    void reset() noexcept;
    void setParams(const ParamValues&) noexcept;
    void process(float* mono, int n) noexcept;
    int latencySamples() const noexcept { return latency_; }

    // Meters, readable from any thread. 0 Hz means unvoiced.
    float detectedHz() const noexcept { return detected_.load(std::memory_order_relaxed); }
    float targetHz() const noexcept { return target_.load(std::memory_order_relaxed); }
    float correctionCents() const noexcept { return cents_.load(std::memory_order_relaxed); }

    // Works while the tuner is off, too. Any thread. Survives reset() and prepare().
    KeyGuess keyGuess() const noexcept { return forgetKey_.load(std::memory_order_relaxed) ? KeyGuess {} : keyFinder_.guess(); }
    void forgetKey() noexcept { forgetKey_.store(true, std::memory_order_relaxed); }   // another song

private:
    static_assert(std::atomic<float>::is_always_lock_free);

    void onFrame() noexcept;

    int latency_ = 0;
    std::int64_t count_ = 0;
    PitchDetector detector_;
    PitchCorrector corrector_;
    KeyFinder keyFinder_;
    std::atomic<bool> forgetKey_ {false};   // done by the audio thread
    PsolaShifter shifter_;
    PitchRing<float> input_;

    double reference_ = 0;          // of the scale against A4 = 440 Hz, semitones
    double formant_ = 0, formantTarget_ = 0, formantGlide_ = 1;
    float mix_ = 0, mixTarget_ = 0, mixStep_ = 0.002f;
    bool fresh_ = true;
    float meterHz_ = 0, meterTarget_ = 0, meterCents_ = 0;
    std::atomic<float> detected_ {0.0f}, target_ {0.0f}, cents_ {0.0f};
};

} // namespace nefes
