#include "ProjectSession.h"

namespace te = tracktion;
namespace composer
{
using arrangementTrack::Block;
namespace arr = arrangementTrack;
namespace
{
constexpr double epsilon = 1.0e-6;
double beatOf(te::Edit& edit, te::TimePosition time) { return edit.tempoSequence.toBeats(time).inBeats(); }
te::TimePosition timeOf(te::Edit& edit, double beat) { return edit.tempoSequence.toTime(te::BeatPosition::fromBeats(beat)); }
std::vector<directions::Part> articulationSlices(te::Edit& edit, const std::vector<double>& cuts)
{
    std::vector<directions::Part> result;
    for (const auto& part : directions::parts(edit))
    {
        std::vector<double> edges { part.start, part.end };
        for (const auto cut : cuts) if (cut > part.start + epsilon && cut < part.end - epsilon) edges.push_back(cut);
        std::sort(edges.begin(), edges.end());
        edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
        for (size_t i = 1; i < edges.size(); ++i) result.push_back(directions::slice(part, edges[i - 1], edges[i], edit.tempoSequence));
    }
    return result;
}
}

juce::ValueTree ProjectSession::arrangementList(bool create)
{
    auto list = edit->state.getChildWithName(arr::list);
    if (!list.isValid() && create) list = edit->state.getOrCreateChildWithName(arr::list, &edit->getUndoManager());
    return list;
}
juce::ValueTree ProjectSession::findBlockTree(int id) const
{
    for (const auto& child : edit->state.getChildWithName(arr::list))
        if (child.hasType(arr::block) && static_cast<int>(child[arr::id]) == id) return child;
    return {};
}
std::vector<Block> ProjectSession::arrangementBlocks() const
{
    std::vector<Block> result;
    if (!edit) return result;
    for (const auto& child : edit->state.getChildWithName(arr::list))
    {
        if (!child.hasType(arr::block)) continue;
        Block b;
        b.id = static_cast<int>(child[arr::id]);
        b.name = child[arr::name].toString();
        const auto argb = static_cast<juce::uint32>(static_cast<juce::int64>(child[arr::colour]));
        if (argb != 0) b.colour = juce::Colour(argb);
        b.start = static_cast<double>(child[arr::start]);
        b.end = static_cast<double>(child[arr::end]);
        if (b.id > 0 && std::isfinite(b.start) && std::isfinite(b.end) && b.end > b.start) result.push_back(b);
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.start < b.start; });
    return result;
}
int ProjectSession::nextBlockId() const
{
    int highest = 0;
    for (const auto& child : edit->state.getChildWithName(arr::list)) highest = std::max(highest, static_cast<int>(child[arr::id]));
    return highest + 1;
}
bool ProjectSession::arrangementWelded() const
{
    return !static_cast<bool>(edit->state.getChildWithName(arr::list)[arr::loose]);
}
juce::Result ProjectSession::setArrangementWelded(bool welded)
{
    if (arrangementWelded() == welded) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(welded ? "Weld arrangement blocks" : "Loosen arrangement blocks");
    auto list = arrangementList(true);
    if (welded) list.removeProperty(arr::loose, &history);
    else list.setProperty(arr::loose, true, &history);
    modified = true;
    return juce::Result::ok();
}
bool ProjectSession::arrangementTrackShown() const
{
    return static_cast<bool>(edit->state.getChildWithName(arr::list)[arr::shown]);
}
void ProjectSession::setArrangementTrackShown(bool shown)
{
    if (arrangementTrackShown() == shown) return;
    arrangementList(true).setProperty(arr::shown, shown, nullptr);
    modified = true;
}

