// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Everything the editor may ask of the plugin. The processor implements it, so
// the UI never touches the sound engine directly. Message thread only.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "assist/Interpreter.h"
#include "assist/Styles.h"
#include "dsp/KeyFinder.h"

namespace nefes {

struct Meters {
    float inputDb = -100.0f, outputDb = -100.0f;        // peak, dBFS
    float gateDb = 0.0f, deessDb = 0.0f, compDb = 0.0f, limiterDb = 0.0f; // gain reduction, positive
    float detectedHz = 0.0f, targetHz = 0.0f;           // 0 = unvoiced
    float correctionCents = 0.0f;
};

enum class ListenState { idle, listening, done, tooQuiet };

class UiBridge {
public:
    virtual ~UiBridge() = default;

    // Parameter IDs are the `key` strings of dsp/Params.h, values are in real units.
    virtual juce::AudioProcessorValueTreeState& parameters() = 0;
    virtual Meters meters() const = 0;
    virtual KeyGuess keyGuess() const = 0;              // from the singing so far; offer it only when ready

    // The offer is settled for this project once it was accepted, declined, or the user chose a key while it was open.
    virtual bool isKeyGuessSettled() const = 0;
    virtual void applyKeyGuess(const KeyGuess&) = 0;    // sets key and scale as one undoable step
    virtual void dismissKeyGuess() = 0;

    // Text request, for example "daha karanlık, C# minör". Applies the result as one undoable step.
    virtual AssistResult ask(const juce::String& text) = 0;
    virtual void applyStyle(const juce::String& styleId) = 0;
    virtual juce::String currentStyleId() const = 0;    // empty if no style was applied
    virtual bool isStyleEdited() const = 0;             // true once a knob differs from the applied style
    virtual juce::String lastMessage() const = 0;

    virtual bool canUndo() const = 0;
    virtual void undo() = 0;

    // A/B comparison of two complete settings.
    virtual bool isSlotB() const = 0;
    virtual void toggleSlot() = 0;

    // Which face the window shows. Saved with the project; not a parameter, not part of undo or A/B.
    virtual bool isAdvancedView() const = 0;
    virtual void setAdvancedView(bool) = 0;

    // Measures the dry vocal for a few seconds, then sets input level and gate.
    virtual void startListening() = 0;
    virtual ListenState listenState() const = 0;
    virtual float listenProgress() const = 0;           // 0..1, only counts while a voice is heard
};

} // namespace nefes
