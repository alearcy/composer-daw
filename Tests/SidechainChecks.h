#pragma once
#include "ProjectSession.h"
#include "MainComponent.h"
#include "SidechainHeader.h"

namespace te = tracktion;

namespace composer
{
struct SidechainChecks
{
// Stereo main input plus two sidechain buses, stereo and mono, like a ducker with a key and an aux.
class SidechainEffect : public juce::AudioPluginInstance
{
public:
    SidechainEffect() : AudioPluginInstance(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withInput("Key", juce::AudioChannelSet::stereo(), true)
        .withInput("Aux", juce::AudioChannelSet::mono(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}
    const juce::String getName() const override { return "D58 sidechain effect"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    using AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}
    void fillInPluginDescription(juce::PluginDescription& d) const override
    {
        d.name = "D58 sidechain effect"; d.fileOrIdentifier = "/test/D58.vst3";
        d.uniqueId = 0xD58; d.deprecatedUid = 0xD58;
        d.pluginFormatName = "VST3"; d.isInstrument = false;
        d.numInputChannels = 5; d.numOutputChannels = 2;
    }
};

static te::Edit& liveEdit() { return *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0]; }

static te::AudioTrack* hiddenBus()
{
    for (auto* track : te::getAudioTracks(liveEdit()))
        if (sidechain::tagged(track->state)) return track;
    return nullptr;
}

static int hiddenBusCount()
{
    int count = 0;
    for (auto* track : te::getAudioTracks(liveEdit())) count += sidechain::tagged(track->state) ? 1 : 0;
    return count;
}

static te::AuxSendPlugin* feed(const juce::ValueTree& trackState)
{
    for (auto* track : te::getAudioTracks(liveEdit()))
        if (track->state == trackState)
            for (auto* plugin : track->pluginList)
                if (auto* send = dynamic_cast<te::AuxSendPlugin*>(plugin); send && sidechain::tagged(send->state))
                    return send;
    return nullptr;
}

static bool beforeFader(const juce::ValueTree& trackState, te::Plugin& plugin)
{
    for (auto* track : te::getAudioTracks(liveEdit()))
        if (track->state == trackState)
            return track->pluginList.state.indexOf(plugin.state) < track->pluginList.state.indexOf(track->getVolumePlugin()->state);
    return false;
}

static te::Plugin* pluginOf(const juce::ValueTree& state)
{
    for (auto* track : te::getAudioTracks(liveEdit()))
        for (auto* plugin : track->pluginList)
            if (plugin->state == state) return plugin;
    return nullptr;
}

static bool wired(const juce::ValueTree& state, int source, int destination)
{
    auto* plugin = pluginOf(state);
    for (int i = 0; plugin != nullptr && i < plugin->getNumWires(); ++i)
        if (auto* wire = plugin->getWire(i); wire->sourceChannelIndex == source && wire->destChannelIndex == destination)
            return true;
    return false;
}

template <typename Type>
static Type* findTitled(juce::Component& root, const juce::String& title)
{
    for (auto* child : root.getChildren())
    {
        if (auto* typed = dynamic_cast<Type*>(child); typed != nullptr && child->getTitle() == title) return typed;
        if (auto* nested = findTitled<Type>(*child, title)) return nested;
    }
    return nullptr;
}

// Installs the fixture on the live engine; returns the previous factory to restore.
static auto installEffect()
{
    auto& engine = *te::Engine::getEngines()[0];
    auto previous = engine.getPluginManager().createPluginInstance;
    engine.getPluginManager().createPluginInstance = [previous](const juce::PluginDescription& description, double rate,
                                                                int block, juce::String& error)
        -> std::unique_ptr<juce::AudioPluginInstance>
    {
        if (description.name == "D58 sidechain effect") return std::make_unique<SidechainEffect>();
        return previous ? previous(description, rate, block, error) : nullptr;
    };
    return previous;
}

static void runInterface(const juce::File& directory)
{
    MainComponent main(directory.getChildFile("SidechainUI"));
    main.setSize(1400, 900);
    auto& session = main.session;
    const auto previous = installEffect();
    juce::PluginDescription description;
    SidechainEffect().fillInPluginDescription(description);
    require(session.addTrack().wasOk(), "Interface fixture: a kick channel");
    const auto strings = session.trackIdentity(0), kick = session.trackIdentity(1);
    // D99: the window waits for a double-click only with "Open plugin on load" off.
    require(session.setOpenPluginOnLoad(false).wasOk(), "Interface fixture: plugin windows open on demand");
    require(session.loadEffect(description, strings).wasOk(), "Interface fixture: a ducker on the strings");
    const auto plugin = session.effectPluginState(0, strings);
    require(!main.commands.enabled(command::pluginSidechainSources) && !main.commands.enabled(command::pluginSidechainToggle),
        "The sidechain commands wait for a plugin window");
    {
        auto component = session.pluginWindowHeader(plugin);
        auto* header = dynamic_cast<SidechainHeader*>(component.get());
        require(header != nullptr && SidechainHeader::front() == header, "A sidechain-capable plugin gets the header bar");
        auto* selector = findTitled<juce::TextButton>(*header, "Sidechain sources");
        auto* power = findTitled<juce::Button>(*header, "Sidechain power");
        require(selector && power && selector->getButtonText() == "Sidechain: none" && !power->isEnabled(),
            "With no source the selector reads none and the power button waits");
        require(main.commands.enabled(command::pluginSidechainSources) && !main.commands.enabled(command::pluginSidechainToggle),
            "Sources can be chosen, nothing to toggle yet");
        require(session.setSidechainSource(plugin, kick, true).wasOk(), "Link the kick");
        header->setSize(400, 28);
        header->showSelector();
        juce::PopupMenu::dismissAllActiveMenus();
        require(main.commands.enabled(command::pluginSidechainToggle) && main.commands.invoke(command::pluginSidechainToggle)
            && !session.sidechainOn(plugin), "Plugin: Toggle sidechain turns the frontmost plugin's sidechain off");
        require(main.commands.invoke(command::pluginSidechainToggle) && session.sidechainOn(plugin), "And on");
        juce::MessageManager::getInstance()->runDispatchLoopUntil(300);
        require(selector->getButtonText() == "Sidechain: Track 2" && power->isEnabled() && power->getToggleState(),
            "The selector names the source and the power button is lit");
    }
    require(SidechainHeader::front() == nullptr && !main.commands.enabled(command::pluginSidechainToggle),
        "A closed plugin window leaves the commands unavailable");
    const auto names = main.commands.search("Sidechain");
    require(std::find(names.begin(), names.end(), command::pluginSidechainSources) != names.end()
        && std::find(names.begin(), names.end(), command::pluginSidechainToggle) != names.end(), "Both actions are in Commands search");

    session.setMixerSections(ProjectSession::mixerSectionsAll);
    require(main.commands.invoke(command::showMixer), "Open the mixer");
    main.refresh();
    auto* strip = main.mixer.stripFor(strings);
    auto* slot = strip ? findTitled<juce::TextButton>(*strip, "D58 sidechain effect") : nullptr;
    require(slot && static_cast<bool>(slot->getProperties()["composerSidechain"])
        && slot->getTooltip().contains("Sidechain from Track 2"), "The insert is outlined and names its source");
    require(session.setSidechainOn(plugin, false).wasOk(), "Sidechain off");
    main.refresh();
    strip = main.mixer.stripFor(strings);
    slot = strip ? findTitled<juce::TextButton>(*strip, "D58 sidechain effect") : nullptr;
    require(slot && !static_cast<bool>(slot->getProperties()["composerSidechain"]), "An off sidechain drops the outline");
    // D99: with "Open plugin on load" on (the default), a loaded effect shows its window at once.
    const int windows = juce::Desktop::getInstance().getNumComponents();
    require(session.setOpenPluginOnLoad(true).wasOk() && session.loadEffect(description, kick).wasOk()
            && juce::Desktop::getInstance().getNumComponents() == windows + 1, "D99 a loaded plugin opens its window");
    require(session.removeEffect(0, kick).wasOk() && juce::Desktop::getInstance().getNumComponents() == windows, "D99 removing it closes the window");
    te::Engine::getEngines()[0]->getPluginManager().createPluginInstance = previous;
}

static void runModel(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("Sidechain"));
    auto& engine = *te::Engine::getEngines()[0];
    const auto previousFactory = installEffect();
    juce::PluginDescription description;
    SidechainEffect().fillInPluginDescription(description);

