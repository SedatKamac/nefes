// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "assist/Calibration.h"

#include <cmath>

namespace nefes {

namespace {
constexpr int kParameterVersion = 1;
constexpr std::size_t kMaxUndo = 100;
constexpr int kListenPollMs = 100;
constexpr double kMaxTailSeconds = 60.0;
const juce::Identifier kStateTag {"NefesState"}, kBaseTag {"StyleValues"},
                       kSlotTag {"Slot"}, kOtherSlotTag {"OtherSlot"}, kSlotBProp {"slotB"},
                       kAdvancedProp {"advancedView"}, kKeySettledProp {"keyGuessSettled"};
const juce::Identifier kStyleProp {"styleId"}, kMessageProp {"message"};

juce::String utf8(const std::string& s) { return juce::String::fromUTF8(s.data(), static_cast<int>(s.size())); }

juce::NormalisableRange<float> rangeOf(const ParamInfo& p)
{
    juce::NormalisableRange<float> r(p.min, p.max);
    r.setSkewForCentre(p.centre);
    return r;
}

int decimalsFor(const ParamInfo& p)
{
    const float span = p.max - p.min;
    return span <= 20.0f ? 2 : span <= 100.0f ? 1 : 0;
}

bool nearlyEqual(ParamId id, float a, float b)
{
    return std::abs(a - b) <= 1.0e-3f * (info(id).max - info(id).min);
}
}

juce::AudioProcessorValueTreeState::ParameterLayout NefesProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const ParamInfo& p : kParams) {
        const juce::ParameterID id(p.key, kParameterVersion);
        const bool automatable = isAutomatable(p.id);
        if (p.kind == ParamKind::toggle) {
            layout.add(std::make_unique<juce::AudioParameterBool>(id, p.name, p.def >= 0.5f,
                juce::AudioParameterBoolAttributes().withAutomatable(automatable)));
        } else if (p.kind == ParamKind::choice) {
            layout.add(std::make_unique<juce::AudioParameterChoice>(id, p.name,
                juce::StringArray::fromTokens(p.choices, "|", {}), static_cast<int>(p.def),
                juce::AudioParameterChoiceAttributes().withAutomatable(automatable)));
        } else {
            const int decimals = decimalsFor(p);
            layout.add(std::make_unique<juce::AudioParameterFloat>(id, p.name, rangeOf(p), p.def,
                juce::AudioParameterFloatAttributes().withLabel(p.unit).withAutomatable(automatable)
                    .withStringFromValueFunction([decimals](float v, int) { return juce::String(v, decimals); })));
        }
    }
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("bypass", kParameterVersion), "Bypass", false));
    return layout;
}

NefesProcessor::NefesProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo())
                                      .withOutput("Output", juce::AudioChannelSet::stereo())),
      apvts_(*this, nullptr, "Parameters", createLayout()),
      handEdits_(*this, [this] { loadsBeforeEdit_ = loads_; beforeEdit_ = capture(); },
                 [this](const HandEdits::Touched& touched, bool continues) { finishHandEdit(touched, continues); })
{
    for (const ParamInfo& p : kParams) {
        raw_[static_cast<std::size_t>(p.id)] = apvts_.getRawParameterValue(p.key);
        if (!isAutomatable(p.id)) apvts_.addParameterListener(p.key, this);
    }
    bypass_ = dynamic_cast<juce::AudioParameterBool*>(apvts_.getParameter("bypass"));
}

NefesProcessor::~NefesProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    for (const ParamInfo& p : kParams)
        if (!isAutomatable(p.id)) apvts_.removeParameterListener(p.key, this);
}

// --- Audio -------------------------------------------------------------------

ParamValues NefesProcessor::currentValues() const noexcept
{
    ParamValues out;
    for (std::size_t i = 0; i < kNumParams; ++i) out.v[i] = raw_[i]->load(std::memory_order_relaxed);
    return out;
}

void NefesProcessor::prepareChain()
{
    const ParamValues p = currentValues();
    chain_.prepare(sampleRate_, maxBlock_, p.index(P::tuneLatency) == 1, p.index(P::tuneRange));
    chain_.setParams(p);
    chain_.setBypassed(bypass_->get());
    chain_.reset();
    setLatencySamples(chain_.latencySamples());
}

void NefesProcessor::prepareToPlay(double sampleRate, int maxBlock)
{
    sampleRate_ = sampleRate;
    maxBlock_ = juce::jmax(1, maxBlock);
    prepareChain();
}

void NefesProcessor::reset()
{
    if (sampleRate_ > 0.0) chain_.reset();
}

bool NefesProcessor::isBusesLayoutSupported(const BusesLayout& layout) const
{
    const auto in = layout.getMainInputChannelSet(), out = layout.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && (out == mono || out == stereo)) || (in == stereo && out == stereo);
}

