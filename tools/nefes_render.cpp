// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
//   nefes_render render in.wav out.wav ["text request"]   processes a file, latency removed
//   nefes_render shots in.wav out-dir                     screenshots of the editor while the file plays
//   nefes_render check                                    undo, A/B, project state, view choice, key guess, undo by hand, tail length
#include "assist/Interpreter.h"
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <vector>

namespace {
constexpr int kBlock = 512;
constexpr double kTailSeconds = 4.0;

struct Audio { juce::AudioBuffer<float> samples; double rate = 48000.0; };

bool load(const juce::File& file, Audio& out)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples == 0) {
        std::cerr << "Cannot read " << file.getFullPathName() << '\n';
        return false;
    }
    out.rate = reader->sampleRate;
    out.samples.setSize(2, static_cast<int>(reader->lengthInSamples));
    reader->read(&out.samples, 0, out.samples.getNumSamples(), 0, true, true);   // mono fills both sides
    return true;
}

bool save(const juce::File& file, const juce::AudioBuffer<float>& samples, double rate)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr) return false;
    juce::WavAudioFormat wav;
    const auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions()
        .withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer(samples, 0, samples.getNumSamples());
}

nefes::VocalAnalysis measure(const Audio& audio)
{
    nefes::VocalAnalyzer analyzer;
    analyzer.prepare(audio.rate);
    analyzer.start();
    analyzer.process(audio.samples.getReadPointer(0), audio.samples.getNumSamples());
    return analyzer.result();
}

void write(nefes::NefesProcessor& p, const nefes::ParamValues& values)
{
    for (const auto& i : nefes::kParams) {
        auto* parameter = p.parameters().getParameter(i.key);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(values.get(i.id)));
    }
}

int render(const juce::File& in, const juce::File& out, const juce::String& request)
{
    Audio audio;
    if (!load(in, audio)) return 1;
    nefes::NefesProcessor p;

    const auto analysis = measure(audio);
    auto values = nefes::defaultValues();
    if (analysis.valid) {
        const auto calibrated = nefes::calibrate(values, analysis);
        values = calibrated.values;
        std::cout << "voice " << analysis.loudnessDb << " dBFS, noise " << analysis.noiseFloorDb << " dBFS\n"
                  << calibrated.messageTr << '\n';
    }
    if (request.isNotEmpty()) {
        const auto result = nefes::interpret(request.toStdString(), values, analysis);
        std::cout << result.messageTr << '\n';
        if (!result.understood) return 2;
        values = result.values;
    }
    write(p, values);
    p.setPlayConfigDetails(2, 2, audio.rate, kBlock);
    p.prepareToPlay(audio.rate, kBlock);

    const int length = audio.samples.getNumSamples() + static_cast<int>(kTailSeconds * audio.rate);
    const int latency = p.getLatencySamples();
    juce::AudioBuffer<float> all(2, length + latency);
    all.clear();
    for (int c = 0; c < 2; ++c) all.copyFrom(c, 0, audio.samples, c, 0, audio.samples.getNumSamples());
    juce::MidiBuffer midi;
    for (int at = 0; at < all.getNumSamples(); at += kBlock) {
        const int n = juce::jmin(kBlock, all.getNumSamples() - at);
        juce::AudioBuffer<float> view(all.getArrayOfWritePointers(), 2, at, n);
        p.processBlock(view, midi);
    }
    const juce::AudioBuffer<float> aligned(all.getArrayOfWritePointers(), 2, latency, length);
    if (!save(out, aligned, audio.rate)) {
        std::cerr << "Cannot write " << out.getFullPathName() << '\n';
        return 1;
    }
    std::cout << "latency " << latency << " samples, wrote " << out.getFullPathName() << '\n';
    return 0;
}

int failures = 0;

void expect(bool ok, const char* what)
{
    std::cout << (ok ? "ok    " : "FAIL  ") << what << '\n';
    if (!ok) ++failures;
}

juce::MemoryBlock stateOf(nefes::NefesProcessor& p)
{
    juce::MemoryBlock state;
    p.getStateInformation(state);
    return state;
}

void load(nefes::NefesProcessor& p, const juce::MemoryBlock& state)
{
    p.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
}

// Version 0.1 wrote the same tree without the properties of the window.
juce::MemoryBlock asWrittenByOldVersion(const juce::MemoryBlock& state)
{
    const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    xml->removeAttribute("advancedView");
    xml->removeAttribute("keyGuessSettled");
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary(*xml, old);
    return old;
}

