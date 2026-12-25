// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "SimpleTunePanel.h"

#include "ParamAccess.h"

namespace nefes::ui {
namespace {

constexpr int kRowHeight = 40, kGap = 6;

} // namespace

SimpleTunePanel::SimpleTunePanel(UiBridge& bridge)
    : state_(bridge.parameters()),
      on_(state_, ParamId::tuneOn, colour::turquoise, Toggle::Shape::labelled),
      key_(state_), scale_(state_, ParamId::tuneScale), notice_(bridge, KeyNotice::Wording::simple),
      strength_(state_, [this] { if (! isOn(state_, ParamId::tuneOn)) setFromUi(state_, ParamId::tuneOn, 1.0f); })
{
    setTitle("Autotune");
    setFocusContainerType(FocusContainerType::focusContainer);
    key_.setProminent(true);
    scale_.setProminent(true);
    display_.hideCents();
    notice_.onShowOrHide = [this] { resized(); };
    key_.onUserChange = scale_.onUserChange = [this] { notice_.userChoseKey(); };
    for (auto* c : std::initializer_list<juce::Component*> {&on_, &key_, &scale_, &display_, &strength_}) addAndMakeVisible(*c);
    addChildComponent(notice_);
}

void SimpleTunePanel::refresh(const Meters& meters)
{
    PitchDisplay::Setup setup;
    setup.key = key_.index();
    setup.scale = scale_.index();
    setup.referenceHz = valueOf(state_, ParamId::tuneReference);
    setup.transpose = valueOf(state_, ParamId::tuneTranspose);
    setup.tuneOn = isOn(state_, ParamId::tuneOn);
    display_.refresh(meters, setup);

    notice_.refresh(setup.tuneOn, setup.key, setup.scale);
    key_.setAttention(notice_.asksForKey());
    scale_.setAttention(notice_.asksForKey());
    strength_.setDimmed(! setup.tuneOn);
}

void SimpleTunePanel::paint(juce::Graphics& g)
{
    g.fillAll(colour::plane);
    drawText(g, tr("Şarkının tonu"), keyLabel_, colour::text, size::body, juce::Justification::centredRight);
}

void SimpleTunePanel::resized()
{
    auto area = getLocalBounds().reduced(8);
    auto top = area.removeFromTop(kRowHeight);
    on_.setBounds(top.removeFromLeft(140));
    scale_.setBounds(top.removeFromRight(186));
    top.removeFromRight(kGap);
    key_.setBounds(top.removeFromRight(66));
    top.removeFromRight(kGap + 4);
    keyLabel_ = top;

    area.removeFromTop(kGap);
    strength_.setBounds(area.removeFromBottom(kRowHeight).reduced(4, 0));
    area.removeFromBottom(2);
    if (notice_.isVisible()) {
        notice_.setBounds(area.removeFromTop(kRowHeight));
        area.removeFromTop(4);
    }
    display_.setBounds(area);
}

} // namespace nefes::ui
