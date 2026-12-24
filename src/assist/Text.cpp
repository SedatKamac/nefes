// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Text.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>

namespace nefes::text {
namespace {

constexpr std::size_t kMaxInput = 2000;   // more than anyone types; bounds the work

struct Glyph { char c = 0; bool upper = false; bool nonAscii = false; };   // c == 0: ignore

struct Fold { char32_t code; char c; bool upper; };

// Both dotted and dotless i fold to 'i', so "KARANLIK", "karanlık" and "karanlik" are the same word.
constexpr std::array kFolds {
    Fold{U'ı', 'i', false}, Fold{U'İ', 'i', true}, Fold{U'ş', 's', false}, Fold{U'Ş', 's', true},
    Fold{U'ğ', 'g', false}, Fold{U'Ğ', 'g', true}, Fold{U'ü', 'u', false}, Fold{U'Ü', 'u', true},
    Fold{U'ö', 'o', false}, Fold{U'Ö', 'o', true}, Fold{U'ç', 'c', false}, Fold{U'Ç', 'c', true},
    Fold{U'â', 'a', false}, Fold{U'Â', 'a', true}, Fold{U'î', 'i', false}, Fold{U'Î', 'i', true},
    Fold{U'û', 'u', false}, Fold{U'Û', 'u', true}, Fold{U'é', 'e', false}, Fold{U'É', 'e', true},
    Fold{U'è', 'e', false}, Fold{U'ñ', 'n', false}, Fold{U'á', 'a', false}, Fold{U'à', 'a', false},
    Fold{U'♯', '#', false}, Fold{U'♭', 'b', false}, Fold{U'’', '\'', false}, Fold{U'‘', '\'', false},
    Fold{U'´', '\'', false}, Fold{U'−', '-', false}, Fold{U'–', ' ', false}, Fold{U'—', ',', false},
    Fold{U'…', ',', false}, Fold{U'½', ' ', false},
};

// Decodes one code point; malformed bytes are returned as U+FFFD one at a time.
char32_t decode(std::string_view s, std::size_t& i)
{
    const auto byte = [&](std::size_t k) { return static_cast<std::uint8_t>(s[k]); };
    const std::uint8_t lead = byte(i++);
    if (lead < 0x80) return lead;
    const int extra = lead >= 0xF0 && lead < 0xF5 ? 3 : lead >= 0xE0 && lead < 0xF0 ? 2 : lead >= 0xC2 && lead < 0xE0 ? 1 : 0;
    if (extra == 0 || i + static_cast<std::size_t>(extra) > s.size()) return 0xFFFD;
    char32_t code = lead & (0x3F >> extra);
    for (int k = 0; k < extra; ++k) {
        const std::uint8_t next = byte(i + static_cast<std::size_t>(k));
        if ((next & 0xC0) != 0x80) return 0xFFFD;
        code = (code << 6) | (next & 0x3F);
    }
    i += static_cast<std::size_t>(extra);
    return code;
}

Glyph fold(char32_t code)
{
    if (code >= 0x300 && code < 0x370) return {};          // combining marks of decomposed text
    if (code >= 'A' && code <= 'Z') return {static_cast<char>(code + 32), true, false};
    if (code < 0x80) return {code < 32 ? (code == '\n' ? ',' : ' ') : static_cast<char>(code), false, false};
    for (const auto& f : kFolds)
        if (f.code == code) return {f.c, f.upper, f.c >= 'a' && f.c <= 'z'};
    return {' ', false, false};
}

bool isLetter(char c) { return c >= 'a' && c <= 'z'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

// Digits with an optional sign, decimal part, "1/4" or "4:1".
std::size_t readNumber(std::string_view s, std::size_t i, Token& t)
{
    const std::size_t start = i;
    if (s[i] == '-' || s[i] == '+') ++i;
    while (i < s.size() && isDigit(s[i])) ++i;
    if (i + 1 < s.size() && (s[i] == '.' || s[i] == ',') && isDigit(s[i + 1])) {
        ++i;
        while (i < s.size() && isDigit(s[i])) ++i;
    } else if (i + 1 < s.size() && (s[i] == '/' || s[i] == ':') && isDigit(s[i + 1])) {
        const bool isRatio = s[i] == ':';
        const std::size_t second = ++i;
        while (i < s.size() && isDigit(s[i])) ++i;
        const std::string_view tail = s.substr(second, i - second);
        t.ratio = isRatio && tail == "1";
        t.fraction = !isRatio && s.substr(start, 2) == "1/";
        if (t.fraction) std::from_chars(tail.data(), tail.data() + tail.size(), t.number);
    }
    t.text = std::string(s.substr(start, i - start));
    t.isNumber = true;
    if (!t.fraction) {
        std::string plain = t.text.substr(t.text[0] == '+' ? 1 : 0);
        std::replace(plain.begin(), plain.end(), ',', '.');
        const auto parsed = std::from_chars(plain.data(), plain.data() + plain.size(), t.number);
        t.isNumber = parsed.ec == std::errc();             // absurdly long numbers are just text
    }
    return i;
}

std::string_view withoutSuffixes()
{
    return "siz|suz|less|sizi|suzu|sizin|suzun|sizlestir|suzlestir";
}

int editDistance(std::string_view a, std::string_view b)   // Damerau-Levenshtein, adjacent swaps
{
    std::vector<int> older(b.size() + 1), previous(b.size() + 1), row(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j) previous[j] = static_cast<int>(j);
    for (std::size_t i = 1; i <= a.size(); ++i) {
        row[0] = static_cast<int>(i);
        for (std::size_t j = 1; j <= b.size(); ++j) {
            row[j] = std::min({previous[j] + 1, row[j - 1] + 1, previous[j - 1] + (a[i - 1] != b[j - 1])});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) row[j] = std::min(row[j], older[j - 2] + 1);
        }
        older.swap(previous);
        previous.swap(row);
    }
    return previous[b.size()];
}

} // namespace

std::vector<std::string_view> split(std::string_view s, char separator)
{
    std::vector<std::string_view> out;
    for (std::size_t from = 0; from <= s.size();) {
        const std::size_t to = std::min(s.find(separator, from), s.size());
        if (to > from) out.push_back(s.substr(from, to - from));
        from = to + 1;
    }
    return out;
}

std::vector<Token> tokenise(std::string_view utf8)
{
    utf8 = utf8.substr(0, kMaxInput);
    std::string s;
    std::vector<bool> upper, accented;
    for (std::size_t i = 0; i < utf8.size();) {
        const Glyph g = fold(decode(utf8, i));
        if (g.c == 0) continue;
        s += g.c;
        upper.push_back(g.upper);
        accented.push_back(g.nonAscii);
    }

    std::vector<Token> out;
    bool pendingBreak = false, pendingPercent = false;
    for (std::size_t i = 0; i < s.size();) {
        const bool signedNumber = (s[i] == '-' || s[i] == '+') && i + 1 < s.size() && isDigit(s[i + 1])
                               && (i == 0 || s[i - 1] == ' ' || s[i - 1] == '=');
        Token t;
        if (isDigit(s[i]) || signedNumber) {
            i = readNumber(s, i, t);
            t.percent = pendingPercent;
            const std::size_t next = s.find_first_not_of(' ', i);
            if (next != std::string::npos && s[next] == '%') { t.percent = true; i = next + 1; }
        } else if (isLetter(s[i]) || s[i] == '#') {
            const std::size_t start = i;
            while (i < s.size() && isLetter(s[i])) {
                t.nonAscii = t.nonAscii || accented[i];
                ++i;
                if (i + 1 < s.size() && s[i] == '&' && isLetter(s[i + 1])) s[i] = 'n';   // r&b -> rnb
            }
            if (i < s.size() && s[i] == '#') ++i;
            if (i > start + 1 && s[i - 1] == '#' && i < s.size() && isLetter(s[i]))      // c#m, c#minor
                while (i < s.size() && isLetter(s[i])) ++i;
            t.text = s.substr(start, i - start);
            t.upperFirst = upper[start];
            t.upperSecond = i > start + 1 && upper[start + 1];
        } else {
            pendingPercent = s[i] == '%';
            pendingBreak = pendingBreak || std::string_view(",.;!?+").find(s[i]) != std::string_view::npos;
            ++i;
            continue;
        }
        if (i + 1 < s.size() && s[i] == '\'' && isLetter(s[i + 1])) {
            const std::size_t start = ++i;
            while (i < s.size() && isLetter(s[i])) ++i;
            t.suffix = s.substr(start, i - start);
            // don't, reverb'süz, s'leri and p'ler are one word; case endings are not needed.
            if (t.suffix == "t" || t.text == "s" || t.text == "p" || t.text == "r" || matchAny(withoutSuffixes(), t.suffix)) t.text += t.suffix;
        }
        t.breakBefore = pendingBreak;
        pendingBreak = pendingPercent = false;
        out.push_back(std::move(t));
    }
    return out;
}

bool isSuffixChain(std::string_view rest)
{
    static const std::vector<std::string_view> endings = split(
        "a|e|i|u|n|m|ya|ye|yi|yu|yla|yle|la|le|da|de|ta|te|dan|den|tan|ten|in|un|nin|nun|na|ne|ni|nu|nda|nde|ndan|nden|"
        "si|su|im|um|imi|lar|ler|li|lu|lik|lig|luk|lug|ca|ce|ci|cu|ki|siz|suz|dir|dur|tir|tur|ir|ar|er|ur|r|t|sana|sene|"
        "sin|sun|siniz|elim|alim|abil|ebil|iver|iyor|uyor|acak|ecek|mis|mus|di|du|ti|tu|ken|ip|up|yip|las|les|lastir|lestir|"
        "lasin|lessin|il|ul|ayim|eyim|vari|imsi|msi|s|es|ed|d|ing|y|est|st|ly|ness|en|ish|less", '|');
    if (rest.empty()) return true;
    if (rest.size() > 14) return false;
    return std::any_of(endings.begin(), endings.end(), [&](std::string_view e) {
        return rest.starts_with(e) && isSuffixChain(rest.substr(e.size()));
    });
}

namespace {
bool meansWithout(std::string_view rest)
{
    if (rest.starts_with("lar") || rest.starts_with("ler")) rest.remove_prefix(3);
    return matchAny(withoutSuffixes(), rest);
}
} // namespace

WordMatch matchWord(std::string_view stem, std::string_view word, bool exactOnly)
{
    if (stem == word) return {true, false};
    constexpr std::size_t shortestInflected = 4;
    if (exactOnly || stem.size() < shortestInflected || word.size() <= stem.size()) return {};
    const std::string_view rest = word.substr(stem.size());
    if (word.starts_with(stem) && isSuffixChain(rest)) return {true, meansWithout(rest)};
    // karanlık -> karanlığı: the final k softens in front of a vowel.
    const bool softened = stem.back() == 'k' && word.starts_with(stem.substr(0, stem.size() - 1)) && word[stem.size() - 1] == 'g';
    return {softened && isSuffixChain(rest), false};
}

WordMatch matchFuzzy(std::string_view stem, std::string_view word, std::size_t minLength)
{
    constexpr std::size_t twoTypoLength = 10;
    if (stem.size() < minLength || word.size() + 1 < stem.size() || stem[0] != word[0]) return {};
    const int allowed = stem.size() >= twoTypoLength ? 2 : 1;
    for (std::size_t length = std::min(stem.size() + 1, word.size()); length + 1 >= stem.size(); --length) {
        const std::string_view rest = word.substr(length);
        if (editDistance(stem, word.substr(0, length)) <= allowed && isSuffixChain(rest)) return {true, meansWithout(rest)};
    }
    return {};
}

bool matchAny(std::string_view alternatives, std::string_view word)
{
    while (!alternatives.empty()) {
        const std::size_t bar = std::min(alternatives.find('|'), alternatives.size());
        if (alternatives.substr(0, bar) == word) return true;
        alternatives.remove_prefix(std::min(bar + 1, alternatives.size()));
    }
    return false;
}

} // namespace nefes::text
