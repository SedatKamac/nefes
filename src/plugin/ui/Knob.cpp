// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Knob.h"

namespace nefes::ui {
namespace {

constexpr float kDragPixelsForFullRange = 200.0f;
constexpr float kFineFactor = 0.1f;
constexpr float kArrowStep = 0.01f, kPageStep = 0.1f;
constexpr float kWheelStep = 0.15f;                       // of the range per unit of wheel delta
constexpr float kStartAngle = -2.356f, kEndAngle = 2.356f; // 270 degrees, gap at the bottom

// The arc shows the distance from the neutral setting.
float neutralAngle(const ParamInfo& p)
{
    if (p.id == ParamId::eqHighCut) return kEndAngle;                       // fully open
    const bool centred = p.min < 0.0f && p.max > 0.0f && juce::exactlyEqual(p.def, 0.0f);
    return centred || p.id == ParamId::tuneReference ? 0.0f : kStartAngle;
}

} // namespace

// Real units and Turkish text for screen readers.
class Knob::ValueInterface : public juce::AccessibilityValueInterface {
public:
    explicit ValueInterface(Knob& k) : knob_(k) {}
    bool isReadOnly() const override { return false; }
    double getCurrentValue() const override { return static_cast<double>(knob_.value_); }
    juce::String getCurrentValueAsString() const override { return knob_.valueText(); }
    void setValue(double v) override { knob_.setValue(static_cast<float>(v)); }
    void setValueAsString(const juce::String& s) override
    {
        if (const auto v = parseValue(knob_.id_, s)) knob_.setValue(*v);
    }
    AccessibleValueRange getRange() const override
    {
        const auto& p = info(knob_.id_);
        return {{static_cast<double>(p.min), static_cast<double>(p.max)}, static_cast<double>(p.max - p.min) * 0.01};
    }

private:
    Knob& knob_;
};

Knob::Knob(juce::AudioProcessorValueTreeState& state, ParamId id, juce::Colour valueColour, bool isHero)
    : parameter_(*state.getParameter(info(id).key)),
      id_(id), colour_(valueColour), hero_(isHero), text_(controlText(id)),
      attachment_(parameter_, [this](float v) { onParameter(v); })
{
    setTitle(text_.title);
    setHelpText(text_.tip);
    setTooltip(text_.tip);
    setWantsKeyboardFocus(true);
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    attachment_.sendInitialUpdate();
}

void Knob::setDimmed(bool dimmed)
{
    if (dimmed_ == dimmed) return;
    dimmed_ = dimmed;
    repaint();
}

void Knob::setSimple(const ControlText& text, std::function<void()> turnOn)
{
    text_ = text;
    turnOn_ = std::move(turnOn);
    setTitle(text_.title);
    setHelpText(text_.tip);
    setTooltip(text_.tip);
    repaint();
}

// Only gestures of the user come here, never automation or a style.
void Knob::wakeModule()
{
    if (dimmed_ && turnOn_) turnOn_();
}

juce::String Knob::valueText() const
{
    return dimmed_ && turnOn_ ? tr("Kapalı") : formatValue(id_, value_);
}

void Knob::onParameter(float value)
{
    value_ = value;
    repaint();
    if (auto* handler = getAccessibilityHandler())
        handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
}

void Knob::setValue(float value)
{
    attachment_.beginGesture();   // around both, so that waking the module is part of the same step
    wakeModule();
    attachment_.setValueAsPartOfGesture(value);
    attachment_.endGesture();
}

void Knob::setProportion(float p) { setValue(parameter_.convertFrom0to1(juce::jlimit(0.0f, 1.0f, p))); }

void Knob::resetToDefault() { setValue(info(id_).def); }

void Knob::resized()
{
    auto area = getLocalBounds();
    labelArea_ = area.removeFromTop(hero_ ? 18 : 15);
    valueArea_ = area.removeFromBottom(hero_ ? 20 : 16);
    const int side = juce::jmin(area.getWidth(), area.getHeight());
    dialArea_ = area.withSizeKeepingCentre(side, side);
}

void Knob::paint(juce::Graphics& g)
{
    const bool enabled = isEnabled();
    const auto dial = dialArea_.toFloat().reduced(hero_ ? 4.0f : 3.0f);
    const auto centre = dial.getCentre();
    const float thickness = hero_ ? 6.0f : 4.0f;
    const float radius = dial.getWidth() * 0.5f - thickness * 0.5f;
    const float p = proportion();
    const float angle = kStartAngle + p * (kEndAngle - kStartAngle);
    const float from = neutralAngle(info(id_));
    const auto stroke = juce::PathStrokeType(thickness, juce::PathStrokeType::curved, juce::PathStrokeType::butt);
    const bool grey = dimmed_ || ! enabled;

    juce::Path ring;
    ring.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, kStartAngle, kEndAngle, true);
    g.setColour(enabled ? colour::track : colour::line);
    g.strokePath(ring, stroke);