void checkView()
{
    nefes::NefesProcessor p;
    expect(!p.isAdvancedView(), "a new instance opens in the simple view");
    p.applyStyle("lofi");
    p.setAdvancedView(true);
    p.undo();
    expect(p.isAdvancedView() && !p.canUndo(), "undo leaves the view alone");
    p.toggleSlot();
    p.toggleSlot();
    expect(p.isAdvancedView(), "A/B leaves the view alone");
    for (auto* x : p.getParameters())
        if (x->getName(100).containsIgnoreCase("view")) expect(false, "the view is not a parameter");

    p.applyStyle("drill");
    const auto state = stateOf(p);
    nefes::NefesProcessor q;
    load(q, state);
    expect(q.isAdvancedView(), "the view survives saving and loading");

    load(q, asWrittenByOldVersion(state));
    bool same = q.currentStyleId() == "drill";
    for (const auto& i : nefes::kParams)
        same = same && juce::approximatelyEqual(p.parameters().getRawParameterValue(i.key)->load(), q.parameters().getRawParameterValue(i.key)->load());
    expect(!q.isAdvancedView() && !q.isKeyGuessSettled() && same, "a 0.1 project opens in the simple view with all its values");
}

void checkKeyGuess()
{
    const auto choice = [](nefes::NefesProcessor& p, const char* key) { return juce::roundToInt(p.parameters().getRawParameterValue(key)->load()); };
    nefes::NefesProcessor p;
    p.applyStyle("lofi");
    p.undo();
    p.applyKeyGuess({9, 2, 0.9f, true});
    expect(choice(p, "tuneKey") == 9 && choice(p, "tuneScale") == 2 && p.isKeyGuessSettled(), "a used guess sets key and scale");
    expect(p.canUndo(), "using a guess can be undone");
    p.undo();
    expect(choice(p, "tuneKey") == 0 && choice(p, "tuneScale") == 0 && !p.canUndo(), "in one step");
    expect(p.isKeyGuessSettled(), "and is not offered again after that");
    nefes::NefesProcessor q;
    load(q, stateOf(p));
    expect(q.isKeyGuessSettled(), "nor after loading the project");
}

template <typename T>
void collect(juce::Component& root, std::vector<T*>& found)
{
    for (auto* child : root.getChildren()) {
        if (auto* match = dynamic_cast<T*>(child)) found.push_back(match);
        collect(*child, found);
    }
}

template <typename T>
T& control(juce::Component& editor, const char* title)
{
    std::vector<T*> all;
    collect(editor, all);
    for (auto* c : all) if (c->getTitle() == juce::String::fromUTF8(title)) return *c;
    std::cerr << "No control " << title << '\n';
    std::exit(1);
}

juce::MouseEvent mouseAt(juce::Component& c, juce::Point<float> at, juce::Point<float> down)
{
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier,
            juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, down, now, 1, at != down};
}

// Press, move up by `pixels` in steps, release; as slow as a quick hand.
void drag(juce::Component& c, int pixels)
{
    const juce::Point<float> down(static_cast<float>(c.getWidth()) * 0.5f, 60.0f);
    c.mouseDown(mouseAt(c, down, down));
    for (int y = 0; y < pixels; y += 5) {
        juce::Thread::sleep(10);
        c.mouseDrag(mouseAt(c, down.translated(0.0f, static_cast<float>(-y - 5)), down));
    }
    c.mouseUp(mouseAt(c, down.translated(0.0f, static_cast<float>(-pixels)), down));
}

int undoAll(nefes::NefesProcessor& p)
{
    int steps = 0;
    for (; p.canUndo(); ++steps) p.undo();
    return steps;
}

