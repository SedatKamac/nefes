// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Text.h"

namespace nefes::text {

enum class HitKind { style, topic, action, strength, preset, link, question, reset, filler };

// A vocabulary entry found in the sentence, covering tokens [first, last].
struct Hit {
    HitKind kind;
    std::size_t index;      // row in the matching table of Vocabulary.h
    std::size_t first, last;
    bool without = false;   // "reverbsüz"
};

// Longest match first; words left over get a second, typo-tolerant pass. Skips tokens already marked in `used`
// and marks the ones it recognises. Hits are returned in sentence order.
std::vector<Hit> findWords(const std::vector<Token>& tokens, std::vector<bool>& used);

} // namespace nefes::text
