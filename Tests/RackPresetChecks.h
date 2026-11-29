#pragma once
#include "ProjectSession.h"
#include "RackModulatorNodes.h"
#include "PresetLibrary.h"
#include "MainComponent.h"

namespace te = tracktion;

// D59.5: rack presets through a file, templates, Empty nodes, missing plugins, the library on disk.
namespace composer
{
// A stereo effect that passes audio and keeps a text state, so a preset can prove it carries plugin state.
class PresetTestEffect : public juce::AudioPluginInstance
{
public:
    PresetTestEffect() : AudioPluginInstance(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}
    const juce::String getName() const override { return "D59.5 test effect"; }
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
    void getStateInformation(juce::MemoryBlock& block) override { block.replaceAll(text.toRawUTF8(), text.getNumBytesAsUTF8()); }
    void setStateInformation(const void* data, int size) override { text = juce::String::fromUTF8(static_cast<const char*>(data), size); }
    void fillInPluginDescription(juce::PluginDescription& d) const override
    {
        d.name = "D59.5 test effect"; d.fileOrIdentifier = "/test/D595.vst3";
        d.uniqueId = 0xD595; d.deprecatedUid = 0xD595;
        d.pluginFormatName = "VST3"; d.isInstrument = false;
        d.numInputChannels = 2; d.numOutputChannels = 2;
    }
    juce::String text { "untouched" };
};

struct RackPresetChecks
{
using Cable = ProjectSession::RackCable;

static te::Edit& liveEdit() { return *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0]; }

static const ProjectSession::RackNode* nodeOfType(const ProjectSession::Rack& rack, const juce::String& type, int nth = 0)
{
    for (auto& n : rack.nodes) if (n.type == type && nth-- == 0) return &n;
    return nullptr;
}

static const ProjectSession::RackNode* nodeNamed(const ProjectSession::Rack& rack, const juce::String& name)
{
    for (auto& n : rack.nodes) if (n.name == name) return &n;
    return nullptr;
}

static bool hasCable(const ProjectSession::Rack& rack, const Cable& cable)
{
    return std::find(rack.cables.begin(), rack.cables.end(), cable) != rack.cables.end();
}

static PresetTestEffect* effectIn(const juce::String& rackID, const juce::String& nodeID)
{
    auto type = liveEdit().getRackList().getRackTypeForID(te::EditItemID::fromString(rackID));
    if (type == nullptr) return nullptr;
    for (auto* p : type->getPlugins())
        if (p->itemID.toString() == nodeID)
            if (auto* external = dynamic_cast<te::ExternalPlugin*>(p))
                return dynamic_cast<PresetTestEffect*>(external->getAudioPluginInstance());
    return nullptr;
}

static void hostTestEffect(bool available)
{
    auto& manager = te::Engine::getEngines()[0]->getPluginManager();
    // Tracktion calls the hook unchecked: "unavailable" is a hook that finds nothing, never an empty one.
    manager.createPluginInstance = [available](const juce::PluginDescription& d, double, int, juce::String&) -> std::unique_ptr<juce::AudioPluginInstance>
    {
        if (available && d.name == "D59.5 test effect") return std::make_unique<PresetTestEffect>();
        return {};
    };
}

static juce::PluginDescription testEffect()
{
    juce::PluginDescription d;
    PresetTestEffect().fillInPluginDescription(d);
    return d;
}

static void runLibrary(const juce::File& directory)
{
    namespace lib = presetLibrary;
    const auto root = directory.getChildFile("RackLibrary");
    require(lib::categories(root).isEmpty(), "D59.5 library: none before first use");
    require(lib::newCategory(root, "Strings").wasOk() && lib::newCategory(root, "Dynamics").wasOk(), "D59.5 library: two categories");
    require(lib::newCategory(root, "Strings").failed(), "D59.5 library: a category name is unique");
    require(lib::categories(root) == juce::StringArray { "Dynamics", "Strings" }, "D59.5 library: categories are folders, sorted");
    juce::ValueTree preset(ProjectSession::rackPresetType);
    preset.setProperty("kind", "instrument", nullptr);
    preset.appendChild(juce::ValueTree("RACK"), nullptr);
    require(lib::save(root, "Strings", "Strings Hi Layer", preset).wasOk(), "D59.5 library: save a preset");
    auto listed = lib::presets(root, "Strings");
    require(listed.size() == 1 && listed[0].name == "Strings Hi Layer" && listed[0].instrument
        && listed[0].file == root.getChildFile("Strings/Strings Hi Layer.composerrack"), "D59.5 library: one .composerrack file, read as an instrument");
    require(lib::freeName(root, "Strings", "Strings Hi Layer") == "Strings Hi Layer 2" && lib::freeName(root, "Strings", "Legato Swell") == "Legato Swell",
        "D59.5 library: Keep both picks the next free name");
    require(lib::save(root, "Strings", lib::freeName(root, "Strings", "Strings Hi Layer"), preset).wasOk()
        && lib::presets(root, "Strings").size() == 2, "D59.5 library: Keep both writes a second file");
    require(lib::save(root, "Strings", "Strings Hi Layer", preset).wasOk() && lib::presets(root, "Strings").size() == 2,
        "D59.5 library: Overwrite replaces the file in place");
    require(lib::load(listed[0].file).hasType(ProjectSession::rackPresetType), "D59.5 library: the file reads back as a preset");
    require(lib::movePreset(listed[0].file, root, "Dynamics", "Brass Tamer").wasOk()
        && lib::presets(root, "Dynamics").size() == 1 && lib::presets(root, "Strings").size() == 1, "D59.5 library: move and rename a preset");
    require(lib::movePreset(lib::presets(root, "Strings")[0].file, root, "Dynamics", "Brass Tamer").failed(), "D59.5 library: a move never overwrites");
    require(lib::renameCategory(root, "Dynamics", "Mix utilities").wasOk() && lib::categories(root) == juce::StringArray { "Mix utilities", "Strings" },
        "D59.5 library: rename a category");
    require(lib::save(root, "Reverbs and Space", "Legato Room", juce::ValueTree()).failed(), "D59.5 library: nothing to save, nothing written");
    require(lib::save(root, "Strings", "M/S Strings", preset).wasOk() && lib::presets(root, "Strings").front().name == "M/S Strings"
        && lib::fileFor(root, "Strings", "M/S Strings").getFileName() == "M:S Strings.composerrack", "D59.5 library: a slash in a name is kept as the Finder shows it");
    require(lib::save(root, "", "Legato Room", preset).failed() && lib::save(root, "Strings", "  ", preset).failed(),
        "D59.5 library: a preset needs a name and a category");
}

static void runPresets(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("RackPresets"));
    hostTestEffect(true);
    require(session.addTrack().wasOk(), "D59.5: a second track");
    const auto first = session.trackIdentity(0), second = session.trackIdentity(1);