// The controls of the real window, moved the way a hand moves them.
void checkHandUndo(bool advanced)
{
    using namespace nefes;
    std::cout << (advanced ? "      advanced view\n" : "      simple view\n");
    NefesProcessor p;
    p.setAdvancedView(advanced);
    const auto value = [&p](const char* key) { return p.parameters().getRawParameterValue(key)->load(); };
    const auto automate = [&p](const char* key, float v) { auto* x = p.parameters().getParameter(key); x->setValueNotifyingHost(x->convertTo0to1(v)); };
    automate("satOn", 0.0f);
    automate("tuneScale", 2.0f);
    expect(!p.canUndo(), "automation adds no step");
    NefesEditor window(p, p);

    auto& reverb = control<ui::Knob>(window, advanced ? "Reverb Mix" : "Reverb");
    const float mix = value("reverbMix");
    drag(reverb, 40);
    drag(reverb, 40);
    const float dragged = value("reverbMix");
    p.undo();
    const float once = value("reverbMix");
    expect(dragged > once && once > mix && p.canUndo(), "each drag is a step");
    p.undo();
    expect(juce::exactlyEqual(value("reverbMix"), mix) && !p.canUndo(), "and ends at the value before it");

    drag(reverb, 0);
    automate("delayMix", 33.0f);
    expect(!p.canUndo(), "a click that changes nothing adds no step");

    const juce::MouseWheelDetails notch {0.0f, 0.2f, false, false, false};
    for (int i = 0; i < 5; ++i) { reverb.mouseWheelMove(mouseAt(reverb, {}, {}), notch); juce::Thread::sleep(20); }
    for (int i = 0; i < 5; ++i) reverb.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    expect(undoAll(p) == 1 && juce::exactlyEqual(value("reverbMix"), mix), "a burst of wheel and arrows is one step");
    reverb.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    juce::Thread::sleep(750);
    reverb.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    expect(undoAll(p) == 2, "a pause starts a new one");
    reverb.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    control<ui::Knob>(window, advanced ? "Delay Mix" : "Delay").keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    expect(undoAll(p) == 2, "so does another control");

    auto& drive = control<ui::Knob>(window, advanced ? "Drive" : "Doygunluk");
    const float before = value("satDrive");
    drag(drive, 40);
    expect(value("satDrive") > before && (value("satOn") > 0.5f) != advanced, advanced ? "a dial of a module that is off moves" : "a dial of a module that is off wakes it");
    expect(undoAll(p) == 1 && juce::exactlyEqual(value("satDrive"), before) && value("satOn") < 0.5f, "which is one step");
    drive.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    drive.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    expect(undoAll(p) == 1 && value("satOn") < 0.5f, "with the arrows, too");

    auto& tune = control<ui::Toggle>(window, "Autotune");
    tune.setToggleState(true, juce::sendNotificationSync);
    expect(value("tuneOn") > 0.5f && p.canUndo(), "a switch is a step");
    tune.setToggleState(false, juce::sendNotificationSync);
    expect(value("tuneOn") < 0.5f && !p.canUndo(), "and none when it is switched straight back");

    control<ui::MenuChoice>(window, "Şarkının dizisi").select(1);
    expect(undoAll(p) == 1 && juce::roundToInt(value("tuneScale")) == 2, "a menu choice is a step");
    if (!advanced) {
        control<ui::StrengthSlider>(window, "Autotune sertliği").keyPressed(juce::KeyPress(juce::KeyPress::upKey));
        expect(value("tuneOn") > 0.5f && undoAll(p) == 1 && value("tuneOn") < 0.5f, "the autotune slider and the switch it turns on are one step");
    }

    {
        NefesEditor closing(p, p);
        auto& held = control<ui::Knob>(closing, advanced ? "Reverb Mix" : "Reverb");
        held.mouseDown(mouseAt(held, {40.0f, 60.0f}, {40.0f, 60.0f}));
        held.mouseDrag(mouseAt(held, {40.0f, 30.0f}, {40.0f, 60.0f}));
    }
    expect(undoAll(p) == 1, "a window closed in the middle of a drag leaves one step");
    drag(reverb, 40);
    expect(undoAll(p) == 1, "and later drags still count");

    juce::MemoryBlock project;
    p.getStateInformation(project);
    reverb.mouseDown(mouseAt(reverb, {40.0f, 60.0f}, {40.0f, 60.0f}));
    reverb.mouseDrag(mouseAt(reverb, {40.0f, 30.0f}, {40.0f, 60.0f}));
    p.setStateInformation(project.getData(), static_cast<int>(project.getSize()));
    reverb.mouseUp(mouseAt(reverb, {40.0f, 30.0f}, {40.0f, 60.0f}));
    expect(!p.canUndo(), "a project loaded during a drag has no step of the old one");

    p.applyStyle("lofi");
    p.ask("reverb azalt");
    expect(undoAll(p) == 2, "a style or a request is one step");
    reverb.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    p.applyStyle("drill");
    reverb.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    expect(undoAll(p) == 3, "and ends a burst");
}

