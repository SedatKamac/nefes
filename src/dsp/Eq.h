// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Low cut, body shelf, mud bell, presence bell, air shelf, high cut.
#pragma once

#include "Biquad.h"
#include "Params.h"
#include "Smoother.h"

namespace nefes {

class Eq {
public:
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues&) noexcept;
    void process(float* mono, int n) noexcept;
    int latencySamples() const noexcept { return 0; }

private:
    void updateCoeffs(bool force) noexcept;

    double fs_ = 48000.0;
    int untilUpdate_ = 0;
    bool forceUpdate_ = true;
    // Frequencies glide in octaves, so sweeps sound even.
    Smoother lowCut_, body_, mudFreq_, mudGain_, presenceFreq_, presenceGain_, air_, highCut_;
    Smoother enabled_, lowCutMix_, highCutMix_;
    Biquad lowCutA_, lowCutB_, bodyF_, mudF_, presenceF_, airF_, highCutF_;
};

} // namespace nefes