void NefesProcessor::process(juce::AudioBuffer<float>& buffer, bool bypassed) noexcept
{
    const juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0 || sampleRate_ <= 0.0 || buffer.getNumChannels() == 0) return;

    double bpm = 0.0;   // the delay falls back to 120
    if (const auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            bpm = position->getBpm().orFallback(0.0);

    chain_.setParams(currentValues());
    chain_.setTempo(bpm);
    if (bpm > 0.0) bpm_.store(bpm, std::memory_order_relaxed);
    chain_.setBypassed(bypassed);

    const bool stereoIn = getTotalNumInputChannels() > 1, stereoOut = getTotalNumOutputChannels() > 1;
    float* left = buffer.getWritePointer(0);
    float* right = stereoOut && buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    chain_.process(left, stereoIn ? right : nullptr, left, right, n);
}

void NefesProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { process(buffer, bypass_->get()); }
void NefesProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { process(buffer, true); }

double NefesProcessor::getTailLengthSeconds() const
{
    // Until everything has faded by 60 dB. The longest synced note is taken, so this may be a little too long.
    const ParamValues p = currentValues();
    double tail = 0.0;
    if (p.on(P::delayOn)) {
        const double seconds = p.on(P::delaySync) ? juce::jmin(4.0, 240.0 / juce::jmax(20.0, bpm_.load(std::memory_order_relaxed)))
                                                  : p.get(P::delayTime) * 0.001;
        const double feedback = juce::jlimit(0.001, 0.95, p.get(P::delayFeedback) * 0.01);
        tail += seconds * (1.0 + std::log(0.001) / std::log(feedback));
    }
    if (p.on(P::reverbOn)) tail += p.get(P::reverbPreDelay) * 0.001 + p.get(P::reverbDecay);
    return juce::jmin(kMaxTailSeconds, tail);
}

void NefesProcessor::parameterChanged(const juce::String&, float) { triggerAsyncUpdate(); }

void NefesProcessor::handleAsyncUpdate()
{
    if (sampleRate_ <= 0.0) return;
    suspendProcessing(true);
    {
        const juce::ScopedLock lock(getCallbackLock());
        prepareChain();
    }
    suspendProcessing(false);
}

Meters NefesProcessor::meters() const
{
    Meters m;
    m.inputDb = juce::jmax(-100.0f, gainToDb(chain_.inputPeak()));
    m.outputDb = juce::jmax(-100.0f, gainToDb(chain_.outputPeak()));
    m.gateDb = chain_.gate().gainReductionDb();
    m.deessDb = chain_.deEsser().gainReductionDb();
    m.compDb = chain_.dynamics().gainReductionDb();
    m.limiterDb = chain_.limiter().gainReductionDb();
    m.detectedHz = chain_.tuner().detectedHz();
    m.targetHz = chain_.tuner().targetHz();
    m.correctionCents = chain_.tuner().correctionCents();
    return m;
}

// --- Styles, text requests, undo and A/B --------------------------------------

void NefesProcessor::writeParameters(const ParamValues& values)
{
    const HandEdits::Pause pause(handEdits_);
    const ParamValues before = currentValues();
    for (const ParamInfo& p : kParams) {
        if (nearlyEqual(p.id, before.get(p.id), values.get(p.id)) && p.kind == ParamKind::continuous) continue;
        auto* parameter = apvts_.getParameter(p.key);
        const float target = parameter->convertTo0to1(values.get(p.id));
        if (juce::exactlyEqual(parameter->getValue(), target)) continue;
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(target);
        parameter->endChangeGesture();
    }
}

NefesProcessor::Snapshot NefesProcessor::capture() const
{
    const juce::ScopedLock lock(stateLock_);
    return {currentValues(), styleId_, message_, styleValues_};
}

void NefesProcessor::restore(const Snapshot& s)
{
    {
        const juce::ScopedLock lock(stateLock_);
        styleId_ = s.styleId;
        message_ = s.message;
        styleValues_ = s.styleValues;
    }
    writeParameters(s.values);
}

void NefesProcessor::pushUndo()
{
    handEdits_.breakBurst();
    pushUndo(capture());
}

void NefesProcessor::pushUndo(Snapshot before)
{
    const juce::ScopedLock lock(stateLock_);
    if (undo_.size() == kMaxUndo) undo_.erase(undo_.begin());
    undo_.push_back(std::move(before));
}

