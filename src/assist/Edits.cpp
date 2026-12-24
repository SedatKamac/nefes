// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Edits.h"
#include "Styles.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace nefes {
namespace {

using text::Amount;
using text::Request;
using text::Target;
using vocab::Act;
using vocab::Concept;
using vocab::ConceptId;
using vocab::Step;
using vocab::Unit;

constexpr float kStrong = 1.5f;     // strength factors from here on mean "a lot"
constexpr float kGentle = 0.6f;
constexpr float kLight = 0.42f;     // up to here "hafif reverb" asks for a low level, not for a bit more

enum class Op { nothing, keep, off, on, light, change };
struct Decision { Op op = Op::nothing; float amount = 0.0f; };   // amount: signed strength for `change`

Decision decideModule(const Target& t)
{
    const Request& r = t.request;
    const float k = r.strength > 0 ? r.strength : 1.0f;
    const bool strong = r.strength >= kStrong, small = r.strength > 0 && r.strength < 1.0f;
    if (r.has(Act::keep)) return {Op::keep};
    if (t.without) return {Op::off};
    if (r.has(Act::dont)) return r.has(Act::raise) || r.has(Act::lower) || r.has(Act::off) ? Decision {Op::keep} : Decision {Op::off};
    if (r.has(Act::negate)) {
        if (r.has(Act::tooMuch) || strong) return {Op::change, -kGentle};     // "çok reverb olmasın"
        if (r.has(Act::less)) return {Op::change, kGentle};
        return {r.has(Act::raise) || r.has(Act::lower) ? Op::keep : Op::off};
    }
    if (r.has(Act::off) || r.has(Act::take)) return small ? Decision {Op::change, -k} : Decision {Op::off};
    if (r.has(Act::raise) || r.has(Act::more)) return {Op::change, k};
    if (r.has(Act::less) && r.has(Act::complaint)) return {Op::change, k};    // "reverb az geliyor"
    if (r.has(Act::lower) || r.has(Act::less)) return {Op::change, -k};
    if (r.has(Act::notEnough)) return {Op::change, k};
    if (r.has(Act::tooMuch)) return {Op::change, r.has(Act::wish) ? k : small ? -k : -1.2f};
    if (r.has(Act::add)) return {Op::change, k};
    if (r.strength > 0) {
        const bool problem = strong && !r.has(Act::wish) && !r.has(Act::on) && (r.has(Act::complaint) || r.strengthAfter);
        if (r.strength <= kLight && !r.has(Act::comparative)) return {Op::light};
        return {Op::change, problem ? -1.0f : k};
    }
    if (r.has(Act::on)) return {Op::on};
    if (r.has(Act::comparative)) return {Op::change, 1.0f};
    return {t.preset || r.has(Act::complaint) ? Op::nothing : Op::on};
}

Decision decideQuality(const Target& t)
{
    const Request& r = t.request;
    const float k = r.strength > 0 ? r.strength : 1.0f;
    const float wanted = static_cast<float>(t.sign);
    const bool wish = r.has(Act::wish) || r.has(Act::comparative) || r.has(Act::take);
    if (r.has(Act::keep)) return {Op::keep};
    if (r.has(Act::dont) || r.has(Act::negate)) return {Op::change, -wanted * (r.has(Act::less) ? -kGentle : kGentle)};
    if (r.has(Act::less) || r.has(Act::lower) || r.has(Act::off) || t.without || (r.has(Act::take) && (t.flags & vocab::fault)))
        return {Op::change, -wanted * k};
    if (r.has(Act::tooMuch)) return {Op::change, -wanted * (r.strength > 0 && r.strength < 1.0f ? k : 1.0f)};
    if (r.has(Act::complaint)) return {Op::change, -wanted};
    if (r.has(Act::notEnough) || r.has(Act::more) || r.has(Act::raise) || r.has(Act::add) || r.has(Act::on)) return {Op::change, wanted * k};
    if (!wish && (t.flags & vocab::fault)) return {Op::change, -wanted * k};          // "boğuk"
    if (!wish && r.strength >= kStrong && (t.subjectBefore || r.strengthAfter)) return {Op::change, -wanted};   // "vokal çok karanlık"
    return {Op::change, wanted * k};
}

Decision decide(const Target& t)
{
    const Concept& c = vocab::concept_(t.id);
    if ((t.flags & (vocab::adjective | vocab::fault)) != 0) return decideQuality(t);
    Decision d = decideModule(t);
    if (c.isModule) return d;
    // A knob has no switch: opening it means more, closing it means a lot less, naming it means nothing.
    if (d.op == Op::on) return t.request.has(Act::on) ? Decision {Op::change, 1.0f} : Decision {};
    if (d.op == Op::off) return {Op::change, -kStrong};
    if (d.op == Op::light) return {Op::change, -1.0f};
    return d;
}

float stepped(float value, const vocab::Delta& d, float k)
{
    constexpr float relativeStep = 0.35f, smallestScaled = 10.0f;
    if (d.step == Step::add) return value + d.amount * k;
    if (d.step == Step::level) return value + std::max(d.amount, relativeStep * value) * k;
    const float factor = std::pow(d.amount, k);
    const bool stuckAtZero = value <= 0.0f && factor > 1.0f;
    return (stuckAtZero ? smallestScaled : value) * factor;
}

// Switches a module on with an audible amount.
ParamValues switchedOn(const ParamValues& v, const Concept& c)
{
    constexpr float audibleShare = 0.4f;
    ParamValues out = v.with(c.toggle, 1);
    for (const auto& d : c.deltas)
        if (d.step == Step::level && out.get(d.id) < audibleShare * info(d.id).def) out = out.with(d.id, info(d.id).def);
    return out;
}

ParamValues shifted(ParamValues v, const Concept& c, float k)
{
    // Brightening needs less than darkening to be heard, and too much of it brings the S sounds up.
    constexpr float brightenShare = 0.75f, audibleHighCutHz = 16000.0f;
    const ParamValues start = v;
    if (c.id == ConceptId::bright && k > 0) k *= brightenShare;
    if (c.id == ConceptId::bright && k < 0) v = v.with(P::eqHighCut, std::min(v.get(P::eqHighCut), audibleHighCutHz));
    for (const auto& d : c.deltas) {
        float value = stepped(v.get(d.id), d, k);
        constexpr float hardTuneMs = 2.0f;
        if (d.id == P::tuneSpeed && k * (c.id == ConceptId::natural ? -1.0f : 1.0f) > 0 && value < hardTuneMs) value = 0.0f;
        v = v.with(d.id, value);
    }
    if (c.id == ConceptId::comp || c.id == ConceptId::aggressive)       // keep the loudness, change the density
        v = v.with(P::compMakeup, v.get(P::compMakeup) + estimatedMakeup(v) - estimatedMakeup(start));
    return v;
}

// Breaths sit 8 to 16 dB under the voice, far above the noise floor the gate is normally set for.
ParamValues breathsShifted(const ParamValues& v, bool louder, float thresholdDb)
{
    constexpr float range = 8.0f, noisyRange = 12.0f, rangeStep = 4.0f, thresholdStep = 2.0f;
    if (louder) return v.with(P::gateRange, v.get(P::gateRange) - rangeStep);
    const bool alreadyThere = v.on(P::gateOn) && v.get(P::gateThreshold) >= thresholdDb;
    if (alreadyThere) return v.with(P::gateRange, v.get(P::gateRange) + rangeStep).with(P::gateThreshold, v.get(P::gateThreshold) + thresholdStep);
    return v.with(P::gateRange, v.on(P::gateOn) ? std::min(v.get(P::gateRange), noisyRange) : range).with(P::gateThreshold, thresholdDb).with(P::gateOn, 1);
}

// The energy of a "p" lies below about 120 Hz, under the voice.
ParamValues plosivesShifted(const ParamValues& v, bool more)
{
    constexpr float cutHz = 125.0f, openHz = 80.0f, stepHz = 20.0f, highestHz = 165.0f;
    const float now = v.get(P::eqLowCut);
    if (more) return v.with(P::eqLowCut, std::min(now, openHz));
    return v.with(P::eqOn, 1).with(P::eqLowCut, now < cutHz ? cutHz : std::max(now, std::min(now + stepHz, highestHz)));
}

// "autotune belli olmasın" from a hard setting needs more than one step.
ParamValues hiddenTune(const ParamValues& v)
{
    constexpr float slowestNeededMs = 60.0f, humanize = 50.0f, amount = 80.0f;
    return v.with(P::tuneSpeed, std::max(v.get(P::tuneSpeed), slowestNeededMs)).with(P::tuneHumanize, std::max(v.get(P::tuneHumanize), humanize))
        .with(P::tuneAmount, std::min(v.get(P::tuneAmount), amount));
}

EditResult change(const ParamValues& v, const Concept& c, float k, float breathThresholdDb)
{
    if (c.id == ConceptId::breath) return {breathsShifted(v, k > 0, breathThresholdDb), {k > 0 ? c.moreTr : c.lessTr}};
    if (c.id == ConceptId::plosive) return {plosivesShifted(v, k > 0), {k > 0 ? c.moreTr : c.lessTr}};
    if (c.deltas.empty()) return {v.with(c.toggle, 1), {std::string(c.label) + " açık"}};   // EQ, limiter
    const bool up = k > 0;
    const std::string note = up ? c.moreTr : c.lessTr;
    const bool hasToggle = c.toggle != P::count, isOff = hasToggle && !v.on(c.toggle);
    if (c.id == ConceptId::natural && up && isOff)          // nothing to relax in the tuner: relax the dynamics
        return {shifted(v, vocab::concept_(ConceptId::comp), -kGentle), {note}};
    if (!isOff) return {shifted(v, c, k), {note}};
    if (c.isModule && !up) return {v, {std::string(c.label) + " zaten kapalı"}};
    if (c.isModule) return {k > 1.0f ? shifted(switchedOn(v, c), c, k) : switchedOn(v, c), {std::string(c.label) + " açıldı"}};
    const bool wakes = c.toggle == P::eqOn || (c.id == ConceptId::natural ? !up : up);
    return {shifted(wakes ? switchedOn(v, c) : v, c, k), {note}};
}

// "hafif reverb", "çok az delay": present, but low.
ParamValues lightly(ParamValues v, const Concept& c)
{
    constexpr float lightShare = 0.6f, gentleTuneMs = 80.0f, gentleHumanize = 50.0f;
    v = v.with(c.toggle, 1);
    if (c.id == ConceptId::tune)
        return v.with(P::tuneSpeed, std::max(v.get(P::tuneSpeed), gentleTuneMs)).with(P::tuneHumanize, std::max(v.get(P::tuneHumanize), gentleHumanize));
    if (c.id == ConceptId::comp) return shifted(v, c, -1.0f);
    for (const auto& d : c.deltas)
        if (d.step == Step::level) v = v.with(d.id, std::min(v.get(d.id), lightShare * info(d.id).def));
    return v;
}

std::string shown(float value, ParamId id)
{
    const ParamInfo& p = info(id);
    if (p.kind == ParamKind::choice) {
        const auto names = text::split(p.choices, '|');
        return std::string(names[static_cast<std::size_t>(value + 0.5f)]);
    }
    const std::string_view unit = p.unit;
    char number[32];
    std::snprintf(number, sizeof number, std::abs(value - std::round(value)) < 0.05f ? "%.0f" : "%.1f", static_cast<double>(value));
    if (unit == "%") return "%" + std::string(number);
    return number + (unit == ":1" ? std::string(unit) : " " + std::string(unit));
}

EditResult setAmount(const ParamValues& v, const Target& t, const Amount& a)
{
    const Concept& c = vocab::concept_(t.id);
    const auto direct = std::find_if(c.directs.begin(), c.directs.end(), [&](const auto& d) { return d.unit == a.unit; });
    if (direct == c.directs.end()) return {v, {}, false};
    const Request& r = t.request;
    const float current = v.get(direct->id);
    float value = a.value * direct->factor;
    const bool down = r.has(Act::lower) || (a.unit == Unit::db && r.has(Act::less));
    const bool up = r.has(Act::raise) || (a.unit == Unit::db && (r.has(Act::more) || r.has(Act::add)));
    if (r.has(Act::negate) || r.has(Act::dont)) value = std::min(current, value);          // "%20'den fazla olmasın"
    else if ((up || down) && !a.absolute) {
        const float step = a.unit == Unit::percent ? current * std::abs(value) / 100.0f : std::abs(value);
        value = current + (down ? -step : step);
    }
    ParamValues out = v.with(direct->id, value);
    if (c.toggle != P::count) out = out.with(c.toggle, 1);
    if (direct->id == P::delayTime) out = out.with(P::delaySync, 0);
    if (direct->id == P::delayNote) out = out.with(P::delaySync, 1);
    return {out, {std::string(c.label) + " " + shown(out.get(direct->id), direct->id)}};
}

ParamValues restored(ParamValues v, const Concept& c, const ParamValues& before)
{
    if (c.first == P::count) return v;
    for (int i = static_cast<int>(c.first); i <= static_cast<int>(c.last); ++i)
        if (const auto id = static_cast<ParamId>(i); !isCalibration(id)) v = v.with(id, before.get(id));
    return v;
}

// "autotune belli olmasın" asks for a natural tuner, not for none; any other effect that shows too much gets less.
Target withVisibility(Target t)
{
    Request& r = t.request;
    if (!r.has(Act::obvious) && !r.has(Act::hidden)) return t;
    const bool show = r.has(Act::obvious) && (r.has(Act::wish) || r.has(Act::more) || r.has(Act::raise))
                   && !(r.has(Act::negate) || r.has(Act::dont) || r.has(Act::less) || r.has(Act::lower) || r.has(Act::tooMuch));
    r = {};
    r.add(show ? Act::more : Act::less);
    if (t.id == ConceptId::tune || t.id == ConceptId::retune) {
        t.id = ConceptId::natural;
        t.hide = !show;
        t.sign = -1;             // less robotic, or more
        t.flags = vocab::adjective;
    }
    return t;
}

EditResult applyOne(const ParamValues& v, const Target& mentioned, const ParamValues& before, float breathThresholdDb)
{
    const Target t = withVisibility(mentioned);
    const Concept& c = vocab::concept_(t.id);
    if (!t.amounts.empty()) {
        EditResult all {v, {}, false};
        for (const auto& a : t.amounts) {
            auto one = setAmount(all.values, t, a);
            all.values = one.values;
            all.notes.insert(all.notes.end(), one.notes.begin(), one.notes.end());
        }
        return all;
    }
    const Decision d = decide(t);
    const std::string label = c.label;
    switch (d.op) {
        case Op::nothing: return {v, {}, false};
        case Op::keep: return {restored(v, c, before), {label + " aynı kaldı"}};
        case Op::off: return {v.with(c.toggle, 0), {label + (v.on(c.toggle) ? " kapandı" : " zaten kapalı")}};
        case Op::on:
            if (!v.on(c.toggle)) return {switchedOn(v, c), {label + " açıldı"}};
            // A module that is merely mentioned is not a request.
            return {v, t.request.has(Act::on) || t.request.has(Act::wish) ? std::vector<std::string> {label + " zaten açık"} : std::vector<std::string> {}};
        case Op::light: return {lightly(v, c), {label + " hafif"}, true};
        case Op::change: {
            auto result = change(v, c, d.amount, breathThresholdDb);
            if (t.hide && result.values.on(P::tuneOn)) result.values = hiddenTune(result.values);
            result.relative = result.values.v != v.v;
            const bool isShift = !result.notes.empty() && (result.notes.front() == c.moreTr || result.notes.front() == c.lessTr);
            if (!result.relative && isShift && !(c.id == ConceptId::eq || c.id == ConceptId::limiter))
                result.notes = {"\"" + result.notes.front() + "\" yönünde sınıra ulaşıldı, bir şey değişmedi"};
            return result;
        }
    }
    return {v, {}, false};
}

} // namespace

EditResult applyEdits(const std::vector<Target>& targets, const ParamValues& base, const ParamValues& before,
                      float breathThresholdDb)
{
    EditResult all {base, {}, false};
    for (const auto& t : targets) {
        const auto one = applyOne(all.values, t, before, breathThresholdDb);
        all.values = one.values;
        all.relative = all.relative || one.relative;
        for (const auto& note : one.notes)
            if (std::find(all.notes.begin(), all.notes.end(), note) == all.notes.end()) all.notes.push_back(note);
    }
    return all;
}

} // namespace nefes
