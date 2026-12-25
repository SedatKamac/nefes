// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The text prompt with its reply, undo, A/B, "listen to my voice" and the change between the views.
#pragma once

#include "Buttons.h"

#include "plugin/UiBridge.h"

namespace nefes::ui {

class PromptBar : public juce::Component {
public:
    explicit PromptBar(UiBridge&);

    enum class Layout { oneRow, twoRows };
    void setLayout(Layout);
    static int heightOf(Layout);

    void refresh();   // once per UI frame

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    enum class Tone { hint, reply, problem };

    void paintReply(juce::Graphics&, juce::Rectangle<int>) const;
    void submit();
    void say(const juce::String&, Tone);
    void rotatePlaceholder();
    void showListenState(ListenState);

    UiBridge& bridge_;
    juce::TextEditor input_;
    ActionButton apply_, undo_;
    PairSwitch slot_;
    ActionButton listen_;
    PairSwitch view_;
    Layout layout_ = Layout::oneRow;

    juce::Rectangle<int> replyArea_;
    juce::String reply_, lastMessage_;
    Tone tone_ = Tone::hint;
    ListenState listenState_ = ListenState::idle;
    int framesToNextExample_ = 0;
    std::size_t example_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PromptBar)
};

} // namespace nefes::ui
