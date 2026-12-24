// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace nefes::text {

// One word, number or note name, folded to lower-case ASCII ("İstanbul'da" -> "istanbul", suffix "da").
struct Token {
    std::string text;
    std::string suffix;          // what followed an apostrophe
    bool upperFirst = false;     // typed with a capital first letter
    bool upperSecond = false;
    bool nonAscii = false;       // contained a Turkish or accented letter
    bool breakBefore = false;    // sentence punctuation or a comma in front
    bool isNumber = false;
    bool percent = false;        // written as %20 or 20%
    bool ratio = false;          // 4:1
    bool fraction = false;       // 1/4, number holds the denominator
    float number = 0.0f;
};

std::vector<Token> tokenise(std::string_view utf8);

struct WordMatch {
    bool matched = false;
    bool without = false;        // carried the Turkish "-siz" (without) suffix
};

// True when `rest` is a chain of common Turkish or English endings ("lerini", "ness").
bool isSuffixChain(std::string_view rest);

// Stem against an inflected word. Stems of three letters or fewer match only exactly.
WordMatch matchWord(std::string_view stem, std::string_view word, bool exactOnly);

// Same, allowing one typo in stems of `minLength`+ letters and two from ten letters on.
WordMatch matchFuzzy(std::string_view stem, std::string_view word, std::size_t minLength);

// Any '|' separated alternative matches the word.
bool matchAny(std::string_view alternatives, std::string_view word);

std::vector<std::string_view> split(std::string_view s, char separator);

} // namespace nefes::text
