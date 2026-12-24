// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Reads parameter values, in real units, for drawing.
#pragma once

#include "dsp/Params.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace nefes::ui {

inline float valueOf(const juce::AudioProcessorValueTreeState& state, ParamId id)
{
    return state.getRawParameterValue(info(id).key)->load(std::memory_order_relaxed);
}

inline bool isOn(const juce::AudioProcessorValueTreeState& state, ParamId id) { return valueOf(state, id) >= 0.5f; }

inline ParamValues allValues(const juce::AudioProcessorValueTreeState& state)
{
    ParamValues out;
    for (const auto& p : kParams) out.v[static_cast<std::size_t>(p.id)] = valueOf(state, p.id);
    return out;
}

inline void setFromUi(juce::AudioProcessorValueTreeState& state, ParamId id, float value)
{
    auto& p = *state.getParameter(info(id).key);
    p.beginChangeGesture();
    p.setValueNotifyingHost(p.convertTo0to1(value));
    p.endChangeGesture();
}

} // namespace nefes::ui
