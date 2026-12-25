// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Single source of truth for every parameter. The host parameters, the styles,
// the text assistant and the UI are all generated from this table.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace nefes {

enum class ParamId : int {
    inputGain, outputGain,
    tuneOn, tuneKey, tuneScale, tuneSpeed, tuneAmount, tuneHumanize, tuneTranspose, tuneFormant, tuneRange, tuneLatency, tuneReference,
    gateOn, gateThreshold, gateRange, gateRelease,
    eqOn, eqLowCut, eqBodyGain, eqMudFreq, eqMudGain, eqPresenceFreq, eqPresenceGain, eqAirGain, eqHighCut,
    deessOn, deessFreq, deessAmount,
    compOn, compThreshold, compRatio, compAttack, compRelease, compMakeup, compMix, levelerAmount,
    satOn, satType, satDrive, satMix,
    doublerOn, doublerAmount, doublerWidth,
    delayOn, delaySync, delayNote, delayTime, delayFeedback, delayTone, delayPingPong, delayDuck, delayMix,
    reverbOn, reverbType, reverbDecay, reverbPreDelay, reverbTone, reverbDuck, reverbMix,
    limiterOn, limiterCeiling,
    count
};

inline constexpr std::size_t kNumParams = static_cast<std::size_t>(ParamId::count);

enum class ParamKind { continuous, toggle, choice };

struct ParamInfo {
    ParamId id;
    const char* key;      // stable host/state identifier, never rename
    const char* name;     // host-visible name
    const char* unit;
    ParamKind kind;
    float min, max, def;
    float centre;         // value shown at the knob's middle; equals the midpoint for linear
    const char* choices;  // '|' separated, choice parameters only
};

inline constexpr const char* kKeyNames = "C|C#|D|D#|E|F|F#|G|G#|A|A#|B";
inline constexpr const char* kScaleNames = "Chromatic|Major|Minor|Harmonic Minor|Major Pentatonic|Minor Pentatonic|Dorian|Phrygian";
inline constexpr const char* kRangeNames = "Auto|Low Voice|Mid Voice|High Voice";
inline constexpr const char* kLatencyNames = "Studio|Live";
inline constexpr const char* kSatNames = "Tape|Tube|Hard";
inline constexpr const char* kNoteNames = "1/16|1/8T|1/8|1/8D|1/4T|1/4|1/4D|1/2";
inline constexpr const char* kReverbNames = "Plate|Hall|Room";

namespace detail {
constexpr ParamInfo lin(ParamId i, const char* k, const char* n, const char* u, float lo, float hi, float d)
{ return {i, k, n, u, ParamKind::continuous, lo, hi, d, (lo + hi) * 0.5f, ""}; }
constexpr ParamInfo skew(ParamId i, const char* k, const char* n, const char* u, float lo, float hi, float d, float c)
{ return {i, k, n, u, ParamKind::continuous, lo, hi, d, c, ""}; }
constexpr ParamInfo toggle(ParamId i, const char* k, const char* n, bool d)
{ return {i, k, n, "", ParamKind::toggle, 0.0f, 1.0f, d ? 1.0f : 0.0f, 0.5f, ""}; }
constexpr ParamInfo choice(ParamId i, const char* k, const char* n, const char* c, int num, int d)
{ return {i, k, n, "", ParamKind::choice, 0.0f, static_cast<float>(num - 1), static_cast<float>(d), static_cast<float>(num - 1) * 0.5f, c}; }
}

