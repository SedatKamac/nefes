// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Clauses.h"

#include <string>

namespace nefes {

struct EditResult {
    ParamValues values;
    std::vector<std::string> notes;   // short Turkish phrases; empty when nothing was understood
    bool relative = false;            // at least one "more" or "less", worth a follow-up
};

// Gate threshold for audible breaths of a voice at the -18 dBFS working level. Breaths measure 8 to 16 dB under the
// voice and the gate closes 4 dB below its threshold, so -36 left them untouched; -28 does not reach the voice.
inline constexpr float kBreathThresholdDb = -28.0f;

// `base` already contains the style, if any; `before` is what the user had, for "reverb'e dokunma".
EditResult applyEdits(const std::vector<text::Target>& targets, const ParamValues& base, const ParamValues& before,
                      float breathThresholdDb = kBreathThresholdDb);

} // namespace nefes
