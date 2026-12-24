// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The nine modules after the autotune, in signal order, and the detail strip of the selected one.
#pragma once

#include "Buttons.h"
#include "Choice.h"
#include "Knob.h"
#include "Meter.h"
#include "ModuleGraph.h"

#include <memory>
#include <vector>

namespace nefes::ui {

// One module: node on the signal line, name, main knobs, and a meter or choice under them.
class ModuleCell : public juce::Component {
public:
    ModuleCell(juce::AudioProcessorValueTreeState&, const ModuleSpec&, std::function<void()> onSelect);
    ~ModuleCell() override;

    void setSelected(bool);
    void refresh(const Meters&);

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override { onSelect_(); }

private:
    class NameButton;

    juce::AudioProcessorValueTreeState& state_;
    const ModuleSpec& spec_;
    std::function<void()> onSelect_;
    Toggle on_;
    std::unique_ptr<NameButton> name_;
    std::vector<std::unique_ptr<Knob>> knobs_;
    std::unique_ptr<MenuChoice> choice_;
    std::unique_ptr<ReductionMeter> meter_;
    bool selected_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ModuleCell)
};

// Remaining controls and the graph of one module.
class DetailStrip : public juce::Component {
public:
    DetailStrip(juce::AudioProcessorValueTreeState&, const ModuleSpec&);

    void refresh(const Meters&);

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    juce::AudioProcessorValueTreeState& state_;
    const ModuleSpec& spec_;
    const ControlText text_;
    std::vector<std::unique_ptr<Knob>> knobs_;
    std::unique_ptr<Toggle> sync_;
    Knob* freeTime_ = nullptr;   // the Delay Time knob inside knobs_
    ModuleGraph graph_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DetailStrip)
};

class ChainPanel : public juce::Component {
public:
    explicit ChainPanel(UiBridge&);

    void refresh(const Meters&);
    void resized() override;

private:
    void select(std::size_t);

    juce::AudioProcessorValueTreeState& state_;
    std::vector<std::unique_ptr<ModuleCell>> cells_;
    std::unique_ptr<DetailStrip> detail_;
    std::size_t selected_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChainPanel)
};

} // namespace nefes::ui
