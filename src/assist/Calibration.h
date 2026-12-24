// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Interpreter.h"

namespace nefes {

struct Fit {
    ParamValues values;
    bool applied = false;
    bool noisy = false;     // voice and noise are too close for a deep gate or strong levelling
};

// Fits a freshly applied style to the recording: de-essing, mud and, for a noisy take, a gentle gate and leveler.
// Never touches a calibration parameter; calibrate() is the only one that sets levels.
Fit fitStyle(const ParamValues& style, const VocalAnalysis& analysis);

inline constexpr float kWorkingLoudnessDb = -18.0f;   // where calibrate() puts the voice
inline constexpr const char* kNoisyMessage = "Kayıtta gürültü sese yakın; gate'i hafifçe açtım, leveler'ı düşük tuttum.";

} // namespace nefes
