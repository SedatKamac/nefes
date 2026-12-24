// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "KeyParser.h"

#include <array>

namespace nefes::text {
namespace {

constexpr int kMajor = 1, kMinor = 2, kHarmonicMinor = 3, kMajorPentatonic = 4, kMinorPentatonic = 5;

struct Named { std::string_view words; int value; };

constexpr std::array kNotes {
    Named{"c|do", 0}, Named{"d|re", 2}, Named{"e|mi", 4}, Named{"f|fa", 5}, Named{"g|sol", 7}, Named{"a|la", 9}, Named{"b|si", 11},
};
constexpr std::array kPlainScales {
    Named{"minor", kMinor}, Named{"major|mejor", kMajor}, Named{"doryan|dorian|doriyen|dorien", 6},
    Named{"frigyen|phrygian|frigian|firigyen|frigya", 7}, Named{"kromatik|chromatic", 0},
};
constexpr std::string_view kSharp = "diyez|diez|dies|diyes|sharp";
constexpr std::string_view kFlat = "bemol|bimol|flat";
constexpr std::string_view kCueBefore = "ton|tonu|tonum|tonunu|tonumuz|tonalite|tonalitesi|gam|gami|key|anahtar";
constexpr std::string_view kCueAfter = "ton|tonu|tonunda|tonundan|tonuna|tonda|gam|gami|gaminda|key|tonalite|tonalitesi";
constexpr std::string_view kCueFillers = "is|of|olarak|olsun|song|sarkinin|the|to";
// "a minor tweak" and "do major changes" are not keys.
constexpr std::string_view kNounsAfterSize = "tweak|change|adjustment|edit|fix|bit|boost|cut|detail|touch|issue|problem|difference|"
    "increase|decrease|reduction|update|improvement|correction|amount|degisiklik|rotus|duzeltme|fark|sorun";
constexpr std::string_view kAfterKeyOfA = "key|scale|please|and|but|with|ve|ama|gibi|yap|olsun|tonunda|gam|pentatonic|pentatonik|lutfen|song|sarki";

struct Note { int pitch = -1; std::size_t words = 0; bool accidental = false; bool symbol = false; };
struct Scale { int value = -1; std::size_t words = 0; };

int noteNamed(std::string_view word)
{
    for (const auto& n : kNotes)
        if (matchAny(n.words, word)) return n.value;
    return -1;
}

bool stemOf(std::string_view alternatives, std::string_view word)
{
    for (auto stem : split(alternatives, '|'))
        if (matchWord(stem, word, false).matched) return true;
    return false;
}

int wrap(int pitch) { return (pitch + 12) % 12; }

Note noteAt(const std::vector<Token>& t, std::size_t i)
{
    std::string_view word = t[i].text;
    Note note {-1, 1, false, false};
    int shift = 0;
    if (word.size() > 1 && word.back() == '#') {
        word.remove_suffix(1);
        shift = 1;
        note.symbol = true;
    } else if (noteNamed(word) < 0 && word.size() > 1 && word.back() == 'b') {
        word.remove_suffix(1);
        shift = -1;
    }
    note.pitch = noteNamed(word);
    if (note.pitch < 0) return note;
    if (shift == 0 && i + 1 < t.size() && !t[i + 1].breakBefore) {
        const std::string_view next = t[i + 1].text;
        if (next == "#" || stemOf(kSharp, next)) shift = 1;
        else if (stemOf(kFlat, next)) shift = -1;
        if (shift != 0) note.words = 2;
        note.symbol = next == "#";
    }
    note.accidental = shift != 0;
    note.pitch = wrap(note.pitch + shift);
    return note;
}

Scale scaleAt(const std::vector<Token>& t, std::size_t i)
{
    const auto plain = [&](std::size_t k) {
        if (k < t.size())
            for (const auto& s : kPlainScales)
                if (stemOf(s.words, t[k].text)) return s.value;
        return -1;
    };
    const auto isWord = [&](std::size_t k, std::string_view w) { return k < t.size() && stemOf(w, t[k].text); };
    const auto pentatonic = [](int base) { return base == kMajor ? kMajorPentatonic : kMinorPentatonic; };

    const bool harmonicFirst = isWord(i, "harmonik|harmonic"), pentaFirst = isWord(i, "pentatonik|pentatonic");
    if (harmonicFirst || pentaFirst || isWord(i, "dogal|natural")) {
        const int base = plain(i + 1);
        if (base != kMajor && base != kMinor) return {};
        return {harmonicFirst && base == kMinor ? kHarmonicMinor : pentaFirst ? pentatonic(base) : base, 2};
    }
    const int base = plain(i);
    if (base == kMajor || base == kMinor) {
        if (isWord(i + 1, "pentatonik|pentatonic")) return {pentatonic(base), 2};
        if (base == kMinor && isWord(i + 1, "harmonik|harmonic")) return {kHarmonicMinor, 2};
    }
    return {base, base >= 0 ? std::size_t {1} : std::size_t {0}};
}

bool isSizeAdjective(const std::vector<Token>& t, std::size_t afterScale)
{
    return afterScale < t.size() && !t[afterScale].breakBefore && stemOf(kNounsAfterSize, t[afterScale].text);
}

bool isCue(const std::vector<Token>& t, std::size_t i, std::string_view cues) { return i < t.size() && matchAny(cues, t[i].text); }

bool cueBefore(const std::vector<Token>& t, std::size_t i)
{
    if (i > 0 && isCue(t, i - 1, kCueBefore)) return true;
    return i > 1 && matchAny(kCueFillers, t[i - 1].text) && isCue(t, i - 2, kCueBefore);
}

// "Cm", "C#m", "bbmin", "laminör" written as one word.
std::optional<KeyRequest> compactKey(const std::vector<Token>& t, std::size_t i)
{
    const std::string_view word = t[i].text;
    for (const auto& ending : {Named{"minor", kMinor}, Named{"major", kMajor}, Named{"maj", kMajor}, Named{"min", kMinor}, Named{"m", kMinor}}) {
        if (!word.ends_with(ending.words) || word.size() == ending.words.size()) continue;
        std::string_view name = word.substr(0, word.size() - ending.words.size());
        const bool longEnding = ending.words.size() == 5;
        const bool hash = name.back() == '#';
        const bool flat = !hash && name.size() == 2 && name[1] == 'b';
        if (hash || flat) name.remove_suffix(1);
        const int pitch = noteNamed(name);
        if (pitch < 0 || (name.size() > 1 && !longEnding)) continue;
        if (!longEnding && !hash && !flat) {
            // "10 cm", "I am", "3 AM", "em", "emin" (sure) and "amin" (amen) are ordinary words.
            if (i > 0 && t[i - 1].isNumber && !t[i].breakBefore) return std::nullopt;
            const bool ordinary = name == "a" || name == "e";
            if (ordinary && ending.words == "min") return std::nullopt;
            const bool typedAsChord = t[i].upperFirst && !t[i].upperSecond;
            if (ordinary && !typedAsChord && !cueBefore(t, i) && !isCue(t, i + 1, kCueAfter) && t.size() > 1) return std::nullopt;
        }
        return KeyRequest {wrap(pitch + (hash ? 1 : flat ? -1 : 0)), ending.value};
    }
    return std::nullopt;
}

bool acceptsBareNote(const std::vector<Token>& t, std::size_t i, const Note& note)
{
    const std::string_view word = t[i].text;
    const std::size_t next = i + note.words;
    if (i > 0 && t[i - 1].isNumber && !t[i].breakBefore) return false;   // 6 dB
    if (note.symbol) return true;
    const bool before = cueBefore(t, i), after = isCue(t, next, kCueAfter);
    if (note.accidental && note.words == 2 && !stemOf("sharp|flat", t[i + 1].text)) return true;   // do diyez
    if (note.accidental && note.words == 2 && t[i].upperFirst) return true;
    if (!before && !after) return false;
    if (word == "mi" && !t[i].upperFirst) return false;                  // the question word
    if ((word == "a" || word == "e") && !t[i].upperFirst)
        return before && (next == t.size() || t[i - 1].text == "of");
    return true;
}

bool isNegated(const std::vector<Token>& t, std::size_t next) { return next < t.size() && matchAny("degil|olmasin", t[next].text); }

} // namespace

std::optional<KeyRequest> parseKey(const std::vector<Token>& t, std::vector<bool>& used)
{
    std::optional<KeyRequest> found;
    std::size_t loneScale = t.size();
    const auto accept = [&](KeyRequest request, std::size_t from, std::size_t words) {
        for (std::size_t k = from; k < from + words; ++k) used[k] = true;
        if (isNegated(t, from + words)) { used[from + words] = true; return; }
        if (request.scale < 0 && found && found->scale >= 0) return;
        found = request;
    };

    for (std::size_t i = 0; i < t.size(); ++i) {
        if (const auto compact = compactKey(t, i)) { accept(*compact, i, 1); continue; }
        const Note note = noteAt(t, i);
        if (note.pitch >= 0) {
            const std::size_t next = i + note.words;
            Scale scale = next < t.size() ? scaleAt(t, next) : Scale {};
            const bool explicitNote = note.accidental || t[i].nonAscii;
            if (scale.value < 0 && next < t.size() && t[next].text.size() <= 3)
                scale = matchAny("min|mn", t[next].text) ? Scale {kMinor, 1} : matchAny("maj|mj", t[next].text) ? Scale {kMajor, 1} : scale;
            const std::size_t end = next + scale.words;
            bool isKey = scale.value >= 0 && !isSizeAdjective(t, end);
            if (isKey && !explicitNote && t[i].text == "a" && !t[i].upperFirst && scale.words == 1 && !t[next].nonAscii)
                isKey = end >= t.size() || t[end].breakBefore || matchAny(kAfterKeyOfA, t[end].text)
                     || (i > 0 && matchAny("in|of|key|ton|tonu", t[i - 1].text));
            if (isKey && t[i].text == "mi" && i > 0 && scaleAt(t, i - 1).value >= 0) isKey = false;   // "minör mi majör mü"
            if (isKey) {
                accept({note.pitch, scale.value}, i, note.words + scale.words);
                i = end - 1;
                continue;
            }
            if (acceptsBareNote(t, i, note)) {
                // English "key of G" conventionally means major.
                const bool keyOf = i > 1 && t[i - 1].text == "of" && t[i - 2].text == "key";
                accept({note.pitch, keyOf ? kMajor : -1}, i, note.words);
                i += note.words - 1;
                continue;
            }
        }
        const Scale lone = scaleAt(t, i);
        if (lone.value >= 0 && !isSizeAdjective(t, i + lone.words)) {
            constexpr std::size_t shortReply = 4;
            const bool cued = i > 0 && matchAny("ton|tonu|gam|gami|scale|dizi", t[i - 1].text);
            const bool cuedAfter = isCue(t, i + lone.words, "gam|gami|scale|ton|tonda|dizi");
            if (lone.value == 0 || cued || cuedAfter || t.size() <= shortReply || (found && found->scale < 0)) loneScale = i;
            i += lone.words - 1;
        }
    }
    if (loneScale < t.size() && (!found || found->scale < 0)) {
        const Scale scale = scaleAt(t, loneScale);
        for (std::size_t k = loneScale; k < loneScale + scale.words; ++k) used[k] = true;
        found = KeyRequest {found ? found->key : -1, scale.value};
    }
    return found;
}

} // namespace nefes::text
