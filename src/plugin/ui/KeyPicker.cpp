// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "KeyPicker.h"

#include "Scales.h"

#include <array>

namespace nefes::ui {
namespace {

constexpr int kKeys = 12;
constexpr std::array<const char*, kKeys> kSolfege {
    "do", "do diyez / re bemol", "re", "re diyez / mi bemol", "mi", "fa",
    "fa diyez / sol bemol", "sol", "sol diyez / la bemol", "la", "la diyez / si bemol", "si"};

} // namespace

KeyPicker::KeyPicker(juce::AudioProcessorValueTreeState& state) : ChoiceBase(state, ParamId::tuneKey) {}

void KeyPicker::setScale(int scale)
{
    if (scale_ == scale) return;
    scale_ = scale;
    repaint();
}

void KeyPicker::setAttention(bool a)
{
    if (attention_ == a) return;
    attention_ = a;
    repaint();
}

juce::Rectangle<int> KeyPicker::keyArea(int i) const
{
    const auto area = getLocalBounds().reduced(3);
    const int x0 = area.getWidth() * i / kKeys, x1 = area.getWidth() * (i + 1) / kKeys;
    return {area.getX() + x0, area.getY(), x1 - x0, area.getHeight()};
}

int KeyPicker::itemAt(juce::Point<int> p) const
{
    for (int i = 0; i < kKeys; ++i)
        if (keyArea(i).contains(p)) return i;
    return -1;
}

juce::String KeyPicker::getTooltip()
{
    if (! juce::isPositiveAndBelow(hovered_, kKeys)) return ChoiceBase::getTooltip();
    return labels_[hovered_] + " = " + tr(kSolfege[static_cast<std::size_t>(hovered_)]) + ". " + ChoiceBase::getTooltip();
}

void KeyPicker::mouseDown(const juce::MouseEvent& e) { select(itemAt(e.getPosition())); }

void KeyPicker::paint(juce::Graphics& g)
{
    for (int i = 0; i < kKeys; ++i) {
        const auto area = keyArea(i).reduced(1, 0);
        const bool current = i == index();
        const auto fill = current ? colour::saffron : isSharp(i) ? colour::ground : colour::raised;
        g.setColour(i == hovered_ && ! current ? colour::hover : fill);
        g.fillRoundedRectangle(area.toFloat(), 3.0f);
        if (isSharp(i) && ! current) {
            g.setColour(colour::line);
            g.drawRoundedRectangle(area.toFloat().reduced(0.5f), 3.0f, 1.0f);
        }
        drawText(g, labels_[i], area.withTrimmedBottom(scale_ == kChromatic ? 0 : 6), current ? colour::ink : colour::text, size::section,
                 juce::Justification::centred, current);
        if (scale_ != kChromatic && isInScale(index(), scale_, i)) {
            g.setColour(current ? colour::ink : colour::turquoise);
            g.fillRect(juce::Rectangle<int>(12, 3).withCentre({area.getCentreX(), area.getBottom() - 6}));
        }
    }
    if (attention_) {
        g.setColour(colour::saffron);
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.0f), size::corner, 2.0f);
    }
    if (showsFocus(*this)) drawFocusRing(g, getLocalBounds().toFloat());
}

KeyMenu::KeyMenu(juce::AudioProcessorValueTreeState& state) : MenuChoice(state, ParamId::tuneKey) {}

juce::String KeyMenu::menuLabel(int i) const { return labels_[i] + "  (" + tr(kSolfege[static_cast<std::size_t>(i)]) + ")"; }

} // namespace nefes::ui