// --- Content helpers: every clip on a channel that holds parts, positions in beats -------------
std::vector<te::Clip*> ProjectSession::clipsWithin(double start, double end) const
{
    std::vector<te::Clip*> result;
    for (auto* track : channelTracks(*edit))
        if (trackRole::acceptsClips(trackRole::read(track->state)))
            for (auto* c : track->getClips())
            {
                const auto range = c->getPosition().time;
                if (beatOf(*edit, range.getStart()) >= start - epsilon && beatOf(*edit, range.getEnd()) <= end + epsilon)
                    result.push_back(c);
            }
    return result;
}
void ProjectSession::splitClipsAt(double beat)
{
    const auto time = timeOf(*edit, beat);
    for (auto* track : channelTracks(*edit))
    {
        if (!trackRole::acceptsClips(trackRole::read(track->state))) continue;
        std::vector<te::Clip*> crossing;
        for (auto* c : track->getClips())
        {
            const auto range = c->getPosition().time;
            if (beatOf(*edit, range.getStart()) < beat - epsilon && beatOf(*edit, range.getEnd()) > beat + epsilon)
                crossing.push_back(c);
        }
        for (auto* c : crossing)
            if (auto* right = track->splitClip(*c, time))
                for (auto* piece : { c, right })
                    if (auto* midi = dynamic_cast<te::MidiClip*>(piece))
                    {
                        const auto p = directions::describe(*midi);
                        if (p.loopLength == 0 && !p.changes.empty())
                        {
                            const auto base = directions::origin(p, edit->tempoSequence);
                            directions::write(midi->state, directions::shifted(p.changes, 0, true,
                                std::max(0.0, p.start - base), p.end - base), &edit->getUndoManager(), piece == right);
                        }
                    }
    }
}
void ProjectSession::placeClip(te::Clip& c, double startBeat, double lengthBeats)
{
    const auto range = te::TimeRange(timeOf(*edit, startBeat), timeOf(*edit, startBeat + lengthBeats));
    c.setPosition({ range, c.getPosition().offset });
}
te::Clip* ProjectSession::copyClip(te::Clip& source, double startBeat)
{
    auto* track = dynamic_cast<te::ClipTrack*>(source.getTrack());
    if (track == nullptr) return nullptr;
    const auto range = source.getPosition().time;
    const auto length = beatOf(*edit, range.getEnd()) - beatOf(*edit, range.getStart());
    auto state = source.state.createCopy();
    te::EditItemID::remapIDs(state, nullptr, *edit);
    state.removeProperty(te::IDs::linkID, nullptr); state.removeProperty(te::IDs::groupID, nullptr);
    if (auto* midi = dynamic_cast<te::MidiClip*>(&source)) directions::write(state, directions::describe(*midi).changes, nullptr, true);
    auto* added = track->insertClipWithState(state);
    if (added != nullptr) placeClip(*added, startBeat, length);
    return added;
}
// Every clip and block starting at or after `from` moves by `delta` beats; tempo, meter and markers stay.
void ProjectSession::shiftContentFrom(double from, double delta, int exceptBlock)
{
    for (auto* c : clipsWithin(from, std::numeric_limits<double>::max()))
    {
        const auto range = c->getPosition().time;
        const auto start = beatOf(*edit, range.getStart());
        placeClip(*c, start + delta, beatOf(*edit, range.getEnd()) - start);
    }
    auto& history = edit->getUndoManager();
    for (auto child : arrangementList(true))
        if (child.hasType(arr::block) && static_cast<int>(child[arr::id]) != exceptBlock
            && static_cast<double>(child[arr::start]) >= from - epsilon)
        {
            child.setProperty(arr::start, static_cast<double>(child[arr::start]) + delta, &history);
            child.setProperty(arr::end, static_cast<double>(child[arr::end]) + delta, &history);
        }
}