    // ---- A rack with everything a preset carries ---------------------------------
    require(session.addRack(first).wasOk(), "D59.5: a rack to save");
    const auto id = session.racks(first).front().id;
    require(session.renameRack(id, "Glue Bus Gentle").wasOk(), "D59.5: name the rack");
    require(session.addRackNode(id, rackNode::gainType, { 0.3f, 0.4f }).wasOk() && session.addRackPlugin(id, testEffect(), { 0.6f, 0.4f }).wasOk()
        && session.addRackNode(id, rackNode::lfoType, { 0.3f, 0.8f }).wasOk(), "D59.5: a Gain, a plugin and an LFO");
    auto rack = *session.rack(id);
    const auto gain = nodeOfType(rack, rackNode::gainType)->id, lfo = nodeOfType(rack, rackNode::lfoType)->id;
    const auto pluginNode = nodeNamed(rack, "D59.5 test effect");
    require(pluginNode != nullptr && effectIn(id, pluginNode->id) != nullptr, "D59.5: the test effect is hosted");
    effectIn(id, pluginNode->id)->text = "Brass at -3 dB, slow attack";
    const auto plugin = pluginNode->id;
    require(session.disconnectRack(id, { { ProjectSession::rackInput, 1, ProjectSession::rackOutput, 1 } }).wasOk()
        && session.connectRack(id, { ProjectSession::rackInput, 1, gain, 0 }).wasOk() && session.connectRack(id, { gain, 0, plugin, 0 }).wasOk()
        && session.connectRack(id, { plugin, 0, ProjectSession::rackOutput, 1 }).wasOk(), "D59.5: In → Gain → plugin → Out");
    const auto macro = session.macros(id).front().id;
    require(session.mapMacro(id, macro, gain, "gain").wasOk() && session.setMacroPinned(id, macro, true).wasOk(), "D59.5: a pinned macro on the gain");
    require(session.modulate(id, lfo, gain, "pan").wasOk(), "D59.5: the LFO modulates the gain's pan");
    require(session.storeSnapshot(id, false).wasOk(), "D59.5: snapshot A");
    require(session.setRackNodesFolded(id, { lfo }, true).wasOk(), "D59.5: a folded node");
    rack = *session.rack(id);

