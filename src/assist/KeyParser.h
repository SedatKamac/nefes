// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Text.h"

#include <optional>

namespace nefes::text {

struct KeyRequest {
    int key = -1;      // 0..11 as in kKeyNames, -1 when only a scale was named
    int scale = -1;    // index into kScaleNames, -1 when only a key was named
};

// Finds the musical key in the sentence and marks its words in `used`. Turkish "la, mi, do, si" and the English
// "a" count only next to a scale word or an explicit cue such as "ton" or "key of".
std::optional<KeyRequest> parseKey(const std::vector<Token>& tokens, std::vector<bool>& used);

} // namespace nefes::text
