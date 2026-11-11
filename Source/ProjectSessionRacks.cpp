#include "ProjectSession.h"
#include "RandomColours.h"
#include "ArticulationValidation.h"
#include "RackModulatorNodes.h"

// D59.1: the rack graph. Tracktion owns the model (RackType plugins, positions and channel
// connections) and its undo history; this file only translates between Tracktion's channel pins
// and the editor's pins (MIDI, or an audio pair) and validates every edit before mutating.
namespace te = tracktion;

namespace composer
{
namespace
{
juce::Result validateArticulationTargetChange(te::Edit& edit, const juce::String& node,
                                            const std::function<void(directions::Target&)>& change)
{
    auto targets = directions::targets(edit);
    for (auto& target : targets) if (target.node == node) change(target);
    std::vector<directions::Span> spans;
    return directions::compile(directions::parts(edit), targets, edit.tempoSequence, spans);
}
juce::Result validateArticulationBase(te::Edit& edit, te::AutomatableParameter& parameter, float value)
{
    auto* split = dynamic_cast<rackNode::ArticulationSplitNode*>(&parameter.automatableEditElement);
    if (split == nullptr || parameter.paramID != "articulation") return juce::Result::ok();
    return validateArticulationTargetChange(edit, split->itemID.toString(), [value](directions::Target& target)
    {
        if (!target.rows.empty()) target.initialRow = target.rows[static_cast<size_t>(juce::jlimit(0, static_cast<int>(target.rows.size()) - 1, juce::roundToInt(value)))];
    });
}
}
std::vector<te::Plugin*> serialInserts(te::AudioTrack&);
te::RackInstance* instrumentRackOf(te::AudioTrack&);
bool addToInstrumentRack(te::RackType&, te::Plugin&, juce::Point<float> at = { -1.0f, -1.0f });

namespace
{
te::RackType::Ptr findRack(te::Edit& edit, const juce::String& id)
{
    return id.isEmpty() ? nullptr : edit.getRackList().getRackTypeForID(te::EditItemID::fromString(id));
}

te::Plugin* findNode(te::RackType& rack, const juce::String& id)
{
    for (auto* plugin : rack.getPlugins())
        if (plugin->itemID.toString() == id) return plugin;
    return nullptr;
}

te::RackInstance* findInstance(te::Edit& edit, te::RackType& rack)
{
    for (auto* plugin : te::getAllPlugins(edit, false))
        // By ID: an instance reused by Tracktion's plugin cache after an undo and redo keeps the
        // previous RackType object, which shares the restored state tree but is not the listed one.
        if (auto* instance = dynamic_cast<te::RackInstance*>(plugin))
            if (te::EditItemID::fromProperty(instance->state, te::IDs::rackType) == rack.itemID) return instance;
    return nullptr;
}

// D59.3a: a rack in the Plugin slot, where MIDI nodes and instruments belong.
bool isInstrumentRack(te::Edit& edit, te::RackType& rack)
{
    auto* instance = findInstance(edit, rack);
    return instance != nullptr && static_cast<bool>(instance->state["composerInstrument"]);
}

bool isOutlet(const te::Plugin& plugin) { return plugin.state[te::IDs::type].toString() == rackNode::outletType; }
rackNode::MorphNode* morphOf(te::RackType& rack)
{
    for (auto* plugin : rack.getPlugins())
        if (auto* morph = dynamic_cast<rackNode::MorphNode*>(plugin)) return morph;
    return nullptr;
}

// Never drawn as nodes: a split's outlets and the D59.4 snapshot holder.
bool isHidden(const te::Plugin& plugin) { return isOutlet(plugin) || plugin.state[te::IDs::type].toString() == rackNode::morphType; }

// D59.4: every assignment child on the rack's nodes and macros (mod cables live on their targets).
template <typename Visit>
void forEachModulatableState(te::RackType& rack, Visit&& visit)
{
    std::vector<juce::ValueTree> lists;
    for (auto* plugin : rack.getPlugins()) lists.push_back(plugin->state.getChildWithName(te::IDs::MODIFIERASSIGNMENTS));
    if (auto* macros = rack.getMacroParameterList()) lists.push_back(macros->state.getChildWithName(te::IDs::MODIFIERASSIGNMENTS));
    for (auto& list : lists)
        for (auto child : list) visit(child);
}

// A split's hidden outlets, one per zone, in zone order.
std::vector<te::Plugin*> outletsOf(te::RackType& rack, const te::Plugin& parent)
{
    std::vector<te::Plugin*> outlets;
    for (auto* plugin : rack.getPlugins())
        if (isOutlet(*plugin) && plugin->state[rackNode::outletOfID].toString() == parent.itemID.toString()) outlets.push_back(plugin);
    std::sort(outlets.begin(), outlets.end(), [](auto* a, auto* b)
    { return static_cast<int>(a->state[rackNode::outletIndexID]) < static_cast<int>(b->state[rackNode::outletIndexID]); });
    return outlets;
}

const juce::Identifier articulationColourID { "composerArticulationColour" };
te::Plugin* articulationOutlet(te::RackType& rack, const juce::String& node, const juce::String& row)
{
    auto* split = dynamic_cast<rackNode::ArticulationSplitNode*>(findNode(rack, node));
    auto* outlet = findNode(rack, row);
    return split && outlet && isOutlet(*outlet) && outlet->state[rackNode::outletOfID].toString() == node
        && juce::isPositiveAndBelow(static_cast<int>(outlet->state[rackNode::outletIndexID]), split->zones()) ? outlet : nullptr;
}

// Adds one outlet for `zone` beside its parent, fed by the parent's MIDI.
bool addOutlet(te::Edit& edit, te::RackType& rack, te::Plugin& parent, int zone)
{
    auto outlet = edit.getPluginCache().createNewPlugin(te::createValueTree(te::IDs::PLUGIN, te::IDs::type, rackNode::outletType,
        rackNode::outletOfID, parent.itemID.toString(), rackNode::outletIndexID, zone));
    const int index = rack.getPlugins().indexOf(&parent);
    if (outlet == nullptr || !rack.addPlugin(outlet, index >= 0 ? rack.getPluginPosition(index) : juce::Point<float>(), false)) return false;
    if (parent.getPluginType() == rackNode::articulationType)
        outlet->state.setProperty(directions::rowTokenKey, juce::Uuid().toString(), nullptr);
    return rack.addConnection(parent.itemID, 0, outlet->itemID, 0);
}

// Channel names come in L/R pairs for native nodes ("Mid L", "Mid R"); external plugins name
// channels freely, so their pins are numbered.
juce::String pinName(const juce::StringArray& names, int index, bool native, const juce::String& fallback, int pinNumber)
{
    if (native && index < names.size())
        return names[index].upToLastOccurrenceOf(" ", false, false);
    return pinNumber == 0 ? fallback : fallback + " " + juce::String(pinNumber + 1);
}

std::vector<ProjectSession::RackPin> audioPins(const juce::StringArray& names, bool native, const juce::String& fallback)
{
    std::vector<ProjectSession::RackPin> pins;
    for (int channel = 0, pin = 0; channel < names.size(); channel += 2, ++pin)
        pins.push_back({ pinName(names, channel, native, fallback, pin), false, channel + 1, std::min(2, names.size() - channel) });
    return pins;
}

// A hosted plugin names its pins after its buses ("Input", "Sidechain"), as its own editor does.
std::vector<ProjectSession::RackPin> busPins(juce::AudioPluginInstance& instance, bool input, int channels)
{
    std::vector<ProjectSession::RackPin> pins;
    int channel = 0;
    for (int b = 0; b < instance.getBusCount(input); ++b)
    {
        auto* bus = instance.getBus(input, b);
        if (bus == nullptr || !bus->isEnabled()) continue;
        const int count = bus->getNumberOfChannels();
        for (int c = 0; c < count; c += 2)
            pins.push_back({ bus->getName() + (count > 2 ? " " + juce::String(c / 2 + 1) : juce::String()), false,
                             channel + c + 1, std::min(2, count - c) });
        channel += count;
    }
    if (channel != channels) return {}; // Tracktion exposes another layout: fall back to numbered pins.
    return pins;
}

ProjectSession::RackNode describe(te::RackType& rack, int index)
{
    auto* plugin = rack.getPlugins()[index];
    ProjectSession::RackNode node;
    node.id = plugin->itemID.toString();
    node.name = plugin->getName();
    node.type = plugin->getPluginType();
    node.position = rack.getPluginPosition(index);
    node.bypassed = !plugin->isEnabled();
    auto* external = dynamic_cast<te::ExternalPlugin*>(plugin);
    node.plugin = external != nullptr;
    node.missing = external != nullptr && external->isMissing();
    node.quarantined = external != nullptr && external->isDisabled();
    if (external != nullptr) node.pluginIdentifier = external->getIdentifierString();
    juce::StringArray ins, outs;
    plugin->getChannelNames(&ins, &outs);
    const bool native = rackNode::isNativeType(node.type);
    node.format = external != nullptr ? external->desc.pluginFormatName : juce::String();
    node.exposed = juce::StringArray::fromTokens(plugin->state["composerExposed"].toString(), "\n", {});
    node.modulator = rackNode::isModulatorType(node.type);
    node.folded = static_cast<bool>(plugin->state["composerFolded"]);
    if (auto* remap = dynamic_cast<rackNode::CcRemapNode*>(plugin)) node.listRows = static_cast<int>(remap->rows().size());
    if (auto* split = dynamic_cast<rackNode::ArticulationSplitNode*>(plugin))
        for (int r = 0; r < split->zones(); ++r) node.articulationSends.add(split->text("out" + juce::String(r + 1)).value_or(juce::String()));
    auto* instance = external != nullptr ? external->getAudioPluginInstance() : nullptr;
    if (node.type == rackNode::midiMergeType)
    {
        // One more input than the cables arriving, from two: every MIDI cable lands on Tracktion's pin 0.
        int arriving = 0;
        for (const auto* connection : rack.getConnections())
            if (connection->destID.get() == plugin->itemID && connection->destPin.get() == 0) ++arriving;
        for (int i = 0; i < std::max(2, arriving + 1); ++i) node.inputs.push_back({ "In " + juce::String(i + 1), true, 0, 1 });
    }
    else if (plugin->takesMidiInput()) node.inputs.push_back({ "MIDI", true, 0, 1 });
    if (auto* split = dynamic_cast<rackNode::SplitNode*>(plugin))
    {
        int zone = 0;
        for (auto* outlet : outletsOf(rack, *plugin)) node.outputs.push_back({ split->zoneName(zone++), true, 0, 1, outlet->itemID.toString() });
    }
    else if (rackNode::isMidiType(node.type) || node.type == rackNode::emptyType || (instance != nullptr && instance->producesMidi()))
        node.outputs.push_back({ "MIDI", true, 0, 1 });
    // D59.5: a missing plugin reports no channels; it keeps a stereo pin each way (MIDI in for an
    // instrument), so its cables stay drawn and keep their place for a Replace.
    if ((node.missing || node.quarantined) && ins.isEmpty() && outs.isEmpty())
    {
        if (external->desc.isInstrument && node.inputs.empty()) node.inputs.push_back({ "MIDI", true, 0, 1 });
        node.inputs.push_back({ "In", false, 1, 2 });
        node.outputs.push_back({ "Out", false, 1, 2 });
    }
    node.caption = plugin->state[rackNode::captionID].toString();
    auto inputs = instance != nullptr ? busPins(*instance, true, ins.size()) : std::vector<ProjectSession::RackPin> {};
    auto outputs = instance != nullptr ? busPins(*instance, false, outs.size()) : std::vector<ProjectSession::RackPin> {};
    if (inputs.empty()) inputs = audioPins(ins, native, "In");
    if (outputs.empty()) outputs = audioPins(outs, native, "Out");
    for (auto& pin : inputs) { pin.sidechain = node.modulator && pin.name == "Sidechain"; node.inputs.push_back(pin); }
    for (auto& pin : outputs) node.outputs.push_back(pin);
    return node;
}

ProjectSession::RackNode rackEnd(bool input)
{
    ProjectSession::RackNode node;
    node.id = input ? ProjectSession::rackInput : ProjectSession::rackOutput;
    node.name = input ? "In" : "Out";
    node.type = node.id;
    node.position = { input ? 0.0f : 1.0f, 0.5f };
    auto& pins = input ? node.outputs : node.inputs;
    pins.push_back({ "MIDI", true, 0, 1 });
    pins.push_back({ "Audio", false, 1, 2 });
    // D59.4: Rack In's sidechain, Tracktion's rack inputs 3 and 4, fed by the instance's sidechain.
    if (input) pins.push_back({ "SC", false, 3, 2, {}, true });
    return node;
}

std::vector<ProjectSession::RackNode> nodesOf(te::RackType& rack)
{
    std::vector<ProjectSession::RackNode> nodes { rackEnd(true) };
    for (int i = 0; i < rack.getPlugins().size(); ++i)
        if (!isHidden(*rack.getPlugins()[i])) nodes.push_back(describe(rack, i));
    nodes.push_back(rackEnd(false));
    return nodes;
}

const ProjectSession::RackNode* nodeIn(const std::vector<ProjectSession::RackNode>& nodes, const juce::String& id)
{
    for (auto& node : nodes) if (node.id == id) return &node;
    return nullptr;
}

int pinContaining(const std::vector<ProjectSession::RackPin>& pins, int channelPin)
{
    for (size_t i = 0; i < pins.size(); ++i)
        if (channelPin >= pins[i].first && channelPin < pins[i].first + pins[i].count) return static_cast<int>(i);
    return -1;
}

te::EditItemID itemOf(const juce::String& id)
{
    return id == ProjectSession::rackInput || id == ProjectSession::rackOutput ? te::EditItemID() : te::EditItemID::fromString(id);
}

// The Tracktion item a cable leaves from: the node itself, or the outlet behind a split's zone pin.
te::EditItemID sourceItemOf(const ProjectSession::RackCable& cable, const ProjectSession::RackPin& from)
{
    return from.via.isNotEmpty() ? te::EditItemID::fromString(from.via) : itemOf(cable.source);
}

// The Tracktion channel connections one editor cable stands for. A mono pin feeds both channels
// of a stereo pin; a stereo pin into a mono one sums into it.
std::vector<std::pair<int, int>> channelPairs(const ProjectSession::RackPin& from, const ProjectSession::RackPin& to)
{
    std::vector<std::pair<int, int>> pairs;
    if (from.midi) { pairs.push_back({ 0, 0 }); return pairs; }
    for (int i = 0; i < std::max(from.count, to.count); ++i)
        pairs.push_back({ from.first + std::min(i, from.count - 1), to.first + std::min(i, to.count - 1) });
    return pairs;
}

struct ResolvedCable { const ProjectSession::RackPin* from = nullptr; const ProjectSession::RackPin* to = nullptr; };

ResolvedCable resolve(const std::vector<ProjectSession::RackNode>& nodes, const ProjectSession::RackCable& cable)
{
    const auto* source = nodeIn(nodes, cable.source);
    const auto* dest = nodeIn(nodes, cable.dest);
    if (source == nullptr || dest == nullptr) return {};
    if (!juce::isPositiveAndBelow(cable.sourcePin, static_cast<int>(source->outputs.size()))
        || !juce::isPositiveAndBelow(cable.destPin, static_cast<int>(dest->inputs.size()))) return {};
    return { &source->outputs[static_cast<size_t>(cable.sourcePin)], &dest->inputs[static_cast<size_t>(cable.destPin)] };
}

std::vector<ProjectSession::RackCable> cablesOf(te::RackType& rack, const std::vector<ProjectSession::RackNode>& nodes)
{
    std::vector<ProjectSession::RackCable> cables;
    // A split's zone pins stand for its outlets; a merge's cables take its input pins in turn.
    std::map<juce::String, std::pair<juce::String, int>> zones;
    for (auto& node : nodes)
        for (size_t i = 0; i < node.outputs.size(); ++i)
            if (node.outputs[i].via.isNotEmpty()) zones[node.outputs[i].via] = { node.id, static_cast<int>(i) };
    std::map<juce::String, int> merged;
    for (const auto* connection : rack.getConnections())
    {
        const auto sourceID = connection->sourceID.get(), destID = connection->destID.get();
        auto source = sourceID.isValid() ? sourceID.toString() : ProjectSession::rackInput;
        const auto dest = destID.isValid() ? destID.toString() : ProjectSession::rackOutput;
        int zonePin = -1;
        if (const auto zone = zones.find(source); zone != zones.end()) { zonePin = zone->second.second; source = zone->second.first; }
        const auto* from = nodeIn(nodes, source);
        const auto* to = nodeIn(nodes, dest);
        if (from == nullptr || to == nullptr) continue;
        const int sourcePin = zonePin >= 0 ? zonePin : pinContaining(from->outputs, connection->sourcePin.get());
        int destPin = pinContaining(to->inputs, connection->destPin.get());
        if (to->type == rackNode::midiMergeType && connection->destPin.get() == 0) destPin = merged[dest]++;
        if (sourcePin < 0 || destPin < 0) continue;
        ProjectSession::RackCable cable { source, sourcePin, dest, destPin, connection->sourcePin.get() == 0 };
        if (std::find(cables.begin(), cables.end(), cable) == cables.end()) cables.push_back(cable);
    }
    return cables;
}
}

// D59.4: racks made before D59.4 have no sidechain inputs (Tracktion pins 3 and 4); added when first used.
void ensureSidechainInputs(te::RackType& rack, bool needed)
{
    if (!needed) return;
    for (int i = rack.getInputNames().size(); i < 5; ++i) rack.addInput(-1, i == 3 ? "sidechain (left)" : "sidechain (right)");
}

// A new rack: In feeds Out when `transparent` (MIDI and both audio channels), with its macros.
// The whole tree is built first and added in one undoable step. Built piece by piece, Tracktion's
// constructors added children outside the history (the rack's window state and pins) or from
// inside another undo action (each macro's MODIFIERASSIGNMENTS list), so undo broke the tree and
// redo lost the macros. Every child they would create is here already, so they add nothing.
// D59.5: the same tree feeds the templates, which take their IDs from `nextID` and are remapped on load.
juce::ValueTree newRackTree(const juce::String& name, bool transparent, int macros, const std::function<te::EditItemID()>& nextID)
{
    juce::ValueTree rack(te::IDs::RACK);
    nextID().writeID(rack, nullptr);
    rack.setProperty(te::IDs::name, name, nullptr);
    rack.appendChild(juce::ValueTree(te::IDs::WINDOWSTATE), nullptr);
    for (const auto* pin : { "midi input", "input 1 (left)", "input 2 (right)", "sidechain (left)", "sidechain (right)" })
        rack.appendChild(te::createValueTree(te::IDs::INPUT, te::IDs::name, pin), nullptr);
    for (const auto* pin : { "midi output", "output 1 (left)", "output 2 (right)" })
        rack.appendChild(te::createValueTree(te::IDs::OUTPUT, te::IDs::name, pin), nullptr);
    rack.appendChild(juce::ValueTree(te::IDs::MODIFIERS), nullptr);
    if (transparent)
        for (int pin = 0; pin < 3; ++pin)
            rack.appendChild(te::createValueTree(te::IDs::CONNECTION, te::IDs::src, te::EditItemID(), te::IDs::dst, te::EditItemID(),
                                                 te::IDs::srcPin, pin, te::IDs::dstPin, pin), nullptr);
    juce::ValueTree list(te::IDs::MACROPARAMETERS);
    nextID().writeID(list, nullptr);
    list.appendChild(juce::ValueTree(te::IDs::MODIFIERASSIGNMENTS), nullptr);
    for (int i = 0; i < macros; ++i)
    {
        juce::ValueTree macro(te::IDs::MACROPARAMETER);
        nextID().writeID(macro, nullptr);
        macro.setProperty(te::IDs::name, "Macro " + juce::String(i + 1), nullptr);
        macro.setProperty(te::IDs::value, 0.0f, nullptr);
        list.appendChild(macro, nullptr);
    }
    rack.appendChild(list, nullptr);
    return rack;
}

te::RackType::Ptr createRackType(te::Edit& edit, const juce::String& name, bool transparent, int macros)
{
    return edit.getRackList().addRackTypeFrom(newRackTree(name, transparent, macros, [&edit] { return edit.createNewItemID(); }));
}

// D59.3a: an instrument joins a rack cabled MIDI In -> it and its main output -> Rack Out, summed with
// the other instruments there; a multi-out instrument's other outputs stay free.
bool addToInstrumentRack(te::RackType& rack, te::Plugin& plugin, juce::Point<float> at)
{
    // Without a place given, instruments stack down the middle of the graph.
    int instruments = 0;
    for (auto* other : rack.getPlugins()) if (other->isSynth()) ++instruments;
    if (at.x < 0) at = { 0.5f, juce::jlimit(0.0f, 1.0f, 0.2f + 0.2f * static_cast<float>(instruments % 4)) };
    if (!rack.addPlugin(&plugin, at, false)) return false;
    // The instrument takes over from the empty rack's In -> Out passthrough instead of summing with it.
    std::vector<std::pair<int, int>> passthrough;
    for (const auto* connection : rack.getConnections())
        if (!connection->sourceID.get().isValid() && !connection->destID.get().isValid())
            passthrough.push_back({ connection->sourcePin.get(), connection->destPin.get() });
    for (const auto& [from, to] : passthrough) rack.removeConnection({}, from, {}, to);
    rack.addConnection({}, 0, plugin.itemID, 0);
    juce::StringArray ins, outs;
    plugin.getChannelNames(&ins, &outs);
    for (int channel = 0; channel < 2 && outs.size() > 0; ++channel)
        rack.addConnection(plugin.itemID, std::min(channel, outs.size() - 1) + 1, {}, channel + 1);
    return true;
}

// Removes a rack and its instance. Tracktion's removeRackType finds instances by pointer and misses
// one its plugin cache reused after an undo and redo (it keeps the previous RackType object).
void removeRack(te::Edit& edit, te::RackInstance& instance)
{
    const auto type = edit.getRackList().getRackTypeForID(te::EditItemID::fromProperty(instance.state, te::IDs::rackType));
    if (type != nullptr)
        for (auto* node : type->getPlugins()) node->windowState->closeWindowExplicitly();
    instance.deleteFromParent();
    if (type != nullptr) edit.getRackList().removeRackType(type);
}

// The track's racks in chain order: the instrument rack first, then the inserts.
std::vector<te::RackInstance*> trackRacks(te::AudioTrack& track)
{
    std::vector<te::RackInstance*> result;
    if (auto* instrument = instrumentRackOf(track)) result.push_back(instrument);
    for (auto* plugin : serialInserts(track))
        if (auto* instance = dynamic_cast<te::RackInstance*>(plugin)) result.push_back(instance);
    return result;
}

juce::ValueTree ProjectSession::rackPluginState(const juce::String& rackID) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* instance = type != nullptr ? findInstance(*edit, *type) : nullptr;
    if (instance == nullptr) return {};
    // Only a rack in a channel's chain can take a sidechain.
    return findPlugin(instance->state) != nullptr ? instance->state : juce::ValueTree();
}

