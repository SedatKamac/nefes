// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Choice.h"

namespace nefes::ui {

class ChoiceBase::ValueInterface : public juce::AccessibilityTextValueInterface {
public:
    explicit ValueInterface(ChoiceBase& c) : choice_(c) {}
    bool isReadOnly() const override { return false; }
    juce::String getCurrentValueAsString() const override { return choice_.labels_[choice_.index_]; }
    void setValueAsString(const juce::String& s) override
    {
        if (const int i = choice_.labels_.indexOf(s, true); i >= 0) choice_.select(i);
    }

private:
    ChoiceBase& choice_;
};

ChoiceBase::ChoiceBase(juce::AudioProcessorValueTreeState& state, ParamId id)
    : labels_(choiceLabels(id)),
      attachment_(*state.getParameter(info(id).key), [this](float v) {
          index_ = juce::roundToInt(v);
          repaint();
          if (auto* handler = getAccessibilityHandler())
              handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
      })
{
    const auto text = controlText(id);
    setTitle(text.title);
    setHelpText(text.tip);
    setTooltip(text.tip);
    setWantsKeyboardFocus(true);
    attachment_.sendInitialUpdate();
}

void ChoiceBase::select(int i)
{
    if (! isEnabled() || ! juce::isPositiveAndBelow(i, labels_.size())) return;
    attachment_.setValueAsCompleteGesture(static_cast<float>(i));
    if (onUserChange) onUserChange();
}

bool ChoiceBase::keyPressed(const juce::KeyPress& key)
{
    using K = juce::KeyPress;
    if (! isEnabled() || key.getModifiers().isAnyModifierKeyDown()) return false;
    const int code = key.getKeyCode();
    if (code == K::rightKey || code == K::downKey) select(juce::jmin(index_ + 1, labels_.size() - 1));
    else if (code == K::leftKey || code == K::upKey) select(juce::jmax(index_ - 1, 0));
    else if (code == K::homeKey) select(0);
    else if (code == K::endKey) select(labels_.size() - 1);
    else if (code == K::returnKey) activate();
    else return false;
    return true;
}

void ChoiceBase::mouseMove(const juce::MouseEvent& e)
{
    const int item = itemAt(e.getPosition());
    if (item == hovered_) return;
    hovered_ = item;
    repaint();
}

void ChoiceBase::mouseExit(const juce::MouseEvent&)
{
    hovered_ = -1;
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> ChoiceBase::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::comboBox,
        juce::AccessibilityActions()
            .addAction(juce::AccessibilityActionType::press, [this] { activate(); })
            .addAction(juce::AccessibilityActionType::focus, [this] { grabKeyboardFocus(); }),
        juce::AccessibilityHandler::Interfaces(std::make_unique<ValueInterface>(*this)));
}

// ---------------------------------------------------------------------------------------------

void MenuChoice::setProminent(bool p) { prominent_ = p; repaint(); }

void MenuChoice::setAttention(bool a)
{
    if (attention_ == a) return;
    attention_ = a;
    repaint();
}

void MenuChoice::paint(juce::Graphics& g)
{
    const auto area = getLocalBounds();
    const auto box = area.toFloat();
    const bool enabled = isEnabled();
    g.setColour(! enabled ? colour::plane : hovered_ >= 0 ? colour::hover : colour::raised);
    g.fillRoundedRectangle(box, size::corner);
    if (attention_ && enabled) {
        g.setColour(colour::saffron);
        g.drawRoundedRectangle(box.reduced(1.0f), size::corner, 2.0f);
    }

    auto inner = area.reduced(prominent_ ? 10 : 6, 0);
    const auto arrow = inner.removeFromRight(10).toFloat().withSizeKeepingCentre(8.0f, 5.0f);
    juce::Path chevron;
    chevron.startNewSubPath(arrow.getTopLeft());
    chevron.lineTo(arrow.getCentreX(), arrow.getBottom());
    chevron.lineTo(arrow.getTopRight());
    g.setColour(enabled ? colour::soft : colour::track);
    g.strokePath(chevron, juce::PathStrokeType(1.8f));

    drawText(g, labels_[index()], inner.withTrimmedRight(3), enabled ? colour::text : colour::soft,
             prominent_ ? size::section : size::label, juce::Justification::centredLeft, prominent_);
    if (showsFocus(*this)) drawFocusRing(g, box);
}

void MenuChoice::mouseDown(const juce::MouseEvent&)
{
    if (isEnabled()) activate();
}

void MenuChoice::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (! juce::approximatelyEqual(wheel.deltaY, 0.0f) && ! wheel.isInertial)
        select(juce::jlimit(0, labels_.size() - 1, index() + (wheel.deltaY > 0.0f ? -1 : 1)));
}

void MenuChoice::activate()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&getLookAndFeel());
    for (int i = 0; i < labels_.size(); ++i)
        menu.addItem(i + 1, menuLabel(i), true, i == index());

    // Shown inside the editor, so it scales with it and needs no extra desktop window.
    menu.showMenuAsync(juce::PopupMenu::Options()
                           .withTargetComponent(this)
                           .withParentComponent(findParentComponentOfClass<Canvas>())
                           .withMinimumWidth(getWidth())
                           .withMaximumNumColumns(1)
                           .withItemThatMustBeVisible(index() + 1),
                       [safe = juce::Component::SafePointer<MenuChoice>(this)](int result) {
                           if (safe != nullptr && result > 0) safe->select(result - 1);
                       });
}

// ---------------------------------------------------------------------------------------------

juce::Rectangle<int> SegmentChoice::segment(int i) const
{
    const int n = labels_.size(), w = getWidth();
    return {w * i / n, 0, w * (i + 1) / n - w * i / n, getHeight()};
}

int SegmentChoice::itemAt(juce::Point<int> p) const
{
    for (int i = 0; i < labels_.size(); ++i)
        if (segment(i).contains(p)) return i;
    return -1;
}

void SegmentChoice::paint(juce::Graphics& g)
{
    const auto box = getLocalBounds().toFloat();
    g.setColour(colour::raised);
    g.fillRoundedRectangle(box, size::corner);

    for (int i = 0; i < labels_.size(); ++i) {
        const auto area = segment(i);
        const bool current = i == index();
        if (current || i == hovered_) {
            g.setColour(current ? colour::saffron : colour::hover);
            g.fillRoundedRectangle(area.toFloat().reduced(2.0f), size::corner - 1.0f);
        }
        drawText(g, labels_[i], area.reduced(3, 0), current ? colour::ink : colour::text, size::label,
                 juce::Justification::centred, current);
    }
    if (showsFocus(*this)) drawFocusRing(g, box);
}

void SegmentChoice::mouseDown(const juce::MouseEvent& e) { select(itemAt(e.getPosition())); }

} // namespace nefes::ui