    if (std::abs(angle - from) > 0.02f && enabled) {
        juce::Path arc;
        arc.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, juce::jmin(from, angle), juce::jmax(from, angle), true);
        g.setColour(grey ? colour::soft : colour_);
        g.strokePath(arc, stroke);
    }

    const float body = radius - thickness * (hero_ ? 1.2f : 1.0f);
    g.setColour(hovered_ || dragging_ ? colour::hover : colour::raised.brighter(0.06f));
    g.fillEllipse(juce::Rectangle<float>(body * 2.0f, body * 2.0f).withCentre(centre));

    g.setColour(enabled ? (grey ? colour::soft : colour::text) : colour::track);
    g.drawLine({centre.getPointOnCircumference(body * 0.45f, angle), centre.getPointOnCircumference(body * 0.95f, angle)},
               hero_ ? 3.0f : 2.0f);

    drawText(g, text_.label, labelArea_, grey ? colour::soft : colour::text, hero_ ? size::section : size::label,
             juce::Justification::centred, hero_);
    if (editor_ == nullptr || ! editor_->isVisible())
        drawText(g, valueText(), valueArea_, grey ? colour::soft : (hovered_ ? colour::text : colour::soft),
                 hero_ ? size::section : size::label, juce::Justification::centred);

    if (showsFocus(*this)) drawFocusRing(g, getLocalBounds().toFloat());
}

// The host may close the window while the mouse is still down.
Knob::~Knob() { if (dragging_) attachment_.endGesture(); }

void Knob::mouseEnter(const juce::MouseEvent&) { hovered_ = true; repaint(); }
void Knob::mouseExit(const juce::MouseEvent&) { hovered_ = false; repaint(); }

void Knob::mouseDown(const juce::MouseEvent& e)
{
    if (! isEnabled() || e.mods.isPopupMenu()) return;
    dragStartedOnValue_ = valueArea_.contains(e.getPosition());
    dragProportion_ = proportion();
    lastDragY_ = e.y;
    dragging_ = true;
    attachment_.beginGesture();
}

void Knob::mouseDrag(const juce::MouseEvent& e)
{
    if (! dragging_) return;
    const float scale = e.mods.isShiftDown() ? kFineFactor : 1.0f;
    dragProportion_ = juce::jlimit(0.0f, 1.0f,
        dragProportion_ + static_cast<float>(lastDragY_ - e.y) * scale / kDragPixelsForFullRange);
    lastDragY_ = e.y;

    wakeModule();
    float value = parameter_.convertFrom0to1(dragProportion_);
    // Whole semitones are what people want from Transpose; Shift gives the steps between.
    if (id_ == ParamId::tuneTranspose && ! e.mods.isShiftDown()) value = std::round(value);
    attachment_.setValueAsPartOfGesture(value);
}

