// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Eight seconds of sung pitch (coral) against corrected pitch (turquoise), over the note
// lanes of the chosen scale. The filled gap between the lines is the work of the autotune.
#pragma once

#include "Theme.h"

#include "plugin/UiBridge.h"

#include <array>

namespace nefes::ui {

class PitchDisplay : public juce::Component, public juce::SettableTooltipClient {
public:
    struct Setup {
        int key = 0, scale = 0;
        float referenceHz = 440.0f;
        float transpose = 0.0f;   // semitones; the display shows the notes before it
        bool tuneOn = false;
        bool operator==(const Setup&) const = default;
    };

    PitchDisplay();

    void hideCents() { showsCents_ = false; }     // for people who do not think in cents
    void refresh(const Meters&, const Setup&);   // once per UI frame

    void paint(juce::Graphics&) override;

private:
    static constexpr int kPoints = 240;           // 8 s at 30 Hz
    struct Point { float sung = 0.0f, corrected = 0.0f; };   // MIDI notes, 0 = no voice

    const Point& at(int age) const;               // 0 = newest
    juce::Rectangle<int> plotArea() const;        // the voice and nothing else
    float xFor(int age) const;
    float yFor(float note) const;
    bool followVoice(float note);                 // true if the visible range moved
    struct NoteSpan { int low, high; };
    NoteSpan visibleNotes() const;
    void paintLanes(juce::Graphics&) const;
    void paintKeys(juce::Graphics&) const;
    void paintVoice(juce::Graphics&) const;
    void paintLegend(juce::Graphics&) const;
    void paintEmpty(juce::Graphics&) const;

    std::array<Point, kPoints> history_ {};
    int newest_ = 0;
    int voicedInHistory_ = 0;
    Setup setup_;
    float centre_ = 57.0f;                        // note in the middle of the display
    float goal_ = 57.0f;
    int targetNote_ = -1;
    bool showsCents_ = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PitchDisplay)
};

} // namespace nefes::ui