void NefesProcessor::finishHandEdit(const HandEdits::Touched& touched, bool continues)
{
    if (loadsBeforeEdit_ != loads_) {   // a project was loaded meanwhile: what was before belongs to the old one
        burstHasStep_ = false;
        inBurst_.reset();
        handEdits_.breakBurst();
        return;
    }
    // Only what the hand touched counts: automation may move other parameters at the same time.
    inBurst_ = continues ? inBurst_ | touched : touched;
    const ParamValues now = currentValues();
    const auto differs = [&](const ParamValues& from) {
        for (std::size_t i = 0; i < kNumParams; ++i)
            if (inBurst_[i] && !juce::exactlyEqual(now.v[i], from.v[i])) return true;
        return false;
    };
    if (continues && burstHasStep_) {
        const juce::ScopedLock lock(stateLock_);
        if (undo_.empty() || differs(undo_.back().values)) return;
        undo_.pop_back();   // back where the burst began, for example a switch clicked twice
        burstHasStep_ = false;
        return;
    }
    burstHasStep_ = differs(beforeEdit_.values);
    if (burstHasStep_) pushUndo(beforeEdit_);
}

// Tells the host that there is something to save although no parameter moved.
void NefesProcessor::markProjectChanged() { updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); }

void NefesProcessor::setAdvancedView(bool advanced)
{
    if (advancedView_.exchange(advanced) != advanced) markProjectChanged();
}

void NefesProcessor::dismissKeyGuess()
{
    if (!keyGuessSettled_.exchange(true)) markProjectChanged();
}

void NefesProcessor::applyKeyGuess(const KeyGuess& guess)
{
    pushUndo();
    const ParamValues values = currentValues().with(P::tuneKey, static_cast<float>(guess.key))
                                              .with(P::tuneScale, static_cast<float>(guess.scale));
    {
        const juce::ScopedLock lock(stateLock_);
        message_ = juce::String::fromUTF8("Şarkının tonu değişti. Eskisi daha iyiyse Geri al.");
    }
    writeParameters(values);
    dismissKeyGuess();
}

AssistResult NefesProcessor::ask(const juce::String& text)
{
    VocalAnalysis analysis;
    {
        const juce::ScopedLock lock(stateLock_);
        analysis = analysis_;
    }
    const ParamValues before = currentValues();
    AssistResult result = interpret(text.toStdString(), before, analysis);
    if (!result.understood) {
        const juce::ScopedLock lock(stateLock_);
        message_ = utf8(result.messageTr);
        return result;
    }

    pushUndo();
    {
        const juce::ScopedLock lock(stateLock_);
        message_ = utf8(result.messageTr);
        if (!result.styleId.empty()) {
            styleId_ = utf8(result.styleId);
            styleValues_ = result.values;
        }
    }
    writeParameters(result.values);
    const bool choseKey = result.values.index(P::tuneKey) != before.index(P::tuneKey)
                       || result.values.index(P::tuneScale) != before.index(P::tuneScale);
    if (choseKey && keyGuess().ready) dismissKeyGuess();
    return result;
}

void NefesProcessor::applyStyle(const juce::String& styleId)
{
    const Style* style = findStyle(styleId.toStdString());
    if (style == nullptr) return;
    pushUndo();
    ParamValues values = keepCalibration(style->values, currentValues());
    {
        const juce::ScopedLock lock(stateLock_);
        if (analysis_.valid) values = fitStyle(values, analysis_).values;   // as a typed request does
        styleId_ = styleId;
        styleValues_ = values;
        message_ = juce::String::fromUTF8(style->descriptionTr);
    }
    writeParameters(values);
}

juce::String NefesProcessor::currentStyleId() const { const juce::ScopedLock lock(stateLock_); return styleId_; }
juce::String NefesProcessor::lastMessage() const { const juce::ScopedLock lock(stateLock_); return message_; }
bool NefesProcessor::canUndo() const { const juce::ScopedLock lock(stateLock_); return !undo_.empty(); }

bool NefesProcessor::isStyleEdited() const
{
    const ParamValues now = currentValues();
    const juce::ScopedLock lock(stateLock_);
    if (styleId_.isEmpty()) return false;
    for (const ParamInfo& p : kParams)
        if (!isCalibration(p.id) && !nearlyEqual(p.id, now.get(p.id), styleValues_.get(p.id))) return true;
    return false;
}

void NefesProcessor::undo()
{
    handEdits_.breakBurst();
    Snapshot last;
    {
        const juce::ScopedLock lock(stateLock_);
        if (undo_.empty()) return;
        last = std::move(undo_.back());
        undo_.pop_back();
    }
    restore(last);
}

void NefesProcessor::toggleSlot()
{
    handEdits_.breakBurst();
    const Snapshot now = capture();
    Snapshot next = now;   // B starts as a copy of A
    {
        const juce::ScopedLock lock(stateLock_);
        if (otherSlotUsed_) next = otherSlot_;
        otherSlot_ = now;
        otherSlotUsed_ = true;
        slotB_ = !slotB_;
        std::swap(undo_, otherUndo_);
    }
    restore(next);
}

// --- Listening ----------------------------------------------------------------

