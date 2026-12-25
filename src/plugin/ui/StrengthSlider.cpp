// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "StrengthSlider.h"

namespace nefes::ui {
namespace {

constexpr int kNaturalWidth = 62, kRoboticWidth = 74, kValueWidth = 58, kWordGap = 20;
constexpr double kArrowStep = 0.02, kPageStep = 0.1;
constexpr float kTrackHeight = 6.0f, kThumb = 20.0f;

} // namespace

StrengthSlider::StrengthSlider(juce::AudioProcessorValueTreeState& state, std::function<void()> turnOn)
    : juce::Slider(LinearHorizontal, NoTextBox), parameter_(*state.getParameter(info(ParamId::tuneSpeed).key)), turnOn_(std::move(turnOn)),
      attachment_(parameter_, *this)
{
    const auto names = simpleText(ParamId::tuneSpeed);
    setTitle(names.title);
    setTooltip(names.tip);
    setHelpText(names.tip);
    setWantsKeyboardFocus(true);
    setRepaintsOnMouseActivity(true);
    // Every gesture of the user, also wheel and keys. The attachment has opened its own by then, so both are one step.
    onDragStart = [this] { if (dimmed_) turnOn_(); };
    textFromValueFunction = [](double v) { return formatValue(ParamId::tuneSpeed, static_cast<float>(v)); };
}

// The host may close the window while the mouse is still down.
StrengthSlider::~StrengthSlider() { if (getThumbBeingDragged() >= 0) parameter_.endChangeGesture(); }

void StrengthSlider::setDimmed(bool dimmed)
{
    if (dimmed_ == dimmed) return;
    dimmed_ = dimmed;
    repaint();
}

juce::Rectangle<int> StrengthSlider::trackArea() const
{
    return getLocalBounds().withTrimmedLeft(kNaturalWidth).withTrimmedRight(kRoboticWidth + kValueWidth);
}

void StrengthSlider::moveTo(double proportion)
{
    const ScopedDragNotification gesture(*this);
    setValue(proportionOfLengthToValue(juce::jlimit(0.0, 1.0, proportion)), juce::sendNotificationSync);
}

bool StrengthSlider::keyPressed(const juce::KeyPress& key)
{
    using K = juce::KeyPress;
    if (key.getModifiers().isCommandDown() || key.getModifiers().isAltDown()) return false;
    const double now = valueToProportionOfLength(getValue());
    const int code = key.getKeyCode();
    if (code == K::upKey || code == K::rightKey) moveTo(now + kArrowStep);
    else if (code == K::downKey || code == K::leftKey) moveTo(now - kArrowStep);
    else if (code == K::pageUpKey) moveTo(now + kPageStep);
    else if (code == K::pageDownKey) moveTo(now - kPageStep);
    else if (code == K::homeKey) moveTo(0.0);
    else if (code == K::endKey) moveTo(1.0);
    else if (code == K::deleteKey || code == K::backspaceKey) moveTo(valueToProportionOfLength(getDoubleClickReturnValue()));
    else return false;
    return true;
}

void StrengthSlider::paint(juce::Graphics& g)
{
    const auto area = trackArea();
    const auto words = dimmed_ ? colour::soft : colour::text;
    drawText(g, tr("Doğal"), getLocalBounds().removeFromLeft(kNaturalWidth - kWordGap), words, size::body);
    drawText(g, tr("Robotik"), getLocalBounds().withLeft(area.getRight() + kWordGap), words, size::body);
    drawText(g, dimmed_ ? tr("Kapalı") : getTextFromValue(getValue()), getLocalBounds().removeFromRight(kValueWidth), colour::soft,
             size::body, juce::Justification::centredRight);

    const auto track = area.toFloat().withSizeKeepingCentre(static_cast<float>(area.getWidth()), kTrackHeight);
    const float x = track.getX() + track.getWidth() * static_cast<float>(valueToProportionOfLength(getValue()));
    g.setColour(colour::track);
    g.fillRoundedRectangle(track, kTrackHeight * 0.5f);
    g.setColour(dimmed_ ? colour::soft : colour::turquoise);
    g.fillRoundedRectangle(track.withRight(x), kTrackHeight * 0.5f);

    const auto thumb = juce::Rectangle<float>(kThumb, kThumb).withCentre({x, track.getCentreY()});
    g.setColour(colour::plane);
    g.fillEllipse(thumb.expanded(2.0f));
    g.setColour(dimmed_ ? colour::soft : isMouseOverOrDragging() ? juce::Colours::white : colour::text);
    g.fillEllipse(thumb);
    if (showsFocus(*this)) drawFocusRing(g, getLocalBounds().toFloat());
}

} // namespace nefes::ui