using P = ParamId;
inline constexpr std::array<ParamInfo, kNumParams> kParams {{
    detail::lin(P::inputGain, "inputGain", "Input", "dB", -24, 24, 0),
    detail::lin(P::outputGain, "outputGain", "Output", "dB", -24, 24, 0),

    // Off until a key is known: full correction to Chromatic can pull notes to the wrong semitone.
    detail::toggle(P::tuneOn, "tuneOn", "Tune On", false),
    detail::choice(P::tuneKey, "tuneKey", "Key", kKeyNames, 12, 0),
    detail::choice(P::tuneScale, "tuneScale", "Scale", kScaleNames, 8, 0),
    detail::skew(P::tuneSpeed, "tuneSpeed", "Retune Speed", "ms", 0, 400, 25, 60),   // 0 = hard, robotic
    detail::lin(P::tuneAmount, "tuneAmount", "Tune Amount", "%", 0, 100, 100),
    detail::lin(P::tuneHumanize, "tuneHumanize", "Humanize", "%", 0, 100, 20),       // relaxes sustained notes
    detail::lin(P::tuneTranspose, "tuneTranspose", "Transpose", "st", -12, 12, 0),
    detail::lin(P::tuneFormant, "tuneFormant", "Formant", "st", -12, 12, 0),
    detail::choice(P::tuneRange, "tuneRange", "Voice Range", kRangeNames, 4, 0),
    detail::choice(P::tuneLatency, "tuneLatency", "Tune Latency", kLatencyNames, 2, 0),
    detail::lin(P::tuneReference, "tuneReference", "Reference", "Hz", 430, 450, 440),

    detail::toggle(P::gateOn, "gateOn", "Gate On", false),
    detail::lin(P::gateThreshold, "gateThreshold", "Gate Threshold", "dB", -80, -10, -50),
    detail::lin(P::gateRange, "gateRange", "Gate Range", "dB", 0, 60, 18),           // maximum attenuation
    detail::skew(P::gateRelease, "gateRelease", "Gate Release", "ms", 20, 1000, 180, 200),

    detail::toggle(P::eqOn, "eqOn", "EQ On", true),
    detail::skew(P::eqLowCut, "eqLowCut", "Low Cut", "Hz", 20, 400, 80, 100),        // 20 = off
    detail::lin(P::eqBodyGain, "eqBodyGain", "Body", "dB", -12, 12, 0),              // low shelf 180 Hz
    detail::skew(P::eqMudFreq, "eqMudFreq", "Mud Freq", "Hz", 150, 1200, 320, 400),
    detail::lin(P::eqMudGain, "eqMudGain", "Mud", "dB", -12, 12, 0),
    detail::skew(P::eqPresenceFreq, "eqPresenceFreq", "Presence Freq", "Hz", 1000, 8000, 3500, 3000),
    detail::lin(P::eqPresenceGain, "eqPresenceGain", "Presence", "dB", -12, 12, 0),
    detail::lin(P::eqAirGain, "eqAirGain", "Air", "dB", -12, 12, 0),                 // high shelf 10 kHz
    detail::skew(P::eqHighCut, "eqHighCut", "High Cut", "Hz", 2000, 20000, 20000, 8000), // 20000 = off

    detail::toggle(P::deessOn, "deessOn", "De-Ess On", true),
    detail::skew(P::deessFreq, "deessFreq", "De-Ess Freq", "Hz", 3000, 12000, 5000, 6500),
    detail::lin(P::deessAmount, "deessAmount", "De-Ess", "%", 0, 100, 35),

    detail::toggle(P::compOn, "compOn", "Comp On", true),
    detail::lin(P::compThreshold, "compThreshold", "Threshold", "dB", -50, 0, -20),
    detail::skew(P::compRatio, "compRatio", "Ratio", ":1", 1, 20, 3.5f, 4),
    detail::skew(P::compAttack, "compAttack", "Attack", "ms", 0.1f, 100, 6, 10),
    detail::skew(P::compRelease, "compRelease", "Release", "ms", 10, 1000, 90, 120),
    detail::lin(P::compMakeup, "compMakeup", "Makeup", "dB", 0, 24, 3),
    detail::lin(P::compMix, "compMix", "Comp Mix", "%", 0, 100, 100),
    detail::lin(P::levelerAmount, "levelerAmount", "Leveler", "%", 0, 100, 30),      // slow opto stage before the fast one

    detail::toggle(P::satOn, "satOn", "Saturation On", true),
    detail::choice(P::satType, "satType", "Saturation Type", kSatNames, 3, 0),
    detail::lin(P::satDrive, "satDrive", "Drive", "%", 0, 100, 20),
    detail::lin(P::satMix, "satMix", "Saturation Mix", "%", 0, 100, 100),

    detail::toggle(P::doublerOn, "doublerOn", "Doubler On", false),
    detail::lin(P::doublerAmount, "doublerAmount", "Doubler", "%", 0, 100, 30),
    detail::lin(P::doublerWidth, "doublerWidth", "Doubler Width", "%", 0, 100, 80),

    detail::toggle(P::delayOn, "delayOn", "Delay On", true),
    detail::toggle(P::delaySync, "delaySync", "Delay Sync", true),
    detail::choice(P::delayNote, "delayNote", "Delay Note", kNoteNames, 8, 5),
    detail::skew(P::delayTime, "delayTime", "Delay Time", "ms", 20, 2000, 350, 400),
    detail::lin(P::delayFeedback, "delayFeedback", "Feedback", "%", 0, 90, 28),
    detail::lin(P::delayTone, "delayTone", "Delay Tone", "%", 0, 100, 45),           // 0 dark, 100 bright
    detail::lin(P::delayPingPong, "delayPingPong", "Ping Pong", "%", 0, 100, 50),
    detail::lin(P::delayDuck, "delayDuck", "Delay Duck", "%", 0, 100, 50),
    detail::lin(P::delayMix, "delayMix", "Delay", "%", 0, 100, 10),                  // send level, dry untouched

    detail::toggle(P::reverbOn, "reverbOn", "Reverb On", true),
    detail::choice(P::reverbType, "reverbType", "Reverb Type", kReverbNames, 3, 0),
    detail::skew(P::reverbDecay, "reverbDecay", "Decay", "s", 0.2f, 10, 1.6f, 2),
    detail::lin(P::reverbPreDelay, "reverbPreDelay", "Pre-Delay", "ms", 0, 200, 25),
    detail::lin(P::reverbTone, "reverbTone", "Reverb Tone", "%", 0, 100, 50),
    detail::lin(P::reverbDuck, "reverbDuck", "Reverb Duck", "%", 0, 100, 60),
    detail::lin(P::reverbMix, "reverbMix", "Reverb", "%", 0, 100, 20),               // send level, dry untouched

    detail::toggle(P::limiterOn, "limiterOn", "Limiter On", true),
    detail::lin(P::limiterCeiling, "limiterCeiling", "Ceiling", "dB", -12, 0, -1),
}};

