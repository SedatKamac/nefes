// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Design tokens. Every colour, size and font of the UI comes from here.
// The meaning of each colour is described in docs/design/UI.md.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace nefes::ui {

// String literals in the UI are UTF-8 Turkish.
inline juce::String tr(const char* utf8) { return juce::String::fromUTF8(utf8); }

namespace colour {
inline const juce::Colour ground    {0xff12191f};
inline const juce::Colour plane     {0xff1a242c};
inline const juce::Colour raised    {0xff25323c};
inline const juce::Colour hover     {0xff31414d};
inline const juce::Colour line      {0xff3a4a55};
inline const juce::Colour track     {0xff465965};
inline const juce::Colour text      {0xfff3f0e6};
inline const juce::Colour soft      {0xffaebbc2};
inline const juce::Colour paper     {0xffeae4d3};
inline const juce::Colour ink       {0xff172027};
inline const juce::Colour inkSoft   {0xff56616a};   // placeholder on paper, 5:1
inline const juce::Colour saffron   {0xfff2bc4b};
inline const juce::Colour coral     {0xffff8b6a};
inline const juce::Colour turquoise {0xff4fd1c1};
inline const juce::Colour cobalt    {0xff86adff};
inline const juce::Colour alarm     {0xffff6464};
}

namespace size {
inline constexpr int simpleWidth = 840, simpleHeight = 610;
inline constexpr int advancedWidth = 1088, advancedHeight = 660;
inline constexpr int margin = 12;
inline constexpr float corner = 4.0f;

inline constexpr float wordmark = 23.0f, prompt = 17.0f, section = 15.0f, body = 13.0f, label = 12.0f, axis = 11.0f;
}

// The fonts come with the plugin. Looking them up in the system, or asking it for fallback glyphs, makes Wine
// open every installed font again and again until the window no longer paints. Look keeps them loaded.
struct Typefaces {
    Typefaces();
    const juce::Typeface::Ptr regular, bold;
};

juce::Font font(float height, bool bold = false);

inline void drawText(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, juce::Colour colour,
                     float height, juce::Justification where = juce::Justification::centredLeft, bool bold = false)
{
    g.setColour(colour);
    g.setFont(font(height, bold));
    g.drawFittedText(text, area, where, 1, 0.8f);
}

// Holds the whole UI at its design size; MainView scales it. Menus open inside it.
// It also remembers whether the user moves around with Tab, so that mouse users never see
// focus rings.
class Canvas : public juce::Component {
public:
    Canvas() { addMouseListener(this, true); }
    ~Canvas() override { removeMouseListener(this); }

    bool isKeyboardInUse() const { return keyboardInUse_; }

    void mouseDown(const juce::MouseEvent&) override { setKeyboardInUse(false); }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key.isKeyCode(juce::KeyPress::tabKey)) setKeyboardInUse(true);
        return false;   // only watching: Tab still moves the focus
    }

private:
    void setKeyboardInUse(bool inUse)
    {
        if (keyboardInUse_ == inUse) return;
        keyboardInUse_ = inUse;
        repaint();
    }

    bool keyboardInUse_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Canvas)
};

inline bool showsFocus(const juce::Component& c)
{
    const auto* canvas = c.findParentComponentOfClass<Canvas>();
    return canvas != nullptr && canvas->isKeyboardInUse() && c.hasKeyboardFocus(false);
}

// Keyboard focus is always shown the same way.
inline void drawFocusRing(juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour(colour::paper);
    g.drawRoundedRectangle(area.reduced(1.0f), size::corner, 1.5f);
}

} // namespace nefes::ui
