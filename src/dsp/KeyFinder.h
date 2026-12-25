// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The song key that fits what has been sung so far.
#pragma once

namespace nefes {

struct KeyGuess {
    int key = 0;               // index into kKeyNames
    int scale = 0;             // index into kScaleNames
    float confidence = 0.0f;   // 0..1; 0 = nothing heard yet
    bool ready = false;        // sure enough to offer to the user
};

} // namespace nefes