void Knob::mouseUp(const juce::MouseEvent& e)
{
    if (! dragging_) return;
    dragging_ = false;
    attachment_.endGesture();
    repaint();
    if (dragStartedOnValue_ && ! e.mouseWasDraggedSinceMouseDown()) openEditor();
}

void Knob::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (isEnabled() && ! valueArea_.contains(e.getPosition())) resetToDefault();
}

void Knob::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! isEnabled() || dragging_) return;
    // Some desktops turn Shift + wheel into a horizontal scroll.
    const float delta = std::abs(wheel.deltaY) > std::abs(wheel.deltaX) ? wheel.deltaY : wheel.deltaX;
    const float direction = wheel.isReversed ? -1.0f : 1.0f;
    setProportion(proportion() + delta * direction * kWheelStep * (e.mods.isShiftDown() ? kFineFactor : 1.0f));
}

bool Knob::keyPressed(const juce::KeyPress& key)
{
    using K = juce::KeyPress;
    if (! isEnabled() || key.getModifiers().isCommandDown() || key.getModifiers().isAltDown()) return false;

    const float unit = id_ == ParamId::tuneTranspose ? 1.0f / 24.0f : kArrowStep;
    const float step = key.getModifiers().isShiftDown() ? unit * kFineFactor : unit;
    const int code = key.getKeyCode();

    if (code == K::upKey || code == K::rightKey) setProportion(proportion() + step);
    else if (code == K::downKey || code == K::leftKey) setProportion(proportion() - step);
    else if (code == K::pageUpKey) setProportion(proportion() + kPageStep);
    else if (code == K::pageDownKey) setProportion(proportion() - kPageStep);
    else if (code == K::homeKey) setProportion(0.0f);
    else if (code == K::endKey) setProportion(1.0f);
    else if (code == K::deleteKey || code == K::backspaceKey) resetToDefault();
    else if (code == K::returnKey) openEditor();
    else return false;
    return true;
}

void Knob::enablementChanged()
{
    if (! isEnabled()) closeEditor(false);
    repaint();
}

void Knob::openEditor()
{
    editor_ = std::make_unique<juce::TextEditor>();
    addAndMakeVisible(*editor_);
    editor_->setBounds(valueArea_.expanded(0, 1));
    editor_->setColour(juce::TextEditor::backgroundColourId, colour::ground);
    editor_->setFont(font(size::label));
    editor_->setJustification(juce::Justification::centred);
    editor_->setIndents(2, 0);
    editor_->setBorder({});
    editor_->setTitle(text_.title);
    editor_->setInputRestrictions(12);
    editor_->setText(formatValue(id_, value_), false);
    editor_->onReturnKey = [this] { closeEditor(true); grabKeyboardFocus(); };
    editor_->onEscapeKey = [this] { closeEditor(false); grabKeyboardFocus(); };
    editor_->onFocusLost = [this] { closeEditor(true); };
    editor_->grabKeyboardFocus();
    editor_->selectAll();
}

void Knob::closeEditor(bool accept)
{
    if (editor_ == nullptr || ! editor_->isVisible()) return;
    const auto typed = editor_->getText();
    editor_->setVisible(false);
    if (accept && typed != formatValue(id_, value_))
        if (const auto v = parseValue(id_, typed)) setValue(*v);
    repaint();

    // The editor may be calling us, so it is deleted after its callback has returned.
    juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Knob>(this)] {
        if (safe != nullptr && safe->editor_ != nullptr && ! safe->editor_->isVisible()) safe->editor_.reset();
    });
}

std::unique_ptr<juce::AccessibilityHandler> Knob::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::slider,
        juce::AccessibilityActions().addAction(juce::AccessibilityActionType::focus, [this] { grabKeyboardFocus(); }),
        juce::AccessibilityHandler::Interfaces(std::make_unique<ValueInterface>(*this)));
}

} // namespace nefes::ui