std::optional<ProjectSession::Rack> ProjectSession::rack(const juce::String& rackID) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return std::nullopt;
    Rack result;
    result.id = rackID;
    result.name = type->rackName.get();
    result.folded = static_cast<bool>(type->state["composerFolded"]);
    result.nodes = nodesOf(*type);
    result.cables = cablesOf(*type, result.nodes);
    // D59.4: each modulator lists what its mod cables reach, with the amount.
    for (const auto& m : modulations(rackID))
        for (auto& node : result.nodes)
            if (node.id == m.source)
                node.modTargets.add(juce::String::fromUTF8("→ ") + m.label + juce::String::fromUTF8(" · ")
                                    + (m.amount > 0 ? "+" : "") + juce::String(juce::roundToInt(m.amount * 100.0)) + " %");
    if (auto* instance = findInstance(*edit, *type))
    {
        result.bypassed = !instance->isEnabled();
        const auto rate = engine->getDeviceManager().getSampleRate();
        result.latencySamples = juce::roundToInt(instance->getLatencySeconds() * (rate > 0 ? rate : 44100.0));
        if (static_cast<bool>(instance->state["composerInstrument"]))
        {
            result.instrument = true;
            result.slot = -1;
            result.slotName = "PLUGIN";
        }
        else if (auto* track = dynamic_cast<te::AudioTrack*>(instance->getOwnerTrack()))
        {
            const auto inserts = serialInserts(*track);
            const auto found = std::find(inserts.begin(), inserts.end(), instance);
            result.slot = static_cast<int>(found - inserts.begin());
            result.slotName = "INSERT " + juce::String(result.slot + 1);
        }
    }
    return result;
}

std::vector<ProjectSession::Rack> ProjectSession::racks(const juce::ValueTree& identity) const
{
    std::vector<Rack> result;
    auto* track = resolveTrack(identity);
    if (track == nullptr) return result;
    for (auto* instance : trackRacks(*track))
        if (auto found = rack(instance->type->itemID.toString()))
        {
            if (!instance->type->state.hasProperty("composerFolded")) found->folded = !result.empty();
            result.push_back(*found);
        }
    return result;
}

juce::Result ProjectSession::renameRack(const juce::String& rackID, const juce::String& name)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    const auto trimmed = name.trim();
    if (trimmed.isEmpty()) return juce::Result::fail("A rack needs a name.");
    if (trimmed == type->rackName.get()) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Rename rack");
    type->rackName = trimmed;
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

// D59.5 review: a rack deleted from the FX Racks tab, an insert or the Plugin slot's; one undo step brings back
// the rack, its instance, states and cables.
juce::Result ProjectSession::deleteRack(const juce::String& rackID)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* instance = type != nullptr ? findInstance(*edit, *type) : nullptr;
    if (instance == nullptr) return juce::Result::fail("The rack no longer exists.");
    const bool instrumentRack = static_cast<bool>(instance->state["composerInstrument"]);
    if (instrumentRack) cancelInstrumentLoad();
    stop();
    edit->getUndoManager().beginNewTransaction(instrumentRack ? "Remove instrument rack" : "Delete rack");
    removeRack(*edit, *instance);
    pruneSidechains();
    edit->getUndoManager().beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

bool ProjectSession::canAddArticulationSplit(const juce::String& rackID) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return false;
    bool owned = false;
    for (auto* plugin : te::getAllPlugins(*edit, false))
        if (auto* instance = dynamic_cast<te::RackInstance*>(plugin))
            if (te::EditItemID::fromProperty(instance->state, te::IDs::rackType) == type->itemID)
            {
                auto* track = dynamic_cast<te::AudioTrack*>(instance->getOwnerTrack());
                if (track == nullptr || articulation::count(track->state, edit->state) != 0) return false;
                owned = true;
            }
    return owned;
}

juce::Result ProjectSession::addRackNode(const juce::String& rackID, const juce::String& nativeType, juce::Point<float> position)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    if (!rackNode::isNativeType(nativeType) || nativeType == rackNode::outletType) return juce::Result::fail("Unknown rack node.");
    if (rackNode::isMidiType(nativeType) && !isInstrumentRack(*edit, *type))
        return juce::Result::fail("MIDI nodes live in instrument racks, before the instruments.");
    if (nativeType == rackNode::articulationType && !canAddArticulationSplit(rackID))
        return juce::Result::fail(articulation::occupiedMessage);
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Add rack node");
    auto plugin = edit->getPluginCache().createNewPlugin(te::createValueTree(te::IDs::PLUGIN, te::IDs::type, nativeType));
    if (plugin == nullptr || !type->addPlugin(plugin, position, false))
        return juce::Result::fail("The node could not be added.");
    if (auto* split = dynamic_cast<rackNode::SplitNode*>(plugin.get()))
        for (int zone = 0; zone < split->zones(); ++zone)
            if (!addOutlet(*edit, *type, *plugin, zone)) { history.undoCurrentTransactionOnly(); return juce::Result::fail("The node could not be added."); }
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::addRackPlugin(const juce::String& rackID, const juce::PluginDescription& description, juce::Point<float> position)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    if (description.pluginFormatName != "VST3" && description.pluginFormatName != "AudioUnit")
        return juce::Result::fail("Choose a VST3 or Audio Unit plugin.");
    const bool instrumentRack = isInstrumentRack(*edit, *type);
    if (description.isInstrument && !instrumentRack)
        return juce::Result::fail("Instruments go in an instrument rack, in the Plugin slot.");
    // A hosted instrument may finish loading later; its outputs, and so its cables, only exist then.
    // The slot's loader waits for it and adds it to the slot's rack, cabled, as choosing it there does.
    if (description.isInstrument)
        if (auto* owner = findInstance(*edit, *type) != nullptr ? dynamic_cast<te::AudioTrack*>(findInstance(*edit, *type)->getOwnerTrack()) : nullptr)
            return loadInstrument(description, { owner->state });
    stop();
    engine->getPluginManager().knownPluginList.addType(description);
    auto plugin = edit->getPluginCache().createNewPlugin(te::ExternalPlugin::xmlTypeName, description);
    if (plugin == nullptr) return juce::Result::fail("Plugin creation failed; the rack is unchanged.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(description.isInstrument ? "Add instrument to rack" : "Add plugin to rack");
    plugin->initialiseFully();
    // D59.3a: an instrument arrives cabled; an effect arrives free, where the user dropped it.
    const bool placed = description.isInstrument ? addToInstrumentRack(*type, *plugin, position) : type->addPlugin(plugin, position, false);
    if (!placed) return juce::Result::fail("The plugin cannot live in a rack.");
    modified = true;
    showOnLoad(*plugin);
    return juce::Result::ok();
}

