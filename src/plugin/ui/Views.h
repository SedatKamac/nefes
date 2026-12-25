// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// The two faces of the plugin under the prompt: simple for everybody, advanced with every control.
#pragma once

#include "ChainPanel.h"
#include "IoPanel.h"
#include "SimpleDials.h"
#include "SimpleTunePanel.h"
#include "StyleList.h"
#include "TunePanel.h"

namespace nefes::ui {

class View : public juce::Component {
public:
    virtual void refresh(const Meters&) = 0;   // once per UI frame
};

class SimpleView : public View {
public:
    explicit SimpleView(UiBridge&);

    void refresh(const Meters&) override;
    void resized() override;

private:
    StyleList styles_;
    SimpleTunePanel tune_;
    SimpleDials dials_;
    IoPanel io_;
};

class AdvancedView : public View {
public:
    explicit AdvancedView(UiBridge&);

    void refresh(const Meters&) override;
    void resized() override;

private:
    StyleList styles_;
    TunePanel tune_;
    IoPanel io_;
    ChainPanel chain_;
};

} // namespace nefes::ui
