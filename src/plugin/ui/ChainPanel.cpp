// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "ChainPanel.h"

#include "ParamAccess.h"

namespace nefes::ui {
namespace {

constexpr int kCellHeight = 146;
constexpr int kNodeRow = 28;       // the signal line runs through its middle
constexpr int kFooterHeight = 24;
constexpr int kKnobHeight = 82;
constexpr int kDescriptionWidth = 196;
constexpr int kDetailKnobWidth = 68;

} // namespace

// Selects the module; a real button so that Tab, Enter and screen readers reach it.
class ModuleCell::NameButton : public juce::Button {
public:
    NameButton(const ControlText& module, std::function<void()> action) : juce::Button(module.label)
    {
        setTitle(module.title + tr(" ayrıntıları"));
        setTooltip(module.tip + tr(" Ayrıntılar için tıkla."));
        onClick = std::move(action);
    }

    int idealWidth() const { return juce::GlyphArrangement::getStringWidthInt(font(size::body, true), getButtonText()) + 8; }

private:
    void paintButton(juce::Graphics& g, bool over, bool) override
    {
        drawText(g, getButtonText(), getLocalBounds().reduced(3, 0), over || getToggleState() ? colour::text : colour::soft,
                 size::body, juce::Justification::centredLeft, true);
        if (showsFocus(*this)) drawFocusRing(g, getLocalBounds().toFloat());
    }
};

ModuleCell::ModuleCell(juce::AudioProcessorValueTreeState& state, const ModuleSpec& spec, std::function<void()> onSelect)
    : state_(state), spec_(spec), onSelect_(std::move(onSelect)), on_(state, spec.on, spec.colour, Toggle::Shape::node)
{
    const auto text = controlText(spec.on);
    setTitle(text.title);
    setFocusContainerType(FocusContainerType::focusContainer);
    addAndMakeVisible(on_);
    name_ = std::make_unique<NameButton>(text, onSelect_);
    addAndMakeVisible(*name_);
    for (const auto id : spec.knobs) {
        knobs_.push_back(std::make_unique<Knob>(state, id, spec.colour));
        addAndMakeVisible(*knobs_.back());
    }
    if (spec.footer) {
        choice_ = std::make_unique<MenuChoice>(state, *spec.footer);
        addAndMakeVisible(*choice_);
    } else if (spec.reduction != nullptr) {
        meter_ = std::make_unique<ReductionMeter>();
        addAndMakeVisible(*meter_);
    }
}

ModuleCell::~ModuleCell() = default;   // NameButton is complete here

void ModuleCell::setSelected(bool s)
{
    selected_ = s;
    name_->setToggleState(s, juce::dontSendNotification);
    repaint();
}

void ModuleCell::refresh(const Meters& meters)
{
    const bool on = isOn(state_, spec_.on);
    for (auto& k : knobs_) k->setDimmed(! on);
    if (meter_ != nullptr) meter_->setReduction(on ? meters.*spec_.reduction : 0.0f);
    if (choice_ != nullptr && spec_.footer == ParamId::delayNote) choice_->setEnabled(isOn(state_, ParamId::delaySync));
}

void ModuleCell::paint(juce::Graphics& g)
{
    g.fillAll(selected_ ? colour::raised : colour::plane);
    // The signal line, interrupted by the node (which clears its own surroundings) and the name.
    g.setColour(colour::track);
    g.fillRect(0, kNodeRow / 2 - 1, on_.getX() + 2, 2);
    g.fillRect(name_->getRight(), kNodeRow / 2 - 1, juce::jmax(0, getWidth() - name_->getRight()), 2);
    g.setColour(colour::line);
    if (getX() > 0) g.fillRect(0, kNodeRow + 4, 1, getHeight() - kNodeRow - 12);
}

void ModuleCell::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop(kNodeRow).withTrimmedLeft(3);
    on_.setBounds(top.removeFromLeft(20).withSizeKeepingCentre(20, 20));
    name_->setBounds(top.withWidth(juce::jmin(top.getWidth(), name_->idealWidth())).reduced(0, 4));

    area.reduce(4, 0);
    area.removeFromBottom(5);
    const auto footer = area.removeFromBottom(kFooterHeight).reduced(3, 0);
    if (choice_ != nullptr) choice_->setBounds(footer);
    if (meter_ != nullptr) meter_->setBounds(footer);