    // ---- Through a file --------------------------------------------------------------
    const auto root = directory.getChildFile("PresetLibrary");
    require(presetLibrary::save(root, "Dynamics", "Glue Bus Gentle", session.rackPreset(id)).wasOk(), "D59.5: save the rack as a preset");
    const auto file = presetLibrary::fileFor(root, "Dynamics", "Glue Bus Gentle");
    const auto loaded = presetLibrary::load(file);
    require(!ProjectSession::presetIsInstrument(loaded) && !presetLibrary::presets(root, "Dynamics").front().instrument, "D59.5: an insert rack saves as an effect preset");
    juce::String copyID;
    require(session.loadRackPreset(second, loaded, {}, false, &copyID).wasOk() && copyID.isNotEmpty() && copyID != id, "D59.5: load it on another track");
    const auto copy = *session.rack(copyID);
    require(copy.name == "Glue Bus Gentle" && copy.slotName == "INSERT 1" && copy.nodes.size() == rack.nodes.size() && copy.cables.size() == rack.cables.size(),
        "D59.5: name, slot, nodes and cables come back");
    const auto copyGain = nodeOfType(copy, rackNode::gainType), copyLfo = nodeOfType(copy, rackNode::lfoType);
    const auto copyPlugin = nodeNamed(copy, "D59.5 test effect");
    require(copyGain && copyLfo && copyPlugin && copyGain->id != gain && copyGain->position == nodeOfType(rack, rackNode::gainType)->position
        && copyLfo->folded, "D59.5: new IDs, same positions, fold state kept");
    require(hasCable(copy, { ProjectSession::rackInput, 1, copyGain->id, 0 }) && hasCable(copy, { copyGain->id, 0, copyPlugin->id, 0 })
        && hasCable(copy, { copyPlugin->id, 0, ProjectSession::rackOutput, 1 }), "D59.5: the cables join the new nodes");
    require(effectIn(copyID, copyPlugin->id) != nullptr && effectIn(copyID, copyPlugin->id)->text == "Brass at -3 dB, slow attack",
        "D59.5: the plugin's own state travels with the preset");
    const auto macros = session.macros(copyID);
    require(macros.size() == session.macros(id).size() && macros.front().pinned && macros.front().mappings.size() == 1
        && macros.front().mappings.front().node == copyGain->id, "D59.5: the macro, its pin and its mapping follow the new gain");
    const auto mods = session.modulations(copyID);
    require(mods.size() == 1 && mods.front().source == copyLfo->id && mods.front().node == copyGain->id, "D59.5: the mod cable joins the new LFO and gain");
    require(session.snapshots(copyID).storedA && !session.snapshots(copyID).storedB, "D59.5: snapshot A comes back");
    require(session.loadRackPreset(second, loaded).wasOk() && session.racks(second).size() == 2 && session.racks(second).back().slotName == "INSERT 2",
        "D59.5: the same preset loads twice, the second at the end of the chain");
    require(session.undo() && session.racks(second).size() == 1, "D59.5: one load is one undo step");
    require(session.redo() && session.racks(second).size() == 2 && session.undo(), "D59.5: redo brings it back");

    // ---- Empty rack filled by a template --------------------------------------------
    require(session.addRack(second).wasOk(), "D59.5: New rack adds an empty rack");
    const auto emptyRack = session.racks(second).back().id;
    require(session.rackIsEmpty(emptyRack) && !session.rackIsEmpty(copyID), "D59.5: an empty rack reads as empty");
    juce::String filled;
    const auto multiband = ProjectSession::rackTemplate(ProjectSession::rackTemplates()[0]);
    require(session.loadRackPreset(second, multiband, emptyRack, false, &filled).wasOk() && session.racks(second).size() == 2
        && !session.rack(emptyRack) && session.racks(second).back().id == filled && session.racks(second).back().slotName == "INSERT 2",
        "D59.5: a template dropped on an empty rack takes its place");
    require(session.loadRackPreset(second, multiband, copyID).failed(), "D59.5: a rack with nodes is not filled");
    require(session.undo() && session.rack(emptyRack) && session.racks(second).size() == 2, "D59.5: undo brings the empty rack back");
    require(session.redo(), "D59.5: redo fills it again");

