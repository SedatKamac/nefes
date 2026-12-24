// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
// Everything the assistant knows, as data. Patterns are folded ASCII (see Text.h), '|' separates alternatives,
// spaces separate words, and a leading '=' switches off inflection and typo tolerance for that alternative.
#pragma once

#include "dsp/Params.h"

#include <vector>

namespace nefes::vocab {

enum class Unit { none, percent, ms, seconds, db, hz, semitone, ratio, note };

enum class Step {
    add,     // shift by the amount
    level,   // shift by the amount or by 35 % of the value, whichever is larger
    scale    // multiply (up) or divide (down) by the amount
};

struct Delta { ParamId id; Step step; float amount; };
struct Direct { Unit unit; ParamId id; float factor; };
struct Setting { ParamId id; float value; };

enum class ConceptId {
    reverb, delay, tune, comp, satur, deess, doubler, gate, eq, limiter,
    leveler, retune, humanize, transpose, formant, reference, lowCut, highCut, body, mud, presence, air,
    threshold, ratio, attack, release, makeup, feedback, preDelay, decay, reverbTone, pingPong, input, output, ceiling,
    bright, warm, thick, clear, wet, distance, width, loud, aggressive, natural, breath, plosive,
    count
};

// Something the user can ask more or less of: a module, a knob or a quality of the voice.
struct Concept {
    ConceptId id;
    const char* label;                 // Turkish, for messages
    const char* moreTr;                // message when pushed up
    const char* lessTr;
    ParamId toggle;                    // ParamId::count when there is none
    bool isModule;                     // "off" switches the toggle; otherwise it means "less"
    std::vector<Delta> deltas;
    std::vector<Direct> directs;
    ParamId first, last;               // parameters protected by "don't touch", count when none
};

const Concept& concept_(ConceptId id);

enum WordFlags : unsigned {
    plainWord = 0,
    adjective = 1,   // a bare mention is a request: "darker"
    fault = 2,       // names a problem: a bare mention asks to remove it
    weak = 4         // "ses", "vocal": a target only for raise/lower verbs
};

struct ConceptWords { const char* patterns; ConceptId id; int sign; unsigned flags; };

enum class Act {
    more, less, raise, lower, tooMuch, notEnough, on, add, off, take, negate, dont, keep, wish, comparative, complaint,
    obvious, hidden,   // "belli", "hissedilmesin": how much the effect shows
    afterTarget   // "reverb on": counts only right behind a target
};
struct ActionWords { const char* patterns; Act act; };
struct StrengthWords { const char* patterns; float factor; };

struct PresetWords { const char* patterns; const char* messageTr; std::vector<Setting> settings; };

struct StyleWords { const char* patterns; const char* styleId; bool artist; bool needsCue; std::vector<Setting> tweaks; };

const std::vector<ConceptWords>& conceptWords();
const std::vector<ActionWords>& actionWords();
const std::vector<StrengthWords>& strengthWords();
const std::vector<PresetWords>& presetWords();
const std::vector<StyleWords>& styleWords();
extern const char* const kFillers;
extern const char* const kStyleCues;
extern const char* const kQuestions;
extern const char* const kResets;
extern const char* const kLinks;
extern const char* const kTypoTraps;

} // namespace nefes::vocab