juce::Result ProjectSession::removeRackNodes(const juce::String& rackID, const juce::StringArray& ids)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    std::vector<te::Plugin::Ptr> doomed;
    for (const auto& id : ids)
        if (auto* plugin = findNode(*type, id); plugin != nullptr && !isHidden(*plugin))
        {
            doomed.push_back(plugin);
            for (auto* outlet : outletsOf(*type, *plugin)) doomed.push_back(outlet); // a split's zones go with it
        }
    if (doomed.empty()) return juce::Result::fail("Select a node to delete; the rack's In and Out stay.");
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(doomed.size() == 1 ? "Delete rack node" : "Delete rack nodes");
    // D59.4: a modulator's mod cables go with it (they live on their targets).
    std::set<juce::String> gone;
    for (auto& plugin : doomed) gone.insert(plugin->itemID.toString());
    std::vector<juce::ValueTree> cut;
    forEachModulatableState(*type, [&](juce::ValueTree child)
    {
        if (child.hasType(composer::modulation::assignmentType) && gone.count(te::EditItemID::fromProperty(child, te::IDs::source).toString()) > 0)
            cut.push_back(child);
    });
    for (auto& child : cut) child.getParent().removeChild(child, &history);
    // Tracktion removes the node's cables with it (removeBrokenConnections).
    for (auto& plugin : doomed)
    {
        plugin->windowState->closeWindowExplicitly();
        plugin->deleteFromParent();
    }
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::duplicateRackNodes(const juce::String& rackID, const juce::StringArray& ids, juce::StringArray* created)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    std::vector<std::pair<te::Plugin*, int>> sources;
    for (const auto& id : ids)
        if (auto* plugin = findNode(*type, id); plugin != nullptr && !isHidden(*plugin))
        {
            sources.push_back({ plugin, type->getPlugins().indexOf(plugin) });
            for (auto* outlet : outletsOf(*type, *plugin)) sources.push_back({ outlet, type->getPlugins().indexOf(outlet) });
        }
    if (sources.empty()) return juce::Result::fail("Select a node to duplicate; the rack's In and Out stay single.");
    for (const auto& source : sources)
        if (articulation::count(source.first->state, edit->state) > 0)
            return juce::Result::fail(articulation::occupiedMessage);
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(sources.size() == 1 ? "Duplicate rack node" : "Duplicate rack nodes");
    std::map<te::EditItemID, te::EditItemID> copies;
    for (const auto& [plugin, index] : sources)
    {
        plugin->flushPluginStateToValueTree();
        auto state = plugin->state.createCopy();
        te::EditItemID::remapIDs(state, nullptr, *edit);
        auto copy = edit->getPluginCache().createNewPlugin(state);
        // A copy sits a little below and right of its original, so both stay visible.
        const auto at = type->getPluginPosition(index) + juce::Point<float> { 0.03f, 0.05f };
        if (copy == nullptr || !type->addPlugin(copy, { juce::jlimit(0.0f, 1.0f, at.x), juce::jlimit(0.0f, 1.0f, at.y) }, false))
            return juce::Result::fail("The node could not be duplicated.");
        copies[plugin->itemID] = copy->itemID;
        if (created && !isOutlet(*copy)) created->add(copy->itemID.toString());
    }
    // A copied split's outlets follow the copy, not the original.
    for (auto* plugin : type->getPlugins())
        if (isOutlet(*plugin))
            for (const auto& [original, copy] : copies)
                if (copy == plugin->itemID)
                    if (const auto parent = copies.find(te::EditItemID::fromString(plugin->state[rackNode::outletOfID].toString())); parent != copies.end())
                        plugin->state.setProperty(rackNode::outletOfID, parent->second.toString(), &history);
    // Cables inside the selection are copied with it; cables to the rest of the graph are not.
    std::vector<std::tuple<te::EditItemID, int, te::EditItemID, int>> inner;
    for (const auto* connection : type->getConnections())
        if (copies.count(connection->sourceID.get()) && copies.count(connection->destID.get()))
            inner.push_back({ copies[connection->sourceID.get()], connection->sourcePin.get(), copies[connection->destID.get()], connection->destPin.get() });
    for (const auto& [source, sourcePin, dest, destPin] : inner) type->addConnection(source, sourcePin, dest, destPin);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::moveRackNode(const juce::String& rackID, const juce::String& id, juce::Point<float> position)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    const int index = type->getPlugins().indexOf(findNode(*type, id));
    if (index < 0) return juce::Result::fail("The node no longer exists.");
    position = { juce::jlimit(0.0f, 1.0f, position.x), juce::jlimit(0.0f, 1.0f, position.y) };
    if (type->getPluginPosition(index) == position) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Move rack node");
    type->setPluginPosition(index, position);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

bool ProjectSession::canConnectRack(const juce::String& rackID, const RackCable& cable) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr || cable.source == rackOutput || cable.dest == rackInput || cable.source == cable.dest) return false;
    const auto nodes = nodesOf(*type);
    const auto [from, to] = resolve(nodes, cable);
    if (from == nullptr || to == nullptr || from->midi != to->midi) return false;
    // D59.4: Rack In's SC pin on a rack made before it: its inputs are added by the connection itself.
    if (from->sidechain && cable.source == rackInput && type->getInputNames().size() < 5) return true;
    for (const auto& [sourcePin, destPin] : channelPairs(*from, *to))
        if (!type->isConnectionLegal(sourceItemOf(cable, *from), sourcePin, itemOf(cable.dest), destPin)) return false;
    return true;
}

juce::Result ProjectSession::connectRack(const juce::String& rackID, const RackCable& cable)
{
    if (!canConnectRack(rackID, cable))
        return juce::Result::fail("Those pins cannot be joined: different kinds, or the cable would close a loop.");
    auto type = findRack(*edit, rackID);
    const auto nodes = nodesOf(*type);
    const auto [from, to] = resolve(nodes, cable);
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Connect rack cable");
    ensureSidechainInputs(*type, from->sidechain && cable.source == rackInput);
    bool added = false;
    for (const auto& [sourcePin, destPin] : channelPairs(*from, *to))
        added = type->addConnection(sourceItemOf(cable, *from), sourcePin, itemOf(cable.dest), destPin) || added;
    history.beginNewTransaction();
    if (added) modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::disconnectRack(const juce::String& rackID, const std::vector<RackCable>& cables)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    const auto nodes = nodesOf(*type);
    std::vector<std::tuple<te::EditItemID, int, te::EditItemID, int>> doomed;
    for (const auto& cable : cables)
    {
        const auto [from, to] = resolve(nodes, cable);
        if (from == nullptr || to == nullptr) continue;
        const auto source = sourceItemOf(cable, *from), dest = itemOf(cable.dest);
        for (const auto* connection : type->getConnections())
            if (connection->sourceID.get() == source && connection->destID.get() == dest
                && pinContaining({ *from }, connection->sourcePin.get()) == 0
                && pinContaining({ *to }, connection->destPin.get()) == 0)
                doomed.push_back({ source, connection->sourcePin.get(), dest, connection->destPin.get() });
    }
    if (doomed.empty()) return juce::Result::fail("Select a cable to delete.");
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(cables.size() == 1 ? "Delete rack cable" : "Delete rack cables");
    for (const auto& [source, sourcePin, dest, destPin] : doomed) type->removeConnection(source, sourcePin, dest, destPin);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setRackNodesBypassed(const juce::String& rackID, const juce::StringArray& ids, bool bypassed)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    std::vector<te::Plugin*> nodes;
    juce::String driver;
    for (const auto& id : ids)
        if (auto* plugin = findNode(*type, id); plugin != nullptr && plugin->canBeDisabled() && plugin->isEnabled() == bypassed)
        {
            // A mapped power follows its macro, like a mapped parameter.
            if (const auto macro = macroMapping(rackID, id, nodePower); macro.isNotEmpty()) driver = macro;
            else nodes.push_back(plugin);
        }
    if (nodes.empty()) return driver.isEmpty() ? juce::Result::ok() : juce::Result::fail("Power mapped to " + driver + ": move the macro to switch it.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(bypassed ? "Bypass rack node" : "Enable rack node");
    for (auto* plugin : nodes) plugin->setEnabled(!bypassed);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setRackNodesFolded(const juce::String& rackID, const juce::StringArray& ids, bool folded)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    for (const auto& id : ids)
        if (auto* plugin = findNode(*type, id); plugin != nullptr && static_cast<bool>(plugin->state["composerFolded"]) != folded)
        {
            plugin->state.setProperty("composerFolded", folded, nullptr);
            modified = true;
        }
    return juce::Result::ok();
}

juce::Result ProjectSession::setRackFolded(const juce::String& rackID, bool folded)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    if (type->state.hasProperty("composerFolded") && static_cast<bool>(type->state["composerFolded"]) == folded) return juce::Result::ok();
    type->state.setProperty("composerFolded", folded, nullptr);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::showRackNodeEditor(const juce::String& rackID, const juce::String& id)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* external = type != nullptr ? dynamic_cast<te::ExternalPlugin*>(findNode(*type, id)) : nullptr;
    if (external == nullptr) return juce::Result::fail("Only plugin nodes have their own window.");
    if (!external->getAudioPluginInstance()) return juce::Result::fail("Plugin unavailable. Scan plugins and load it again.");
    external->showWindowExplicitly();
    return juce::Result::ok();
}

bool ProjectSession::rackSpectrumInput(const juce::String& rackID, const juce::String& id, float* dest, int count, double& sampleRate) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* crossover = type != nullptr ? dynamic_cast<rackNode::CrossoverNode*>(findNode(*type, id)) : nullptr;
    if (crossover == nullptr) return false;
    crossover->copyScope(dest, count);
    const auto rate = engine->getDeviceManager().getSampleRate();
    sampleRate = rate > 0 ? rate : 44100.0;
    return true;
}

double ProjectSession::rackNodeValue(const juce::String& rackID, const juce::String& id, const juce::String& key) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* plugin = type != nullptr ? findNode(*type, id) : nullptr;
    if (plugin == nullptr) return 0.0;
    if (auto* gain = dynamic_cast<rackNode::GainNode*>(plugin))
    {
        if (key == "invertLeft") return gain->invertLeft.get() ? 1.0 : 0.0;
        if (key == "invertRight") return gain->invertRight.get() ? 1.0 : 0.0;
    }
    if (auto* crossover = dynamic_cast<rackNode::CrossoverNode*>(plugin); crossover != nullptr && key == "bands")
        return crossover->bands();
    // D59.4 live readouts: a modulator's output, and where an LFO is in its cycle.
    if (auto* modulator = dynamic_cast<rackNode::ModulatorNode*>(plugin); modulator != nullptr && key == "live") return modulator->modulationValue();
    if (auto* lfo = dynamic_cast<rackNode::LfoNode*>(plugin); lfo != nullptr && key == "phaseNow") return lfo->displayPhase();
    if (auto* midi = dynamic_cast<rackNode::MidiNode*>(plugin))
        if (const auto value = midi->setting(key)) return *value;
    if (auto parameter = plugin->getAutomatableParameterByID(key))
    {
        // D59.4: a modulated control shows where its knob sits, not the swing.
        if (const auto view = modulationView(rackID, id, key)) return parameter->getValueRange().getStart() + view->base * parameter->getValueRange().getLength();
        return parameter->getCurrentValue();
    }
    return 0.0;
}

juce::String ProjectSession::rackValueText(const juce::String& rackID, const juce::String& id, const juce::String& key, double value) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* plugin = type != nullptr ? findNode(*type, id) : nullptr;
    auto parameter = plugin != nullptr ? plugin->getAutomatableParameterByID(key) : nullptr;
    if (parameter == nullptr) return juce::String(value);
    auto text = parameter->valueToString(static_cast<float>(value)).trim();
    const auto label = parameter->getLabel().trim();
    if (label.isNotEmpty() && !text.endsWithIgnoreCase(label)) text << " " << label;
    return text;
}

juce::Array<int> ProjectSession::rackNodeControllers(const juce::String& rackID, const juce::String& id) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* filter = type != nullptr ? dynamic_cast<rackNode::MidiFilterNode*>(findNode(*type, id)) : nullptr;
    return filter != nullptr ? filter->controllers() : juce::Array<int> {};
}

juce::String ProjectSession::rackNodeText(const juce::String& rackID, const juce::String& id, const juce::String& key) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* midi = type != nullptr ? dynamic_cast<rackNode::MidiNode*>(findNode(*type, id)) : nullptr;
    return midi != nullptr ? midi->text(key).value_or(juce::String()) : juce::String();
}

juce::Result ProjectSession::setRackNodeText(const juce::String& rackID, const juce::String& id, const juce::String& key, const juce::String& text)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* midi = type != nullptr ? dynamic_cast<rackNode::MidiNode*>(findNode(*type, id)) : nullptr;
    if (midi == nullptr || !midi->text(key)) return juce::Result::fail("Unknown node setting.");
    if (dynamic_cast<rackNode::ArticulationSplitNode*>(midi) != nullptr && key.startsWith("out") && !rackNode::parseSends(text))
        return juce::Result::fail(rackNode::sendsError);
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Rack node setting");
    const auto before = *midi->text(key);
    if (const auto result = midi->setText(key, text, &history); result.failed()) return result;
    history.beginNewTransaction();
    if (*midi->text(key) != before) modified = true;
    return juce::Result::ok();
}

juce::Colour ProjectSession::articulationColour(const juce::String& rackID, const juce::String& node, const juce::String& row) const
{
    auto rack = edit ? findRack(*edit, rackID) : nullptr;
    auto* outlet = rack ? articulationOutlet(*rack, node, row) : nullptr;
    if (!outlet) return {};
    const auto stored = outlet->state[articulationColourID].toString();
    if (stored.length() == 8 && stored.containsOnly("0123456789abcdefABCDEF"))
        if (const auto colour = juce::Colour::fromString(stored); !colour.isTransparent()) return colour.withAlpha(1.0f);
    auto* instance = findInstance(*edit, *rack);
    return trackColour(instance && instance->getOwnerTrack() ? instance->getOwnerTrack()->state : juce::ValueTree());
}

