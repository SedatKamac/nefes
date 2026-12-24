// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
#include "Theme.h"

#include "NefesFonts.h"

namespace nefes::ui {

Typefaces::Typefaces()
    : regular(juce::Typeface::createSystemTypefaceFor(NefesFonts::LiberationSansRegular_ttf, NefesFonts::LiberationSansRegular_ttfSize)),
      bold(juce::Typeface::createSystemTypefaceFor(NefesFonts::LiberationSansBold_ttf, NefesFonts::LiberationSansBold_ttfSize))
{
}

juce::Font font(float height, bool bold)
{
    const juce::SharedResourcePointer<Typefaces> typefaces;
    return juce::Font(juce::FontOptions(bold ? typefaces->bold : typefaces->regular).withHeight(height).withFallbackEnabled(false));
}

} // namespace nefes::ui
