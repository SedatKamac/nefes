// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "TunePanel.h"

#include "ParamAccess.h"
#include "Scales.h"

namespace nefes::ui {

KeyPrompt::KeyPrompt(juce::AudioProcessorValueTreeState& state)
    : major_(tr("Majör"), tr("Neşeli ve açık duyulan şarkıların çoğu majördür."), ActionButton::Style::onSaffron),
      minor_(tr("Minör"), tr("Hüzünlü veya karanlık duyulan şarkıların çoğu minördür; rap ve trap'te en sık görülen budur."), ActionButton::Style::onSaffron),
      keep_(tr("Kromatik kalsın"), tr("Ses en yakın yarım sese çekilir. Tonu bilmiyorsan güvenli ama daha zayıf sonuç verir."), ActionButton::Style::onSaffron)
{
    setOpaque(true);
    major_.onClick = [&state] { setFromUi(state, ParamId::tuneScale, static_cast<float>(kMajor)); };
    minor_.onClick = [&state] { setFromUi(state, ParamId::tuneScale, static_cast<float>(kMinor)); };
    keep_.onClick = [this] { if (onDismiss) onDismiss(); };
    for (auto* b : {&major_, &minor_, &keep_}) addAndMakeVisible(*b);
}

void KeyPrompt::paint(juce::Graphics& g)
{
    g.fillAll(colour::saffron);
    drawText(g, tr("Şarkının tonunu yukarıdan seç, sonra:"), getLocalBounds().withTrimmedLeft(12).withTrimmedRight(330),
             colour::ink, size::section, juce::Justification::centredLeft, true);
}

void KeyPrompt::resized()
{
    auto area = getLocalBounds().reduced(5);
    keep_.setBounds(area.removeFromRight(130));
    area.removeFromRight(6);
    minor_.setBounds(area.removeFromRight(84));
    area.removeFromRight(6);
    major_.setBounds(area.removeFromRight(84));
}

TunePanel::TunePanel(UiBridge& bridge)
    : state_(bridge.parameters()),
      on_(state_, ParamId::tuneOn, colour::turquoise, Toggle::Shape::labelled),
      key_(state_), scale_(state_, ParamId::tuneScale), prompt_(state_),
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
    prompt_.onDismiss = [this] { chromaticAccepted_ = true; };
    for (auto* c : std::initializer_list<juce::Component*> {&on_, &key_, &scale_, &display_, &speed_, &humanize_, &amount_,
                                                            &transpose_, &formant_, &reference_, &range_, &latency_})
        addAndMakeVisible(*c);
    addChildComponent(prompt_);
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

    if (setup.scale != kChromatic) chromaticAccepted_ = false;
    const bool needsKey = setup.tuneOn && setup.scale == kChromatic && ! chromaticAccepted_;
    key_.setScale(setup.scale);
    key_.setAttention(needsKey);
    scale_.setAttention(needsKey);
    if (prompt_.isVisible() != needsKey) {
        prompt_.setVisible(needsKey);
        resized();
    }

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
    // The question gets its own row. The voice stays visible, because hearing and seeing it
    // is how the user finds the key.
    const auto promptArea = area.withTop(area.getBottom() - 36);
    prompt_.setBounds(promptArea);
    display_.setBounds(prompt_.isVisible() ? area.withBottom(promptArea.getY() - 4) : area);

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