juce::Result ProjectSession::setArticulationColour(const juce::String& rackID, const juce::String& node, const juce::String& row, juce::Colour colour)
{
    auto rack = edit ? findRack(*edit, rackID) : nullptr;
    auto* outlet = rack ? articulationOutlet(*rack, node, row) : nullptr;
    if (!outlet) return juce::Result::fail("The articulation no longer exists.");
    if (!colour.isTransparent() && !colour.isOpaque()) return juce::Result::fail("Articulation colours must be opaque.");
    const auto value = colour.isTransparent() ? juce::String() : colour.withAlpha(1.0f).toString();
    if (outlet->state[articulationColourID].toString() == value) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Articulation colour");
    if (value.isEmpty()) outlet->state.removeProperty(articulationColourID, &history);
    else outlet->state.setProperty(articulationColourID, value, &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::randomiseArticulationColours(const juce::String& rackID, const juce::String& node)
{
    auto rack = edit ? findRack(*edit, rackID) : nullptr;
    const auto model = this->rack(rackID);
    std::vector<juce::ValueTree> outlets;
    if (rack && model)
        for (const auto& candidate : model->nodes)
            if (candidate.id == node && candidate.type == rackNode::articulationType)
                for (const auto& output : candidate.outputs)
                    if (auto* outlet = articulationOutlet(*rack, node, output.via)) outlets.push_back(outlet->state);
    if (outlets.empty()) return juce::Result::fail("The articulation split no longer exists.");
    const auto colours = randomColours(outlets.size());
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Random articulation colours");
    for (size_t i = 0; i < outlets.size(); ++i) outlets[i].setProperty(articulationColourID, colours[i].toString(), &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::removeArticulationRow(const juce::String& rackID, const juce::String& id, int row)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* split = type != nullptr ? dynamic_cast<rackNode::ArticulationSplitNode*>(findNode(*type, id)) : nullptr;
    if (split == nullptr) return juce::Result::fail("The node no longer exists.");
    const int rows = split->zones();
    if (!juce::isPositiveAndBelow(row, rows)) return juce::Result::fail("No such row.");
    if (rows <= rackNode::minimumRows) return juce::Result::fail("An articulation split keeps at least one row.");
    if (auto result = validateArticulationTargetChange(*edit, id, [&](directions::Target& target)
    {
        if (!juce::isPositiveAndBelow(row, static_cast<int>(target.rows.size()))) return;
        const auto removed = target.rows[static_cast<size_t>(row)];
        target.rows.erase(target.rows.begin() + row); target.rowTokens.erase(removed);
        const auto active = juce::roundToInt(split->active.parameter->getCurrentBaseValue());
        const auto base = active >= row ? (active > row ? active - 1 : 0) : active;
        target.initialRow = target.rows[static_cast<size_t>(juce::jlimit(0, static_cast<int>(target.rows.size()) - 1, base))];
    }); result.failed()) return result;
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Remove articulation " + split->rowName(row));
    auto outlets = outletsOf(*type, *split);
    // The row's output goes with its cables; the outputs after it move up one, cables and all.
    outlets[(size_t) row]->deleteFromParent();
    for (int k = row + 1; k < static_cast<int>(outlets.size()); ++k) outlets[(size_t) k]->state.setProperty(rackNode::outletIndexID, k - 1, &history);
    // shortcut: automation and macro mappings on a later row's advance stay with its old number; move them if that matters.
    // Names and triggers default by row number, so later rows move up with their values written out.
    std::vector<std::pair<juce::String, int>> moved;
    for (int k = row + 1; k < rows; ++k) moved.push_back({ split->rowName(k), split->trigger(k).pack() });
    for (int k = row; k < rows; ++k)
    {
        const auto id = [k](const char* prefix) { return juce::Identifier(prefix + juce::String(k + 1)); };
        const auto next = [k](const char* prefix) { return juce::Identifier(prefix + juce::String(k + 2)); };
        if (k + 1 < rows)
        {
            split->state.setProperty(id("composerMidi_name"), moved[(size_t) (k - row)].first, &history);
            split->state.setProperty(id("composerMidi_trigger"), moved[(size_t) (k - row)].second, &history);
            split->state.setProperty(id("composerMidi_skipFirst"), split->state.getProperty(next("composerMidi_skipFirst"), 0), &history);
            if (split->state.hasProperty(next("composerMidi_out"))) split->state.setProperty(id("composerMidi_out"), split->state[next("composerMidi_out")], &history);
            else split->state.removeProperty(id("composerMidi_out"), &history);
        }
        else
            for (const auto* prefix : { "composerMidi_name", "composerMidi_trigger", "composerMidi_out", "composerMidi_skipFirst" }) split->state.removeProperty(id(prefix), &history);
    }
    // Parameters move through themselves (their stored values follow, undoable), so playback sees them now.
    for (int k = row; k < rows; ++k)
        split->advances[(size_t) k].parameter->setParameter(k + 1 < rows ? split->advances[(size_t) k + 1].get() : 0.0f, juce::sendNotificationSync);
    const int active = juce::roundToInt(split->active.parameter->getCurrentBaseValue());
    if (active >= row) split->active.parameter->setParameter(static_cast<float>(active > row ? active - 1 : 0), juce::sendNotificationSync);
    split->setSetting("rows", rows - 1, &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

int ProjectSession::rackPlayingArticulation(const juce::String& rackID, const juce::String& id) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* split = type != nullptr ? dynamic_cast<rackNode::ArticulationSplitNode*>(findNode(*type, id)) : nullptr;
    return split != nullptr ? split->playingRow() : -1;
}

std::optional<std::pair<int, int>> ProjectSession::instrumentRange(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    auto* guard = track != nullptr ? rackNode::firstOnPath<rackNode::RangeGuardNode>(*track) : nullptr;
    if (guard == nullptr || !guard->isEnabled()) return std::nullopt;
    return guard->range();
}

juce::Result ProjectSession::setRackNodeValue(const juce::String& rackID, const juce::String& id, const juce::String& key, double value)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* plugin = type != nullptr ? findNode(*type, id) : nullptr;
    if (plugin == nullptr) return juce::Result::fail("The node no longer exists.");
    if (!std::isfinite(value)) return juce::Result::fail("Enter a number.");
    auto& history = edit->getUndoManager();
    if (auto* gain = dynamic_cast<rackNode::GainNode*>(plugin); gain != nullptr && (key == "invertLeft" || key == "invertRight"))
    {
        auto& flag = key == "invertLeft" ? gain->invertLeft : gain->invertRight;
        if (flag.get() == (value != 0.0)) return juce::Result::ok();
        if (!channelGesture) history.beginNewTransaction("Phase invert");
        flag = value != 0.0;
    }
    else if (auto* crossover = dynamic_cast<rackNode::CrossoverNode*>(plugin); crossover != nullptr && key == "bands")
    {
        const int bands = juce::roundToInt(value);
        if (bands < rackNode::minimumBands || bands > rackNode::maximumBands)
            return juce::Result::fail("A crossover has 2 to 5 bands.");
        if (bands == crossover->bands()) return juce::Result::ok();
        stop();
        history.beginNewTransaction("Crossover bands");
        // Cables from bands that no longer exist go with them, inside the same undo step.
        std::vector<std::tuple<int, te::EditItemID, int>> doomed;
        for (const auto* connection : type->getConnections())
            if (connection->sourceID.get() == plugin->itemID && connection->sourcePin.get() > bands * 2)
                doomed.push_back({ connection->sourcePin.get(), connection->destID.get(), connection->destPin.get() });
        for (const auto& [sourcePin, dest, destPin] : doomed) type->removeConnection(plugin->itemID, sourcePin, dest, destPin);
        crossover->bandsValue = bands;
        // The band count sets the node's channel count, which the playback graph reads when built.
        edit->restartPlayback();
    }
    else if (auto* split = dynamic_cast<rackNode::SplitNode*>(plugin);
             split != nullptr && ((key == "zones" && dynamic_cast<rackNode::KeySplitNode*>(plugin) != nullptr)
                                  || (key == "rows" && dynamic_cast<rackNode::ArticulationSplitNode*>(plugin) != nullptr)))
    {
        auto* keys = dynamic_cast<rackNode::KeySplitNode*>(plugin);
        auto* articulations = dynamic_cast<rackNode::ArticulationSplitNode*>(plugin);
        const int zones = juce::roundToInt(value);
        if (keys != nullptr && (zones < rackNode::minimumZones || zones > rackNode::maximumZones)) return juce::Result::fail("A key split has 2 to 8 zones.");
        if (articulations != nullptr && (zones < rackNode::minimumRows || zones > rackNode::maximumRows))
            return juce::Result::fail("An articulation split has 1 to 16 rows.");
        if (zones == split->zones()) return juce::Result::ok();
        if (articulations != nullptr)
            if (auto result = validateArticulationTargetChange(*edit, id, [&](directions::Target& target)
            {
                while (static_cast<int>(target.rows.size()) > zones) { target.rowTokens.erase(target.rows.back()); target.rows.pop_back(); }
                while (static_cast<int>(target.rows.size()) < zones)
                {
                    const auto future = "new-articulation-row-" + juce::String(static_cast<int>(target.rows.size()));
                    target.rows.push_back(future); target.rowTokens[future] = juce::Uuid().toString();
                }
                target.initialRow = target.rows[static_cast<size_t>(juce::jlimit(0, zones - 1, juce::roundToInt(articulations->active.parameter->getCurrentBaseValue())))];
            }); result.failed()) return result;
        stop();
        history.beginNewTransaction(keys != nullptr ? "Key split zones" : "Articulation rows");
        auto outlets = outletsOf(*type, *plugin);
        // Zones that go take their cables with them; new zones start an octave above the last split.
        for (int z = static_cast<int>(outlets.size()) - 1; z >= zones; --z) outlets[(size_t) z]->deleteFromParent();
        for (int z = static_cast<int>(outlets.size()); z < zones; ++z)
        {
            if (keys != nullptr && z >= 1)
            {
                auto& next = keys->splits[(size_t) z - 1];
                const auto below = z >= 2 ? keys->splits[(size_t) z - 2].value.get() : -12.0f;
                next.value = std::min(127.0f, below + 12.0f);
            }
            // A new articulation row takes a free keyswitch, starting from its own default.
            if (articulations != nullptr)
            {
                auto trigger = rackNode::ArticulationSplitNode::defaultTrigger(z);
                const auto taken = [&](const rackNode::Trigger& t)
                { for (int r = 0; r < z; ++r) if (articulations->trigger(r) == t) return true; return false; };
                while (taken(trigger) && trigger.number < 127) ++trigger.number;
                plugin->state.setProperty("composerMidi_trigger" + juce::String(z + 1), taken(trigger) ? rackNode::Trigger {}.pack() : trigger.pack(), &history);
            }
            if (!addOutlet(*edit, *type, *plugin, z)) { history.undoCurrentTransactionOnly(); return juce::Result::fail("The zone could not be added."); }
        }
        if (articulations != nullptr && juce::roundToInt(articulations->active.value.get()) >= zones)
            articulations->active.value.setValue(static_cast<float>(zones - 1), &history);
        split->setSetting(keys != nullptr ? "zones" : "rows", zones, &history);
    }
    else if (auto* midi = dynamic_cast<rackNode::MidiNode*>(plugin); midi != nullptr && midi->setting(key).has_value())
    {
        const int setting = juce::roundToInt(value);
        if (*midi->setting(key) == setting) return juce::Result::ok();
        if (!channelGesture) history.beginNewTransaction("Rack node setting");
        if (const auto result = midi->setSetting(key, setting, &history); result.failed()) return result;
        // D59.4: the Pump's lookahead is its latency, which the playback graph reads when built.
        if (dynamic_cast<rackNode::PumpNode*>(plugin) != nullptr && key == "lookahead") edit->restartPlayback();
    }
    else if (auto parameter = plugin->getAutomatableParameterByID(key))
    {
        // A mapped parameter follows its macro; its range is edited in the mapping editor.
        if (const auto driver = macroMapping(rackID, id, key); driver.isNotEmpty())
            return juce::Result::fail("Mapped to " + driver + ": edit its range in the mapping editor.");
        const auto range = parameter->getValueRange();
        const auto clamped = juce::jlimit(range.getStart(), range.getEnd(), static_cast<float>(value));
        if (juce::approximatelyEqual(parameter->getCurrentBaseValue(), clamped)) return juce::Result::ok();
        if (auto result = validateArticulationBase(*edit, *parameter, clamped); result.failed()) return result;
        // A knob or fader drag is one channel gesture: one undo step for the whole movement.
        if (!channelGesture) history.beginNewTransaction("Rack node " + parameter->getParameterName());
        parameter->setParameter(clamped, juce::sendNotificationSync);
    }
    else return juce::Result::fail("Unknown node setting.");
    if (!channelGesture) history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

//==============================================================================
// D59.2 macros. Tracktion owns values, names and assignments; Composer keeps its own settings as
// extra properties on the same trees (macro kind, pin, learned CC; mapping values, curve, invert),
// so everything is saved, undone and later carried by a rack preset together.
namespace
{
const juce::Identifier kindID { "composerKind" }, pinnedID { "composerPinned" }, ccID { "composerCC" },
    channelID { "composerChannel" }, deviceID { "composerDevice" }, at0ID { "composerAt0" }, at100ID { "composerAt100" },
    curveID { "composerCurve" }, invertID { "composerInvert" }, exposedID { "composerExposed" },
    pinnedShownID { "composerPinnedMacrosShown" }, powerMacroID { "composerPowerMacro" }, powerAt0ID { "composerPowerAt0" },
    powerAt100ID { "composerPowerAt100" }, powerInvertID { "composerPowerInvert" };

te::MacroParameter* findMacro(te::RackType& rack, const juce::String& id)
{
    for (auto* macro : rack.getMacroParameters())
        if (macro->paramID == id) return macro;
    return nullptr;
}

te::MacroParameter::Assignment* assignmentOf(te::AutomatableParameter& parameter, te::MacroParameter& macro)
{
    for (auto* assignment : parameter.getAssignments())
        if (auto* found = dynamic_cast<te::MacroParameter::Assignment*>(assignment); found != nullptr && found->isForModifierSource(macro))
            return found;
    return nullptr;
}

// Every parameter of the rack's nodes a macro can drive, node by node in rack order.
template <typename Visit>
void forEachRackParameter(te::RackType& rack, Visit&& visit)
{
    for (auto* plugin : rack.getPlugins())
        for (auto* parameter : plugin->getAutomatableParameters())
            visit(*plugin, *parameter);
}

// Tracktion's assignment is a bend (-0.5..0.5, 0 linear) on an input range; Composer's curves are
// fixed points of it. Equal power sits close to the sine law; Step narrows the input to its midpoint.
void applyMapping(te::MacroParameter::Assignment& assignment, const ProjectSession::MacroMapping& mapping, juce::UndoManager* undo)
{
    const auto lo = static_cast<float>(mapping.invert ? mapping.at100 : mapping.at0);
    const auto hi = static_cast<float>(mapping.invert ? mapping.at0 : mapping.at100);
    float bend = 0.0f;
    switch (mapping.curve)
    {
        case ProjectSession::MacroCurve::exponential: bend = 0.45f; break;
        case ProjectSession::MacroCurve::logarithmic: bend = -0.45f; break;
        case ProjectSession::MacroCurve::equalPower: bend = -0.3f; break;
        default: break;
    }
    const bool step = mapping.curve == ProjectSession::MacroCurve::step;
    assignment.offset = lo;
    assignment.value = hi - lo;
    assignment.curve = bend;
    assignment.inputStart = step ? 0.499f : 0.0f;
    assignment.inputEnd = step ? 0.501f : 1.0f;
    auto state = assignment.state;
    state.setProperty(at0ID, mapping.at0, undo);
    state.setProperty(at100ID, mapping.at100, undo);
    state.setProperty(curveID, static_cast<int>(mapping.curve), undo);
    state.setProperty(invertID, mapping.invert, undo);
}

ProjectSession::MacroMapping mappingOf(te::Plugin& plugin, te::AutomatableParameter& parameter, te::MacroParameter::Assignment& assignment)
{
    ProjectSession::MacroMapping mapping;
    mapping.node = plugin.itemID.toString();
    mapping.parameter = parameter.paramID;
    mapping.label = plugin.getName() + juce::String::fromUTF8(" › ") + parameter.getParameterName();
    const auto& state = assignment.state;
    mapping.at0 = state.getProperty(at0ID, assignment.offset.get());
    mapping.at100 = state.getProperty(at100ID, assignment.offset.get() + assignment.value.get());
    mapping.curve = static_cast<ProjectSession::MacroCurve>(juce::jlimit(0, 4, static_cast<int>(state.getProperty(curveID, 0))));
    mapping.invert = state.getProperty(invertID, false);
    return mapping;
}

// A node's power follows a macro through properties on the node, since it has no parameter.
bool followsPower(te::Plugin& plugin, const te::MacroParameter& macro)
{
    return plugin.canBeDisabled() && plugin.state[powerMacroID].toString() == macro.paramID;
}

ProjectSession::MacroMapping powerMappingOf(te::Plugin& plugin)
{
    ProjectSession::MacroMapping mapping;
    mapping.node = plugin.itemID.toString();
    mapping.parameter = ProjectSession::nodePower;
    mapping.label = plugin.getName() + juce::String::fromUTF8(" › Power");
    mapping.at0 = plugin.state.getProperty(powerAt0ID, 0.0);
    mapping.at100 = plugin.state.getProperty(powerAt100ID, 1.0);
    mapping.invert = plugin.state.getProperty(powerInvertID, false);
    return mapping;
}

std::vector<te::Plugin*> powerTargets(te::RackType& rack, const te::MacroParameter& macro)
{
    std::vector<te::Plugin*> result;
    for (auto* plugin : rack.getPlugins())
        if (followsPower(*plugin, macro)) result.push_back(plugin);
    return result;
}

ProjectSession::Macro describeMacro(te::RackType& rack, te::MacroParameter& macro)
{
    ProjectSession::Macro result;
    result.id = macro.paramID;
    result.name = macro.macroName.get();
    result.kind = static_cast<ProjectSession::MacroKind>(juce::jlimit(0, 2, static_cast<int>(macro.state.getProperty(kindID, 0))));
    result.value = macro.getCurrentBaseValue(); // D59.4: a modulated macro sits at its base
    result.defaultValue = macro.getDefaultValue().value_or(0.0f);
    result.pinned = macro.state.getProperty(pinnedID, false);
    result.cc = macro.state.getProperty(ccID, -1);
    result.channel = macro.state.getProperty(channelID, 0);
    result.device = macro.state[deviceID].toString();
    forEachRackParameter(rack, [&](te::Plugin& plugin, te::AutomatableParameter& parameter)
    {
        if (auto* assignment = assignmentOf(parameter, macro)) result.mappings.push_back(mappingOf(plugin, parameter, *assignment));
    });
    for (auto* plugin : powerTargets(rack, macro)) result.mappings.push_back(powerMappingOf(*plugin));
    return result;
}

// The node of a power row: power rows follow the parameter rows, in describeMacro order.
te::Plugin* powerAt(te::RackType& rack, te::MacroParameter& macro, int index)
{
    int rows = 0;
    forEachRackParameter(rack, [&](te::Plugin&, te::AutomatableParameter& parameter) { if (assignmentOf(parameter, macro) != nullptr) ++rows; });
    const auto targets = powerTargets(rack, macro);
    return index >= rows && index - rows < static_cast<int>(targets.size()) ? targets[static_cast<size_t>(index - rows)] : nullptr;
}

// The parameter's assignment for one mapping row of a macro, in describeMacro order.
std::pair<te::AutomatableParameter*, te::MacroParameter::Assignment*> mappingAt(te::RackType& rack, te::MacroParameter& macro, int index)
{
    std::pair<te::AutomatableParameter*, te::MacroParameter::Assignment*> found {};
    int row = 0;
    forEachRackParameter(rack, [&](te::Plugin&, te::AutomatableParameter& parameter)
    {
        if (auto* assignment = assignmentOf(parameter, macro); assignment != nullptr && row++ == index) found = { &parameter, assignment };
    });
    return found;
}

// `undo` null: a performance gesture (a controller) switches power without an undo step.
void followMacros(te::Edit& edit, te::MacroParameter& macro, juce::UndoManager* undo)
{
    const auto now = edit.getTransport().getPosition();
    for (auto parameter : te::getAllParametersBeingModifiedBy(edit, macro)) parameter->updateFromAutomationSources(now);
    // Power: on at or above half way between the mapped values at the two ends.
    // shortcut: follows only macro moves made through the session, not macro automation; hook D61's playback when it lands.
    const auto value = static_cast<double>(macro.getCurrentValue());
    for (auto type : edit.getRackList().getTypes())
        for (auto* plugin : powerTargets(*type, macro))
        {
            const auto mapping = powerMappingOf(*plugin);
            const auto lo = mapping.invert ? mapping.at100 : mapping.at0, hi = mapping.invert ? mapping.at0 : mapping.at100;
            const bool on = lo + (hi - lo) * value >= 0.5;
            if (plugin->isEnabled() != on) plugin->state.setProperty(te::IDs::enabled, on, undo);
        }
}

// Removes an assignment and leaves the target where the macro had put it.
void releaseTarget(te::AutomatableParameter& parameter, te::MacroParameter::Assignment& assignment)
{
    const auto effective = parameter.getCurrentValue();
    parameter.removeModifier(assignment);
    parameter.setParameter(effective, juce::sendNotificationSync);
}
}

std::vector<ProjectSession::Macro> ProjectSession::macros(const juce::String& rackID) const
{
    std::vector<Macro> result;
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return result;
    for (auto* macro : type->getMacroParameters()) result.push_back(describeMacro(*type, *macro));
    return result;
}

std::optional<ProjectSession::Macro> ProjectSession::macro(const juce::String& rackID, const juce::String& macroID) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* found = type != nullptr ? findMacro(*type, macroID) : nullptr;
    if (found == nullptr) return std::nullopt;
    return describeMacro(*type, *found);
}

juce::Result ProjectSession::setMacroCount(const juce::String& rackID, int count)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    if (count < 1 || count > maximumMacros) return juce::Result::fail("A rack has 1 to 16 macros.");
    auto current = type->getMacroParameters();
    if (current.size() == count) return juce::Result::ok();
    for (int i = current.size() - 1; i >= count; --i)
        for (auto parameter : te::getAllParametersBeingModifiedBy(*edit, *current[i]))
            if (auto result = validateArticulationBase(*edit, *parameter, parameter->getCurrentValue()); result.failed()) return result;
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Macro count");
    auto& list = type->getMacroParameterListForWriting();
    for (int i = current.size(); i < count; ++i) list.createMacroParameter();
    // The highest macros go, with their mappings; their targets stay where the macro left them.
    for (int i = current.size() - 1; i >= count; --i)
    {
        auto macro = current[i];
        if (mapMacroID == macro->paramID) armMacroMap({}, {});
        for (auto parameter : te::getAllParametersBeingModifiedBy(*edit, *macro))
            if (auto* assignment = assignmentOf(*parameter, *macro)) releaseTarget(*parameter, *assignment);
        for (auto* plugin : powerTargets(*type, *macro)) plugin->state.removeProperty(powerMacroID, &history);
        list.removeMacroParameter(*macro);
    }
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setMacroValue(const juce::String& rackID, const juce::String& macroID, double value)
{
    if (macroID == morphMacro) return setMorph(rackID, value); // D59.4: the pinned morph
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* macro = type != nullptr ? findMacro(*type, macroID) : nullptr;
    if (macro == nullptr) return juce::Result::fail("The macro no longer exists.");
    if (!std::isfinite(value)) return juce::Result::fail("Enter a number.");
    const auto clamped = juce::jlimit(0.0f, 1.0f, static_cast<float>(value));
    if (juce::approximatelyEqual(macro->getCurrentBaseValue(), clamped)) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    if (!channelGesture) history.beginNewTransaction("Macro " + macro->macroName.get());
    macro->setParameter(clamped, juce::sendNotificationSync);
    followMacros(*edit, *macro, &edit->getUndoManager());
    if (!channelGesture) history.beginNewTransaction();
    ++macroRevision;
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::resetMacro(const juce::String& rackID, const juce::String& macroID)
{
    if (macroID == morphMacro) return setMorph(rackID, 0.0);
    const auto found = macro(rackID, macroID);
    if (!found) return juce::Result::fail("The macro no longer exists.");
    return setMacroValue(rackID, macroID, found->defaultValue);
}

juce::Result ProjectSession::renameMacro(const juce::String& rackID, const juce::String& macroID, const juce::String& name)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* macro = type != nullptr ? findMacro(*type, macroID) : nullptr;
    if (macro == nullptr) return juce::Result::fail("The macro no longer exists.");
    const auto trimmed = name.trim();
    if (trimmed.isEmpty()) return juce::Result::fail("A macro needs a name.");
    if (trimmed == macro->macroName.get()) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Rename macro");
    macro->macroName = trimmed;
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setMacroKind(const juce::String& rackID, const juce::String& macroID, MacroKind kind)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* macro = type != nullptr ? findMacro(*type, macroID) : nullptr;
    if (macro == nullptr) return juce::Result::fail("The macro no longer exists.");
    if (static_cast<int>(macro->state.getProperty(kindID, 0)) == static_cast<int>(kind)) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Macro type");
    macro->state.setProperty(kindID, static_cast<int>(kind), &history);
    // A toggle or a button rests at an end: off unless it was past half way.
    if (kind != MacroKind::knob) macro->setParameter(kind == MacroKind::toggle && macro->getCurrentValue() >= 0.5f ? 1.0f : 0.0f, juce::sendNotificationSync);
    followMacros(*edit, *macro, &edit->getUndoManager());
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setMacroDefault(const juce::String& rackID, const juce::String& macroID, double value)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* macro = type != nullptr ? findMacro(*type, macroID) : nullptr;
    if (macro == nullptr) return juce::Result::fail("The macro no longer exists.");
    if (!std::isfinite(value)) return juce::Result::fail("Enter a number.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Macro default");
    macro->defaultValue = juce::jlimit(0.0f, 1.0f, static_cast<float>(value));
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setMacroPinned(const juce::String& rackID, const juce::String& macroID, bool pinned)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* macro = type != nullptr ? findMacro(*type, macroID) : nullptr;
    if (macro == nullptr) return juce::Result::fail("The macro no longer exists.");
    if (static_cast<bool>(macro->state.getProperty(pinnedID, false)) == pinned) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(pinned ? "Pin macro" : "Unpin macro");
    macro->state.setProperty(pinnedID, pinned, &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::String ProjectSession::macroMapping(const juce::String& rackID, const juce::String& node, const juce::String& parameterID) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* plugin = type != nullptr ? findNode(*type, node) : nullptr;
    if (plugin != nullptr && parameterID == nodePower)
    {
        for (auto* macro : type->getMacroParameters())
            if (followsPower(*plugin, *macro)) return macro->macroName.get();
        return {};
    }
    auto parameter = plugin != nullptr ? plugin->getAutomatableParameterByID(parameterID) : nullptr;
    if (parameter == nullptr) return {};
    for (auto* macro : type->getMacroParameters())
        if (assignmentOf(*parameter, *macro) != nullptr) return macro->macroName.get();
    return {};
}

juce::Result ProjectSession::mapMacro(const juce::String& rackID, const juce::String& macroID, const juce::String& node, const juce::String& parameterID)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* macro = type != nullptr ? findMacro(*type, macroID) : nullptr;
    if (macro == nullptr) return juce::Result::fail("The macro no longer exists.");
    auto* plugin = findNode(*type, node);
    // D59.4: the morph sets the macros, so no macro may drive it.
    if (plugin != nullptr && isHidden(*plugin)) return juce::Result::fail("The morph moves the macros; a macro cannot map it.");
    if (plugin != nullptr && parameterID == nodePower)
    {
        if (!plugin->canBeDisabled()) return juce::Result::fail("That node cannot be bypassed.");
        if (followsPower(*plugin, *macro)) return juce::Result::ok();
        if (const auto other = macroMapping(rackID, node, parameterID); other.isNotEmpty())
            return juce::Result::fail(plugin->getName() + " power is already mapped to " + other + ".");
        auto& history = edit->getUndoManager();
        history.beginNewTransaction("Map macro");
        for (const auto& id : { powerAt0ID, powerAt100ID, powerInvertID }) plugin->state.removeProperty(id, &history);
        plugin->state.setProperty(powerMacroID, macroID, &history);
        followMacros(*edit, *macro, &history);
        history.beginNewTransaction();
        modified = true;
        return juce::Result::ok();
    }
    auto parameter = plugin != nullptr ? plugin->getAutomatableParameterByID(parameterID) : nullptr;
    if (parameter == nullptr) return juce::Result::fail("A macro maps parameters of its own rack's nodes.");
    if (assignmentOf(*parameter, *macro) != nullptr) return juce::Result::ok();
    if (const auto other = macroMapping(rackID, node, parameterID); other.isNotEmpty())
        return juce::Result::fail(parameter->getParameterName() + " is already mapped to " + other + ".");
    if (auto result = validateArticulationBase(*edit, *parameter, parameter->getValueRange().getStart()); result.failed()) return result;
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Map macro");
    // The base rests at the minimum, so the assignment alone sets the value between its two ends.
    parameter->setParameter(parameter->getValueRange().getStart(), juce::sendNotificationSync);
    auto added = parameter->addModifier(*macro, 1.0f, 0.0f, 0.0f);
    auto* assignment = dynamic_cast<te::MacroParameter::Assignment*>(added.get());
    if (assignment == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("That parameter cannot follow a macro."); }
    applyMapping(*assignment, {}, &history);
    followMacros(*edit, *macro, &edit->getUndoManager());
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setMacroMapping(const juce::String& rackID, const juce::String& macroID, int index, const MacroMapping& mapping)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* macro = type != nullptr ? findMacro(*type, macroID) : nullptr;
    if (macro == nullptr) return juce::Result::fail("The macro no longer exists.");
    const auto [parameter, assignment] = mappingAt(*type, *macro, index);
    auto* power = assignment == nullptr ? powerAt(*type, *macro, index) : nullptr;
    if (assignment == nullptr && power == nullptr) return juce::Result::fail("The mapping no longer exists.");
    if (!std::isfinite(mapping.at0) || !std::isfinite(mapping.at100)) return juce::Result::fail("Enter a number.");
    auto clean = mapping;
    clean.at0 = juce::jlimit(0.0, 1.0, mapping.at0);
    clean.at100 = juce::jlimit(0.0, 1.0, mapping.at100);
    auto& history = edit->getUndoManager();
    if (!channelGesture) history.beginNewTransaction("Edit macro mapping");
    if (power != nullptr)
    {
        power->state.setProperty(powerAt0ID, clean.at0, &history);
        power->state.setProperty(powerAt100ID, clean.at100, &history);
        power->state.setProperty(powerInvertID, clean.invert, &history);
    }
    else applyMapping(*assignment, clean, &history);
    followMacros(*edit, *macro, &edit->getUndoManager());
    if (!channelGesture) history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::unmapMacro(const juce::String& rackID, const juce::String& macroID, int index)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* macro = type != nullptr ? findMacro(*type, macroID) : nullptr;
    if (macro == nullptr) return juce::Result::fail("The macro no longer exists.");
    const auto [parameter, assignment] = mappingAt(*type, *macro, index);
    auto* power = assignment == nullptr ? powerAt(*type, *macro, index) : nullptr;
    if (assignment == nullptr && power == nullptr) return juce::Result::fail("The mapping no longer exists.");
    auto& history = edit->getUndoManager();
    if (parameter != nullptr)
        if (auto result = validateArticulationBase(*edit, *parameter, parameter->getCurrentValue()); result.failed()) return result;
    history.beginNewTransaction("Remove macro mapping");
    // A released node keeps the power state the macro left it in.
    if (power != nullptr) for (const auto& id : { powerMacroID, powerAt0ID, powerAt100ID, powerInvertID }) power->state.removeProperty(id, &history);
    else releaseTarget(*parameter, *assignment);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

double ProjectSession::rackParameterNormalised(const juce::String& rackID, const juce::String& node, const juce::String& parameterID) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* plugin = type != nullptr ? findNode(*type, node) : nullptr;
    if (plugin != nullptr && parameterID == nodePower) return plugin->isEnabled() ? 1.0 : 0.0;
    auto parameter = plugin != nullptr ? plugin->getAutomatableParameterByID(parameterID) : nullptr;
    if (parameter == nullptr) return 0.0;
    if (const auto view = modulationView(rackID, node, parameterID)) return view->base; // D59.4: the knob sits at its base
    return parameter->getCurrentNormalisedValue();
}

juce::Result ProjectSession::setRackParameterNormalised(const juce::String& rackID, const juce::String& node, const juce::String& parameterID, double value)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* plugin = type != nullptr ? findNode(*type, node) : nullptr;
    auto parameter = plugin != nullptr ? plugin->getAutomatableParameterByID(parameterID) : nullptr;
    if (parameter == nullptr) return juce::Result::fail("The parameter no longer exists.");
    return setRackNodeValue(rackID, node, parameterID, parameter->valueRange.convertFrom0to1(juce::jlimit(0.0f, 1.0f, static_cast<float>(value))));
}

juce::String ProjectSession::rackParameterText(const juce::String& rackID, const juce::String& node, const juce::String& parameterID, double normalised) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* plugin = type != nullptr ? findNode(*type, node) : nullptr;
    if (plugin != nullptr && parameterID == nodePower) return normalised >= 0.5 ? "On" : "Off";
    auto parameter = plugin != nullptr ? plugin->getAutomatableParameterByID(parameterID) : nullptr;
    if (parameter == nullptr) return {};
    const auto value = parameter->valueRange.convertFrom0to1(juce::jlimit(0.0f, 1.0f, static_cast<float>(normalised)));
    auto text = parameter->valueToString(value).trim();
    const auto label = parameter->getLabel().trim();
    if (label.isNotEmpty() && !text.endsWithIgnoreCase(label)) text << " " << label;
    return text;
}

std::optional<double> ProjectSession::parseRackParameter(const juce::String& rackID, const juce::String& node, const juce::String& parameterID, const juce::String& text) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* plugin = type != nullptr ? findNode(*type, node) : nullptr;
    auto parameter = plugin != nullptr ? plugin->getAutomatableParameterByID(parameterID) : nullptr;
    const auto trimmed = text.trim();
    if (plugin != nullptr && parameterID == nodePower)
    {
        if (trimmed.equalsIgnoreCase("on") || trimmed == "1") return 1.0;
        if (trimmed.equalsIgnoreCase("off") || trimmed == "0") return 0.0;
        return std::nullopt;
    }
    if (parameter == nullptr || trimmed.isEmpty()) return std::nullopt;
    if (trimmed.startsWithIgnoreCase("-inf") || trimmed.startsWith(juce::String::fromUTF8("−inf"))) return 0.0;
    const auto value = parameter->stringToValue(trimmed.replace(juce::String::fromUTF8("−"), "-"));
    if (!std::isfinite(value)) return std::nullopt;
    return parameter->valueRange.convertTo0to1(parameter->getValueRange().clipValue(value));
}

