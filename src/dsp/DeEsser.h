// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Split-band de-esser. It compares the high band with the whole signal, so it
// works the same on quiet and loud takes.
#pragma once

#include "Biquad.h"
#include "Params.h"
#include "Smoother.h"

#include <array>
#include <atomic>

namespace nefes {

class DeEsser {
public:
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues&) noexcept;
    void process(float* mono, int n) noexcept;
    int latencySamples() const noexcept { return 0; }

    // Largest high-band reduction of the last block, 0 or positive. Any thread.
    float gainReductionDb() const noexcept { return meter_.load(std::memory_order_relaxed); }

private:
    void updateCrossover() noexcept;

    double fs_ = 48000.0;
    int untilUpdate_ = 0;
    // The split keeps running when the module is off: fading an LR4 allpass
    // against the dry signal would notch the crossover frequency.
    std::array<Biquad, 2> low_, high_;
    double rmsCoeff_ = 0.0, attackCoeff_ = 0.0, releaseCoeff_ = 0.0;
    double highPower_ = 0.0, fullPower_ = 0.0, reductionDb_ = 0.0;
    Smoother freq_, amount_;
    std::atomic<float> meter_ {0.0f};
};

} // namespace nefes
