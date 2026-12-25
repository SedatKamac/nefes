// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// One row about the song's key. It asks for the key while autotune is on without one, and offers the key
// heard in the singing when that differs from the chosen one. It never changes the key by itself.
#pragma once

#include "Buttons.h"

#include "plugin/UiBridge.h"

namespace nefes::ui {

class KeyNotice : public juce::Component {
public:
    // The simple wording has no Major/Minor buttons and no "Chromatic".
    enum class Wording { simple, full };

    KeyNotice(UiBridge&, Wording);

    void refresh(bool tuneOn, int key, int scale);   // once per UI frame
    bool asksForKey() const { return mode_ == Mode::question; }
    void userChoseKey();                             // that settles an open offer

    std::function<void()> onShowOrHide;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    enum class Mode { hidden, question, offer };

    Mode wantedMode(bool tuneOn, int key, int scale, const KeyGuess&) const;
    void show(Mode, const KeyGuess&);
    void close();
    juce::String text() const;

    UiBridge& bridge_;
    const Wording wording_;
    ActionButton major_, minor_, keep_, use_;
    CloseButton close_;
    Mode mode_ = Mode::hidden;
    KeyGuess offered_;
    bool questionClosed_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KeyNotice)
};

} // namespace nefes::ui
