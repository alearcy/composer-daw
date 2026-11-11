#include "ProjectSession.h"
#include "RackPerformanceNodes.h"

namespace composer
{
int ProjectSession::rackConfiguredArticulation(const juce::String& rackID, const juce::String& node) const
{
    if (edit) for (auto* plugin : tracktion::getAllPlugins(*edit, false))
        if (plugin->itemID.toString() == node)
            if (auto* split = dynamic_cast<rackNode::ArticulationSplitNode*>(plugin))
                for (const auto& target : directions::targets(*edit))
                    if (target.rack == rackID && target.node == node)
                        return juce::roundToInt(split->active.parameter->getCurrentBaseValue());
    return 0;
}
juce::String ProjectSession::takeArticulationPlaybackError()
{
    if (!edit) return {};
    if (midi::opaqueMidiEncountered.exchange(false))
    { stop(); return directions::unsupportedPathMessage; }
    for (auto* plugin : tracktion::getAllPlugins(*edit, false))
    {
        bool capacity = false;
        if (auto* native = dynamic_cast<rackNode::MidiNode*>(plugin)) capacity = native->routingOverflow.exchange(false);
        if (auto* split = dynamic_cast<rackNode::ArticulationSplitNode*>(plugin))
        {
            if (split->invalidSends.exchange(false)) { stop(); return rackNode::invalidSendsError; }
            capacity = split->directionOverflow.exchange(false) || capacity;
            if (split->unavailableDirection.exchange(false) && unavailableArticulationsReported.insert(plugin->itemID.toString()).second)
                return "An articulation target is unavailable. Its notes were not rerouted.";
        }
        if (auto* arp = dynamic_cast<rackNode::ArpeggiatorNode*>(plugin)) capacity = arp->contextOverflow.exchange(false) || capacity;
        if (capacity)
        {
            stop();
            return "Articulation playback capacity exceeded. Playback stopped and owned notes were released.";
        }
    }
    return {};
}

juce::Result ProjectSession::validateArticulationPlayback() const
{
    if (!edit) return juce::Result::ok();
    for (auto* plugin : tracktion::getAllPlugins(*edit, false))
        if (auto* split = dynamic_cast<rackNode::ArticulationSplitNode*>(plugin); split != nullptr && !split->validSends())
            return juce::Result::fail(rackNode::invalidSendsError);
    const auto parts = directions::parts(*edit);
    for (const auto& target : directions::targets(*edit))
    {
        const bool used = std::any_of(parts.begin(), parts.end(), [&](const auto& part)
        {
            return part.track == target.track && std::any_of(part.changes.begin(), part.changes.end(), [&](const auto& d)
            { return d.rack == target.rack && d.node == target.node && d.nodeToken == target.nodeToken; });
        });
        if (used) for (auto* track : tracktion::getAudioTracks(*edit))
            if (track->state == target.track && directions::unsupportedMidiPath(*track, target.node))
                return juce::Result::fail(directions::unsupportedPathMessage);
    }
    return juce::Result::ok();
}

std::vector<directions::Direction> ProjectSession::articulationDirections(const juce::ValueTree& identity) const
{
    auto* part = findPart(identity);
    if (part == nullptr) return {};
    auto result = directions::describe(*part).changes;
    const auto targets = directions::targets(*edit);
    for (auto& d : result)
        for (const auto& target : targets)
            if (target.track == part->getTrack()->state && target.nodeToken == d.nodeToken
                && target.rack == d.rack && target.node == d.node)
                d.available = target.rowTokens.count(d.row) != 0 && target.rowTokens.at(d.row) == d.rowToken;
    return result;
}

juce::Result ProjectSession::compiledArticulationSpans(std::vector<directions::Span>& spans) const
{
    return directions::compile(directions::parts(*edit), directions::targets(*edit), edit->tempoSequence, spans);
}

std::optional<directions::Part> ProjectSession::articulationPart(const juce::ValueTree& identity) const
{
    if (auto* part = findPart(identity)) return directions::describe(*part);
    return {};
}
double ProjectSession::articulationSourceOrigin(const juce::ValueTree& identity) const
{
    if (auto part = articulationPart(identity)) return directions::origin(*part, edit->tempoSequence);
    return 0;
}
juce::Result ProjectSession::setArticulationDirection(const juce::ValueTree& identity, directions::Direction changed, juce::String* writtenID)
{
    juce::StringArray written;
    auto result = editArticulationDirections(identity, { std::move(changed) }, {}, &written);
    if (result.wasOk() && writtenID && !written.isEmpty()) *writtenID = written[0];
    return result;
}

juce::Result ProjectSession::editArticulationDirections(const juce::ValueTree& identity, std::vector<directions::Direction> changes,
                                                        const std::vector<juce::String>& removed, juce::StringArray* written)
{
    auto* part = findPart(identity);
    if (part == nullptr) return juce::Result::fail("Part no longer exists.");
    auto proposal = directions::describe(*part);
    const auto base = directions::origin(proposal, edit->tempoSequence);
    const auto from = proposal.loopLength > 0 ? proposal.loopStart : std::max(0.0, proposal.start - base);
    const auto end = proposal.loopLength > 0 ? proposal.loopStart + proposal.loopLength : proposal.end - base;
    auto targets = directions::targets(*edit);
    struct TokenWrite { juce::ValueTree state; juce::Identifier key; juce::String value; };
    std::vector<TokenWrite> tokenWrites;
    const auto ownerState = [&](const juce::String& id)
    {
        for (auto* plugin : tracktion::getAllPlugins(*edit, false)) if (plugin->itemID.toString() == id) return plugin->state;
        return juce::ValueTree();
    };
    for (const auto& id : removed)
        if (std::none_of(proposal.changes.begin(), proposal.changes.end(), [&](const auto& d) { return d.id == id; }))
            return juce::Result::fail("The articulation direction no longer exists.");
    std::erase_if(proposal.changes, [&](const auto& d) { return std::find(removed.begin(), removed.end(), d.id) != removed.end(); });
    const auto original = proposal.changes;
    std::set<juce::String> moving;
    for (const auto& change : changes) if (change.id.isNotEmpty())
    {
        if (!moving.insert(change.id).second || std::none_of(original.begin(), original.end(), [&](const auto& d) { return d.id == change.id; }))
            return juce::Result::fail("The articulation direction no longer exists.");
    }
    std::erase_if(proposal.changes, [&](const auto& d) { return moving.count(d.id) != 0; });
    juce::StringArray ids;
    for (auto& changed : changes)
    {
        if (!std::isfinite(changed.beat) || changed.beat < from - directions::epsilon || changed.beat >= end - directions::epsilon)
            return juce::Result::fail("The articulation direction is outside the part.");
        bool available = false;
        for (auto& target : targets)
        {
            if (target.track != proposal.track || target.rack != changed.rack || target.node != changed.node) continue;
            if (target.nodeToken.isEmpty())
            {
                target.nodeToken = juce::Uuid().toString();
                tokenWrites.push_back({ ownerState(target.node), directions::nodeTokenKey, target.nodeToken });
            }
            for (const auto& row : target.rows)
                if (target.rowTokens[row].isEmpty())
                {
                    target.rowTokens[row] = juce::Uuid().toString();
                    tokenWrites.push_back({ ownerState(row), directions::rowTokenKey, target.rowTokens[row] });
                }
            if (changed.nodeToken.isEmpty()) changed.nodeToken = target.nodeToken;
            if (changed.rowToken.isEmpty() && target.rowTokens.count(changed.row)) changed.rowToken = target.rowTokens.at(changed.row);
            available = changed.nodeToken == target.nodeToken && target.rowTokens.count(changed.row)
                && changed.rowToken == target.rowTokens.at(changed.row);
        }
        if (!available) return juce::Result::fail("That articulation target is unavailable on this part's track.");
        const auto destination = std::find_if(proposal.changes.begin(), proposal.changes.end(), [&](const auto& d)
            { return directions::sameTarget(d, changed) && std::abs(d.beat - changed.beat) < directions::epsilon; });
        if (changed.id.isEmpty()) changed.id = destination != proposal.changes.end() ? destination->id : juce::Uuid().toString();
        proposal.changes.erase(std::remove_if(proposal.changes.begin(), proposal.changes.end(), [&](const auto& d)
            { return d.id == changed.id || (directions::sameTarget(d, changed) && std::abs(d.beat - changed.beat) < directions::epsilon); }), proposal.changes.end());
        proposal.changes.push_back(changed);
        ids.add(changed.id);
    }
    std::vector<directions::Direction> canonical;
    juce::ValueTree holder("CLIP");
    holder.appendChild(directions::tree(proposal.changes), nullptr);
    if (auto result = directions::read(holder, canonical); result.failed()) return result;
    proposal.changes = std::move(canonical);
    if (auto result = directions::preflight(*edit, { proposal }, {}, &targets); result.failed()) return result;
    if (directions::tree(proposal.changes).isEquivalentTo(part->state.getChildWithName(directions::listType)))
    { if (written) *written = ids; return juce::Result::ok(); }
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction("Edit articulation directions");
    for (auto& write : tokenWrites) write.state.setProperty(write.key, write.value, &undo);
    directions::write(part->state, proposal.changes, &undo);
    undo.beginNewTransaction();
    modified = true;
    if (written) *written = ids;
    return juce::Result::ok();
}

juce::Result ProjectSession::deleteArticulationDirections(const juce::ValueTree& identity, const std::vector<juce::String>& ids)
{
    auto* part = findPart(identity);
    if (part == nullptr) return juce::Result::fail("Part no longer exists.");
    if (ids.empty()) return juce::Result::ok();
    auto proposal = directions::describe(*part);
    for (const auto& id : ids)
        if (std::none_of(proposal.changes.begin(), proposal.changes.end(), [&](const auto& d) { return d.id == id; }))
            return juce::Result::fail("The articulation direction no longer exists.");
    proposal.changes.erase(std::remove_if(proposal.changes.begin(), proposal.changes.end(), [&](const auto& d)
        { return std::find(ids.begin(), ids.end(), d.id) != ids.end(); }), proposal.changes.end());
    if (auto result = directions::preflight(*edit, { proposal }); result.failed()) return result;
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction("Delete articulation directions");
    directions::write(part->state, proposal.changes, &undo);
    undo.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
}
