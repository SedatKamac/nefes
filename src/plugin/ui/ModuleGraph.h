// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Picture of the selected module, drawn from its parameters (EQ curve, echoes, reverb tail)
// or from its recent gain reduction.
#pragma once

#include "Modules.h"

#include <array>

namespace nefes::ui {

class ModuleGraph : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit ModuleGraph(const ModuleSpec&);

    void refresh(const ParamValues&, const Meters&);

    void paint(juce::Graphics&) override;

private:
    void paintReduction(juce::Graphics&, juce::Rectangle<float>) const;
    void paintEq(juce::Graphics&, juce::Rectangle<float>) const;
    void paintSaturation(juce::Graphics&, juce::Rectangle<float>) const;
    void paintDoubler(juce::Graphics&, juce::Rectangle<float>) const;
    void paintDelay(juce::Graphics&, juce::Rectangle<float>) const;
    void paintReverb(juce::Graphics&, juce::Rectangle<float>) const;

    const ModuleSpec& spec_;
    ParamValues values_;
    std::array<float, 180> reduction_ {};   // 6 s, ring buffer
    std::size_t newest_ = 0;
    bool quiet_ = true;                     // nothing but zeros in the ring

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ModuleGraph)
};

// Response of the EQ in dB.
float eqResponseDb(const ParamValues&, float hz);

} // namespace nefes::ui