int checkSession()
{
    const auto drive = [](nefes::NefesProcessor& p) { return p.parameters().getRawParameterValue("satDrive")->load(); };
    const auto setDrive = [](nefes::NefesProcessor& p, float v) {
        auto* parameter = p.parameters().getParameter("satDrive");
        parameter->setValueNotifyingHost(parameter->convertTo0to1(v));
    };
    const auto near = [](float a, float b) { return std::abs(a - b) < 0.05f; };

    nefes::NefesProcessor p;
    expect(!p.canUndo() && !p.isSlotB() && !p.isStyleEdited(), "starts clean");
    p.applyStyle("lofi");
    expect(p.currentStyleId() == "lofi" && !p.isStyleEdited(), "a fresh style is not marked as edited");
    setDrive(p, 77.0f);
    expect(p.isStyleEdited(), "a moved knob marks it as edited");
    p.applyStyle("podcast");
    p.undo();
    expect(p.currentStyleId() == "lofi" && near(drive(p), 77.0f) && p.isStyleEdited(), "undo brings back style and knobs");

    p.toggleSlot();
    expect(p.isSlotB() && near(drive(p), 77.0f) && !p.canUndo(), "B starts as a copy with its own history");
    p.applyStyle("drill");
    const float drill = drive(p);
    p.toggleSlot();
    expect(!p.isSlotB() && p.currentStyleId() == "lofi" && near(drive(p), 77.0f), "A is untouched by changes in B");

    nefes::NefesProcessor q;
    q.applyStyle("ballad");
    q.toggleSlot();
    load(q, stateOf(p));
    expect(!q.isSlotB() && !q.canUndo() && q.currentStyleId() == "lofi" && near(drive(q), 77.0f) && q.isStyleEdited(),
           "a loaded project replaces everything");
    q.toggleSlot();
    expect(q.currentStyleId() == "drill" && near(drive(q), drill), "B survives saving and loading");

    const auto before = p.ask("zxcv qwer");
    expect(!before.understood && near(drive(p), 77.0f), "a request it cannot read changes nothing");
    expect(p.getTailLengthSeconds() > 1.0 && p.getTailLengthSeconds() <= 60.0, "tail length is sensible");
    checkView();
    checkKeyGuess();
    checkHandUndo(false);
    checkHandUndo(true);
    return failures == 0 ? 0 : 1;
}

// The real plugin with a key guess that the photographer decides.
class StagedBridge final : public nefes::UiBridge {
public:
    explicit StagedBridge(nefes::NefesProcessor& p) : p_(p) {}
    nefes::KeyGuess guess;

    juce::AudioProcessorValueTreeState& parameters() override { return p_.parameters(); }
    nefes::Meters meters() const override { return p_.meters(); }
    nefes::KeyGuess keyGuess() const override { return guess; }
    bool isKeyGuessSettled() const override { return p_.isKeyGuessSettled(); }
    void applyKeyGuess(const nefes::KeyGuess& g) override { p_.applyKeyGuess(g); }
    void dismissKeyGuess() override { p_.dismissKeyGuess(); }
    nefes::AssistResult ask(const juce::String& text) override { return p_.ask(text); }
    void applyStyle(const juce::String& id) override { p_.applyStyle(id); }
    juce::String currentStyleId() const override { return p_.currentStyleId(); }
    bool isStyleEdited() const override { return p_.isStyleEdited(); }
    juce::String lastMessage() const override { return p_.lastMessage(); }
    bool canUndo() const override { return p_.canUndo(); }
    void undo() override { p_.undo(); }
    bool isSlotB() const override { return p_.isSlotB(); }
    void toggleSlot() override { p_.toggleSlot(); }
    bool isAdvancedView() const override { return p_.isAdvancedView(); }
    void setAdvancedView(bool a) override { p_.setAdvancedView(a); }
    void startListening() override { p_.startListening(); }
    nefes::ListenState listenState() const override { return p_.listenState(); }
    float listenProgress() const override { return p_.listenProgress(); }

private:
    nefes::NefesProcessor& p_;
};

// Plays the file in real time and walks through the states worth looking at.
class Photographer : private juce::Timer {
public:
    Photographer(Audio audio, juce::File folder) : audio_(std::move(audio)), folder_(std::move(folder))
    {
        folder_.createDirectory();
        processor_.setPlayConfigDetails(2, 2, audio_.rate, kBlock);
        processor_.prepareToPlay(audio_.rate, kBlock);
        openEditor();
        startTimerHz(30);
    }

private:
    struct Step { int frames; const char* name; std::function<void()> then; };

