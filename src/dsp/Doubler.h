// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Two detuned, slightly late copies of the voice around an untouched dry centre.
#pragma once

#include "Biquad.h"
#include "Params.h"
#include "Smoother.h"
#include "SpaceUtil.h"

#include <array>
#include <cstdint>

namespace nefes {

class Doubler {
public:
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues& p) noexcept;
    void process(float* l, float* r, int n) noexcept;   // in place; the dry signal has no delay
    int latencySamples() const noexcept { return 0; }

private:
    // A read head that drifts through the delay line. Before it leaves its window it
    // moves back by a whole number of pitch periods, hidden by a crossfade.
    struct Voice {
        double centre = 0.0, delay = 0.0, oldDelay = 0.0, speed = 0.0;
        double cents = 0.0, driftTarget = 0.0, driftSlow = 0.0, drift = 0.0;
        float fade = 1.0f;
        int driftTicks = 0;
        Biquad highpass;
    };

    void tick(Voice& v) noexcept;
    double findSplice(const Voice& v, double direction) const noexcept;
    float render(Voice& v) noexcept;
    float random() noexcept;   // -1 to 1

    double sampleRate_ = 48000.0, driftCoeff_ = 0.0;
    float fadeStep_ = 1.0f;
    int tick_ = 0;
    std::uint32_t seed_ = 1;
    space::DelayLine line_;
    std::array<Voice, 2> voices_;
    Smoother on_, amount_, width_;
};

} // namespace nefes
