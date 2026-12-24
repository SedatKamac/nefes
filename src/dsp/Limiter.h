// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Stereo-linked look-ahead limiter that reads inter-sample peaks.
#pragma once

#include "Oversampler.h"
#include "Params.h"
#include "Smoother.h"

#include <array>
#include <atomic>
#include <vector>

namespace nefes {

class Limiter {
public:
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues&) noexcept;
    void process(float* l, float* r, int n) noexcept;   // r may be nullptr for mono
    int latencySamples() const noexcept { return lookahead_ + TruePeakReader::delay; }

    // Largest reduction of the last block, 0 or positive. Any thread.
    float gainReductionDb() const noexcept { return meter_.load(std::memory_order_relaxed); }

private:
    float slidingMinimum(float value) noexcept;
    float movingAverage(float value) noexcept;

    struct Entry { float value; unsigned time; };

    double fs_ = 48000.0, release_ = 0.0;
    int lookahead_ = 72;
    std::array<TruePeakReader, 2> readers_;
    std::array<std::vector<float>, 2> delay_;
    std::size_t delayPos_ = 0;
    std::vector<Entry> queue_;   // increasing values, oldest first, used as a ring
    std::size_t head_ = 0, count_ = 0;
    unsigned time_ = 0;
    std::vector<float> average_;
    std::size_t averagePos_ = 0;
    double averageSum_ = 0.0, freshSum_ = 0.0;
    double held_ = 1.0;
    Smoother ceiling_, enabled_;
    std::atomic<float> meter_ {0.0f};
};

} // namespace nefes