std::vector<ProjectSession::RackParameter> ProjectSession::rackParameters(const juce::String& rackID, const juce::String& node) const
{
    std::vector<RackParameter> result;
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* plugin = type != nullptr ? findNode(*type, node) : nullptr;
    if (plugin == nullptr) return result;
    for (auto* parameter : plugin->getAutomatableParameters()) result.push_back({ parameter->paramID, parameter->getParameterName() });
    return result;
}

juce::StringArray ProjectSession::exposedParameters(const juce::String& rackID, const juce::String& node) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* plugin = type != nullptr ? findNode(*type, node) : nullptr;
    if (plugin == nullptr) return {};
    return juce::StringArray::fromTokens(plugin->state[exposedID].toString(), "\n", {});
}

juce::Result ProjectSession::setExposedParameters(const juce::String& rackID, const juce::String& node, const juce::StringArray& ids)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* plugin = type != nullptr ? findNode(*type, node) : nullptr;
    if (plugin == nullptr) return juce::Result::fail("The node no longer exists.");
    juce::StringArray valid;
    for (const auto& id : ids)
        if (plugin->getAutomatableParameterByID(id) != nullptr) valid.addIfNotAlreadyThere(id);
    const auto joined = valid.joinIntoString("\n");
    if (joined == plugin->state[exposedID].toString()) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Node parameters");
    plugin->state.setProperty(exposedID, joined, &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

//==============================================================================
// Map mode: every parameter of the armed rack is watched; the first one touched by the host or a
// plugin window (not by automation or a macro) is mapped, on the message thread.
struct ProjectSession::MacroTouch : te::AutomatableParameter::Listener, juce::AsyncUpdater
{
    MacroTouch(ProjectSession& s, te::RackType& rack) : session(s)
    {
        forEachRackParameter(rack, [this](te::Plugin& plugin, te::AutomatableParameter& parameter)
        {
            parameter.addListener(this);
            watched.push_back({ &parameter, plugin.itemID.toString() });
        });
    }
    ~MacroTouch() override
    {
        cancelPendingUpdate();
        for (auto& [parameter, node] : watched) parameter->removeListener(this);
    }
    void curveHasChanged(te::AutomatableParameter&) override {}
    void parameterChangeGestureBegin(te::AutomatableParameter& parameter) override { touched(parameter); }
    void parameterChanged(te::AutomatableParameter& parameter, float) override { touched(parameter); }
    void touched(te::AutomatableParameter& parameter)
    {
        if (muted || session.channelGesture) return;
        for (auto& [candidate, node] : watched)
            if (candidate.get() == &parameter) { pending = { node, parameter.paramID }; triggerAsyncUpdate(); }
    }
    void handleAsyncUpdate() override
    {
        if (!pending) return;
        const auto [node, parameter] = *pending;
        pending.reset();
        if (session.macroMapping(session.mapRack, node, parameter).isNotEmpty()) return;
        const juce::ScopedValueSetter<bool> quiet(muted, true);
        const auto result = session.mapMacro(session.mapRack, session.mapMacroID, node, parameter);
        if (result.wasOk() && session.onMacrosChanged) session.onMacrosChanged();
    }
    ProjectSession& session;
    std::vector<std::pair<te::AutomatableParameter::Ptr, juce::String>> watched;
    std::optional<std::pair<juce::String, juce::String>> pending;
    bool muted = false;
};

void ProjectSession::armMacroMap(const juce::String& rackID, const juce::String& macroID)
{
    macroTouch.reset();
    mapRack.clear();
    mapMacroID.clear();
    auto type = edit && macroID.isNotEmpty() ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr || findMacro(*type, macroID) == nullptr) return;
    mapRack = rackID;
    mapMacroID = macroID;
    macroTouch = std::make_shared<MacroTouch>(*this, *type);
}