// --- Blocks ------------------------------------------------------------------------------------
juce::Result ProjectSession::addArrangementBlock(double start, double end, const juce::String& name, int* createdId)
{
    if (!std::isfinite(start) || !std::isfinite(end) || start < 0 || end <= start || !beatIsReachable(end))
        return juce::Result::fail("A block needs a start before its end inside the project.");
    if (name.trim().isEmpty()) return juce::Result::fail("Enter a block name.");
    for (const auto& b : arrangementBlocks())
        if (b.overlaps(start, end)) return juce::Result::fail("Blocks cannot overlap \"" + b.name + "\".");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Add arrangement block");
    const auto id = nextBlockId();
    juce::ValueTree block(arr::block);
    block.setProperty(arr::id, id, nullptr);
    block.setProperty(arr::name, name.trim(), nullptr);
    block.setProperty(arr::start, start, nullptr);
    block.setProperty(arr::end, end, nullptr);
    auto list = arrangementList(true);
    list.addChild(block, -1, &history);
    list.setProperty(arr::shown, true, nullptr);
    if (createdId != nullptr) *createdId = id;
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::renameArrangementBlock(int id, const juce::String& name)
{
    auto block = findBlockTree(id);
    if (!block.isValid()) return juce::Result::fail("Block no longer exists.");
    if (name.trim().isEmpty()) return juce::Result::fail("Enter a block name.");
    if (block[arr::name].toString() == name.trim()) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction("Rename arrangement block");
    block.setProperty(arr::name, name.trim(), &edit->getUndoManager());
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::setArrangementBlockColour(int id, juce::Colour colour)
{
    auto block = findBlockTree(id);
    if (!block.isValid()) return juce::Result::fail("Block no longer exists.");
    edit->getUndoManager().beginNewTransaction("Arrangement block colour");
    if (colour.getAlpha() == 0) block.removeProperty(arr::colour, &edit->getUndoManager());
    else block.setProperty(arr::colour, static_cast<juce::int64>(colour.getARGB()), &edit->getUndoManager());
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::resizeArrangementBlock(int id, double start, double end)
{
    auto block = findBlockTree(id);
    if (!block.isValid()) return juce::Result::fail("Block no longer exists.");
    if (!std::isfinite(start) || !std::isfinite(end) || start < 0 || end <= start || !beatIsReachable(end))
        return juce::Result::fail("A block needs a start before its end inside the project.");
    for (const auto& b : arrangementBlocks())
        if (b.id != id && b.overlaps(start, end)) return juce::Result::fail("Blocks cannot overlap \"" + b.name + "\".");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Resize arrangement block");
    block.setProperty(arr::start, start, &history);
    block.setProperty(arr::end, end, &history);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::moveArrangementBlock(int id, double newStart, bool copy)
{
    const auto blocks = arrangementBlocks();
    const auto source = std::find_if(blocks.begin(), blocks.end(), [id](const auto& b) { return b.id == id; });
    if (source == blocks.end()) return juce::Result::fail("Block no longer exists.");
    const auto b = *source;
    const auto delta = newStart - b.start;
    if (!std::isfinite(newStart) || newStart < 0 || !beatIsReachable(newStart + b.length()))
        return juce::Result::fail("The block would leave the project.");
    if (!copy && std::abs(delta) < epsilon) return juce::Result::ok();
    for (const auto& other : blocks)
        if ((copy || other.id != id) && other.overlaps(newStart, newStart + b.length()))
            return juce::Result::fail("Blocks cannot overlap \"" + other.name + "\".");
    if (arrangementWelded())
    {
        auto proposal = articulationSlices(*edit, { b.start, b.end });
        std::vector<directions::Part> copies;
        for (auto& part : proposal)
            if (part.start >= b.start - epsilon && part.end <= b.end + epsilon)
            {
                if (copy) { auto copied = part; copied.start += delta; copied.end += delta; copies.push_back(std::move(copied)); }
                else { part.start += delta; part.end += delta; }
            }
        proposal.insert(proposal.end(), copies.begin(), copies.end());
        if (auto result = directions::validate(*edit, proposal); result.failed()) return result;
    }
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(copy ? "Copy arrangement block" : "Move arrangement block");
    if (arrangementWelded())
    {
        splitClipsAt(b.start);
        splitClipsAt(b.end);
        for (auto* c : clipsWithin(b.start, b.end))
        {
            const auto range = c->getPosition().time;
            const auto start = beatOf(*edit, range.getStart());
            if (copy) copyClip(*c, start + delta);
            else placeClip(*c, start + delta, beatOf(*edit, range.getEnd()) - start);
        }
    }
    if (copy)
    {
        juce::ValueTree block = findBlockTree(id).createCopy();
        block.setProperty(arr::id, nextBlockId(), nullptr);
        block.setProperty(arr::start, newStart, nullptr);
        block.setProperty(arr::end, newStart + b.length(), nullptr);
        arrangementList(true).addChild(block, -1, &history);
    }
    else
    {
        auto block = findBlockTree(id);
        block.setProperty(arr::start, newStart, &history);
        block.setProperty(arr::end, newStart + b.length(), &history);
    }
    restoreSelection();
    reconcileCrossfades(); // D70: block edits move and cut audio parts too
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::deleteArrangementBlock(int id)
{
    auto block = findBlockTree(id);
    if (!block.isValid()) return juce::Result::fail("Block no longer exists.");
    const double start = block[arr::start], end = block[arr::end];
    if (arrangementWelded())
    {
        auto proposal = articulationSlices(*edit, { start, end });
        proposal.erase(std::remove_if(proposal.begin(), proposal.end(), [&](const auto& p)
            { return p.start >= start - epsilon && p.end <= end + epsilon; }), proposal.end());
        for (auto& p : proposal) if (p.start >= end - epsilon) { p.start += start - end; p.end += start - end; }
        if (auto result = directions::validate(*edit, proposal); result.failed()) return result;
    }
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Delete arrangement block");
    arrangementList(true).removeChild(block, &history);
    if (arrangementWelded())
    {
        splitClipsAt(start);
        splitClipsAt(end);
        for (auto* c : clipsWithin(start, end)) c->removeFromParent();
        shiftContentFrom(end, start - end);
    }
    auto list = playlist();
    list.erase(std::remove(list.begin(), list.end(), id), list.end());
    {
        juce::StringArray ids;
        for (auto entry : list) ids.add(juce::String(entry));
        arrangementList(true).setProperty(arr::playlist, ids.joinIntoString(" "), &history);
    }
    restoreSelection();
    reconcileCrossfades(); // D70: block edits move and cut audio parts too
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::insertArrangementBlock(double at, double length, const juce::String& name)
{
    if (!std::isfinite(at) || at < 0 || !std::isfinite(length) || length <= 0 || !beatIsReachable(at + length))
        return juce::Result::fail("A block needs a positive length inside the project.");
    if (name.trim().isEmpty()) return juce::Result::fail("Enter a block name.");
    const bool welded = arrangementWelded();
    for (const auto& b : arrangementBlocks())
        if (welded ? (at > b.start + epsilon && at < b.end - epsilon) : b.overlaps(at, at + length))
            return juce::Result::fail("Insert at a block edge, not inside \"" + b.name + "\".");
    if (welded)
    {
        auto proposal = articulationSlices(*edit, { at });
        for (auto& p : proposal) if (p.start >= at - epsilon) { p.start += length; p.end += length; }
        if (auto result = directions::validate(*edit, proposal); result.failed()) return result;
    }
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Insert arrangement block");
    if (welded)
    {
        splitClipsAt(at);
        shiftContentFrom(at, length);
    }
    juce::ValueTree block(arr::block);
    block.setProperty(arr::id, nextBlockId(), nullptr);
    block.setProperty(arr::name, name.trim(), nullptr);
    block.setProperty(arr::start, at, nullptr);
    block.setProperty(arr::end, at + length, nullptr);
    auto list = arrangementList(true);
    list.addChild(block, -1, &history);
    list.setProperty(arr::shown, true, nullptr);
    restoreSelection();
    reconcileCrossfades(); // D70: block edits move and cut audio parts too
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::duplicateArrangementBlock(int id)
{
    const auto blocks = arrangementBlocks();
    const auto source = std::find_if(blocks.begin(), blocks.end(), [id](const auto& b) { return b.id == id; });
    if (source == blocks.end()) return juce::Result::fail("Block no longer exists.");
    const auto b = *source;
    if (!arrangementWelded()) return moveArrangementBlock(id, b.end, true);
    if (!beatIsReachable(b.end + b.length())) return juce::Result::fail("The copy would leave the project.");
    auto proposal = articulationSlices(*edit, { b.start, b.end });
    std::vector<directions::Part> copies;
    for (auto& p : proposal)
    {
        if (p.start >= b.start - epsilon && p.end <= b.end + epsilon)
        { auto copy = p; copy.start += b.length(); copy.end += b.length(); copies.push_back(std::move(copy)); }
        if (p.start >= b.end - epsilon) { p.start += b.length(); p.end += b.length(); }
    }
    proposal.insert(proposal.end(), copies.begin(), copies.end());
    if (auto result = directions::validate(*edit, proposal); result.failed()) return result;
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Duplicate arrangement block");
    splitClipsAt(b.start);
    splitClipsAt(b.end);
    const auto content = clipsWithin(b.start, b.end);
    shiftContentFrom(b.end, b.length(), id);
    for (auto* c : content) copyClip(*c, beatOf(*edit, c->getPosition().time.getStart()) + b.length());
    juce::ValueTree block = findBlockTree(id).createCopy();
    block.setProperty(arr::id, nextBlockId(), nullptr);
    block.setProperty(arr::start, b.end, nullptr);
    block.setProperty(arr::end, b.end + b.length(), nullptr);
    arrangementList(true).addChild(block, -1, &history);
    restoreSelection();
    reconcileCrossfades(); // D70: block edits move and cut audio parts too
    modified = true;
    return juce::Result::ok();
}

// --- Playlist ----------------------------------------------------------------------------------
std::vector<int> ProjectSession::playlist() const
{
    std::vector<int> result;
    for (const auto& token : juce::StringArray::fromTokens(edit->state.getChildWithName(arr::list)[arr::playlist].toString(), " ", {}))
        if (findBlockTree(token.getIntValue()).isValid()) result.push_back(token.getIntValue());
    return result;
}
juce::Result ProjectSession::setPlaylist(const std::vector<int>& ids)
{
    juce::StringArray tokens;
    for (const auto id : ids)
    {
        if (!findBlockTree(id).isValid()) return juce::Result::fail("A playlist entry names a missing block.");
        tokens.add(juce::String(id));
    }
    if (playlist() == ids) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction("Edit playlist");
    arrangementList(true).setProperty(arr::playlist, tokens.joinIntoString(" "), &edit->getUndoManager());
    modified = true;
    return juce::Result::ok();
}
void ProjectSession::setPlaylistPlayback(bool on)
{
    playlistOn = on;
    playlistStarted = playlistPosted = false;
    playlistIdleTicks = 0;
    playlistEntry = -1;
    // shortcut: block-end jumps run on a 5 ms message-thread timer, so a jump can land up to ~5 ms
    // early or late; sample-accurate playlist playback needs an engine-side playback node.
    if (on && !playlistFollower) playlistFollower = std::make_unique<juce::TimedCallback>([this] { followPlaylist(); });
    if (playlistFollower)
    {
        if (on) playlistFollower->startTimer(5);
        else playlistFollower->stopTimer();
    }
}
juce::Result ProjectSession::startPlaylist()
{
    const auto entries = playlist();
    if (entries.empty()) return juce::Result::fail("The playlist is empty.");
    const auto first = findBlockTree(entries.front());
    if (isPlaying() || isRecording()) stop();
    auto result = moveTransport(static_cast<double>(first[arr::start]));
    if (result.failed()) return result;
    refreshMidiChase();
    setPlaylistPlayback(true);
    playlistEntry = 0;
    result = play();
    if (result.failed()) setPlaylistPlayback(false);
    return result;
}
void ProjectSession::stopPlaylist()
{
    if (!playlistOn) return;
    setPlaylistPlayback(false);
    stop();
}
void ProjectSession::followPlaylist()
{
    if (!playlistOn) return;
    // A transport stop ends the playlist once it has been seen playing; a locate briefly reports
    // "not playing", so only ~100 ms of stillness counts as a stop.
    if (!isPlaying())
    {
        if (playlistStarted && ++playlistIdleTicks >= 20) setPlaylistPlayback(false);
        return;
    }
    playlistStarted = true;
    playlistIdleTicks = 0;
    // The list itself is re-looked-up each tick: undo can replace it, and a new document brings another.
    playlistWatch.watch(edit->state.getChildWithName(arr::list));
    if (std::exchange(playlistWatch.stale, false)) { playlistEntries = playlist(); playlistBlocks = arrangementBlocks(); }
    const auto& entries = playlistEntries;
    const auto& blocks = playlistBlocks;
    const auto blockAt = [&](int entry) -> std::optional<Block>
    {
        if (entry < 0 || entry >= static_cast<int>(entries.size())) return {};
        for (const auto& b : blocks) if (b.id == entries[static_cast<size_t>(entry)]) return b;
        return {};
    };
    auto* context = edit->getTransport().getCurrentPlaybackContext();
    if (context == nullptr) return;
    // The engine's own playhead, not the latency-compensated audible time.
    const auto now = beatOf(*edit, context->getPosition());
    if (playlistPosted && !context->getPendingPositionChange())
    {
        // The posted jump ran (or a locate cancelled it): advance only if the engine landed in the next entry.
        playlistPosted = false;
        const auto next = blockAt(playlistEntry + 1);
        playlistEntry = next && now >= next->start - 0.01 && now < next->end ? playlistEntry + 1 : -1;
    }
    if (const auto current = blockAt(playlistEntry); !current || now < current->start - 0.01 || now > current->end + 1.0)
    {
        // A locate outside the current entry resynchronises to the first entry that holds the playhead.
        playlistEntry = -1;
        for (int i = 0; i < static_cast<int>(entries.size()); ++i)
            if (const auto b = blockAt(i); b && b->contains(now)) { playlistEntry = i; break; }
        if (playlistEntry < 0) return;
    }
    if (playlistPosted) return;
    const auto current = *blockAt(playlistEntry);
    const auto next = blockAt(playlistEntry + 1);
    // An entry starting where this one ends needs no jump, and Tracktion runs a jump to its own time at once.
    const bool adjacent = next && std::abs(next->start - current.end) < 1.0e-9;
    if (now < current.end - 1.0e-4)
    {
        // The engine jumps sample-accurately at the block end; the last entry stops from here.
        if (adjacent) {}
        else if (next)
        {
            context->postPosition(timeOf(*edit, next->start), timeOf(*edit, current.end));
            playlistPosted = true;
        }
        else if ((timeOf(*edit, current.end) - context->getPosition()).inSeconds() <= 0.005) stopPlaylist();
        return;
    }
    // Already past the end (a late resync): jump now.
    if (next)
    {
        ++playlistEntry;
        if (!adjacent && moveTransport(next->start).wasOk()) refreshMidiChase();
    }
    else stopPlaylist();
}
juce::Result ProjectSession::flattenPlaylist()
{
    const auto entries = playlist();
    const auto blocks = arrangementBlocks();
    if (entries.empty() || blocks.empty()) return juce::Result::fail("The playlist is empty.");
    const auto regionStart = blocks.front().start, regionEnd = blocks.back().end;
    double sequenceLength = 0;
    for (const auto id : entries)
        for (const auto& b : blocks) if (b.id == id) sequenceLength += b.length();
    if (!beatIsReachable(regionStart + sequenceLength + std::max(0.0, regionEnd - regionStart)))
        return juce::Result::fail("The flattened arrangement would leave the project.");
    std::vector<double> articulationCuts;
    for (const auto& b : blocks) { articulationCuts.push_back(b.start); articulationCuts.push_back(b.end); }
    auto proposal = articulationSlices(*edit, articulationCuts);
    std::map<int, std::vector<directions::Part>> capturedDirections;
    for (const auto& b : blocks)
        for (const auto& p : proposal)
            if (p.start >= b.start - epsilon && p.end <= b.end + epsilon) capturedDirections[b.id].push_back(p);
    proposal.erase(std::remove_if(proposal.begin(), proposal.end(), [&](const auto& p)
        { return p.start >= regionStart - epsilon && p.end <= regionEnd + epsilon; }), proposal.end());
    for (auto& p : proposal)
        if (p.start >= regionEnd - epsilon) { p.start += sequenceLength - (regionEnd - regionStart); p.end += sequenceLength - (regionEnd - regionStart); }
    auto articulationPosition = regionStart;
    for (const auto id : entries)
    {
        const auto& b = *std::find_if(blocks.begin(), blocks.end(), [id](const auto& candidate) { return candidate.id == id; });
        for (auto p : capturedDirections[id])
        { p.start += articulationPosition - b.start; p.end += articulationPosition - b.start; proposal.push_back(std::move(p)); }
        articulationPosition += b.length();
    }
    if (auto result = directions::validate(*edit, proposal); result.failed()) return result;
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Flatten playlist");
    for (const auto& b : blocks) { splitClipsAt(b.start); splitClipsAt(b.end); }
    // Capture every block's content before the region is cleared.
    struct Captured { te::ClipTrack* track; juce::ValueTree state; double offset, length; };
    std::map<int, std::vector<Captured>> content;
    for (const auto& b : blocks)
        for (auto* c : clipsWithin(b.start, b.end))
        {
            const auto range = c->getPosition().time;
            const auto start = beatOf(*edit, range.getStart());
            content[b.id].push_back({ dynamic_cast<te::ClipTrack*>(c->getTrack()), c->state.createCopy(),
                                      start - b.start, beatOf(*edit, range.getEnd()) - start });
        }
    splitClipsAt(regionStart);
    splitClipsAt(regionEnd);
    for (auto* c : clipsWithin(regionStart, regionEnd)) c->removeFromParent();
    auto list = arrangementList(true);
    for (const auto& b : blocks) list.removeChild(findBlockTree(b.id), &history);
    shiftContentFrom(regionEnd, sequenceLength - (regionEnd - regionStart));
    double position = regionStart;
    for (const auto id : entries)
    {
        const auto b = *std::find_if(blocks.begin(), blocks.end(), [id](const auto& candidate) { return candidate.id == id; });
        for (const auto& captured : content[id])
        {
            if (captured.track == nullptr) continue;
            auto state = captured.state.createCopy();
            te::EditItemID::remapIDs(state, nullptr, *edit);
            state.removeProperty(te::IDs::linkID, nullptr); state.removeProperty(te::IDs::groupID, nullptr);
            std::vector<directions::Direction> copiedDirections;
            if (directions::read(state, copiedDirections).wasOk()) directions::write(state, copiedDirections, nullptr, true);
            if (auto* added = captured.track->insertClipWithState(state))
                placeClip(*added, position + captured.offset, captured.length);
        }
        position += b.length();
    }
    // The timeline now is the linear song: the blocks are gone and the playlist starts over.
    list.setProperty(arr::playlist, juce::String(), &history);
    setPlaylistPlayback(false);
    restoreSelection();
    reconcileCrossfades(); // D70: block edits move and cut audio parts too
    modified = true;
    return juce::Result::ok();
}
}
