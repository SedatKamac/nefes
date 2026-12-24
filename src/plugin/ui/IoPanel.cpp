// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "IoPanel.h"

namespace nefes::ui {

IoPanel::IoPanel(UiBridge& bridge)
    : inputMeter_(tr("Giriş seviyesi"), colour::coral), outputMeter_(tr("Çıkış seviyesi"), colour::turquoise),
      inputGain_(bridge.parameters(), ParamId::inputGain, colour::coral),
      outputGain_(bridge.parameters(), ParamId::outputGain, colour::turquoise)
{
    for (auto* c : std::initializer_list<juce::Component*> {&inputMeter_, &inputGain_, &outputMeter_, &outputGain_})
        addAndMakeVisible(*c);
}

void IoPanel::refresh(const Meters& m)
{
    inputMeter_.setLevel(m.inputDb);
    outputMeter_.setLevel(m.outputDb);
}

void IoPanel::resized()
{
    auto area = getLocalBounds();
    const auto place = [](juce::Rectangle<int> half, LevelMeter& meter, Knob& gain) {
        meter.setBounds(half.removeFromLeft(32));
        gain.setBounds(half.withSizeKeepingCentre(half.getWidth(), 84));
    };
    place(area.removeFromTop(area.getHeight() / 2 - 6), inputMeter_, inputGain_);
    area.removeFromTop(12);
    place(area, outputMeter_, outputGain_);
}

} // namespace nefes::ui
