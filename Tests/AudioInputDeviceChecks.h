#pragma once
#include "ProjectSession.h"
#include "AudioSettingsPanel.h"
#include "ComposerTheme.h"
#include <stdexcept>

namespace composer
{
// Unlike Tracktion's hosted device, this fixture honours sparse physical input
// enablement and counts the expensive driver discovery method.
struct SparseInputState
{
    juce::BigInteger active;
    int channelNameQueries = 0;
    juce::Array<int> buffers {128};
    int buffer = 128, failBuffer = -1;
    bool honourOpenMasks = false;
    juce::BigInteger outputActive {3};
    SparseInputState() { active.setBit(1); active.setBit(9); }
};
class SparseInputDevice final : public juce::AudioIODevice
{
public:
    explicit SparseInputDevice(SparseInputState& s) : AudioIODevice("Sparse inputs", "Hosted Device"), state(s) {}
    juce::StringArray getInputChannelNames() override
    {
        ++state.channelNameQueries;
        juce::StringArray names;
        for (int i = 1; i <= 24; ++i) names.add("Input " + juce::String(i));
        return names;
    }
    juce::StringArray getOutputChannelNames() override { return {"Output 1", "Output 2"}; }
    juce::Array<double> getAvailableSampleRates() override { return {48000}; }
    juce::Array<int> getAvailableBufferSizes() override { return state.buffers; }
    int getDefaultBufferSize() override { return state.buffer; }
    juce::String open(const juce::BigInteger& inputs, const juce::BigInteger& outputs, double, int size) override
    {
        if (size == state.failBuffer) return "Injected buffer failure";
        if (size > 0) state.buffer = size;
        if (state.honourOpenMasks) { state.active = inputs; state.outputActive = outputs; }
        opened = true; return {};
    }
    void close() override { opened = false; }
    bool isOpen() override { return opened; }
    void start(juce::AudioIODeviceCallback* c) override { callback = c; callback->audioDeviceAboutToStart(this); }
    void stop() override { if (callback) callback->audioDeviceStopped(); callback = nullptr; }
    bool isPlaying() override { return callback != nullptr; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return state.buffer; }
    double getCurrentSampleRate() override { return 48000; }
    int getCurrentBitDepth() override { return 32; }
    juce::BigInteger getActiveInputChannels() const override { return state.active; }
    juce::BigInteger getActiveOutputChannels() const override { return state.outputActive; }
    int getInputLatencyInSamples() override { return 0; }
    int getOutputLatencyInSamples() override { return 0; }
private:
    SparseInputState& state;
    bool opened = false;
    juce::AudioIODeviceCallback* callback = nullptr;
};
class SparseInputType final : public juce::AudioIODeviceType
{
public:
    explicit SparseInputType(SparseInputState& s) : AudioIODeviceType("Hosted Device"), state(s) {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames(bool) const override { return {"Sparse inputs"}; }
    int getDefaultDeviceIndex(bool) const override { return 0; }
    int getIndexOfDevice(juce::AudioIODevice*, bool) const override { return 0; }
    bool hasSeparateInputsAndOutputs() const override { return false; }
    juce::AudioIODevice* createDevice(const juce::String&, const juce::String&) override { return new SparseInputDevice(state); }
private:
    SparseInputState& state;
};
inline void checkSparseAudioInputs(const juce::File& directory)
{
    const auto check = [](bool ok, const char* message) { if (!ok) throw std::runtime_error(message); };
    SparseInputState state;
    ProjectSession session(directory.getChildFile("SparseInputs"));
    auto& devices = tracktion::Engine::getEngines()[0]->getDeviceManager();
    auto& manager = devices.deviceManager;
    manager.addAudioDeviceType(std::make_unique<SparseInputType>(state));
    manager.setCurrentAudioDeviceType("Hosted Device", true);
    check(session.initialisePlayback().wasOk(), "Initialise sparse device fixture");
    devices.setAllWaveInputsToNumChannels(2);
    devices.dispatchPendingUpdates();
    state.channelNameQueries = 0;
    const auto inputs = session.audioInputs();
    check(inputs.size() == 2 && inputs[0].name.startsWith("Mono: Input 2 ") && inputs[1].name.startsWith("Mono: Input 10 "),
        "Individually enabled physical inputs 2 and 10 remain selectable within stereo layout");
    check(state.active.countNumberOfSetBits() == 2 && !state.active[0] && !state.active[8],
        "Sparse discovery never opens disabled neighbour channels");
    check(state.channelNameQueries > 0, "Fixture observes initial discovery");
    check(session.addAudioTrack().wasOk(), "Sparse input audio track");
    check(session.setAudioInput(inputs[0].identifier).wasOk() && !session.audioMonitoring(),
        "Sparse input selection does not silently enable monitoring");
    check(session.setAudioMonitoring(true).wasOk(), "Sparse physical input can be explicitly monitored");
    manager.dispatchPendingMessages(); devices.dispatchPendingUpdates();
    session.updateMidiInputs();
    state.channelNameQueries = 0;
    for (int i = 0; i < 100; ++i)
    {
        session.updateMidiInputs();
        check(session.audioInputs() == inputs && session.audioInputName().contains("Input 2"), "Stable cached discovery during transport UI polling");
    }
    check(state.channelNameQueries == 0, "Steady UI polling makes zero driver channel-name queries");
    check(session.setAudioMonitoring(false).wasOk(), "Disable sparse monitoring");
    check(session.save(directory.getChildFile("SparseInputs.composer")).wasOk(), "Save before sparse device-only changes");
    state.active.clearBit(1);
    auto available = session.audioInputs();
    check(available.size() == 1 && available[0].name.contains("Input 10"), "Channel disable immediately invalidates cached discovery");
    check(session.audioInputName().startsWith("Unavailable:"), "Disabled saved mono source remains visible and unconnected");
    state.active.setBit(1);
    check(session.audioInputs() == inputs, "Re-enabled sparse physical input reappears");
    session.updateMidiInputs();
    check(!session.isModified(), "Sparse channel enablement changes do not dirty the saved project");
    state.channelNameQueries = 0;
    manager.sendSynchronousChangeMessage();
    check(session.audioInputs() == inputs && state.channelNameQueries > 0, "Device-change notification refreshes channel metadata even with unchanged masks");

    state.honourOpenMasks = true;
    auto setup = manager.getAudioDeviceSetup();
    setup.inputDeviceName = "Sparse inputs";
    setup.inputChannels = state.active; setup.useDefaultInputChannels = false;
    setup.outputChannels.clear(); setup.outputChannels.setBit(0); setup.useDefaultOutputChannels = false;
    check(manager.setAudioDeviceSetup(setup, true).isEmpty(), "Prepare independently sparse output enablement");
    session.updateMidiInputs();
    check(session.save(directory.getChildFile("SelectAllChannels.composer")).wasOk(), "Save before select-all device actions");
    const auto source = session.audioInputID();
    const auto midiSource = session.midiInputID();
    const auto canUndo = session.canUndo(), canRedo = session.canRedo();
    const bool monitoredBefore = session.monitoring(); // D67: the selected Auto track may monitor
    const auto selectInputsResult = session.selectAllAudioChannels(true);
    check(selectInputsResult.wasOk() && state.active.countNumberOfSetBits() == 24
        && state.outputActive.countNumberOfSetBits() == 1, "Select all inputs preserves output selection");
    check(session.selectAllAudioChannels(false).wasOk() && state.outputActive.countNumberOfSetBits() == 2
        && state.active.countNumberOfSetBits() == 24, "Select all outputs preserves input selection");
    check(!session.audioMonitoring() && session.monitoring() == monitoredBefore && !session.isRecording() && session.audioInputID() == source
        && session.midiInputID() == midiSource && !session.isModified() && session.canUndo() == canUndo && session.canRedo() == canRedo,
        "Select-all channel enablement preserves track routes, monitoring, recording and musical history");

    composer::style::LookAndFeel look;
    applyComposerLookAndFeel(look);
    AudioSettingsPanel panel(session.createAudioSettings());
    panel.setLookAndFeel(&look);
    panel.setHints("F8", "F9");
    int channelToggles = 0;
    juce::ToggleButton* firstInputToggle = nullptr;
    juce::ToggleButton* secondOutputToggle = nullptr;
    const auto inspect = [&](auto&& self, juce::Component& component) -> void
    {
        if (auto* toggle = dynamic_cast<juce::ToggleButton*>(&component))
        {
            ++channelToggles;
            if (toggle->getButtonText() == "Input 1") firstInputToggle = toggle;
            if (toggle->getButtonText() == "Output 2") secondOutputToggle = toggle;
        }
        for (auto* child : component.getChildren()) self(self, *child);
    };
    inspect(inspect, panel);
    check(channelToggles >= 26 && firstInputToggle, "Settings exposes native visual checkboxes for every input and output channel");
    {
        // A checked channel must render a visible tick on the field background; the tick uses the
        // shared accent so it stays readable in the one dark theme the app now has.
        firstInputToggle->setToggleState(true, juce::dontSendNotification);
        const auto tickImage = firstInputToggle->createComponentSnapshot(firstInputToggle->getLocalBounds().removeFromLeft(24));
        firstInputToggle->setToggleState(false, juce::dontSendNotification);
        const auto tickColour = palette::accent;
        bool visibleTick = false;
        for (int y = 0; y < tickImage.getHeight() && !visibleTick; ++y)
            for (int x = 0; x < tickImage.getWidth() && !visibleTick; ++x)
            {
                const auto pixel = tickImage.getPixelAt(x, y);
                visibleTick = std::abs((int) pixel.getRed() - (int) tickColour.getRed())
                            + std::abs((int) pixel.getGreen() - (int) tickColour.getGreen())
                            + std::abs((int) pixel.getBlue() - (int) tickColour.getBlue()) < 90;
            }
        check(visibleTick, "Checked channel checkbox renders a visible tick on the light list background");
    }
    check(panel.allInputs.getTooltip().contains("F8") && panel.allOutputs.getTooltip().contains("F9"), "Settings select-all tooltips reflect live bindings");
    firstInputToggle->setToggleState(false, juce::dontSendNotification);
    firstInputToggle->onClick();
    check(!state.active[0] && state.active.countNumberOfSetBits() == 23 && state.outputActive.countNumberOfSetBits() == 2,
        "Visual input checkbox changes only that physical input");
    panel.onSelectAll = [&](bool input) { check(session.selectAllAudioChannels(input).wasOk(), "Settings select-all button applies device action"); };
    panel.allInputs.onClick();
    check(state.active.countNumberOfSetBits() == 24, "Visible Select All Inputs button restores all input checkmarks");
    manager.dispatchPendingMessages();
    secondOutputToggle = nullptr;
    inspect(inspect, panel);
    check(secondOutputToggle != nullptr, "Settings exposes individual output checkbox");
    secondOutputToggle->setToggleState(false, juce::dontSendNotification);
    secondOutputToggle->onClick();
    check(!state.outputActive[1] && state.outputActive.countNumberOfSetBits() == 1 && state.active.countNumberOfSetBits() == 24,
        "Visual output checkbox changes only that physical output");
    panel.allOutputs.onClick();
    check(state.outputActive.countNumberOfSetBits() == 2, "Visible Select All Outputs button restores all outputs");
    manager.dispatchPendingMessages();
    for (const auto size : {juce::Point<int>(660, 600), juce::Point<int>(720, 720)})
    {
        panel.setSize(size.x, size.y);
        check(panel.getLocalBounds().contains(panel.allInputs.getBounds()) && panel.getLocalBounds().contains(panel.allOutputs.getBounds())
            && !panel.allInputs.getBounds().intersects(panel.allOutputs.getBounds()) && panel.viewport.getHeight() > 200,
            "Settings actions and scrollable channel area fit minimum and default sizes");
    }
    const auto image = panel.createComponentSnapshot(panel.getLocalBounds());
    auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("Composer-D24-Audio-Settings.png");
    file.deleteFile();
    auto output = file.createOutputStream();
    check(output && juce::PNGImageFormat().writeImageToStream(image, *output), "Render native settings regression artifact");
    panel.setLookAndFeel(nullptr);
}
}
