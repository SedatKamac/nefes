// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "TunePanel.h"

#include "ParamAccess.h"

namespace nefes::ui {

TunePanel::TunePanel(UiBridge& bridge)
    : state_(bridge.parameters()),
      on_(state_, ParamId::tuneOn, colour::turquoise, Toggle::Shape::labelled),
      key_(state_), scale_(state_, ParamId::tuneScale), notice_(bridge, KeyNotice::Wording::full),
      speed_(state_, ParamId::tuneSpeed, colour::turquoise, true),
      humanize_(state_, ParamId::tuneHumanize, colour::turquoise, true),
      amount_(state_, ParamId::tuneAmount, colour::turquoise, true),
      transpose_(state_, ParamId::tuneTranspose, colour::turquoise),
      formant_(state_, ParamId::tuneFormant, colour::turquoise),
      reference_(state_, ParamId::tuneReference, colour::turquoise),
      range_(state_, ParamId::tuneRange), latency_(state_, ParamId::tuneLatency)
{
    setTitle("Autotune");
    setFocusContainerType(FocusContainerType::focusContainer);
    scale_.setProminent(true);
    notice_.onShowOrHide = [this] { resized(); };
    key_.onUserChange = scale_.onUserChange = [this] { notice_.userChoseKey(); };
    for (auto* c : std::initializer_list<juce::Component*> {&on_, &key_, &scale_, &display_, &speed_, &humanize_, &amount_,
                                                            &transpose_, &formant_, &reference_, &range_, &latency_})
        addAndMakeVisible(*c);
    addChildComponent(notice_);
}

void TunePanel::refresh(const Meters& meters)
{
    PitchDisplay::Setup setup;
    setup.key = key_.index();
    setup.scale = scale_.index();
    setup.referenceHz = valueOf(state_, ParamId::tuneReference);
    setup.transpose = valueOf(state_, ParamId::tuneTranspose);
    setup.tuneOn = isOn(state_, ParamId::tuneOn);
    display_.refresh(meters, setup);

    notice_.refresh(setup.tuneOn, setup.key, setup.scale);
    key_.setScale(setup.scale);
    key_.setAttention(notice_.asksForKey());
    scale_.setAttention(notice_.asksForKey());

    for (auto* k : {&speed_, &humanize_, &amount_, &transpose_, &formant_, &reference_}) k->setDimmed(! setup.tuneOn);
}

void TunePanel::paint(juce::Graphics& g)
{
    g.fillAll(colour::plane);
    drawText(g, tr("Ses aralığı"), rangeLabel_, colour::text, size::label);
    drawText(g, tr("Gecikme"), latencyLabel_, colour::text, size::label);
}

void TunePanel::resized()
{
    auto area = getLocalBounds().reduced(8, 6);

    auto top = area.removeFromTop(38);
    on_.setBounds(top.removeFromLeft(132));
    scale_.setBounds(top.removeFromRight(180).reduced(0, 3));
    top.removeFromRight(8);
    key_.setBounds(top);

    area.removeFromTop(6);
    auto controls = area.removeFromBottom(102);
    area.removeFromBottom(6);
    // The question or offer gets its own row. The voice stays visible, because hearing and seeing it
    // is how the user finds the key.
    const auto noticeArea = area.withTop(area.getBottom() - 36);
    notice_.setBounds(noticeArea);
    display_.setBounds(notice_.isVisible() ? area.withBottom(noticeArea.getY() - 4) : area);

    for (auto* k : {&speed_, &humanize_, &amount_}) k->setBounds(controls.removeFromLeft(108));
    controls.removeFromLeft(14);
    for (auto* k : {&transpose_, &formant_, &reference_}) k->setBounds(controls.removeFromLeft(68).reduced(0, 9));
    controls.removeFromLeft(18);
    auto column = controls.reduced(0, 5);
    rangeLabel_ = column.removeFromTop(16);
    range_.setBounds(column.removeFromTop(26));
    column.removeFromTop(4);
    latencyLabel_ = column.removeFromTop(16);
    latency_.setBounds(column.removeFromTop(28));
}

} // namespace nefes::ui