    // ---- Templates ---------------------------------------------------------------------
    const auto bands = *session.rack(filled);
    require(bands.name == "Multiband Comp 3" && nodeOfType(bands, rackNode::crossoverType) && nodeOfType(bands, rackNode::emptyType, 2)
        && nodeOfType(bands, rackNode::emptyType, 0)->caption == "Low" && nodeOfType(bands, rackNode::emptyType, 2)->caption == "High",
        "D59.5: the multiband template has a Crossover and three captioned Empty nodes");
    const auto split = nodeOfType(bands, rackNode::crossoverType)->id;
    const auto low = nodeOfType(bands, rackNode::emptyType, 0)->id, mid = nodeOfType(bands, rackNode::emptyType, 1)->id;
    require(hasCable(bands, { split, 0, low, 1 }) && hasCable(bands, { split, 1, mid, 1 }) && hasCable(bands, { low, 1, ProjectSession::rackOutput, 1 }),
        "D59.5: each band feeds its Empty node, which feeds Out");
    for (const auto& name : ProjectSession::rackTemplates())
    {
        const auto preset = ProjectSession::rackTemplate(name);
        require(preset.hasType(ProjectSession::rackPresetType) && ProjectSession::presetIsInstrument(preset) == (name == "Strings layer"),
            ("D59.5: every template is a preset of its kind: " + name).toRawUTF8());
    }

    // ---- Empty node replaced and taken by a plugin node ---------------------------------
    require(session.replaceRackNode(filled, low, testEffect()).wasOk(), "D59.5: a plugin replaces the Low Empty node");
    auto replaced = *session.rack(filled);
    const auto lowPlugin = nodeNamed(replaced, "D59.5 test effect");
    require(lowPlugin != nullptr && !nodeOfType(replaced, rackNode::emptyType, 2) && lowPlugin->position == nodeOfType(bands, rackNode::emptyType, 0)->position
        && hasCable(replaced, { split, 0, lowPlugin->id, 0 }) && hasCable(replaced, { lowPlugin->id, 0, ProjectSession::rackOutput, 1 }),
        "D59.5: it keeps the Empty's place and cables");
    require(session.undo() && nodeOfType(*session.rack(filled), rackNode::emptyType, 2) != nullptr, "D59.5: one undo brings the Empty back");
    require(session.replaceRackNode(filled, split, testEffect()).failed(), "D59.5: only Empty and missing nodes are replaced");
    require(session.addRackPlugin(filled, testEffect(), { 0.9f, 0.9f }).wasOk(), "D59.5: a free plugin node");
    const auto free = nodeNamed(*session.rack(filled), "D59.5 test effect")->id;
    require(session.placeOnEmptyNode(filled, mid, free).wasOk(), "D59.5: drop the plugin node on the Mid Empty");
    auto placed = *session.rack(filled);
    require(!nodeOfType(placed, rackNode::emptyType, 2) && nodeNamed(placed, "D59.5 test effect")->position == nodeOfType(bands, rackNode::emptyType, 1)->position
        && hasCable(placed, { split, 1, free, 0 }) && hasCable(placed, { free, 0, ProjectSession::rackOutput, 1 }), "D59.5: it moves there and takes the cables");
    require(session.placeOnEmptyNode(filled, split, free).failed(), "D59.5: a plugin node only lands on an Empty node");
    require(session.undo() && nodeOfType(*session.rack(filled), rackNode::emptyType, 2) != nullptr, "D59.5: one undo step");

    // ---- Instrument presets and the Plugin slot -----------------------------------------
    const auto layer = ProjectSession::rackTemplate("Strings layer");
    juce::String strings;
    require(session.loadRackPreset(first, layer, {}, false, &strings).wasOk() && session.instrumentRack(first) == strings, "D59.5: an instrument preset fills the Plugin slot");
    const auto stringsRack = *session.rack(strings);
    require(stringsRack.instrument && stringsRack.slotName == "PLUGIN" && nodeOfType(stringsRack, rackNode::emptyType, 2)
        && nodeOfType(stringsRack, rackNode::emptyType, 2)->caption == "Cellos"
        && hasCable(stringsRack, { ProjectSession::rackInput, 0, nodeOfType(stringsRack, rackNode::emptyType, 1)->id, 0 })
        && hasCable(stringsRack, { nodeOfType(stringsRack, rackNode::emptyType, 1)->id, 1, ProjectSession::rackOutput, 1 }),
        "D59.5: three Empty instrument nodes take MIDI from In and are summed at Out");
    const auto saved = session.rackPreset(strings);
    require(ProjectSession::presetIsInstrument(saved), "D59.5: an instrument rack saves as an instrument preset");
    require(session.loadRackPreset(first, saved).failed() && session.instrumentRack(first) == strings, "D59.5: an occupied Plugin slot is not replaced unasked");
    juce::String again;
    require(session.loadRackPreset(first, saved, {}, true, &again).wasOk() && session.instrumentRack(first) == again && !session.rack(strings),
        "D59.5: asked, the preset replaces the instrument");
    require(session.undo() && session.instrumentRack(first) == strings, "D59.5: one undo restores the old instrument");
    require(session.loadRackPreset(first, multiband, strings).failed(), "D59.5: an effect preset never fills the Plugin slot");