    require(session.addTrack().wasOk() && session.addTrack().wasOk() && session.addTrack().wasOk(), "Create kick, piano and pad channels");
    const auto strings = session.trackIdentity(0), kick = session.trackIdentity(1), piano = session.trackIdentity(2),
               pad = session.trackIdentity(3);
    const auto channelCount = channelTracks(liveEdit()).size();
    const auto names = session.trackNames();
    require(session.loadEffect(description, strings).wasOk(), "Load a sidechain-capable effect on the strings");
    const auto ducker = [&] { return session.effectPluginState(0, strings); };
    require(session.canSidechain(ducker()), "The effect exposes a sidechain input");
    require(session.sidechainInputs(ducker()) == juce::StringArray { "Key", "Aux" }, "Sidechain inputs are listed by bus name");
    auto sources = session.sidechainSources(ducker());
    require(sources.size() == 4 && !sources[0].available && sources[1].available && !sources[1].linked,
        "Every MIDI channel but the plugin's own is an unlinked candidate");

    // ---- Two summed sources, pre and post fader ------------------------------
    require(session.setSidechainSource(ducker(), kick, true, true).wasOk(), "Link the kick pre-fader");
    require(session.setSidechainSource(ducker(), piano, true, false).wasOk(), "Link the piano post-fader");
    auto* bus = hiddenBus();
    require(hiddenBusCount() == 1 && bus != nullptr && bus->isMuted(false), "One muted hidden summing bus");
    require(pluginOf(ducker())->getSidechainSourceID() == bus->itemID, "The plugin's sidechain source is its bus");
    require(feed(kick) && feed(piano) && feed(kick)->getBusNumber() == feed(piano)->getBusNumber()
        && bus->pluginList.findFirstPluginOfType<te::AuxReturnPlugin>()->busNumber.get() == feed(kick)->getBusNumber(),
        "Both sources send into the bus's return");
    require(beforeFader(kick, *feed(kick)) && !beforeFader(piano, *feed(piano)), "Pre and post fader are send placement");
    require(wired(ducker(), 0, 0) && wired(ducker(), 1, 1) && wired(ducker(), 2, 2) && wired(ducker(), 3, 3),
        "The sum reaches the first sidechain input, the channel its main input");
    require(channelTracks(liveEdit()).size() == channelCount && session.trackNames() == names
        && session.musicalTrackCount() == channelCount - 1, "The hidden bus is no channel");
    const auto layout = session.mixerLayout();
    require(layout.bank.size() + layout.dock.size() == static_cast<size_t>(channelCount), "The mixer has no strip for the bus");
    require(session.sends(kick).empty(), "Sidechain feeds are not listed as sends");
    require(session.removeSend(kick, feed(kick)->getBusNumber()).wasOk() && feed(kick) != nullptr,
        "The sends API cannot remove a sidechain feed");
    require(session.effectSidechainSources(0, strings) == juce::StringArray { "Track 2", "Track 3" },
        "The insert names its active sources");

