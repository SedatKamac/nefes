// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Finds out when the user changes something by hand. Every control of the window opens a change gesture on
// its parameter; automation does not, so no control has to report anything itself.
#pragma once

#include "dsp/Params.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <bitset>
#include <functional>
#include <optional>

namespace nefes {

class HandEdits final : private juce::AudioProcessorListener {
public:
    using Touched = std::bitset<kNumParams>;

    // `onEnd` hears which parameters were touched, and whether this continues the previous edit:
    // the next notch of the wheel or key press on the same control, soon after the last one.
    HandEdits(juce::AudioProcessor&, std::function<void()> onBegin, std::function<void(const Touched&, bool continues)> onEnd);
    ~HandEdits() override;

    void breakBurst() { last_.reset(); }   // something else happened in between

    // The plugin's own writes use gestures too; they are not hand edits.
    struct Pause {
        explicit Pause(HandEdits& h) : edits(h) { ++edits.paused_; }
        ~Pause() { --edits.paused_; }
        HandEdits& edits;
        JUCE_DECLARE_NON_COPYABLE(Pause)
    };

private:
    void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int index) override;
    void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int index) override;
    bool ignores(int index) const;

    juce::AudioProcessor& processor_;
    std::function<void()> onBegin_;
    std::function<void(const Touched&, bool)> onEnd_;

    int paused_ = 0, open_ = 0;     // gestures may be nested: a dial that also switches its module on
    int control_ = -1;              // the first parameter of the gesture stands for the control
    juce::uint32 began_ = 0;
    Touched touched_;
    struct Last { int control; juce::uint32 ended; };
    std::optional<Last> last_;      // only after an edit that can be continued

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HandEdits)
};

} // namespace nefes