    // ---- Missing plugin -------------------------------------------------------------------
    hostTestEffect(false);
    juce::String missingRack;
    require(session.loadRackPreset(first, loaded, {}, false, &missingRack).wasOk(), "D59.5: a preset loads with its plugin missing");
    const auto absent = *session.rack(missingRack);
    const auto missing = nodeNamed(absent, "D59.5 test effect");
    require(missing != nullptr && missing->missing && missing->inputs.size() == 1 && missing->outputs.size() == 1, "D59.5: the missing node keeps a stereo pin each way");
    require(absent.cables.size() == rack.cables.size() && hasCable(absent, { missing->id, 0, ProjectSession::rackOutput, 1 }),
        "D59.5: and its cables");
    hostTestEffect(true);
    require(session.replaceRackNode(missingRack, missing->id, testEffect()).wasOk(), "D59.5: Replace the missing plugin");
    const auto fixed = *session.rack(missingRack);
    const auto replacement = nodeNamed(fixed, "D59.5 test effect");
    require(replacement && !replacement->missing && replacement->position == missing->position && fixed.cables.size() == absent.cables.size()
        && effectIn(missingRack, replacement->id)->text == "untouched", "D59.5: the replacement keeps place and cables; the old state goes");

    // ---- Save and reopen keep Empty nodes and captions ------------------------------------
    const auto document = directory.getChildFile("RackPresets.composer");
    require(session.save(document).wasOk() && session.open(document).wasOk(), "D59.5: save and reopen");
    const auto reopened = session.racks(session.trackIdentity(1));
    require(reopened.size() == 2 && nodeOfType(reopened.back(), rackNode::emptyType, 0)->caption == "Low", "D59.5: Empty nodes and captions are saved");
    hostTestEffect(false);
}

// Renders track 0 through its chain; the source is stereo noise with L and R differing.
static juce::AudioBuffer<float> render(const juce::File& directory, const juce::String& name)
{
    auto& edit = liveEdit();
    const auto file = directory.getChildFile(name);
    file.deleteFile();
    require(te::Renderer::renderToFile(edit, file, false), "D59.5 render: render the edit");
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    require(reader != nullptr, "D59.5 render: read the render back");
    juce::AudioBuffer<float> buffer(2, static_cast<int>(reader->lengthInSamples));
    reader->read(&buffer, 0, buffer.getNumSamples(), 0, true, true);
    return buffer;
}

static float rmsDb(const juce::AudioBuffer<float>& buffer, int channel)
{
    return juce::Decibels::gainToDecibels(buffer.getRMSLevel(channel, 0, buffer.getNumSamples()), -200.0f);
}

static float errorDb(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int channel)
{
    juce::AudioBuffer<float> error(a);
    error.addFrom(channel, 0, b, channel, 0, std::min(a.getNumSamples(), b.getNumSamples()), -1.0f);
    return rmsDb(error, channel) - rmsDb(b, channel);
}