    // ---- Muted source keeps feeding -----------------------------------------
    auto& behaviour = engine.getEngineBehaviour();
    require(behaviour.shouldProcessAuxSendWhenTrackIsMuted(*feed(kick)), "A sidechain feed passes the source's mute");
    require(session.addFxTrack().wasOk(), "Create an FX return");
    const auto fx = session.fxBuses().front();
    require(session.setSend(kick, fx.bus, true, 0, false).wasOk(), "Kick also sends to the FX return");
    te::AuxSendPlugin* fxSend = nullptr;
    for (auto* track : channelTracks(liveEdit()))
        if (track->state == kick) fxSend = track->getAuxSendPlugin(fx.bus, te::AuxPosition::byBus);
    require(fxSend && !behaviour.shouldProcessAuxSendWhenTrackIsMuted(*fxSend), "An ordinary send stays muted with its track");
    for (auto* track : channelTracks(liveEdit()))
        if (track->state == kick) require(track->processAudioNodesWhileMuted(),
            "A sidechain source is processed while muted");
    require(session.fxBuses().front().bus != feed(kick)->getBusNumber(), "FX returns never reuse the sidechain bus number");

    // ---- Loops ---------------------------------------------------------------
    require(session.loadEffect(description, kick).wasOk(), "A second sidechain effect on the kick");
    const auto kickDucker = session.effectPluginState(0, kick);
    sources = session.sidechainSources(kickDucker);
    require(!sources[0].available && !sources[1].available && sources[2].available,
        "The strings already hear the kick, so they cannot feed it back");
    require(session.setSidechainSource(kickDucker, strings, true).failed() && feed(strings) == nullptr,
        "A loop is rejected before any change");
    require(session.removeEffect(0, kick).wasOk(), "Drop the kick's effect");

