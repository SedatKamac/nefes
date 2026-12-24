// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Downward gate with hysteresis. Never attenuates by more than gateRange.
#pragma once

#include "Biquad.h"
#include "Params.h"
#include "Smoother.h"

#include <atomic>

namespace nefes {

class Gate {
public:
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues&) noexcept;
    void process(float* mono, int n) noexcept;
    int latencySamples() const noexcept { return 0; }

    // Largest attenuation of the last block, 0 or positive. Any thread.
    float gainReductionDb() const noexcept { return meter_.load(std::memory_order_relaxed); }

private:
    double fs_ = 48000.0;
    Biquad sidechain_;
    double rmsCoeff_ = 0.0, attackCoeff_ = 0.0, releaseCoeff_ = 0.0;
    double openPower_ = 0.0, closePower_ = 0.0;
    double power_ = 0.0, attenuationDb_ = 0.0;
    int holdLength_ = 0, holdLeft_ = 0;
    bool open_ = false;
    Smoother range_, enabled_;
    std::atomic<float> meter_ {0.0f};
};

} // namespace nefes