static void runRender(const juce::File& directory)
{
    const auto source = directory.getChildFile("PresetSource.wav");
    {
        juce::WavAudioFormat wav;
        source.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(new juce::FileOutputStream(source), 44100, 2, 24, {}, 0));
        require(writer != nullptr, "D59.5 render: write a stereo source");
        juce::AudioBuffer<float> buffer(2, 44100);
        juce::Random random(59);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < buffer.getNumSamples(); ++i) buffer.setSample(c, i, (random.nextFloat() * 2.0f - 1.0f) * (c == 0 ? 0.25f : 0.1f));
        writer->writeFromAudioSampleBuffer(buffer, 0, buffer.getNumSamples());
    }
    ProjectSession session(directory.getChildFile("PresetRender"));
    auto* track = te::getAudioTracks(liveEdit())[0];
    require(track->insertWaveClip("source", source, { { {}, te::TimePosition::fromSeconds(1.0) }, {} }, false) != nullptr, "D59.5 render: a clip");
    const auto identity = session.trackIdentity(0);
    const auto dry = render(directory, "PresetDry.wav");
    const auto through = [&](const juce::String& name)
    {
        juce::String id;
        require(session.loadRackPreset(identity, ProjectSession::rackTemplate(name), {}, false, &id).wasOk(), ("D59.5 render: load " + name).toRawUTF8());
        auto wet = render(directory, "Preset" + juce::String(name.hashCode()) + ".wav");
        require(session.undo(), ("D59.5 render: unload " + name).toRawUTF8());
        return wet;
    };
    const auto ms = through("M/S EQ");
    require(errorDb(ms, dry, 0) < -90 && errorDb(ms, dry, 1) < -90, "D59.5 render: M/S EQ with Empty nodes nulls against dry");
    // The Linkwitz-Riley bands sum to an allpass: the level holds, the phase turns.
    const auto bands = through(ProjectSession::rackTemplates()[0]);
    require(std::abs(rmsDb(bands, 0) - rmsDb(dry, 0)) < 0.2f && std::abs(rmsDb(bands, 1) - rmsDb(dry, 1)) < 0.2f,
        "D59.5 render: the multiband template keeps the level with Empty bands");
    // Equal-power Mix at 50 %: an Empty wet branch equals the dry one, so the sum is +3 dB.
    const auto parallel = through("Parallel compression");
    require(std::abs(rmsDb(parallel, 0) - rmsDb(dry, 0) - 3.01f) < 0.1f, "D59.5 render: parallel compression sums dry and an Empty wet branch");
    // A missing plugin passes audio.
    hostTestEffect(true);
    require(session.addRack(identity).wasOk(), "D59.5 render: a rack for the plugin");
    const auto id = session.racks(identity).back().id;
    require(session.addRackPlugin(id, testEffect(), { 0.5f, 0.5f }).wasOk(), "D59.5 render: the test effect");
    const auto plugin = nodeNamed(*session.rack(id), "D59.5 test effect")->id;
    require(session.disconnectRack(id, { { ProjectSession::rackInput, 1, ProjectSession::rackOutput, 1 } }).wasOk()
        && session.connectRack(id, { ProjectSession::rackInput, 1, plugin, 0 }).wasOk()
        && session.connectRack(id, { plugin, 0, ProjectSession::rackOutput, 1 }).wasOk(), "D59.5 render: In → plugin → Out");
    const auto preset = session.rackPreset(id);
    for (int i = 0; i < 10 && !session.racks(identity).empty(); ++i) session.undo();
    require(session.racks(identity).empty(), "D59.5 render: back to dry");
    hostTestEffect(false);
    require(session.loadRackPreset(identity, preset).wasOk(), "D59.5 render: the preset with its plugin missing");
    const auto absent = render(directory, "PresetMissing.wav");
    require(errorDb(absent, dry, 0) < -90 && errorDb(absent, dry, 1) < -90, "D59.5 render: a missing plugin passes the audio");
}


static juce::AlertWindow* modalAlert()
{
    // The alert opens through posted messages; a slow machine needs more than one short pump.
    for (int i = 0; i < 100; ++i)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
        if (auto* alert = dynamic_cast<juce::AlertWindow*>(juce::Component::getCurrentlyModalComponent())) return alert;
    }
    return nullptr;
}

static void answer(juce::AlertWindow* window, int code)
{
    require(window != nullptr, "D59.5 UI: a dialog is open");
    window->exitModalState(code);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
}

static int rowNamed(PresetList& browser, const juce::String& name)
{
    for (int i = 0; i < static_cast<int>(browser.rows().size()); ++i) if (browser.rows()[static_cast<size_t>(i)].name == name) return i;
    return -1;
}