    auto knobs = area.withSizeKeepingCentre(area.getWidth(), kKnobHeight);
    const int width = juce::jmin(60, knobs.getWidth() / static_cast<int>(knobs_.size()));
    knobs = knobs.withSizeKeepingCentre(width * static_cast<int>(knobs_.size()), knobs.getHeight());
    for (auto& k : knobs_) k->setBounds(knobs.removeFromLeft(width));
}

// ---------------------------------------------------------------------------------------------

DetailStrip::DetailStrip(juce::AudioProcessorValueTreeState& state, const ModuleSpec& spec)
    : state_(state), spec_(spec), text_(controlText(spec.on)), graph_(spec)
{
    setTitle(text_.title + tr(" ayrıntıları"));
    setFocusContainerType(FocusContainerType::focusContainer);
    for (const auto id : spec.details) {
        if (info(id).kind == ParamKind::toggle) {
            sync_ = std::make_unique<Toggle>(state, id, spec.colour, Toggle::Shape::labelled);
            addAndMakeVisible(*sync_);
            continue;
        }
        knobs_.push_back(std::make_unique<Knob>(state, id, spec.colour));
        if (id == ParamId::delayTime) freeTime_ = knobs_.back().get();
        addAndMakeVisible(*knobs_.back());
    }
    if (spec.graph != GraphKind::none) addAndMakeVisible(graph_);
}

void DetailStrip::refresh(const Meters& meters)
{
    const auto values = allValues(state_);
    for (auto& k : knobs_) k->setDimmed(! values.on(spec_.on));
    if (freeTime_ != nullptr) freeTime_->setEnabled(! values.on(ParamId::delaySync));
    if (graph_.isVisible()) graph_.refresh(values, meters);
}

void DetailStrip::paint(juce::Graphics& g)
{
    g.fillAll(colour::raised);
    auto area = getLocalBounds().reduced(12, 9).removeFromLeft(kDescriptionWidth - 16);
    drawText(g, text_.title, area.removeFromTop(20), colour::text, size::section, juce::Justification::centredLeft, true);
    g.setColour(colour::soft);
    g.setFont(font(size::body));
    g.drawFittedText(text_.tip, area.withTrimmedTop(3), juce::Justification::topLeft, 4, 0.9f);
}

void DetailStrip::resized()
{
    auto area = getLocalBounds().withTrimmedLeft(kDescriptionWidth).reduced(4, 10);
    if (sync_ != nullptr) sync_->setBounds(area.removeFromLeft(112).withSizeKeepingCentre(108, 30));
    for (auto& k : knobs_)
        k->setBounds(area.removeFromLeft(kDetailKnobWidth).withSizeKeepingCentre(kDetailKnobWidth, 88));
    area.removeFromLeft(14);
    area.removeFromRight(6);
    graph_.setBounds(area);
}

// ---------------------------------------------------------------------------------------------

ChainPanel::ChainPanel(UiBridge& bridge) : state_(bridge.parameters())
{
    const auto& specs = moduleSpecs();
    for (std::size_t i = 0; i < specs.size(); ++i) {
        cells_.push_back(std::make_unique<ModuleCell>(state_, specs[i], [this, i] { select(i); }));
        addAndMakeVisible(*cells_.back());
        if (specs[i].on == ParamId::eqOn) selected_ = i;
    }
    select(selected_);
}

void ChainPanel::select(std::size_t index)
{
    if (detail_ != nullptr && index == selected_) return;
    selected_ = index;
    for (std::size_t i = 0; i < cells_.size(); ++i) cells_[i]->setSelected(i == index);
    detail_ = std::make_unique<DetailStrip>(state_, moduleSpecs()[index]);
    addAndMakeVisible(*detail_);
    resized();
}

void ChainPanel::refresh(const Meters& meters)
{
    for (auto& c : cells_) c->refresh(meters);
    detail_->refresh(meters);
}

void ChainPanel::resized()
{
    auto area = getLocalBounds();
    auto row = area.removeFromTop(kCellHeight);
    for (std::size_t i = 0; i < cells_.size(); ++i)
        cells_[i]->setBounds(row.removeFromLeft(moduleSpecs()[i].width));
    if (detail_ != nullptr) detail_->setBounds(area);
}

} // namespace nefes::ui
