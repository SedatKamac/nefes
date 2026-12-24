// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/Params.h"

#include <string>
#include <string_view>

namespace nefes {

// Measured on the raw mono vocal before the input gain, in 50 ms frames; "active" frames contain voice.
struct VocalAnalysis {
    float loudnessDb = 0.0f;       // RMS of the active frames, dBFS
    float peakDb = 0.0f;           // 99th percentile of the frame peaks after a 100 Hz high-pass, dBFS: one bump does not count
    float noiseFloorDb = 0.0f;     // RMS of the quietest pauses, dBFS; 45 dB below the voice when there was no pause
    float medianHz = 0.0f;         // 0 when unknown
    // In the next two, exactly 0 means "not measured".
    float sibilanceDb = 0.0f;      // level of the S sounds in 4-10 kHz minus the level of the vowels, dB; -14 to -7 is normal, higher is sharp
    float mudRatio = 0.0f;         // share of the total power in 200-500 Hz, 0..1, mean of active frames; 0.2-0.45 is normal, above 0.6 muddy
    float brightnessRatio = 0.0f;  // share above 8 kHz, 0..1, mean of active frames; 0.003-0.03 is normal
    bool valid = false;
};

struct AssistResult {
    ParamValues values;
    std::string styleId;      // empty unless this request applied a style
    std::string messageTr;
    bool understood = false;  // false: values are exactly `current`
};

// Turns a Turkish or English request into knob positions. Runs locally; allocates, so not for the audio thread.
AssistResult interpret(std::string_view text, const ParamValues& current, const VocalAnalysis& analysis);

// "Listen to my voice" without a text request: sets inputGain and gateThreshold and, for a noisy take, switches on
// a gentle gate and limits the leveler. Nothing else is touched. understood is false when the analysis is not usable.
AssistResult calibrate(const ParamValues& current, const VocalAnalysis& analysis);

} // namespace nefes