    void openEditor()
    {
        editor_ = std::make_unique<nefes::NefesEditor>(processor_, bridge_);
        editor_->setVisible(true);
        editor_->addToDesktop(0);
    }

    // As in a host that never changes its window.
    void moveIntoFixedHost()
    {
        editor_ = nullptr;
        processor_.setAdvancedView(false);
        editor_ = std::make_unique<nefes::NefesEditor>(processor_, bridge_);
        host_.setSize(editor_->getWidth(), editor_->getHeight());
        host_.addAndMakeVisible(*editor_);
        host_.setVisible(true);
        host_.addToDesktop(0);
        processor_.setAdvancedView(true);
    }

    void timerCallback() override
    {
        const int n = static_cast<int>(audio_.rate / 30.0);
        juce::AudioBuffer<float> block(2, n);
        for (int i = 0; i < n; ++i, position_ = (position_ + 1) % audio_.samples.getNumSamples())
            for (int c = 0; c < 2; ++c) block.setSample(c, i, playing_ ? audio_.samples.getSample(c, position_) : 0.0f);
        juce::MidiBuffer midi;
        processor_.processBlock(block, midi);

        if (++frame_ < steps_[step_].frames) return;
        shoot(steps_[step_].name);
        steps_[step_].then();
        frame_ = 0;
        if (++step_ == steps_.size()) {
            stopTimer();
            juce::MessageManager::getInstance()->stopDispatchLoop();
        }
    }

    void shoot(const juce::String& name)
    {
        juce::Component& subject = editor_->getParentComponent() != nullptr ? host_ : static_cast<juce::Component&>(*editor_);
        const auto image = subject.createComponentSnapshot(subject.getLocalBounds());
        const auto file = folder_.getChildFile(name + ".png");
        file.deleteFile();
        juce::FileOutputStream stream(file);
        if (!stream.openedOk() || !juce::PNGImageFormat().writeImageToStream(image, stream))
            std::cerr << "Cannot write " << file.getFullPathName() << '\n';
    }

    template <typename T>
    std::vector<T*> visible()
    {
        std::vector<T*> all, shown;
        collect(*editor_, all);
        for (auto* c : all) if (c->isShowing()) shown.push_back(c);
        return shown;
    }

    // Types into the prompt and presses Enter, as a person does.
    void type(const char* text)
    {
        const auto fields = visible<juce::TextEditor>();
        if (fields.empty()) return;
        fields.front()->setText(juce::String::fromUTF8(text), true);
        if (fields.front()->onReturnKey) fields.front()->onReturnKey();
    }

    void click(const char* title)
    {
        for (auto* b : visible<juce::Button>())
            if (b->getTitle() == juce::String::fromUTF8(title)) { b->triggerClick(); return; }
        std::cerr << "No button " << title << '\n';
    }

    // A key press on the control with this title.
    template <typename T>
    void press(const char* title, int key)
    {
        for (auto* c : visible<T>())
            if (c->getTitle() == juce::String::fromUTF8(title)) { c->keyPressed(juce::KeyPress(key)); return; }
        std::cerr << "No control " << title << '\n';
    }

    // Walks through the controls as Tab does; each needs a name and an explanation.
    void auditKeyboard()
    {
        auto* view = visible<nefes::ui::MainView>().front();
        for (auto* c : view->createKeyboardFocusTraverser()->getAllComponents(view)) {
            if (!c->isShowing() || !c->getWantsKeyboardFocus()) continue;
            auto* tip = dynamic_cast<juce::TooltipClient*>(c);
            const bool explained = c->getHelpText().isNotEmpty() || (tip != nullptr && tip->getTooltip().isNotEmpty()) || dynamic_cast<juce::ListBox*>(c) != nullptr;
            std::cout << (c->getTitle().isNotEmpty() && explained ? "tab   " : "FAIL  ") << c->getTitle() << "  " << c->getWidth() << " x " << c->getHeight() << '\n';
        }
    }

    // Shows the focus ring on this control, as after pressing Tab.
    template <typename T>
    void focus(const char* title)
    {
        std::vector<nefes::ui::Canvas*> canvas;
        collect(*editor_, canvas);
        canvas.front()->keyPressed(juce::KeyPress(juce::KeyPress::tabKey));
        for (auto* c : visible<T>())
            if (c->getTitle() == juce::String::fromUTF8(title)) c->grabKeyboardFocus();
    }

