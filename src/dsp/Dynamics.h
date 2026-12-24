// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Slow leveler followed by a fast feed-forward compressor. compOn switches both.
#pragma once

#include "Params.h"
#include "Smoother.h"

#include <atomic>

namespace nefes {

class Dynamics {
public:
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues&) noexcept;
    void process(float* mono, int n) noexcept;
    int latencySamples() const noexcept { return 0; }

    // Compressor reduction, peak of the last block, 0 or positive. Any thread.
    float gainReductionDb() const noexcept { return meter_.load(std::memory_order_relaxed); }
    // Leveler gain at the end of the last block; positive when it lifts a quiet passage.
    float levelerGainDb() const noexcept { return levelerMeter_.load(std::memory_order_relaxed); }

    // Reduction in dB for a steady level (quadratic soft knee).
    static float staticReductionDb(float levelDb, float thresholdDb, float ratio, float kneeDb) noexcept;

private:
    double fs_ = 48000.0;
    double levelerRms_ = 0.0, levelerAttack_ = 0.0, levelerFast_ = 0.0, levelerSlow_ = 0.0;
    double rms_ = 0.0, peakDecay_ = 0.0, attack_ = 0.0, release_ = 0.0;
    double levelerPower_ = 0.0, power_ = 0.0, peak_ = 0.0;
    double fastDb_ = 0.0, slowDb_ = 0.0, reductionDb_ = 0.0;
    Smoother threshold_, slope_, makeup_, mix_, leveler_, enabled_;
    std::atomic<float> meter_ {0.0f}, levelerMeter_ {0.0f};
};

} // namespace nefes
