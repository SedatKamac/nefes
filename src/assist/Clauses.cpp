// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Clauses.h"

#include <algorithm>
#include <cmath>

namespace nefes::text {
namespace {

using vocab::Act;
using vocab::ConceptId;
using vocab::Unit;

struct Placed { Target target; std::size_t at; };
struct Mark { Act act; bool isStrength; float strength; std::size_t at; };

struct Clause {
    std::vector<Placed> targets;
    std::vector<Mark> marks;
    std::vector<Amount> amounts;       // without a target in this clause
    bool softStart = true;             // joined to the previous clause by a comma or "ve", not "ama"
    bool prefixOrder = false;          // "less reverb" rather than "reverb azalt"
    bool hasStyle = false;
    bool unknownWords = false;
    std::size_t begin = 0, end = 0;
};

bool isNeutral(const Mark& m) { return m.isStrength || m.act == Act::wish || m.act == Act::comparative || m.act == Act::complaint; }

bool describesNextWord(const Mark& m) { return m.isStrength || m.act == Act::comparative || m.act == Act::tooMuch; }

bool isModule(const Target& t) { return (t.flags & (vocab::adjective | vocab::fault | vocab::weak)) == 0; }

Request toRequest(const std::vector<Mark>& marks, std::size_t targetAt)
{
    Request r;
    for (const auto& m : marks) {
        if (!m.isStrength) { r.add(m.act); continue; }
        const bool small = m.strength < 1.0f;
        r.strength = r.strength == 0.0f ? m.strength : small ? std::min(r.strength, m.strength) : std::max(r.strength, m.strength);
        r.strengthAfter = m.at > targetAt;
    }
    return r;
}

Unit unitNamed(std::string_view w)
{
    struct Row { std::string_view words; Unit unit; };
    static constexpr Row rows[] {
        {"ms|msn|milisaniye|millisecond|milliseconds", Unit::ms}, {"s|sn|sec|saniye|saniyelik|second|seconds", Unit::seconds},
        {"db|desibel|decibel|decibels", Unit::db}, {"hz|hertz|khz|k|kilohertz", Unit::hz}, {"percent|yuzde", Unit::percent},
        {"st|semitone|semitones|yarim", Unit::semitone},
    };
    for (const auto& row : rows)
        if (matchAny(row.words, w)) return row.unit;
    return Unit::none;
}

// delayNote index for "1/8", "1/8 dotted" and "1/8 triplet"; -1 when there is no such choice.
float noteIndex(const std::vector<Token>& t, std::size_t i)
{
    const std::string_view next = i + 1 < t.size() ? std::string_view(t[i + 1].text) : std::string_view();
    const bool dotted = matchAny("d|dotted|noktali", next), triplet = matchAny("t|triplet|triole|ucleme|uclemeli", next);
    const int denominator = static_cast<int>(t[i].number);
    if (denominator == 16) return 0;
    if (denominator == 2) return 7;
    if (denominator == 8) return triplet ? 1.0f : dotted ? 3.0f : 2.0f;
    if (denominator == 4) return triplet ? 4.0f : dotted ? 6.0f : 5.0f;
    return -1;
}

Amount readAmount(const std::vector<Token>& t, std::size_t i)
{
    const Token& number = t[i];
    if (number.fraction) return {Unit::note, noteIndex(t, i), true};
    Amount a {number.ratio ? Unit::ratio : number.percent ? Unit::percent : Unit::none, number.number, false};
    std::string_view ending = number.suffix;
    std::size_t next = i + 1;
    if (a.unit == Unit::none && i > 0 && t[i - 1].text == "yuzde") a.unit = Unit::percent;
    if (a.unit == Unit::none && next < t.size() && !t[next].breakBefore) {
        a.unit = unitNamed(t[next].text);
        if (a.unit != Unit::none) {
            if (t[next].text.front() == 'k') a.value *= 1000.0f;
            ending = t[next].suffix;
            ++next;
        }
    }
    if (ending.empty() && next < t.size()) ending = t[next].text;
    a.absolute = matchAny("e|a|ye|ya|ne|na", ending) || (i > 0 && t[i - 1].text == "to");
    return a;
}

bool accepts(const Target& target, Unit unit)
{
    const auto& directs = vocab::concept_(target.id).directs;
    return std::any_of(directs.begin(), directs.end(), [&](const auto& d) { return d.unit == unit; });
}

void placeAmounts(const std::vector<Token>& t, const std::vector<bool>& used, Clause& c)
{
    for (std::size_t i = c.begin; i < c.end; ++i) {
        if (!t[i].isNumber || used[i]) continue;
        const Amount amount = readAmount(t, i);
        if (!std::isfinite(amount.value) || (amount.unit == Unit::note && amount.value < 0)) continue;
        Placed* best = nullptr;
        std::size_t bestCost = 0;
        for (auto& p : c.targets) {
            if (!accepts(p.target, amount.unit) || (amount.unit == Unit::none && p.at > i)) continue;
            constexpr std::size_t taken = 100;
            const std::size_t cost = (p.at > i ? 2 * (p.at - i) + 1 : 2 * (i - p.at)) + (p.target.amounts.empty() ? 0 : taken);
            if (!best || cost < bestCost) { best = &p; bestCost = cost; }
        }
        if (best) best->target.amounts.push_back(amount);
        else c.amounts.push_back(amount);
    }
}

std::vector<Clause> splitClauses(const std::vector<Token>& t, const std::vector<bool>& used, const std::vector<Hit>& hits)
{
    std::vector<Clause> clauses(1);
    std::size_t next = 0;
    bool hardLink = false;
    for (std::size_t i = 0; i < t.size(); ++i) {
        const bool atHit = next < hits.size() && hits[next].first == i;
        const bool link = atHit && hits[next].kind == HitKind::link;
        if (i > 0 && (t[i].breakBefore || link)) {
            if (clauses.back().begin < i) {
                clauses.back().end = i;
                clauses.emplace_back().begin = i;
            }
        }
        if (link) hardLink = hardLink || matchAny("ama|fakat|ancak|but", t[i].text);
        clauses.back().softStart = !hardLink;
        if (!link) hardLink = false;
        Clause& c = clauses.back();
        if (!atHit) {
            if (used[i] || t[i].isNumber || unitNamed(t[i].text) != Unit::none) continue;
            c.unknownWords = true;
            // "reverb çok güzel": the strength describes a word we do not know, not the reverb.
            if (!c.marks.empty() && c.marks.back().at + 1 == i && describesNextWord(c.marks.back())) c.marks.pop_back();
            continue;
        }
        const Hit& h = hits[next++];
        if (h.kind == HitKind::topic) {
            const auto& w = vocab::conceptWords()[h.index];
            c.targets.push_back({{w.id, w.sign, w.flags, h.without, false, false, false, {}, {}}, h.last});
        } else if (h.kind == HitKind::preset) {
            const auto& preset = vocab::presetWords()[h.index];
            const ParamId first = preset.settings.front().id;
            const auto extra = [&](ConceptId id) { c.targets.push_back({{id, 1, 0, h.without, true, false, false, {}, {}}, h.last}); };
            if (first == P::reverbOn) extra(ConceptId::reverb);
            if (first == P::satOn) extra(ConceptId::satur);
            if (first == P::tuneOn) extra(ConceptId::tune);
        } else if (h.kind == HitKind::action) {
            Act act = vocab::actionWords()[h.index].act;
            if (act == Act::afterTarget) {
                if (c.targets.empty() || c.targets.back().at + 1 != h.first) continue;
                act = Act::on;
            }
            c.marks.push_back({act, false, 0.0f, h.first});
        } else if (h.kind == HitKind::strength) {
            c.marks.push_back({Act::wish, true, vocab::strengthWords()[h.index].factor, h.first});
        }
        c.hasStyle = c.hasStyle || h.kind == HitKind::style;
    }
    clauses.back().end = t.size();
    return clauses;
}

bool isNoiseSubject(const Target& t)
{
    return (t.flags & vocab::fault) != 0
        && (t.id == ConceptId::deess || t.id == ConceptId::breath || t.id == ConceptId::plosive || t.id == ConceptId::gate);
}

bool isDescription(const Target& t)
{
    return (t.flags & vocab::adjective) != 0
        && (t.id == ConceptId::bright || t.id == ConceptId::aggressive || t.id == ConceptId::clear || t.id == ConceptId::loud);
}

// "s harfleri çok sert": the adjective describes the S sounds and says nothing about the voice.
void describeNoises(Clause& c, bool continuesNoise)
{
    const auto closedBetween = [&](std::size_t from, std::size_t to) {
        return std::any_of(c.marks.begin(), c.marks.end(), [&](const Mark& m) {
            const bool qualifies = isNeutral(m) || m.act == Act::tooMuch || m.act == Act::less || m.act == Act::more || m.act == Act::notEnough;
            return m.at > from && m.at < to && !qualifies;
        });
    };
    // "s'ler çok sert ve parlak": the list goes on unless the clause brings a request of its own.
    const bool onlyStrengths = std::all_of(c.marks.begin(), c.marks.end(), [](const Mark& m) { return m.isStrength; });
    if (continuesNoise && onlyStrengths && !c.targets.empty() && isDescription(c.targets.front().target)) c.targets.erase(c.targets.begin());

    for (std::size_t i = 0; i < c.targets.size(); ++i) {
        if (!isNoiseSubject(c.targets[i].target)) continue;
        const auto next = i + 1 < c.targets.size() ? i + 1 : i;
        std::size_t word = i;
        if (next != i && isDescription(c.targets[next].target) && !closedBetween(c.targets[i].at, c.targets[next].at)) word = next;
        else if (i > 0 && isDescription(c.targets[i - 1].target) && !closedBetween(c.targets[i - 1].at, c.targets[i].at)) word = i - 1;
        if (word == i) continue;
        const Target quality = c.targets[word].target;
        Target& noise = c.targets[i].target;
        if (quality.id == ConceptId::clear && quality.sign > 0) {
            c.marks.push_back({Act::take, false, 0.0f, c.targets[i].at});      // "gürültüyü temizle"
        } else if (quality.sign < 0) {
            noise.sign = -noise.sign;                                          // "s'ler yumuşak olsun", "s'ler çok boğuk"
            noise.flags = vocab::adjective;
        }
        c.targets.erase(c.targets.begin() + static_cast<std::ptrdiff_t>(word));
        if (word < i) --i;
    }
}

// "ses" and "vokal" are usually just the subject; they mean volume only in "sesi aç" or "vokal 2 dB".
void dropSubjects(Clause& c)
{
    const bool hasOther = std::any_of(c.targets.begin(), c.targets.end(), [](const Placed& p) { return !(p.target.flags & vocab::weak); });
    const auto moves = [](const Mark& m) { return !m.isStrength && (m.act == Act::raise || m.act == Act::lower || m.act == Act::on); };
    const bool moved = std::any_of(c.marks.begin(), c.marks.end(), moves);
    // "ses kısılsın reverb artsın": a verb right behind it makes it a target even next to others.
    const auto movedDirectly = [&](std::size_t at) {
        return std::any_of(c.marks.begin(), c.marks.end(), [&](const Mark& m) { return moves(m) && m.at == at + 1; });
    };
    std::size_t subjectAt = c.end;
    std::vector<Placed> kept;
    bool haveLevel = false;
    for (auto& p : c.targets) {
        const bool isWeak = (p.target.flags & vocab::weak) != 0;
        if (isWeak && (((hasOther || c.hasStyle) && !movedDirectly(p.at)) || haveLevel || (!moved && p.target.amounts.empty()))) {
            subjectAt = std::min(subjectAt, p.at);
            continue;
        }
        haveLevel = haveLevel || isWeak;
        p.target.subjectBefore = subjectAt < p.at;
        kept.push_back(std::move(p));
    }
    c.targets = std::move(kept);
}

void distribute(Clause& c)
{
    const std::size_t n = c.targets.size();
    if (n == 0) return;
    std::vector<std::vector<Mark>> gaps(n + 1);   // gaps[i] sits in front of target i
    for (const auto& m : c.marks) {
        std::size_t g = 0;
        while (g < n && c.targets[g].at < m.at) ++g;
        gaps[g].push_back(m);
    }
    c.prefixOrder = std::any_of(gaps[0].begin(), gaps[0].end(), [](const Mark& m) { return !isNeutral(m); });

    std::vector<std::vector<Mark>> own(n);
    const auto append = [](std::vector<Mark>& to, auto from, auto end) { to.insert(to.end(), from, end); };
    append(own[0], gaps[0].begin(), gaps[0].end());
    for (std::size_t g = 1; g < n; ++g) {
        if (c.prefixOrder) { append(own[g], gaps[g].begin(), gaps[g].end()); continue; }
        // "reverbü azalt | biraz delay ekle": words after the last verb belong to the next target.
        auto cut = gaps[g].end();
        while (cut != gaps[g].begin() && (std::prev(cut)->isStrength || std::prev(cut)->act == Act::comparative)) --cut;
        append(own[g - 1], gaps[g].begin(), cut);
        append(own[g], cut, gaps[g].end());
    }
    append(own[n - 1], gaps[n].begin(), gaps[n].end());
    for (std::size_t i = 0; i < n; ++i) c.targets[i].target.request = toRequest(own[i], c.targets[i].at);

    const auto borrow = [&](std::size_t to, std::size_t from) {
        Target& a = c.targets[to].target;
        const Target& b = c.targets[from].target;
        if (isModule(a) && isModule(b) && a.request.empty() && a.amounts.empty() && !a.without) a.request = b.request;
    };
    if (c.prefixOrder) for (std::size_t i = 1; i < n; ++i) borrow(i, i - 1);
    else for (std::size_t i = n - 1; i-- > 0;) borrow(i, i + 1);
}

// "autotune çok sert olmasın" is about the tuner and "reverb daha koyu" about the reverb, not about the voice.
void qualify(Clause& c)
{
    for (std::size_t i = 0; i + 1 < c.targets.size(); ++i) {
        for (const bool moduleFirst : {true, false}) {
            const Target& module = c.targets[moduleFirst ? i : i + 1].target;
            Target& quality = c.targets[moduleFirst ? i + 1 : i].target;
            if (!module.amounts.empty() || (moduleFirst && !module.request.empty())) continue;
            if (module.id == ConceptId::tune && quality.id == ConceptId::aggressive) {
                quality.id = ConceptId::natural;
                quality.sign = -quality.sign;
            } else if (module.id == ConceptId::tune && quality.id == ConceptId::natural && !moduleFirst) {
                quality.hide = quality.sign > 0;
                std::swap(c.targets[i], c.targets[i + 1]);   // "doğal autotune": switch it on, then relax it
                break;
            } else if (module.id == ConceptId::reverb && quality.id == ConceptId::bright) {
                quality.id = ConceptId::reverbTone;
            }
        }
    }
}

bool isBare(const Target& t) { return isModule(t) && t.request.empty() && t.amounts.empty() && !t.without && !t.preset; }

// "reverb ve delay kapat", "no reverb or delay", "reverb kapat, delay de"
void shareAcrossClauses(const std::vector<Token>& t, std::vector<Clause>& clauses)
{
    for (std::size_t i = clauses.size() - 1; i-- > 0;) {
        const Clause& from = clauses[i + 1];
        if (from.targets.empty() || !from.softStart || from.prefixOrder || !isModule(from.targets.front().target)) continue;
        for (auto& p : clauses[i].targets)
            if (isBare(p.target)) p.target.request = from.targets.front().target.request;
    }
    for (std::size_t i = 1; i < clauses.size(); ++i) {
        const Clause& from = clauses[i - 1];
        if (from.targets.empty() || !clauses[i].softStart || !isModule(from.targets.back().target)) continue;
        bool shared = false;
        for (auto& p : clauses[i].targets) {
            const bool also = p.at + 1 < t.size() && matchAny("da|de|too|also", t[p.at + 1].text);
            if (!isBare(p.target) || !(from.prefixOrder || also)) continue;
            p.target.request = from.targets.back().target.request;
            shared = true;
        }
        clauses[i].prefixOrder = clauses[i].prefixOrder || shared;
    }
}

// "reverb çok fazla, azalt": a clause without its own subject talks about the last one.
void attachOrphans(std::vector<Clause>& clauses)
{
    Target* last = nullptr;
    for (auto& c : clauses) {
        if (!c.targets.empty()) { last = &c.targets.back().target; continue; }
        if (!last || c.hasStyle || c.unknownWords) continue;
        if (std::any_of(c.marks.begin(), c.marks.end(), [](const Mark& m) { return !isNeutral(m); })) last->request.merge(toRequest(c.marks, 0));
        for (const auto& a : c.amounts)
            if (accepts(*last, a.unit) && last->amounts.empty() && a.unit != Unit::none) last->amounts.push_back(a);
    }
}

// "442 Hz" on its own is a tuning reference. "440 Hz'i kıs" is an EQ move and is left alone.
void adoptReference(const Clause& c, std::vector<Target>& out)
{
    const auto& range = info(P::tuneReference);
    if (std::any_of(c.marks.begin(), c.marks.end(), [](const Mark& m) { return !isNeutral(m); })) return;
    for (const auto& a : c.amounts)
        if (a.unit == Unit::hz && a.value >= range.min && a.value <= range.max)
            out.push_back({ConceptId::reference, 1, 0, false, false, false, false, {}, {a}});
}

} // namespace

void Request::merge(const Request& other)
{
    acts |= other.acts;
    if (other.strength == 0.0f) return;
    strength = other.strength;
    strengthAfter = other.strengthAfter;
}

std::vector<Target> findTargets(const std::vector<Token>& tokens, const std::vector<bool>& used, const std::vector<Hit>& hits)
{
    if (tokens.empty()) return {};
    auto clauses = splitClauses(tokens, used, hits);
    bool continuesNoise = false;
    for (auto& c : clauses) {
        placeAmounts(tokens, used, c);
        describeNoises(c, c.softStart && continuesNoise);
        if (!c.targets.empty()) continuesNoise = isNoiseSubject(c.targets.back().target);
        dropSubjects(c);
        distribute(c);
        qualify(c);
    }
    shareAcrossClauses(tokens, clauses);
    attachOrphans(clauses);
    std::vector<Target> out;
    for (auto& c : clauses) {
        for (auto& p : c.targets) out.push_back(std::move(p.target));
        adoptReference(c, out);
    }
    return out;
}

} // namespace nefes::text
