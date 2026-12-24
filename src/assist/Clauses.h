// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
// Works out which request belongs to which thing: "reverbü azalt delayi artır", "no reverb or delay".
#pragma once

#include "Lexicon.h"
#include "Vocabulary.h"

namespace nefes::text {

struct Request {
    unsigned acts = 0;            // bit set of vocab::Act
    float strength = 0.0f;        // 0 when no strength word was used
    bool strengthAfter = false;   // "reverb çok" describes a problem, "çok reverb" a wish

    bool has(vocab::Act a) const { return (acts & (1u << static_cast<unsigned>(a))) != 0; }
    void add(vocab::Act a) { acts |= 1u << static_cast<unsigned>(a); }
    bool empty() const { return acts == 0 && strength == 0.0f; }
    void merge(const Request& other);
};

struct Amount { vocab::Unit unit; float value; bool absolute; };   // absolute: "%20'ye"

struct Target {
    vocab::ConceptId id;
    int sign = 1;
    unsigned flags = 0;
    bool without = false;
    bool preset = false;          // already applied as "hall reverb"; only extra requests matter
    bool hide = false;            // "autotune belli olmasın": as unobtrusive as possible
    bool subjectBefore = false;   // "vokal çok karanlık"
    Request request;
    std::vector<Amount> amounts;
};

std::vector<Target> findTargets(const std::vector<Token>& tokens, const std::vector<bool>& used, const std::vector<Hit>& hits);

} // namespace nefes::text