//==============================================================================
// Macro MIDI: one listener per physical input. Learning takes the next controller; otherwise
// controllers that some macro learned are queued for the message thread.
struct ProjectSession::MacroMidi : juce::AsyncUpdater
{
    struct Ear : te::PhysicalMidiInputDevice::Listener
    {
        Ear(MacroMidi& o, te::PhysicalMidiInputDevice& d) : owner(o), device(&d), name(d.getName()) {}
        void handleIncomingMidiMessage(const juce::MidiMessage& m) override
        {
            if (!m.isController()) return;
            {
                const juce::SpinLock::ScopedLockType lock(owner.lock);
                if (owner.queue.size() >= 256) return;
                owner.queue.push_back({ name, m.getChannel(), m.getControllerNumber(), m.getControllerValue() });
            }
            owner.triggerAsyncUpdate();
        }
        MacroMidi& owner;
        te::PhysicalMidiInputDevice* device;
        juce::String name;
    };
    struct Event { juce::String device; int channel, controller, value; };
    explicit MacroMidi(ProjectSession& s) : session(s) { queue.reserve(256); }
    ~MacroMidi() override { cancelPendingUpdate(); detach(); }
    void sync()
    {
        const auto devices = session.engine->getDeviceManager().getMidiInDevices();
        // A vanished device must never be touched again: only current device objects are detached.
        std::erase_if(ears, [&](const auto& ear)
        {
            return std::none_of(devices.begin(), devices.end(), [&](const auto& d) { return d.get() == ear->device; });
        });
        for (const auto& device : devices)
            if (auto* physical = dynamic_cast<te::PhysicalMidiInputDevice*>(device.get()))
                if (std::none_of(ears.begin(), ears.end(), [&](const auto& ear) { return ear->device == physical; }))
                {
                    ears.push_back(std::make_unique<Ear>(*this, *physical));
                    physical->addListener(ears.back().get());
                }
    }
    void detach()
    {
        for (const auto& device : session.engine->getDeviceManager().getMidiInDevices())
            for (const auto& ear : ears)
                if (ear->device == device.get()) ear->device->removeListener(ear.get());
        ears.clear();
    }
    void handleAsyncUpdate() override
    {
        std::vector<Event> events;
        { const juce::SpinLock::ScopedLockType lock(this->lock); events.swap(queue); queue.reserve(256); }
        for (const auto& event : events) session.receiveMacroController(event.device, event.channel, event.controller, event.value);
    }
    ProjectSession& session;
    std::vector<std::unique_ptr<Ear>> ears;
    juce::SpinLock lock;
    std::vector<Event> queue;
    juce::String learnRack, learnMacro;
};

void ProjectSession::syncMacroMidi()
{
    if (!macroMidi) macroMidi = std::make_shared<MacroMidi>(*this);
    macroMidi->sync();
}

void ProjectSession::releaseMacroListeners()
{
    macroTouch.reset();
    macroMidi.reset();
}

void ProjectSession::learnMacroMidi(const juce::String& rackID, const juce::String& macroID)
{
    syncMacroMidi();
    macroMidi->learnRack = rackID;
    macroMidi->learnMacro = macroID;
}

juce::String ProjectSession::learningMacro() const { return macroMidi ? macroMidi->learnMacro : juce::String(); }

juce::Result ProjectSession::clearMacroMidi(const juce::String& rackID, const juce::String& macroID)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* macro = type != nullptr ? findMacro(*type, macroID) : nullptr;
    if (macro == nullptr) return juce::Result::fail("The macro no longer exists.");
    if (macroMidi && macroMidi->learnMacro == macroID) macroMidi->learnMacro.clear();
    if (static_cast<int>(macro->state.getProperty(ccID, -1)) < 0) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Clear macro MIDI");
    for (const auto& id : { ccID, channelID, deviceID }) macro->state.removeProperty(id, &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

void ProjectSession::receiveMacroController(const juce::String& device, int channel, int controller, int value)
{
    if (!edit) return;
    bool changed = false;
    if (macroMidi && macroMidi->learnMacro.isNotEmpty())
    {
        auto type = findRack(*edit, macroMidi->learnRack);
        if (auto* macro = type != nullptr ? findMacro(*type, macroMidi->learnMacro) : nullptr)
        {
            auto& history = edit->getUndoManager();
            history.beginNewTransaction("Learn macro MIDI");
            macro->state.setProperty(ccID, controller, &history);
            macro->state.setProperty(channelID, channel, &history);
            macro->state.setProperty(deviceID, device, &history);
            history.beginNewTransaction();
            modified = true;
        }
        macroMidi->learnMacro.clear();
        if (onMacrosChanged) onMacrosChanged();
        return;
    }
    for (auto type : edit->getRackList().getTypes())
        for (auto* macro : type->getMacroParameters())
        {
            const auto& state = macro->state;
            if (static_cast<int>(state.getProperty(ccID, -1)) != controller || static_cast<int>(state.getProperty(channelID, 0)) != channel) continue;
            if (state[deviceID].toString().isNotEmpty() && state[deviceID].toString() != device) continue;
            // A controller move is a performance gesture, not an edit: no undo step.
            // The tree takes the value first without the undo manager, so setParameter finds it unchanged.
            macro->value.setValue(value / 127.0f, nullptr);
            macro->setParameter(value / 127.0f, juce::sendNotificationSync);
            followMacros(*edit, *macro, nullptr);
            changed = true;
        }
    if (changed) ++macroRevision;
}

juce::String ProjectSession::macroValueText(const juce::String& rackID, const Macro& macro) const
{
    if (macro.id == morphMacro) return juce::String(juce::roundToInt(macro.value * 100.0)) + " %";
    if (macro.mappings.size() == 1)
    {
        const auto& target = macro.mappings.front();
        const auto text = rackParameterText(rackID, target.node, target.parameter, rackParameterNormalised(rackID, target.node, target.parameter));
        if (text.isNotEmpty()) return text;
    }
    return juce::String(juce::roundToInt(macro.value * 100.0)) + " %";
}

void ProjectSession::syncMacrosFromState()
{
    if (!edit) return;
    // D59.4: the morph rejoins its stored value too; the macros were restored with it.
    for (auto type : edit->getRackList().getTypes())
        if (auto* morph = morphOf(*type); morph != nullptr && !juce::approximatelyEqual(morph->morphValue.get(), morph->morph->getCurrentBaseValue()))
        {
            morph->morph->setParameter(morph->morphValue.get(), juce::sendNotificationSync);
            morph->applied = morph->morph->getCurrentValue();
        }
    for (auto type : edit->getRackList().getTypes())
        for (auto* macro : type->getMacroParameters())
            if (!juce::approximatelyEqual(macro->value.get(), macro->getCurrentBaseValue()))
            {
                // The undo already restored the power switches, so no new undo step either.
                macro->setParameter(macro->value.get(), juce::sendNotificationSync);
                followMacros(*edit, *macro, nullptr);
                ++macroRevision;
            }
}

std::vector<std::pair<juce::String, ProjectSession::Macro>> ProjectSession::pinnedMacros(const juce::ValueTree& track) const
{
    std::vector<std::pair<juce::String, Macro>> result;
    for (const auto& rack : racks(track))
    {
        for (auto& macro : macros(rack.id))
            if (macro.pinned) result.push_back({ rack.id, macro });
        // D59.4: a pinned morph sits after the rack's macros, as a knob.
        if (const auto s = snapshots(rack.id); s.pinned)
        {
            Macro morph;
            morph.id = morphMacro;
            morph.name = "Morph";
            morph.value = s.morph;
            morph.pinned = true;
            result.push_back({ rack.id, morph });
        }
    }
    return result;
}

bool ProjectSession::hasPinnedMacros(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return false;
    for (auto* instance : trackRacks(*track))
    {
        for (auto* macro : instance->type->getMacroParameters())
            if (static_cast<bool>(macro->state.getProperty(pinnedID, false))) return true;
        for (auto* plugin : instance->type->getPlugins())
            if (plugin->getPluginType() == rackNode::morphType && static_cast<bool>(plugin->state.getProperty(pinnedID, false))) return true;
    }
    return false;
}

bool ProjectSession::pinnedMacrosShown(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    return track == nullptr || static_cast<bool>(track->state.getProperty(pinnedShownID, true));
}

juce::Result ProjectSession::setPinnedMacrosShown(const juce::ValueTree& identity, bool shown)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (pinnedMacrosShown(identity) == shown) return juce::Result::ok();
    // A view setting: saved with the document, not an undo step.
    track->state.setProperty(pinnedShownID, shown, nullptr);
    modified = true;
    return juce::Result::ok();
}

