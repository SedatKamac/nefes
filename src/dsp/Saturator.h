// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Three saturation characters: Tape, Tube, Hard. The middle of the voice is driven and only what the
// curve adds is mixed to the untouched voice, so lows stay firm and sibilants clean. The drive
// follows the level of the phrase; loudness is compensated.
#pragma once

#include "Biquad.h"
#include "Oversampler.h"
#include "Params.h"
#include "PhraseLevel.h"
#include "Smoother.h"

#include <array>
#include <vector>

namespace nefes {

class Saturator {
public:
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues&) noexcept;
    void process(float* mono, int n) noexcept;
    int latencySamples() const noexcept { return oversampler_.latencySamples(); }

private:
    static constexpr std::size_t kTypes = 3, kSteps = 101;   // one table entry per percent of drive
    struct Setting { float drive, gain; };
    using Table = std::array<Setting, kSteps>;

    static Setting lookup(const Table&, float percent) noexcept;
    void updateTone() noexcept;
    void followPhrase() noexcept;
    void matchLoudness() noexcept;
    float pushDelayed(std::vector<float>& line, float x) const noexcept;

    double fs_ = 48000.0;
    std::array<Table, kTypes> tables_ {};
    Oversampler oversampler_;
    Biquad tone_, dcBlock_, bandLow_, bandHigh_, smooth_;
    PhraseLevel level_;
    float reach_ = 1.0f, reachStep_ = 0.0f;   // gain that brings this phrase to the working level
    double inPower_ = 0.0, outPower_ = 0.0, listen_ = 0.0;   // slow means over the sung parts
    float trim_ = 1.0f, trimStep_ = 0.0f;
    std::vector<float> dry_, band_;   // delay lines that keep both paths aligned with the oversampler
    std::size_t dryPos_ = 0;
    int untilUpdate_ = 0;
    std::size_t type_ = 0, previousType_ = 0;
    bool typeSet_ = false;
    float typeFade_ = 1.0f, typeFadeStep_ = 1.0f;   // previous type -> current type
    Smoother drive_, wet_, topLoss_;
};

} // namespace nefes
