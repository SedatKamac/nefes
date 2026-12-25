// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "SimpleDials.h"

#include "ParamAccess.h"

#include <array>

namespace nefes::ui {
namespace {

constexpr int kDialHeight = 126, kSwitchHeight = 34, kDuckHeight = 38, kPill = 36;

struct DialSpec { ParamId amount, module; juce::Colour colour; bool hasSwitch; };

// Brightness has no switch: it would silence the whole EQ, low cut included, and 0 dB is already "off".
const std::array<DialSpec, 5>& dialSpecs()
{
    using P = ParamId;
    static const std::array<DialSpec, 5> specs {{
        {P::eqAirGain, P::eqOn, colour::turquoise, false},
        {P::compMix, P::compOn, colour::turquoise, true},
        {P::satDrive, P::satOn, colour::turquoise, true},
        {P::delayMix, P::delayOn, colour::cobalt, true},
        {P::reverbMix, P::reverbOn, colour::cobalt, true}}};
    return specs;
}

} // namespace

DuckSwitch::DuckSwitch(juce::AudioProcessorValueTreeState& state)
    : juce::Button({}), lastAmount_(info(ParamId::reverbDuck).def),
      attachment_(*state.getParameter(info(ParamId::reverbDuck).key), [this](float v) {
          if (v > 0.0f) lastAmount_ = v;
          setToggleState(v > 0.0f, juce::dontSendNotification);
      })
{
    const auto words = simpleText(ParamId::reverbDuck);
    setButtonText(words.label);
    setTitle(words.title);
    setTooltip(words.tip);
    setHelpText(words.tip);
    setToggleable(true);
    onClick = [this] { attachment_.setValueAsCompleteGesture(getToggleState() ? 0.0f : lastAmount_); };
    attachment_.sendInitialUpdate();
}

void DuckSwitch::paintButton(juce::Graphics& g, bool over, bool)
{
    auto area = getLocalBounds().reduced(4, 0);
    const bool on = getToggleState() && isEnabled();
    drawSwitch(g, area.removeFromRight(kPill), on, over, colour::cobalt);
    drawText(g, getButtonText(), area.withTrimmedRight(10), on || over ? colour::text : colour::soft, size::body,
             juce::Justification::centredRight);
    if (showsFocus(*this)) drawFocusRing(g, getLocalBounds().toFloat());
}

SimpleDials::SimpleDials(juce::AudioProcessorValueTreeState& state) : state_(state), duck_(state)
{
    setTitle(tr("Ses ayarları"));
    setFocusContainerType(FocusContainerType::focusContainer);
    for (const auto& spec : dialSpecs()) {
        Dial dial {spec.module, std::make_unique<Knob>(state, spec.amount, spec.colour, true), nullptr};
        dial.knob->setSimple(simpleText(spec.amount), [this, module = spec.module] {
            if (! isOn(state_, module)) setFromUi(state_, module, 1.0f);
        });
        addAndMakeVisible(*dial.knob);
        if (spec.hasSwitch) {
            dial.on = std::make_unique<Toggle>(state, spec.module, spec.colour, Toggle::Shape::plain);
            dial.on->setTitle(simpleText(spec.amount).title + tr(" açık"));
            addAndMakeVisible(*dial.on);
        }
        dials_.push_back(std::move(dial));
    }
    addAndMakeVisible(duck_);
}

void SimpleDials::refresh()
{
    for (auto& d : dials_) d.knob->setDimmed(! isOn(state_, d.module));
    duck_.setEnabled(isOn(state_, ParamId::reverbOn));
}

void SimpleDials::paint(juce::Graphics& g) { g.fillAll(colour::plane); }

void SimpleDials::resized()
{
    auto area = getLocalBounds().reduced(8, 6);
    const int width = area.getWidth() / static_cast<int>(dials_.size());
    // Its switch stands in the column of the reverb, so the two read as one thing.
    const auto duckRow = area.removeFromBottom(kDuckHeight);
    duck_.setBounds(duckRow.withRight(duckRow.getX() + width * 4 + width / 2 + kPill / 2 + 4).withTrimmedLeft(width * 2));
    for (auto& d : dials_) {
        auto column = area.removeFromLeft(width);
        d.knob->setBounds(column.removeFromTop(kDialHeight));
        if (d.on != nullptr) d.on->setBounds(column.removeFromTop(kSwitchHeight).withSizeKeepingCentre(60, kSwitchHeight));
    }
}

} // namespace nefes::ui
