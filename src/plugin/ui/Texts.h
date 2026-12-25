// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Turkish labels and tooltips for every parameter, and value <-> text conversion.
#pragma once

#include "dsp/Params.h"

#include <juce_core/juce_core.h>

#include <optional>

namespace nefes::ui {

struct ControlText {
    juce::String label;   // short, shown next to the control
    juce::String title;   // full name for screen readers
    juce::String tip;     // one sentence: what it does to a voice
};

ControlText controlText(ParamId);

// The words of the simple view, for people who have never mixed. Falls back to controlText.
ControlText simpleText(ParamId);

// Labels of a choice parameter in index order.
juce::StringArray choiceLabels(ParamId);

juce::String formatValue(ParamId, float value);

// Accepts "3,5", "3.5 kHz", "%40", "-6 dB", "1.2 s". Empty if there is no number.
std::optional<float> parseValue(ParamId, const juce::String& typed);

} // namespace nefes::ui
