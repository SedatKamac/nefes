// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "HandEdits.h"
#include "UiBridge.h"
#include "dsp/Chain.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <vector>

namespace nefes {

class NefesProcessor final : public juce::AudioProcessor,
                             public UiBridge,
                             private juce::AudioProcessorValueTreeState::Listener,
                             private juce::AsyncUpdater,
                             private juce::Timer {
public:
    NefesProcessor();
    ~NefesProcessor() override;

    // juce::AudioProcessor
    void prepareToPlay(double sampleRate, int maxBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass_; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Nefes"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // UiBridge
    juce::AudioProcessorValueTreeState& parameters() override { return apvts_; }
    Meters meters() const override;
    KeyGuess keyGuess() const override { return chain_.tuner().keyGuess(); }
    bool isKeyGuessSettled() const override { return keyGuessSettled_; }
    void applyKeyGuess(const KeyGuess&) override;
    void dismissKeyGuess() override;
    AssistResult ask(const juce::String& text) override;
    void applyStyle(const juce::String& styleId) override;
    juce::String currentStyleId() const override;
    bool isStyleEdited() const override;
    juce::String lastMessage() const override;
    bool canUndo() const override;
    void undo() override;
    bool isSlotB() const override { return slotB_; }
    void toggleSlot() override;
    bool isAdvancedView() const override { return advancedView_; }
    void setAdvancedView(bool) override;
    void startListening() override;
    ListenState listenState() const override;
    float listenProgress() const override { return chain_.analyzer().progress(); }

private:
    // One complete setting: what undo, A/B and the "edited" mark work with.
    struct Snapshot {
        ParamValues values = defaultValues();
        juce::String styleId, message;
        ParamValues styleValues = defaultValues();   // as applied, before any knob was moved
    };

    static juce::ValueTree toTree(const juce::Identifier& tag, const Snapshot&);
    static Snapshot fromTree(const juce::ValueTree&);
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    ParamValues currentValues() const noexcept;
    Snapshot capture() const;
    void restore(const Snapshot&);
    void pushUndo();
    void pushUndo(Snapshot);
    void finishHandEdit(const HandEdits::Touched&, bool continues);
    void markProjectChanged();
    void writeParameters(const ParamValues&);
    void prepareChain();
    void process(juce::AudioBuffer<float>&, bool bypassed) noexcept;

    void parameterChanged(const juce::String& id, float value) override;
    void handleAsyncUpdate() override;   // latency-relevant choice changed
    void timerCallback() override;       // waits for the end of a measurement

    juce::AudioProcessorValueTreeState apvts_;
    std::array<std::atomic<float>*, kNumParams> raw_ {};
    juce::AudioParameterBool* bypass_ = nullptr;

    mutable Chain chain_;
    double sampleRate_ = 0.0;
    int maxBlock_ = 0;
    std::atomic<double> bpm_ {120.0};   // last known tempo, for the tail length

    // Hosts may load state from any thread.
    mutable juce::CriticalSection stateLock_;
    juce::String styleId_, message_;
    ParamValues styleValues_ = defaultValues();
    std::vector<Snapshot> undo_, otherUndo_;   // each slot has its own history
    Snapshot otherSlot_;
    std::atomic<bool> slotB_ {false};
    bool otherSlotUsed_ = false;
    std::atomic<bool> advancedView_ {false}, keyGuessSettled_ {false};   // of the project, not of a setting
    VocalAnalysis analysis_ {};

    std::atomic<int> loads_ {0};   // projects loaded so far
    int loadsBeforeEdit_ = 0;
    Snapshot beforeEdit_;          // when the current hand edit began
    bool burstHasStep_ = false;    // the top of undo_ belongs to the burst that is going on
    HandEdits::Touched inBurst_;   // everything it has moved so far
    HandEdits handEdits_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NefesProcessor)
};

} // namespace nefes