void NefesProcessor::startListening()
{
    chain_.analyzer().start();
    startTimer(kListenPollMs);
}

ListenState NefesProcessor::listenState() const
{
    switch (chain_.analyzer().state()) {
        case VocalAnalyzer::State::listening: return ListenState::listening;
        case VocalAnalyzer::State::done: {
            if (isTimerRunning()) return ListenState::listening;
            const juce::ScopedLock lock(stateLock_);
            return analysis_.valid ? ListenState::done : ListenState::tooQuiet;
        }
        case VocalAnalyzer::State::tooQuiet: return ListenState::tooQuiet;
        case VocalAnalyzer::State::idle: break;
    }
    return ListenState::idle;
}

void NefesProcessor::timerCallback()
{
    const auto state = chain_.analyzer().state();
    if (state == VocalAnalyzer::State::listening) return;
    stopTimer();
    if (state != VocalAnalyzer::State::done) return;

    const VocalAnalysis measured = chain_.analyzer().result();
    const AssistResult result = calibrate(currentValues(), measured);
    if (result.understood) pushUndo();
    {
        const juce::ScopedLock lock(stateLock_);
        analysis_ = measured;
        message_ = utf8(result.messageTr);
    }
    if (result.understood) writeParameters(result.values);
}

// --- State --------------------------------------------------------------------

juce::ValueTree NefesProcessor::toTree(const juce::Identifier& tag, const Snapshot& s)
{
    juce::ValueTree tree(tag), base(kBaseTag);
    tree.setProperty(kStyleProp, s.styleId, nullptr);
    tree.setProperty(kMessageProp, s.message, nullptr);
    for (const ParamInfo& p : kParams) {
        tree.setProperty(p.key, s.values.get(p.id), nullptr);
        base.setProperty(p.key, s.styleValues.get(p.id), nullptr);
    }
    tree.appendChild(base, nullptr);
    return tree;
}

NefesProcessor::Snapshot NefesProcessor::fromTree(const juce::ValueTree& tree)
{
    // The state comes from a file: unknown styles are dropped and every number is checked.
    const auto read = [](const juce::ValueTree& t) {
        ParamValues values = defaultValues();
        for (const ParamInfo& p : kParams) {
            const float v = static_cast<float>(t.getProperty(p.key, p.def));
            values = values.with(p.id, std::isfinite(v) ? v : p.def);
        }
        return values;
    };
    const juce::String id = tree.getProperty(kStyleProp).toString();
    return {read(tree), findStyle(id.toStdString()) != nullptr ? id : juce::String(),
            tree.getProperty(kMessageProp).toString().substring(0, 500), read(tree.getChildWithName(kBaseTag))};
}

void NefesProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    const Snapshot now = capture();
    juce::ValueTree state(kStateTag);
    state.appendChild(apvts_.copyState(), nullptr);
    state.appendChild(toTree(kSlotTag, now), nullptr);
    {
        const juce::ScopedLock lock(stateLock_);
        state.setProperty(kSlotBProp, slotB_.load(), nullptr);
        state.setProperty(kAdvancedProp, advancedView_.load(), nullptr);
        state.setProperty(kKeySettledProp, keyGuessSettled_.load(), nullptr);
        if (otherSlotUsed_) state.appendChild(toTree(kOtherSlotTag, otherSlot_), nullptr);
    }
    if (const auto xml = state.createXml()) copyXmlToBinary(*xml, destination);
}

void NefesProcessor::setStateInformation(const void* data, int size)
{
    const auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr || !xml->hasTagName(kStateTag)) return;
    const auto state = juce::ValueTree::fromXml(*xml);

    const auto parameters = state.getChildWithName(apvts_.state.getType());
    if (parameters.isValid()) apvts_.replaceState(parameters.createCopy());

    const Snapshot loaded = fromTree(state.getChildWithName(kSlotTag));
    const auto other = state.getChildWithName(kOtherSlotTag);
    const juce::ScopedLock lock(stateLock_);
    styleId_ = loaded.styleId;
    message_ = loaded.message;
    styleValues_ = loaded.styleValues;
    slotB_ = static_cast<bool>(state.getProperty(kSlotBProp, false));
    advancedView_ = static_cast<bool>(state.getProperty(kAdvancedProp, false));   // 0.1 did not have it: simple
    keyGuessSettled_ = static_cast<bool>(state.getProperty(kKeySettledProp, false));
    otherSlotUsed_ = other.isValid();
    otherSlot_ = otherSlotUsed_ ? fromTree(other) : Snapshot();
    undo_.clear();
    otherUndo_.clear();
    ++loads_;
    chain_.forgetKey();
}

juce::AudioProcessorEditor* NefesProcessor::createEditor() { return new NefesEditor(*this, *this); }

} // namespace nefes

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new nefes::NefesProcessor(); }
