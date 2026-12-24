// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Lexicon.h"
#include "Vocabulary.h"

#include <algorithm>
#include <array>
#include <optional>

namespace nefes::text {
namespace {

struct Entry {
    std::vector<std::string_view> words;
    bool exact;
    HitKind kind;
    std::size_t index;
};

using Buckets = std::array<std::vector<Entry>, 256>;   // by first character

const Buckets& lexicon()
{
    static const Buckets buckets = [] {
        Buckets b;
        const auto add = [&](std::string_view patterns, HitKind kind, std::size_t index) {
            for (auto pattern : split(patterns, '|')) {
                const bool exact = pattern.front() == '=';
                if (exact) pattern.remove_prefix(1);
                b[static_cast<unsigned char>(pattern.front())].push_back({split(pattern, ' '), exact, kind, index});
            }
        };
        const auto addTable = [&](const auto& table, HitKind kind) {
            for (std::size_t i = 0; i < table.size(); ++i) add(table[i].patterns, kind, i);
        };
        addTable(vocab::styleWords(), HitKind::style);
        addTable(vocab::presetWords(), HitKind::preset);
        addTable(vocab::conceptWords(), HitKind::topic);
        addTable(vocab::actionWords(), HitKind::action);
        addTable(vocab::strengthWords(), HitKind::strength);
        add(vocab::kLinks, HitKind::link, 0);
        add(vocab::kQuestions, HitKind::question, 0);
        add(vocab::kResets, HitKind::reset, 0);
        add(vocab::kFillers, HitKind::filler, 0);
        return b;
    }();
    return buckets;
}

bool cueNear(const std::vector<Token>& t, std::size_t first, std::size_t last)
{
    return (last + 1 < t.size() && matchAny(vocab::kStyleCues, t[last + 1].text)) || (first > 0 && t[first - 1].text == "like")
        || t[last].text.ends_with("vari");
}

struct Candidate { Hit hit; std::size_t score; };

std::optional<Candidate> tryEntry(const Entry& e, const std::vector<Token>& t, const std::vector<bool>& used, std::size_t i, bool fuzzy)
{
    constexpr std::size_t minSingle = 6, minInPhrase = 5;   // short words have too many neighbours
    if (i + e.words.size() > t.size() || (fuzzy && e.exact)) return std::nullopt;
    std::size_t letters = 0;
    bool without = false;
    for (std::size_t k = 0; k < e.words.size(); ++k) {
        const Token& token = t[i + k];
        if (used[i + k] || (k > 0 && token.breakBefore)) return std::nullopt;
        WordMatch m = matchWord(e.words[k], token.text, e.exact);
        if (!m.matched && fuzzy && !token.isNumber && !matchAny(vocab::kTypoTraps, token.text))
            m = matchFuzzy(e.words[k], token.text, e.words.size() > 1 ? minInPhrase : minSingle);
        if (!m.matched) return std::nullopt;
        without = without || m.without;
        letters += e.words[k].size();
    }
    const std::size_t last = i + e.words.size() - 1;
    if (e.kind == HitKind::style && vocab::styleWords()[e.index].needsCue && !cueNear(t, i, last)) return std::nullopt;
    return Candidate {{e.kind, e.index, i, last, without}, e.words.size() * 100 + letters};
}

void scan(const std::vector<Token>& t, std::vector<bool>& used, std::vector<Hit>& hits, bool fuzzy)
{
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (used[i] || t[i].text.empty()) continue;
        std::optional<Candidate> best;
        for (const auto& entry : lexicon()[static_cast<unsigned char>(t[i].text.front())])
            if (const auto c = tryEntry(entry, t, used, i, fuzzy); c && (!best || c->score > best->score)) best = c;
        if (!best) continue;
        for (std::size_t k = best->hit.first; k <= best->hit.last; ++k) used[k] = true;
        hits.push_back(best->hit);
        i = best->hit.last;
    }
}

} // namespace

std::vector<Hit> findWords(const std::vector<Token>& tokens, std::vector<bool>& used)
{
    std::vector<Hit> hits;
    scan(tokens, used, hits, false);
    scan(tokens, used, hits, true);
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.first < b.first; });
    return hits;
}

} // namespace nefes::text