//==============================================================================
void ProjectSession::dropMacroModulations()
{
    if (!edit) return;
    for (auto* type : edit->getRackList().getTypes())
        if (auto* macros = type->getMacroParameterList())
        {
            auto list = macros->state.getChildWithName(te::IDs::MODIFIERASSIGNMENTS);
            for (int i = list.getNumChildren(); --i >= 0;)
                if (list.getChild(i).hasType(modulation::assignmentType)) list.removeChild(i, nullptr);
        }
}

// D59.4 modulation: COMPOSERMOD assignments on the targets' modifier states (Source/Modulation.h).
namespace
{
namespace mod = composer::modulation;

// A mod target: a parameter of a node shown in the graph (not a macro, not the hidden morph).
te::AutomatableParameter* modulationTarget(te::RackType& rack, const juce::String& node, const juce::String& parameter)
{
    auto* plugin = findNode(rack, node);
    return plugin != nullptr && !isHidden(*plugin) ? plugin->getAutomatableParameterByID(parameter).get() : nullptr;
}

rackNode::ModulatorNode* modulatorIn(te::RackType& rack, const juce::String& id)
{
    return dynamic_cast<rackNode::ModulatorNode*>(findNode(rack, id));
}

juce::ValueTree modulationOf(te::AutomatableParameter& target, const te::EditItemID& source)
{
    for (auto child : target.parentState.getChildWithName(te::IDs::MODIFIERASSIGNMENTS))
        if (child.hasType(mod::assignmentType) && child[te::IDs::paramID].toString() == target.paramID
            && te::EditItemID::fromProperty(child, te::IDs::source) == source)
            return child;
    return {};
}

// Every modulatable control of a rack with its node's ID.
template <typename Visit>
void forEachModulatable(te::RackType& rack, Visit&& visit)
{
    for (auto* plugin : rack.getPlugins())
        if (!isHidden(*plugin))
            for (auto* parameter : plugin->getAutomatableParameters()) visit(plugin->itemID.toString(), *parameter);
}

// What a modulator currently adds to a parameter, normalised.
double modulationNow(te::RackType& rack, te::AutomatableParameter& target, bool span, bool low)
{
    double total = 0.0;
    for (auto child : target.parentState.getChildWithName(te::IDs::MODIFIERASSIGNMENTS))
    {
        if (!child.hasType(mod::assignmentType) || child[te::IDs::paramID].toString() != target.paramID) continue;
        auto* source = modulatorIn(rack, te::EditItemID::fromProperty(child, te::IDs::source).toString());
        if (source == nullptr || !source->modulationOn()) continue;
        const auto amount = static_cast<float>(child.getProperty(te::IDs::value, 0.0));
        const int curve = child.getProperty(mod::curveProperty, 0);
        const bool invert = child.getProperty(mod::invertProperty, false);
        if (!span) { total += mod::contribution(source->modulationValue(), source->modulationBipolar(), amount, curve, invert); continue; }
        // The swing: the contribution at the source's two extremes.
        const auto a = mod::contribution(source->modulationBipolar() ? -1.0f : 0.0f, source->modulationBipolar(), amount, curve, invert);
        const auto b = mod::contribution(1.0f, source->modulationBipolar(), amount, curve, invert);
        total += low ? std::min(a, b) : std::max(a, b);
    }
    return total;
}

// Nodes reached from a node through mod cables (source -> target node): a new cable may not let its
// target reach its source. Macros and the morph take no mod cables, so they close no loop.
bool reaches(te::RackType& rack, const juce::String& from, const juce::String& goal)
{
    std::multimap<juce::String, juce::String> edges;
    forEachModulatable(rack, [&](const juce::String& owner, te::AutomatableParameter& parameter)
    {
        for (auto child : parameter.parentState.getChildWithName(te::IDs::MODIFIERASSIGNMENTS))
            if (child[te::IDs::paramID].toString() == parameter.paramID && child.hasType(mod::assignmentType))
                edges.insert({ te::EditItemID::fromProperty(child, te::IDs::source).toString(), owner });
    });
    std::set<juce::String> seen;
    std::vector<juce::String> open { from };
    while (!open.empty())
    {
        const auto here = open.back();
        open.pop_back();
        if (here == goal) return true;
        if (!seen.insert(here).second) continue;
        const auto [first, last] = edges.equal_range(here);
        for (auto it = first; it != last; ++it) open.push_back(it->second);
    }
    return false;
}
}

std::vector<ProjectSession::Modulation> ProjectSession::modulations(const juce::String& rackID) const
{
    std::vector<Modulation> result;
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return result;
    forEachModulatable(*type, [&](const juce::String& owner, te::AutomatableParameter& parameter)
    {
        for (auto child : parameter.parentState.getChildWithName(te::IDs::MODIFIERASSIGNMENTS))
        {
            if (!child.hasType(mod::assignmentType) || child[te::IDs::paramID].toString() != parameter.paramID) continue;
            auto* source = modulatorIn(*type, te::EditItemID::fromProperty(child, te::IDs::source).toString());
            if (source == nullptr) continue;
            Modulation m;
            m.source = source->itemID.toString();
            m.sourceName = source->getName();
            m.node = owner;
            m.parameter = parameter.paramID;
            m.label = findNode(*type, owner)->getName() + juce::String::fromUTF8(" › ") + parameter.getParameterName();
            m.amount = child.getProperty(te::IDs::value, 0.5);
            m.curve = static_cast<MacroCurve>(juce::jlimit(0, 4, static_cast<int>(child.getProperty(mod::curveProperty, 0))));
            m.invert = child.getProperty(mod::invertProperty, false);
            result.push_back(m);
        }
    });
    return result;
}

bool ProjectSession::canModulate(const juce::String& rackID, const juce::String& source, const juce::String& node, const juce::String& parameter) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr || modulatorIn(*type, source) == nullptr) return false;
    if (node == source || parameter == nodePower || modulationTarget(*type, node, parameter) == nullptr) return false;
    return !reaches(*type, node, source);
}