static void runUi(const juce::File& directory)
{
    MainComponent main(directory.getChildFile("PresetUI"));
    main.setSize(1600, 1000);
    auto& session = main.session;
    const auto root = directory.getChildFile("UILibrary");
    session.setRackLibraryRoot(root);
    require(session.selectTrack(0), "D59.5 UI: select the first track");
    main.refresh();
    require(main.commands.invoke(command::showFxRacks), "D59.5 UI: the FX Racks tab");
    auto& editor = main.rackEditor;
    // D94: the rack browser is the Browser's Racks segment, in the right dock; the old command opens it.
    require(main.commands.invoke(command::rackShowBrowser) && main.browser.isVisible() && main.browser.segment() == Browser::racks
        && main.browser.getWidth() == 248, "D94: Show rack browser opens the Browser on Racks, 248 px wide");
    auto& browser = main.browser.rackPresets();
    browser.rescan();
    require(browser.isVisible(), "D94: the Racks list shows");
    const auto& rows = browser.rows();
    require(rows.size() == 6 && rows[0].name == "TEMPLATES" && rows[1].kind == PresetList::Row::Kind::templ && rows[4].name == "Strings layer"
        && rows[4].instrument && rows[5].name == "MY RACKS", "D59.5 UI: four templates above an empty My Racks");
    require(main.commands.invoke(command::rackShowBrowser) && !main.browser.isVisible(), "D94: the same command closes it again");
    require(main.commands.invoke(command::browserRacks) && main.browser.isVisible(), "D94: Browser: Racks opens it");

    // ---- Insert from the browser -----------------------------------------------------------
    const auto track = session.selectedTrackIdentity();
    browser.insertRow(rowNamed(browser, "M/S EQ"));
    auto racks = session.racks(track);
    require(racks.size() == 1 && racks[0].name == "M/S EQ" && editor.focusedRack() == racks[0].id, "D59.5 UI: Return or double-click inserts the template and focuses it");
    require(main.commands.invoke(command::newRack) && session.rackIsEmpty(editor.focusedRack()), "D59.5 UI: New rack adds an empty rack at once");
    const auto blank = editor.focusedRack();
    editor.insertPreset(ProjectSession::rackTemplate("Parallel compression"), "Parallel compression", blank);
    racks = session.racks(track);
    require(racks.size() == 2 && racks[1].name == "Parallel Comp" && !session.rack(blank), "D59.5 UI: a template dropped on the empty rack fills it");
    browser.insertRow(rowNamed(browser, "Strings layer"));
    require(session.instrumentRack(track).isNotEmpty() && !editor.presetQuestionOpen(), "D59.5 UI: an instrument template takes the free Plugin slot");
    browser.insertRow(rowNamed(browser, "Strings layer"));
    require(editor.presetQuestionOpen(), "D59.5 UI: on a taken Plugin slot it asks first");
    answer(modalAlert(), 0);
    require(!editor.presetQuestionOpen() && session.racks(track).size() == 3, "D59.5 UI: Cancel leaves the slot as it was");

    // ---- Save as preset: the dialog, a new category, a name taken ----------------------------
    editor.focusRack(racks[0].id);
    require(main.commands.invoke(command::rackSavePreset) && editor.savingPreset(), "D59.5 UI: Save rack as preset opens its dialog");
    auto* dialog = modalAlert();
    require(dialog != nullptr && dialog->getTextEditorContents("name") == "M/S EQ" && dialog->getComboBoxComponent("category")->getNumItems() == 1,
        "D59.5 UI: it offers the rack's name and New category… on an empty library");
    answer(dialog, 1);
    auto* naming = modalAlert();
    require(naming != nullptr && naming->getTextEditor("category") != nullptr, "D59.5 UI: New category… asks for its name");
    naming->getTextEditor("category")->setText("Mix utilities");
    answer(naming, 1);
    require(presetLibrary::fileFor(root, "Mix utilities", "M/S EQ").existsAsFile() && rowNamed(browser, "Mix utilities") >= 0 && rowNamed(browser, "M/S EQ") >= 0,
        "D59.5 UI: the preset is written and listed under its new category");
    require(main.commands.invoke(command::rackSavePreset), "D59.5 UI: save the same rack again");
    answer(modalAlert(), 1); // Mix utilities is now the first category
    require(editor.presetQuestionOpen(), "D59.5 UI: the name is taken: Overwrite / Keep both / Cancel");
    answer(modalAlert(), 2);
    require(presetLibrary::fileFor(root, "Mix utilities", "M/S EQ 2").existsAsFile() && presetLibrary::presets(root, "Mix utilities").size() == 2,
        "D59.5 UI: Keep both saves M/S EQ 2");

    // ---- Search, menus, rename ---------------------------------------------------------------
    browser.setSearch("eq");
    require(browser.rows().size() == 3 && browser.rows()[0].name == "M/S EQ" && browser.rows()[0].kind == PresetList::Row::Kind::templ,
        "D59.5 UI: the search lists matching templates and presets, flat");
    browser.setSearch({});
    const int preset = rowNamed(browser, "M/S EQ 2");
    browser.renameRow(preset);
    require(browser.renaming(), "D59.5 UI: Rename edits the row in place");
    // The window is not on screen, so focus cannot be checked; the field is found by its title.
    std::function<juce::TextEditor*(juce::Component&)> find = [&](juce::Component& in) -> juce::TextEditor*
    {
        if (auto* text = dynamic_cast<juce::TextEditor*>(&in); text != nullptr && text->getTitle() == "Preset name") return text;
        for (auto* child : in.getChildren()) if (auto* found = find(*child)) return found;
        return nullptr;
    };
    auto* field = find(browser);
    require(field != nullptr && field->getText() == "M/S EQ 2" && field->isVisible(), "D59.5 UI: the rename field sits on the row with its name");
    field->setText("Wide Strings M/S");
    field->onReturnKey();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
    require(!browser.renaming() && presetLibrary::fileFor(root, "Mix utilities", "Wide Strings M/S").existsAsFile(), "D59.5 UI: Return renames the file");

    // ---- Empty and missing nodes ---------------------------------------------------------------
    editor.focusRack(racks[1].id);
    main.refresh();
    const auto parallel = *session.rack(racks[1].id);
    const auto* empty = nodeOfType(parallel, rackNode::emptyType);
    require(empty != nullptr && empty->caption == "Compressor", "D59.5 UI: the parallel template's wet branch is an Empty node");
    editor.choosePlugin(parallel.id, empty->id, editor.getScreenBounds().withSizeKeepingCentre(10, 10));
    require(editor.pickerOpen(), "D59.5 UI: a click on an Empty node opens the plugin picker");
    juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
    if (auto* box = juce::Component::getCurrentlyModalComponent())
        if (auto* callout = dynamic_cast<juce::CallOutBox*>(box)) callout->dismiss();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
    RackEditorChecks::snapshot(main, "RackBrowser");
    require(!main.commands.enabled(command::rackReplaceMissing), "D59.5 UI: Replace missing plugin… needs a selected missing node");

    // ---- Review: a drag onto the row; JUCE asks for interest with the drag's start point in the browser ----
    const auto dragOf = [&](const juce::String& name, juce::Point<int> at)
    {
        PresetList::Row row;
        row.kind = PresetList::Row::Kind::templ;
        row.name = name;
        row.instrument = ProjectSession::presetIsInstrument(ProjectSession::rackTemplate(name));
        return juce::DragAndDropTarget::SourceDetails(browser.dragDescription(row), &browser, at);
    };
    const auto overRow = editor.getLocalBounds().getCentre();
    require(editor.isInterestedInDragSource(dragOf("Strings layer", { 40, 60 })), "D59.5 review: the row takes a drag that started in the browser");
    const auto before = session.racks(track).size();
    const auto layerBefore = session.instrumentRack(track);
    const auto multibandName = juce::String::fromUTF8("Multiband compressor · 3 bands");
    editor.itemDragMove(dragOf(multibandName, overRow));
    editor.itemDropped(dragOf(multibandName, overRow));
    require(session.racks(track).size() == before + 1 && session.racks(track).back().name == "Multiband Comp 3", "D59.5 review: an effect template dropped on the row adds a rack");
    editor.itemDragMove(dragOf("Strings layer", overRow));
    editor.itemDropped(dragOf("Strings layer", overRow));
    require(editor.presetQuestionOpen(), "D59.5 review: an instrument template dropped on the row asks for the taken Plugin slot");
    answer(modalAlert(), 1);
    require(session.instrumentRack(track).isNotEmpty() && session.instrumentRack(track) != layerBefore, "D59.5 review: Replace loads it in the Plugin slot");

    // ---- Review: Delete rack from the FX Racks tab ------------------------------------------
    const auto multiband = session.racks(track).back().id;
    editor.focusRack(multiband);
    require(editor.canDeleteSelection() && main.commands.enabled(command::rackDelete), "D59.5 review: a focused rack with nothing selected can be deleted");
    editor.deleteSelection();
    require(!session.rack(multiband) && session.racks(track).size() == before, "D59.5 review: Delete with nothing selected deletes the focused rack");
    require(session.undo() && session.rack(multiband), "D59.5 review: one undo step brings the rack back");
    editor.focusRack(session.instrumentRack(track));
    require(main.commands.invoke(command::rackDelete) && session.instrumentRack(track).isEmpty() && session.instrumentName(track) == "None",
        "D59.5 review: Delete rack on the instrument rack empties the Plugin slot");
    require(session.undo() && session.instrumentRack(track).isNotEmpty(), "D59.5 review: and undo puts it back");
}
static void run(const juce::File& directory)
{
    runLibrary(directory);
    runPresets(directory);
    runRender(directory);
    runUi(directory);
}
};
}
