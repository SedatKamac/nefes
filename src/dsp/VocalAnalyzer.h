// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// "Listen to my voice": measures a few seconds of the raw vocal. The audio thread
// fills a fixed array of frames; the message thread reads it once the state says done.
#pragma once

#include "Biquad.h"
#include "assist/Interpreter.h"

#include <array>
#include <atomic>

namespace nefes {

class VocalAnalyzer {
public:
    enum class State { idle, listening, done, tooQuiet };

    void prepare(double sampleRate) noexcept;

    // Message thread. Restarting while listening starts over.
    void start() noexcept { startRequested_.store(true, std::memory_order_release); }
    State state() const noexcept;
    float progress() const noexcept { return progress_.load(std::memory_order_relaxed); }

    // Message thread, only in state done. `valid` is false otherwise.
    VocalAnalysis result() const;

    // Audio thread. Does almost nothing unless listening.
    void process(const float* mono, int n) noexcept;

private:
    struct Frame { float rmsDb, peakDb, sibilance, mud, brightness; };   // the last three are shares of the power
    static constexpr int kMaxFrames = 1200;      // 60 s of 50 ms frames
    static constexpr int kActiveFrames = 100;    // 5 s of voice

    void begin() noexcept;
    void endFrame() noexcept;

    std::array<Biquad, 2> sibilanceBand_, mudBand_;
    Biquad brightnessBand_, rumbleCut_;
    std::array<Frame, kMaxFrames> frames_ {};
    int frameCount_ = 0, activeCount_ = 0, elapsedFrames_ = 0;
    int frameLength_ = 2400, inFrame_ = 0;
    double total_ = 0.0, sibilance_ = 0.0, mud_ = 0.0, brightness_ = 0.0;
    float framePeak_ = 0.0f, quietestDb_ = 0.0f;

    std::atomic<bool> startRequested_ {false};
    std::atomic<State> state_ {State::idle};
    std::atomic<float> progress_ {0.0f};
};

} // namespace nefes
