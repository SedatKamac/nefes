// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Three saturation characters: Tape, Tube, Hard. Oversampled and level compensated.
#pragma once

#include "Biquad.h"
#include "Oversampler.h"
#include "Params.h"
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

    double fs_ = 48000.0;
    std::array<Table, kTypes> tables_ {};
    Oversampler oversampler_;
    Biquad tone_, dcBlock_;
    std::vector<float> dry_;   // delay line that keeps the dry path aligned
    std::size_t dryPos_ = 0;
    int untilUpdate_ = 0;
    std::size_t type_ = 0, previousType_ = 0;
    bool typeSet_ = false;
    float typeFade_ = 1.0f, typeFadeStep_ = 1.0f;   // previous type -> current type
    Smoother drive_, wet_, topLoss_;
};

} // namespace nefes
