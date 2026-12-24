// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/Params.h"

#include <vector>

namespace nefes {

struct Style {
    const char* id;             // stable identifier, never rename
    const char* name;           // neutral, host-visible name
    const char* descriptionTr;  // one line, Turkish
    ParamValues values;         // complete set; calibration parameters stay at their defaults
};

const std::vector<Style>& styles();
const Style* findStyle(std::string_view id);

// Makeup gain (dB) that keeps the loudness of a typical phrase for the threshold and ratio in `v`.
float estimatedMakeup(const ParamValues& v);

// Calibration belongs to the singer and the song, not to a style.
bool isCalibration(ParamId id);

// Returns `target` with every calibration parameter taken from `source`.
ParamValues keepCalibration(const ParamValues& target, const ParamValues& source);

} // namespace nefes