    void set(const char* key, float value)
    {
        auto* parameter = processor_.parameters().getParameter(key);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    }

    void size(double scale)
    {
        const auto design = nefes::ui::MainView::designSize(processor_.isAdvancedView());
        editor_->setSize(juce::roundToInt(design.x * scale), juce::roundToInt(design.y * scale));
    }

    // The staged guess is unknown to the processor, which would settle it by itself.
    void ask(const char* text)
    {
        processor_.ask(juce::String::fromUTF8(text));
        processor_.dismissKeyGuess();
    }

    Audio audio_;
    juce::File folder_;
    nefes::NefesProcessor processor_;
    StagedBridge bridge_ {processor_};
    juce::Component host_;
    std::unique_ptr<juce::AudioProcessorEditor> editor_;
    int position_ = 0, frame_ = 0;
    std::size_t step_ = 0;
    bool playing_ = false;
    std::vector<Step> steps_ {
        {20, "s01-idle", [this] { auditKeyboard(); playing_ = true; processor_.applyStyle("melodic-rap"); }},
        {90, "s02-style-chosen", [] {}},
        {100, "s03-asks-for-key", [this] { focus<nefes::ui::Knob>("Doygunluk"); bridge_.guess = {9, 2, 0.9f, true}; }},
        {60, "s04-key-offered", [this] { click("Kullan"); }},
        {180, "s05-key-used", [this] { ask("bana travis scott gibi vokal yap, C# minör"); }},
        {60, "s06-long-reply", [this] { for (auto* k : {"delayOn", "satOn", "eqOn", "reverbOn"}) set(k, 0.0f); }},
        {20, "s07-modules-off", [this] { press<nefes::ui::Knob>("Reverb", juce::KeyPress::upKey); }},
        {20, "s08-dial-woke-reverb", [this] { set("satOn", 1); set("eqOn", 1); set("delayOn", 1); set("tuneOn", 0); processor_.startListening(); }},
        {60, "s09-listening-tune-off", [this] { type("asdf qwerty"); }},
        {8, "s10-not-understood", [] {}},
        {260, "s10b-measured", [this] { set("tuneOn", 1); processor_.applyStyle("melodic-rap"); set("tuneScale", 4); set("tuneKey", 1); set("eqAirGain", -12); set("tuneSpeed", 400); }},
        {30, "s11-longest-texts", [this] { press<nefes::ui::MenuChoice>("Şarkının tonu", juce::KeyPress::returnKey); }},
        {3, "s12-key-menu", [this] { juce::PopupMenu::dismissAllActiveMenus(); size(0.7); }},
        {15, "s13-small", [this] { size(2.0); }},
        {15, "s14-large", [this] { size(1.0); ask("bana travis scott gibi vokal yap, C# minör"); click("Görünüm"); }},
        {150, "a01-advanced", [this] { auditKeyboard(); click("Reverb ayrıntıları"); set("tuneScale", 0); }},
        {20, "a02-asks-for-key", [this] { set("tuneScale", 2); size(0.7); }},
        {15, "a03-small", [this] { size(1.0); click("Saturation ayrıntıları"); }},
        {30, "a05-saturation", [this] { size(2.0); }},
        {15, "a04-large", [this] { size(0.8); click("Görünüm"); }},
        {30, "s15-back-at-80", [this] { moveIntoFixedHost(); }},
        {40, "f01-host-keeps-its-window", [this] { processor_.setAdvancedView(false); }},
        {40, "f02-and-back", [] {}},
    };
};
}

int main(int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add(juce::String::fromUTF8(argv[i]));
    const auto path = [&](int i) { return juce::File::getCurrentWorkingDirectory().getChildFile(args[i]); };

    if (args.size() >= 3 && args[0] == "render") return render(path(1), path(2), args[3]);
    if (args.size() == 1 && args[0] == "check") return checkSession();
    if (args.size() == 3 && args[0] == "shots") {
        Audio audio;
        if (!load(path(1), audio)) return 1;
        Photographer photographer(std::move(audio), path(2));
        juce::MessageManager::getInstance()->runDispatchLoop();
        return 0;
    }
    std::cerr << "nefes_render render in.wav out.wav [\"request\"]\nnefes_render shots in.wav out-dir\nnefes_render check\n";
    return 1;
}