constexpr bool paramsAreInOrder()
{
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (static_cast<std::size_t>(kParams[i].id) != i) return false;
    return true;
}
static_assert(paramsAreInOrder(), "kParams must follow the ParamId order");

constexpr const ParamInfo& info(ParamId id) { return kParams[static_cast<std::size_t>(id)]; }

// Plain values in real units, indexed by ParamId. Trivially copyable, so it is
// safe to build on the audio thread.
struct ParamValues {
    std::array<float, kNumParams> v {};

    constexpr float get(ParamId id) const { return v[static_cast<std::size_t>(id)]; }
    constexpr bool on(ParamId id) const { return get(id) >= 0.5f; }
    constexpr int index(ParamId id) const { return static_cast<int>(get(id) + 0.5f); }

    // Returns a copy with one value replaced, clamped to the legal range.
    [[nodiscard]] constexpr ParamValues with(ParamId id, float value) const
    {
        ParamValues out = *this;
        out.v[static_cast<std::size_t>(id)] = std::clamp(value, info(id).min, info(id).max);
        return out;
    }
};

constexpr ParamValues defaultValues()
{
    ParamValues out;
    for (std::size_t i = 0; i < kNumParams; ++i) out.v[i] = kParams[i].def;
    return out;
}

// These two change the reported latency, so hosts must not automate them.
constexpr bool isAutomatable(ParamId id) { return id != ParamId::tuneLatency && id != ParamId::tuneRange; }

constexpr const ParamInfo* findParam(std::string_view key)
{
    for (const auto& p : kParams)
        if (key == p.key) return &p;
    return nullptr;
}

} // namespace nefes
