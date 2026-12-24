// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Buttons.h"

namespace nefes::ui {

Toggle::Toggle(juce::AudioProcessorValueTreeState& state, ParamId id, juce::Colour onColour, Shape shape)
    : juce::Button(controlText(id).label), colour_(onColour), shape_(shape),
      attachment_(*state.getParameter(info(id).key), *this)
{
    const auto names = controlText(id);
    setTitle(names.title);
    setTooltip(names.tip);
    setHelpText(names.tip);
    setClickingTogglesState(true);
}

void Toggle::paintButton(juce::Graphics& g, bool over, bool)
{
    if (shape_ == Shape::node) paintNode(g, over);
    else paintLabelled(g, over);
    if (showsFocus(*this)) drawFocusRing(g, getLocalBounds().toFloat());
}

void Toggle::paintNode(juce::Graphics& g, bool over) const
{
    const auto circle = juce::Rectangle<float>(14.0f, 14.0f).withCentre(getLocalBounds().toFloat().getCentre());
    g.setColour(colour::ground);
    g.fillEllipse(circle.expanded(2.0f));
    if (getToggleState()) {
        g.setColour(over ? colour_.brighter(0.25f) : colour_);
        g.fillEllipse(circle);
    } else {
        g.setColour(over ? colour::text : colour::soft);
        g.drawEllipse(circle.reduced(1.0f), 2.0f);
    }
}

void Toggle::paintLabelled(juce::Graphics& g, bool over) const
{
    auto area = getLocalBounds().reduced(4, 0);
    const auto slot = area.removeFromLeft(36).toFloat().withSizeKeepingCentre(36.0f, 20.0f);
    const bool on = getToggleState();
    g.setColour(on ? colour_ : (over ? colour::hover : colour::raised));
    g.fillRoundedRectangle(slot, 10.0f);
    if (! on) {
        g.setColour(colour::soft);
        g.drawRoundedRectangle(slot.reduced(0.75f), 9.25f, 1.5f);
    }
    g.setColour(on ? colour::ink : colour::soft);
    g.fillEllipse(juce::Rectangle<float>(12.0f, 12.0f).withCentre({on ? slot.getRight() - 10.0f : slot.getX() + 10.0f, slot.getCentreY()}));
    drawText(g, getButtonText(), area.withTrimmedLeft(8), on ? colour::text : colour::soft, size::section,
             juce::Justification::centredLeft, true);
}

ActionButton::ActionButton(const juce::String& name, const juce::String& tip, Style style)
    : juce::Button(name), style_(style)
{
    setTitle(name);
    setTooltip(tip);
    setHelpText(tip);
}

void ActionButton::setProgress(float p)
{
    if (std::abs(p - progress_) < 0.004f) return;
    progress_ = p;
    repaint();
}

void ActionButton::paintButton(juce::Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds().toFloat();
    auto fill = style_ == Style::primary ? colour::saffron : style_ == Style::plain ? colour::raised : colour::ink;
    auto ink = style_ == Style::primary ? colour::ink : colour::text;
    if (! isEnabled()) {
        fill = colour::plane;
        ink = colour::soft.withMultipliedBrightness(0.72f);
    } else if (over || down) {
        fill = fill.brighter(down ? 0.05f : 0.14f);
    }
    g.setColour(fill);
    g.fillRoundedRectangle(area, size::corner);

    if (progress_ >= 0.0f) {
        g.setColour(colour::saffron);
        g.fillRect(area.withTop(area.getBottom() - 4.0f).withWidth(area.getWidth() * juce::jlimit(0.0f, 1.0f, progress_)));
    }
    drawText(g, getButtonText(), getLocalBounds().reduced(6, 0), ink, size::body, juce::Justification::centred,
             style_ != Style::plain);
    if (showsFocus(*this)) drawFocusRing(g, area);
}

} // namespace nefes::ui