    // ---- Plugin on/off and source on/off --------------------------------------
    require(session.setSidechainOn(ducker(), false).wasOk() && !session.sidechainOn(ducker())
        && !pluginOf(ducker())->getSidechainSourceID().isValid() && hiddenBusCount() == 1 && feed(kick),
        "Off keeps the bus and the sends");
    require(session.effectSidechainSources(0, strings).isEmpty(), "An off sidechain shows no sources on the insert");
    require(session.undo() && session.sidechainOn(ducker()), "Off undoes");
    require(session.setSidechainOn(ducker(), false).wasOk() && session.setSidechainOn(ducker(), true).wasOk()
        && pluginOf(ducker())->getSidechainSourceID() == hiddenBus()->itemID, "On restores the bus as source");
    require(session.setSidechainSource(ducker(), kick, true, true, false).wasOk() && !feed(kick)->isEnabled()
        && feed(piano)->isEnabled(), "Source off bypasses only its own feed");
    require(session.effectSidechainSources(0, strings) == juce::StringArray { "Track 3" }, "The insert lists enabled sources");
    require(session.undo() && feed(kick)->isEnabled(), "Source off undoes");

    // ---- Input choice ----------------------------------------------------------
    require(session.setSidechainInput(ducker(), 1).wasOk() && session.sidechainInput(ducker()) == 1
        && wired(ducker(), 2, 4) && wired(ducker(), 3, 4) && !wired(ducker(), 2, 2) && wired(ducker(), 0, 0),
        "The second, mono input takes both halves of the sum");
    require(session.setSidechainInput(ducker(), 2).failed(), "A missing input is rejected");
    require(session.undo() && session.sidechainInput(ducker()) == 0 && wired(ducker(), 2, 2), "Input choice undoes");
    require(session.redo() && session.sidechainInput(ducker()) == 1, "Input choice redoes");

    // ---- Save and reopen ---------------------------------------------------------
    require(session.setSidechainSource(ducker(), piano, true, false, false).wasOk(), "Piano off before saving");
    const auto file = directory.getChildFile("Sidechain.composer");
    require(session.save(file).wasOk() && session.open(file).wasOk(), "Save and reopen");
    const auto reopenedStrings = session.trackIdentity(0), reopenedKick = session.trackIdentity(1),
               reopenedPiano = session.trackIdentity(2);
    const auto reopened = session.effectPluginState(0, reopenedStrings);
    require(hiddenBusCount() == 1 && session.sidechainOn(reopened) && session.sidechainInput(reopened) == 1
        && feed(reopenedKick) && beforeFader(reopenedKick, *feed(reopenedKick)) && !feed(reopenedPiano)->isEnabled()
        && pluginOf(reopened)->getSidechainSourceID() == hiddenBus()->itemID, "Links, toggles and input survive reopen");
    require(channelTracks(liveEdit()).size() == channelCount + 1 && session.trackName(session.trackIdentity(channelCount - 1)) == "FX 1",
        "The reopened channels exclude the bus; the first FX return is FX 1");

    // ---- Deletion ------------------------------------------------------------------
    const auto strings2 = reopenedStrings, kick2 = reopenedKick, piano2 = reopenedPiano;
    const auto plugin2 = [&] { return session.effectPluginState(0, strings2); };
    require(session.deleteTrack(piano2).wasOk() && hiddenBusCount() == 1 && feed(kick2), "Deleting one source keeps the others");
    require(session.undo() && feed(session.trackIdentity(2)) != nullptr, "Undo restores the deleted source's link");
    require(session.setSidechainSource(plugin2(), kick2, false).wasOk() && hiddenBusCount() == 1, "Unlink the kick");
    require(session.setSidechainSource(plugin2(), session.trackIdentity(2), false).wasOk() && hiddenBusCount() == 0
        && !pluginOf(plugin2())->getSidechainSourceID().isValid(), "Unlinking the last source removes the bus");
    require(session.undo() && hiddenBusCount() == 1 && session.sidechainOn(plugin2()), "Undo brings the bus back");
    require(session.removeEffect(0, strings2).wasOk() && hiddenBusCount() == 0 && feed(session.trackIdentity(2)) == nullptr,
        "Removing the plugin removes its bus and feeds");
    require(session.undo() && hiddenBusCount() == 1 && feed(session.trackIdentity(2)) != nullptr, "Undo restores the plugin's sidechain");
    require(session.clearSidechain(session.effectPluginState(0, strings2)).wasOk() && hiddenBusCount() == 0
        && feed(session.trackIdentity(2)) == nullptr, "None clears every source");
    require(session.undo() && session.deleteTrack(strings2).wasOk() && hiddenBusCount() == 0 && feed(session.trackIdentity(1)) == nullptr,
        "Deleting the host removes its sidechain");
    engine.getPluginManager().createPluginInstance = previousFactory;
}
static void run(const juce::File& directory)
{
    runModel(directory);
    runInterface(directory);
}

};
}