juce::Result ProjectSession::modulate(const juce::String& rackID, const juce::String& source, const juce::String& node, const juce::String& parameter)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    auto* modulator = modulatorIn(*type, source);
    auto* target = modulationTarget(*type, node, parameter);
    if (modulator == nullptr || target == nullptr) return juce::Result::fail("That control cannot be modulated.");
    if (modulationOf(*target, modulator->itemID).isValid()) return juce::Result::ok();
    if (!canModulate(rackID, source, node, parameter)) return juce::Result::fail("That cable would close a modulation loop.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Modulate " + target->getParameterName());
    auto list = target->parentState.getOrCreateChildWithName(te::IDs::MODIFIERASSIGNMENTS, &history);
    list.appendChild(te::createValueTree(mod::assignmentType, te::IDs::source, modulator->itemID, te::IDs::paramID, target->paramID,
                                         te::IDs::value, 0.5f), &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setModulation(const juce::String& rackID, const Modulation& change)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* modulator = type != nullptr ? modulatorIn(*type, change.source) : nullptr;
    auto* target = type != nullptr ? modulationTarget(*type, change.node, change.parameter) : nullptr;
    auto state = modulator != nullptr && target != nullptr ? modulationOf(*target, modulator->itemID) : juce::ValueTree();
    if (!state.isValid()) return juce::Result::fail("The modulation no longer exists.");
    if (!std::isfinite(change.amount)) return juce::Result::fail("Enter a number.");
    const auto amount = juce::jlimit(-1.0f, 1.0f, static_cast<float>(change.amount));
    const int curve = static_cast<int>(change.curve);
    if (juce::approximatelyEqual(static_cast<float>(state.getProperty(te::IDs::value, 0.0)), amount)
        && static_cast<int>(state.getProperty(mod::curveProperty, 0)) == curve && static_cast<bool>(state.getProperty(mod::invertProperty, false)) == change.invert)
        return juce::Result::ok();
    auto& history = edit->getUndoManager();
    if (!channelGesture) history.beginNewTransaction("Modulation amount");
    state.setProperty(te::IDs::value, amount, &history);
    state.setProperty(mod::curveProperty, curve, &history);
    state.setProperty(mod::invertProperty, change.invert, &history);
    if (!channelGesture) history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::unmodulate(const juce::String& rackID, const juce::String& source, const juce::String& node, const juce::String& parameter)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* modulator = type != nullptr ? modulatorIn(*type, source) : nullptr;
    auto* target = type != nullptr ? modulationTarget(*type, node, parameter) : nullptr;
    auto state = modulator != nullptr && target != nullptr ? modulationOf(*target, modulator->itemID) : juce::ValueTree();
    if (!state.isValid()) return juce::Result::fail("The modulation no longer exists.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Remove modulation");
    state.getParent().removeChild(state, &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

std::optional<ProjectSession::ModulationView> ProjectSession::modulationView(const juce::String& rackID, const juce::String& node, const juce::String& parameter) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* target = type != nullptr ? modulationTarget(*type, node, parameter) : nullptr;
    if (target == nullptr) return std::nullopt;
    bool any = false;
    for (auto child : target->parentState.getChildWithName(te::IDs::MODIFIERASSIGNMENTS))
        any = any || (child.hasType(mod::assignmentType) && child[te::IDs::paramID].toString() == target->paramID);
    if (!any) return std::nullopt;
    ModulationView view;
    view.live = target->getCurrentNormalisedValue();
    // Tracktion keeps the base apart from what modifiers add. A macro-mapped control's base sits at its
    // minimum (D59.2), so there the base is the live value less what the modulators add now.
    // shortcut: that subtraction jitters while the LFO moves and drifts while the sum is clamped; record
    // each source's last contribution if mapped and modulated controls become common.
    bool mapped = false;
    for (auto child : target->parentState.getChildWithName(te::IDs::MODIFIERASSIGNMENTS))
        mapped = mapped || (child.hasType(te::IDs::MACRO) && child[te::IDs::paramID].toString() == target->paramID);
    view.base = mapped ? juce::jlimit(0.0, 1.0, view.live - modulationNow(*type, *target, false, false))
                       : static_cast<double>(target->getValueRange().getLength() > 0.0f
                             ? (target->getCurrentBaseValue() - target->getValueRange().getStart()) / target->getValueRange().getLength() : 0.0f);
    view.low = juce::jlimit(0.0, 1.0, view.base + modulationNow(*type, *target, true, true));
    view.high = juce::jlimit(0.0, 1.0, view.base + modulationNow(*type, *target, true, false));
    return view;
}

//==============================================================================
// D59.4 snapshots and morph.
namespace
{
// The macros between A and B at `at`; `undo` null for a performance move (automation, mod cable).
void applyMorph(te::Edit& edit, te::RackType& rack, rackNode::MorphNode& morph, float at, juce::UndoManager* undo)
{
    morph.applied = at;
    const auto a = morph.snapshot(false), b = morph.snapshot(true);
    for (auto* macro : rack.getMacroParameters())
    {
        const auto from = a.find(macro->paramID), to = b.find(macro->paramID);
        if (from == a.end() && to == b.end()) continue;
        const auto start = from != a.end() ? from->second : macro->getCurrentBaseValue();
        const auto end = to != b.end() ? to->second : macro->getCurrentBaseValue();
        const bool stepped = static_cast<int>(macro->state.getProperty(kindID, 0)) != 0; // toggle, momentary
        const auto value = stepped ? (at < 0.5f ? start : end) : start + (end - start) * at;
        if (juce::approximatelyEqual(macro->getCurrentBaseValue(), value)) continue;
        macro->setParameter(value, juce::sendNotificationSync);
        followMacros(edit, *macro, undo);
    }
}
}

ProjectSession::Snapshots ProjectSession::snapshots(const juce::String& rackID) const
{
    Snapshots result;
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* morph = type != nullptr ? morphOf(*type) : nullptr;
    if (morph == nullptr) return result;
    result.node = morph->itemID.toString();
    result.storedA = morph->stored(false);
    result.storedB = morph->stored(true);
    result.pinned = morph->state.getProperty(pinnedID, false);
    result.morph = morph->morph->getCurrentBaseValue();
    return result;
}

juce::Result ProjectSession::storeSnapshot(const juce::String& rackID, bool b)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(b ? "Store snapshot B" : "Store snapshot A");
    auto* morph = morphOf(*type);
    if (morph == nullptr)
    {
        stop();
        auto plugin = edit->getPluginCache().createNewPlugin(te::createValueTree(te::IDs::PLUGIN, te::IDs::type, rackNode::morphType));
        if (plugin == nullptr || !type->addPlugin(plugin, { 0.5f, 0.0f }, false))
            return juce::Result::fail("The snapshots could not be created.");
        morph = dynamic_cast<rackNode::MorphNode*>(plugin.get());
    }
    juce::StringArray values;
    for (auto* macro : type->getMacroParameters()) values.add(macro->paramID + "=" + juce::String(macro->getCurrentBaseValue(), 5));
    morph->state.setProperty(rackNode::MorphNode::snapshotID(b), values.joinIntoString(";"), &history);
    // Stored where the morph stands at that end, so the next move starts from what was just kept.
    if (morph->morph->getCurrentBaseValue() == (b ? 1.0f : 0.0f)) morph->applied = b ? 1.0f : 0.0f;
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setMorph(const juce::String& rackID, double value)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* morph = type != nullptr ? morphOf(*type) : nullptr;
    if (morph == nullptr) return juce::Result::fail("Store snapshot A or B first.");
    if (!std::isfinite(value)) return juce::Result::fail("Enter a number.");
    const auto at = juce::jlimit(0.0f, 1.0f, static_cast<float>(value));
    if (juce::approximatelyEqual(morph->morph->getCurrentBaseValue(), at) && juce::approximatelyEqual(morph->applied, at)) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    if (!channelGesture) history.beginNewTransaction("Morph");
    morph->morph->setParameter(at, juce::sendNotificationSync);
    applyMorph(*edit, *type, *morph, at, &history);
    if (!channelGesture) history.beginNewTransaction();
    ++macroRevision;
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setMorphPinned(const juce::String& rackID, bool pinned)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    auto* morph = type != nullptr ? morphOf(*type) : nullptr;
    if (morph == nullptr) return juce::Result::fail("Store snapshot A or B first.");
    if (static_cast<bool>(morph->state.getProperty(pinnedID, false)) == pinned) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(pinned ? "Pin morph" : "Unpin morph");
    morph->state.setProperty(pinnedID, pinned, &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

void ProjectSession::followMorphs()
{
    if (!edit) return;
    const auto now = edit->getTransport().getPosition();
    bool moved = false;
    for (auto type : edit->getRackList().getTypes())
        if (auto* morph = morphOf(*type))
        {
            // The morph's own node never plays, so its automation and mod cables are read here.
            if (morph->morph->isAutomationActive()) morph->morph->updateFromAutomationSources(now);
            const auto at = morph->morph->getCurrentValue();
            if (morph->applied < 0.0f) { morph->applied = at; continue; } // just loaded: the macros are as saved
            if (std::abs(at - morph->applied) < 1.0e-4f) continue;
            applyMorph(*edit, *type, *morph, at, nullptr);
            moved = true;
        }
    if (moved) ++macroRevision;
}

//==============================================================================
// D59.5 rack presets and templates.
namespace
{
const juce::Identifier presetKindID { "kind" }, presetVersionID { "version" };

// Template nodes take IDs from 1 up; every load remaps them, as it does a saved preset's.
struct TemplateRack
{
    TemplateRack(const juce::String& name, bool instrument) : instrument(instrument)
    {
        rack = newRackTree(name, false, ProjectSession::newRackMacros, [this] { return nextID(); });
    }
    te::EditItemID nextID() { return te::EditItemID::fromRawID(next++); }
    te::EditItemID node(const juce::String& type, juce::Point<float> at, const juce::String& caption = {})
    {
        const auto id = nextID();
        auto plugin = te::createValueTree(te::IDs::PLUGIN, te::IDs::type, type);
        id.writeID(plugin, nullptr);
        if (caption.isNotEmpty()) plugin.setProperty(rackNode::captionID, caption, nullptr);
        auto instance = te::createValueTree(te::IDs::PLUGININSTANCE, te::IDs::x, at.x, te::IDs::y, at.y);
        instance.appendChild(plugin, nullptr);
        rack.appendChild(instance, nullptr);
        return id;
    }
    // Channel pins: 0 MIDI, then audio from 1. An invalid ID is the rack's In or Out.
    void cable(te::EditItemID source, int sourcePin, te::EditItemID dest, int destPin)
    {
        rack.appendChild(te::createValueTree(te::IDs::CONNECTION, te::IDs::src, source, te::IDs::dst, dest,
                                             te::IDs::srcPin, sourcePin, te::IDs::dstPin, destPin), nullptr);
    }
    void stereo(te::EditItemID source, int sourceFirst, te::EditItemID dest, int destFirst)
    {
        cable(source, sourceFirst, dest, destFirst);
        cable(source, sourceFirst + 1, dest, destFirst + 1);
    }
    juce::ValueTree preset() const
    {
        juce::ValueTree result(ProjectSession::rackPresetType);
        result.setProperty(presetVersionID, 1, nullptr);
        result.setProperty(presetKindID, instrument ? "instrument" : "effect", nullptr);
        result.appendChild(rack, nullptr);
        return result;
    }
    juce::ValueTree rack;
    bool instrument;
    uint64_t next = 1;
};

// A plugin's cables, so a node taking its place can be cabled the same way.
struct HeldCable { bool outgoing; te::EditItemID other; int ownPin, otherPin; };
std::vector<HeldCable> cablesAt(te::RackType& rack, te::EditItemID node)
{
    std::vector<HeldCable> held;
    for (const auto* connection : rack.getConnections())
    {
        if (connection->sourceID.get() == node) held.push_back({ true, connection->destID.get(), connection->sourcePin.get(), connection->destPin.get() });
        else if (connection->destID.get() == node) held.push_back({ false, connection->sourceID.get(), connection->destPin.get(), connection->sourcePin.get() });
    }
    return held;
}

// Re-cables `held` onto `node`, skipping pins it does not have.
void recable(te::RackType& rack, te::EditItemID node, const std::vector<HeldCable>& held)
{
    for (const auto& cable : held)
    {
        if (cable.outgoing && rack.isConnectionLegal(node, cable.ownPin, cable.other, cable.otherPin))
            rack.addConnection(node, cable.ownPin, cable.other, cable.otherPin);
        else if (!cable.outgoing && rack.isConnectionLegal(cable.other, cable.otherPin, node, cable.ownPin))
            rack.addConnection(cable.other, cable.otherPin, node, cable.ownPin);
    }
}
}

// D59.5: Composer's own references inside a rack follow Tracktion's ID map: a split outlet's parent, a
// node power's macro and the snapshots' macro values. D94 runs it over whole track presets too.
void remapRackReferences(juce::ValueTree tree, const te::EditItemID::IDMap& map)
{
    const auto mapped = [&map](const juce::String& id)
    {
        const auto found = map.find(te::EditItemID::fromString(id));
        return found != map.end() ? found->second.toString() : id;
    };
    if (tree.hasProperty(rackNode::outletOfID)) tree.setProperty(rackNode::outletOfID, mapped(tree[rackNode::outletOfID].toString()), nullptr);
    if (tree.hasProperty(powerMacroID)) tree.setProperty(powerMacroID, mapped(tree[powerMacroID].toString()), nullptr);
    for (const bool b : { false, true })
    {
        const auto key = rackNode::MorphNode::snapshotID(b);
        if (!tree.hasProperty(key)) continue;
        juce::StringArray values;
        for (const auto& token : juce::StringArray::fromTokens(tree[key].toString(), ";", {}))
            values.add(mapped(token.upToFirstOccurrenceOf("=", false, false)) + token.fromFirstOccurrenceOf("=", true, false));
        tree.setProperty(key, values.joinIntoString(";"), nullptr);
    }
    for (auto child : tree) remapRackReferences(child, map);
}

// D59.5: a preset's rack with every ID new. Tracktion remaps IDs and the references it knows (cables,
// assignments, mod sources); Composer's own references follow the same map.
juce::ValueTree remappedRackTree(te::Edit& edit, const juce::ValueTree& presetRack)
{
    auto rack = presetRack.createCopy();
    te::EditItemID::IDMap map;
    te::EditItemID::remapIDs(rack, nullptr, edit, &map);
    remapRackReferences(rack, map);
    directions::OwnerTokens renewed;
    directions::renewOwnerTokens(rack, renewed);
    return rack;
}

juce::ValueTree ProjectSession::rackPreset(const juce::String& rackID) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return {};
    type->flushStateToValueTree();
    juce::ValueTree preset(rackPresetType);
    preset.setProperty(presetVersionID, 1, nullptr);
    preset.setProperty(presetKindID, isInstrumentRack(*edit, *type) ? "instrument" : "effect", nullptr);
    preset.appendChild(type->state.createCopy(), nullptr);
    return preset;
}

bool ProjectSession::presetIsInstrument(const juce::ValueTree& preset) { return preset[presetKindID].toString() == "instrument"; }

juce::StringArray ProjectSession::rackTemplates()
{
    return { juce::String::fromUTF8("Multiband compressor · 3 bands"), "M/S EQ", "Parallel compression", "Strings layer" };
}

juce::ValueTree ProjectSession::rackTemplate(const juce::String& name)
{
    const auto names = rackTemplates();
    const te::EditItemID io; // the rack's In or Out
    if (name == names[0])
    {
        TemplateRack rack("Multiband Comp 3", false);
        const auto split = rack.node(rackNode::crossoverType, { 0.25f, 0.5f });
        rack.stereo(io, 1, split, 1);
        int band = 0;
        for (const auto* caption : { "Low", "Mid", "High" })
        {
            const auto empty = rack.node(rackNode::emptyType, { 0.6f, 0.2f + 0.3f * static_cast<float>(band) }, caption);
            rack.stereo(split, 1 + band * 2, empty, 1);
            rack.stereo(empty, 1, io, 1);
            ++band;
        }
        return rack.preset();
    }
    if (name == names[1])
    {
        TemplateRack rack("M/S EQ", false);
        const auto encode = rack.node(rackNode::msEncodeType, { 0.2f, 0.5f });
        const auto mid = rack.node(rackNode::emptyType, { 0.5f, 0.3f }, "Mid");
        const auto side = rack.node(rackNode::emptyType, { 0.5f, 0.7f }, "Side");
        const auto decode = rack.node(rackNode::msDecodeType, { 0.8f, 0.5f });
        rack.stereo(io, 1, encode, 1);
        rack.stereo(encode, 1, mid, 1);
        rack.stereo(encode, 3, side, 1);
        rack.stereo(mid, 1, decode, 1);
        rack.stereo(side, 1, decode, 3);
        rack.stereo(decode, 1, io, 1);
        return rack.preset();
    }
    if (name == names[2])
    {
        TemplateRack rack("Parallel Comp", false);
        const auto wet = rack.node(rackNode::emptyType, { 0.4f, 0.65f }, "Compressor");
        const auto mix = rack.node(rackNode::mixType, { 0.75f, 0.4f });
        rack.stereo(io, 1, mix, 1);
        rack.stereo(io, 1, wet, 1);
        rack.stereo(wet, 1, mix, 3);
        rack.stereo(mix, 1, io, 1);
        return rack.preset();
    }
    if (name == names[3])
    {
        TemplateRack rack("Strings Layer", true);
        int layer = 0;
        for (const auto* caption : { "Violins", "Violas", "Cellos" })
        {
            const auto empty = rack.node(rackNode::emptyType, { 0.5f, 0.2f + 0.3f * static_cast<float>(layer++) }, caption);
            rack.cable(io, 0, empty, 0);
            rack.stereo(empty, 1, io, 1);
        }
        return rack.preset();
    }
    return {};
}

bool ProjectSession::rackIsEmpty(const juce::String& rackID) const
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return false;
    for (auto* plugin : type->getPlugins())
        if (!isHidden(*plugin)) return false;
    return true;
}

juce::Result ProjectSession::replaceRackNode(const juce::String& rackID, const juce::String& id, const juce::PluginDescription& description)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    te::Plugin::Ptr old = findNode(*type, id);
    auto* external = dynamic_cast<te::ExternalPlugin*>(old.get());
    if (old == nullptr || !(old->getPluginType() == rackNode::emptyType || (external != nullptr && external->isMissing())))
        return juce::Result::fail("Only an Empty node or a missing plugin can be replaced.");
    if (description.pluginFormatName != "VST3" && description.pluginFormatName != "AudioUnit")
        return juce::Result::fail("Choose a VST3 or Audio Unit plugin.");
    if (description.isInstrument && !isInstrumentRack(*edit, *type))
        return juce::Result::fail("Instruments go in an instrument rack, in the Plugin slot.");
    stop();
    engine->getPluginManager().knownPluginList.addType(description);
    auto plugin = edit->getPluginCache().createNewPlugin(te::ExternalPlugin::xmlTypeName, description);
    if (plugin == nullptr) return juce::Result::fail("Plugin creation failed; the rack is unchanged.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Replace rack node");
    plugin->initialiseFully();
    const auto at = type->getPluginPosition(old);
    const auto held = cablesAt(*type, old->itemID);
    old->windowState->closeWindowExplicitly();
    old->deleteFromParent();
    if (!type->addPlugin(plugin, at, false)) { history.undoCurrentTransactionOnly(); return juce::Result::fail("The plugin cannot live in a rack."); }
    recable(*type, plugin->itemID, held);
    history.beginNewTransaction();
    modified = true;
    showOnLoad(*plugin);
    return juce::Result::ok();
}

juce::Result ProjectSession::placeOnEmptyNode(const juce::String& rackID, const juce::String& emptyID, const juce::String& pluginID)
{
    auto type = edit ? findRack(*edit, rackID) : nullptr;
    if (type == nullptr) return juce::Result::fail("The rack no longer exists.");
    te::Plugin::Ptr empty = findNode(*type, emptyID);
    te::Plugin::Ptr plugin = findNode(*type, pluginID);
    if (empty == nullptr || empty->getPluginType() != rackNode::emptyType) return juce::Result::fail("Drop the plugin on an Empty node.");
    if (plugin == nullptr || dynamic_cast<te::ExternalPlugin*>(plugin.get()) == nullptr) return juce::Result::fail("Only a plugin node takes an Empty node's place.");
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Place plugin on Empty node");
    const auto at = type->getPluginPosition(empty);
    const auto held = cablesAt(*type, empty->itemID);
    // The plugin leaves its old cables behind: it now stands where the Empty stood.
    for (const auto& cable : cablesAt(*type, plugin->itemID))
    {
        if (cable.outgoing) type->removeConnection(plugin->itemID, cable.ownPin, cable.other, cable.otherPin);
        else type->removeConnection(cable.other, cable.otherPin, plugin->itemID, cable.ownPin);
    }
    empty->deleteFromParent();
    type->setPluginPosition(type->getPlugins().indexOf(plugin.get()), at);
    recable(*type, plugin->itemID, held);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

juce::File ProjectSession::rackLibraryRoot() const
{
    return rackLibrary != juce::File() ? rackLibrary
                                       : juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("Composer DAW").getChildFile("Racks");
}

void ProjectSession::setRackLibraryRoot(const juce::File& root) { rackLibrary = root; }

juce::File ProjectSession::trackLibraryRoot() const
{
    return trackLibrary != juce::File() ? trackLibrary
                                        : juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("Composer DAW").getChildFile("Tracks");
}

void ProjectSession::setTrackLibraryRoot(const juce::File& root) { trackLibrary = root; }

ProjectSession::BrowserView ProjectSession::browserView() const
{
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    BrowserView view;
    view.width = juce::jlimit(200, 400, properties.getIntValue("browserWidth", view.width));
    view.segment = juce::jlimit(0, 2, properties.getIntValue("browserSegment", view.segment));
    return view;
}

void ProjectSession::setBrowserView(BrowserView view)
{
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    properties.setValue("browserWidth", juce::jlimit(200, 400, view.width));
    properties.setValue("browserSegment", juce::jlimit(0, 2, view.segment));
}

juce::StringArray ProjectSession::favouritePlugins() const
{
    return juce::StringArray::fromLines(engine->getPropertyStorage().getPropertiesFile().getValue("browserFavourites"));
}

juce::StringArray ProjectSession::recentPlugins() const
{
    return juce::StringArray::fromLines(engine->getPropertyStorage().getPropertiesFile().getValue("pluginRecent"));
}

void ProjectSession::noteRecentPlugin(const juce::PluginDescription& plugin)
{
    auto list = recentPlugins();
    const auto id = plugin.createIdentifierString();
    list.removeString(id);
    list.insert(0, id);
    list.removeEmptyStrings();
    while (list.size() > 8) list.remove(list.size() - 1);
    engine->getPropertyStorage().getPropertiesFile().setValue("pluginRecent", list.joinIntoString("\n"));
}

juce::String ProjectSession::preferredPluginFormat() const
{
   #if JUCE_MAC
    const juce::String fallback = "AudioUnit";
   #else
    const juce::String fallback = "VST3";
   #endif
    const auto value = engine->getPropertyStorage().getPropertiesFile().getValue("pluginPreferredFormat", fallback);
    return value == "VST3" || value == "AudioUnit" ? value : fallback;
}

void ProjectSession::setPreferredPluginFormat(const juce::String& format)
{
    engine->getPropertyStorage().getPropertiesFile().setValue("pluginPreferredFormat", format == "VST3" ? "VST3" : "AudioUnit");
}

void ProjectSession::setFavouritePlugin(const juce::PluginDescription& plugin, bool favourite)
{
    auto list = favouritePlugins();
    const auto id = plugin.createIdentifierString();
    list.removeString(id);
    if (favourite) list.add(id);
    list.removeEmptyStrings();
    engine->getPropertyStorage().getPropertiesFile().setValue("browserFavourites", list.joinIntoString("\n"));
}
}
