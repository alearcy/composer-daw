#include "ProjectSession.h"
#include "ProjectPackage.h"

// D76 audio takes. A host wave clip keeps the takes and the comp (Source/AudioTakes.h) and never plays itself;
// its segments, ordinary wave clips marked with the host's id, play the comp with a crossfade at every cut.
// Every edit writes the host's state and rebuilds the segments in the same undo step, so playback, render,
// PDC and D70's fade path stay Tracktion's own and no real-time code changes. Message thread only.
namespace composer
{
namespace te = tracktion;
namespace at = audioTakes;

namespace
{
constexpr double epsilon = 1.0e-6;
bool isSegment(const juce::ValueTree& clip) { return clip.hasProperty(at::segmentOfID); }
double seconds(const juce::ValueTree& v, const juce::Identifier& id) { return static_cast<double>(v[id]); }
}

// ---- Finding hosts -----------------------------------------------------------------------------------
te::WaveAudioClip* ProjectSession::findAudioHost(const juce::ValueTree& identity) const
{
    auto* wave = findAudioPart(identity);
    return wave && at::isHost(wave->state) ? wave : nullptr;
}
std::vector<te::WaveAudioClip*> ProjectSession::audioHosts(te::AudioTrack& track) const
{
    std::vector<te::WaveAudioClip*> result;
    for (auto* item : track.getClips())
        if (auto* wave = dynamic_cast<te::WaveAudioClip*>(item); wave && !isSegment(wave->state) && at::isHost(wave->state))
            result.push_back(wave);
    std::sort(result.begin(), result.end(), [](auto* a, auto* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
    return result;
}
std::vector<te::WaveAudioClip*> ProjectSession::groupOf(te::WaveAudioClip& host) const
{
    std::vector<te::WaveAudioClip*> result { &host };
    const auto group = host.state[at::groupID].toString();
    if (group.isEmpty() || !edit) return result;
    for (auto* track : channelTracks(*edit))
        for (auto* other : audioHosts(*track))
            if (other != &host && other->state[at::groupID].toString() == group) result.push_back(other);
    return result;
}
bool ProjectSession::isAudioTakePart(const juce::ValueTree& part) const { return findAudioHost(part) != nullptr; }
bool ProjectSession::anyAudioTakePart(const std::vector<juce::ValueTree>& parts) const
{
    return std::any_of(parts.begin(), parts.end(), [this](const auto& part) { return isAudioTakePart(part); });
}
juce::Result ProjectSession::refuseAudioTakes(const std::vector<juce::ValueTree>& parts) const
{
    for (const auto& part : parts)
        if (auto* host = findAudioHost(part)) return juce::Result::fail(host->getName() + " " + flattenFirst);
    return juce::Result::ok();
}
double ProjectSession::contentOrigin(const te::WaveAudioClip& host) const
{
    const auto position = host.getPosition();
    return position.getStart().inSeconds() - position.getOffset().inSeconds();
}
at::Host ProjectSession::hostGeometry(const te::WaveAudioClip& host) const
{
    const auto position = host.getPosition();
    at::Host geometry;
    geometry.from = position.getOffset().inSeconds();
    geometry.to = geometry.from + position.getLength().inSeconds();
    geometry.fadeIn = host.getFadeIn().inSeconds();
    geometry.fadeOut = host.getFadeOut().inSeconds();
    geometry.fadeInShape = static_cast<int>(host.getFadeInType());
    geometry.fadeOutShape = static_cast<int>(host.getFadeOutType());
    geometry.gainDb = host.getGainDB();
    return geometry;
}
std::vector<double> ProjectSession::laneGains(const juce::ValueTree& track) const
{
    std::vector<double> result;
    for (const auto& lane : track.getChildWithName(takes::laneListID))
        result.push_back(std::clamp(at::number(lane, at::laneGainID), at::minimumGain, at::maximumGain));
    return result;
}

// ---- Segments ----------------------------------------------------------------------------------------
void ProjectSession::reconcileAudioTakes(juce::UndoManager* history)
{
    if (!edit) return;
    // D77: Tracktion's split and copies keep a clip plugin's item ID; each copy's gain stage gets its own.
    renewCopiedGainStages(history);
    for (auto* track : channelTracks(*edit)) reconcileAudioTakes(*track, history);
}
void ProjectSession::reconcileAudioTakes(te::AudioTrack& track, juce::UndoManager* history)
{
    std::map<juce::String, std::vector<juce::ValueTree>> segments;
    std::vector<te::WaveAudioClip*> hosts;
    for (auto* item : track.getClips())
        if (auto* wave = dynamic_cast<te::WaveAudioClip*>(item))
        {
            if (isSegment(wave->state)) segments[wave->state[at::segmentOfID].toString()].push_back(wave->state);
            else if (at::isHost(wave->state)) hosts.push_back(wave);
        }
    if (hosts.empty() && segments.empty()) return;
    const auto gains = laneGains(track.state);
    const auto solo = takeSolos.find(track.state[te::IDs::id].toString());
    const auto fallback = compCrossfadeDefault();
    // A new segment is filled before it joins the track, outside the history; an existing one changes in it.
    juce::UndoManager* um = history;
    const auto set = [&um](juce::ValueTree v, const juce::Identifier& id, const juce::var& value)
    {
        if (v[id] != value) v.setProperty(id, value, um);
    };
    const auto setNumber = [&um](juce::ValueTree v, const juce::Identifier& id, double value)
    {
        if (!v.hasProperty(id) || std::abs(static_cast<double>(v[id]) - value) > 1.0e-9) v.setProperty(id, value, um);
    };
    for (auto* host : hosts)
    {
        // The host never plays: its segments do (Tracktion builds no node for a disabled clip).
        um = history;
        set(host->state, te::IDs::disabled, true);
        const auto id = host->itemID.toString();
        const auto state = at::read(host->state);
        const auto specs = at::segments(state, hostGeometry(*host), fallback, gains,
            solo != takeSolos.end() && solo->second < static_cast<int>(state.takes.size()) ? std::optional<int>(solo->second) : std::nullopt);
        auto& existing = segments[id];
        const double origin = contentOrigin(*host);
        const bool muted = host->isMuted();
        for (size_t i = 0; i < specs.size(); ++i)
        {
            const auto& spec = specs[i];
            juce::ValueTree v;
            um = i < existing.size() ? history : nullptr;
            if (i < existing.size()) v = existing[i];
            else
            {
                v = juce::ValueTree(te::IDs::AUDIOCLIP);
                edit->createNewItemID().writeID(v, nullptr);
                v.setProperty(te::IDs::name, host->getName(), nullptr);
                v.setProperty(at::segmentOfID, id, nullptr);
            }
            set(v, te::IDs::source, spec.source);
            setNumber(v, te::IDs::start, origin + spec.start);
            setNumber(v, te::IDs::length, spec.end - spec.start);
            setNumber(v, te::IDs::offset, spec.offset);
            setNumber(v, te::IDs::gain, spec.gainDb);
            setNumber(v, te::IDs::fadeIn, spec.fadeIn);
            setNumber(v, te::IDs::fadeOut, spec.fadeOut);
            set(v, te::IDs::fadeInType, spec.fadeInShape > 0 ? spec.fadeInShape : static_cast<int>(te::AudioFadeCurve::convex));
            set(v, te::IDs::fadeOutType, spec.fadeOutShape > 0 ? spec.fadeOutShape : static_cast<int>(te::AudioFadeCurve::convex));
            set(v, te::IDs::mute, muted);
            if (i >= existing.size()) track.state.appendChild(v, history);
            um = history;
        }
        for (size_t i = specs.size(); i < existing.size(); ++i) existing[i].getParent().removeChild(existing[i], history);
        segments.erase(id);
    }
    // D77: segments of a host with a gain curve play it through their own stage.
    ensureGainStages(track, history);
    // Segments whose host is gone (deleted, or no longer has takes).
    for (auto& [id, list] : segments)
        for (auto& v : list) v.getParent().removeChild(v, history);
}

void ProjectSession::writeHost(te::WaveAudioClip& host, const at::State& state, juce::UndoManager& history, bool syncGroup)
{
    at::write(host.state, state, &history);
    if (!syncGroup) return;
    for (auto* other : groupOf(host))
    {
        if (other == &host) continue;
        auto mine = at::read(other->state);
        mine.comp = state.comp;
        for (auto& section : mine.comp) section.take = std::min(section.take, std::max(0, static_cast<int>(mine.takes.size()) - 1));
        at::write(other->state, mine, &history);
    }
}

void ProjectSession::endTakeSolos()
{
    if (takeSolos.empty()) return;
    takeSolos.clear();
    reconcileAudioTakes(nullptr);
}

// ---- Queries -----------------------------------------------------------------------------------------
std::vector<ProjectSession::TakeAudio> ProjectSession::takeAudio(const juce::ValueTree& part, int take) const
{
    std::vector<TakeAudio> result;
    auto* host = findAudioHost(part);
    if (!host) return result;
    const auto state = at::read(host->state);
    if (take < 0 || take >= static_cast<int>(state.takes.size())) return result;
    const auto geometry = hostGeometry(*host);
    const double origin = contentOrigin(*host);
    const auto beat = [&](double content) { return edit->tempoSequence.toBeats(te::TimePosition::fromSeconds(origin + content)).inBeats(); };
    const auto gains = laneGains(host->getTrack()->state);
    const double lane = take < static_cast<int>(gains.size()) ? gains[static_cast<size_t>(take)] : 0.0;
    for (const auto& region : at::slipped(state.takes[static_cast<size_t>(take)]))
    {
        const double s = std::max(geometry.from, region.start), e = std::min(geometry.to, region.start + region.length);
        if (!(e > s + epsilon)) continue;
        result.push_back({ projectPackage::resolve(mediaRoot(), region.source), beat(s), beat(e), region.offset + (s - region.start),
                           region.gainDb + lane + geometry.gainDb, false });
    }
    return result;
}
std::vector<ProjectSession::TakeAudio> ProjectSession::compAudio(const juce::ValueTree& part) const
{
    std::vector<TakeAudio> result;
    auto* host = findAudioHost(part);
    if (!host) return result;
    const double origin = contentOrigin(*host);
    const auto beat = [&](double content) { return edit->tempoSequence.toBeats(te::TimePosition::fromSeconds(origin + content)).inBeats(); };
    const auto solo = takeSolos.find(host->getTrack()->state[te::IDs::id].toString());
    // Drawn without crossfades, so each section shows its own take up to the cut.
    for (const auto& s : at::segments(at::read(host->state), hostGeometry(*host), 0.0, laneGains(host->getTrack()->state),
                                      solo != takeSolos.end() ? std::optional<int>(solo->second) : std::nullopt))
        result.push_back({ projectPackage::resolve(mediaRoot(), s.source), beat(s.start), beat(s.end), s.offset, s.gainDb, true });
    return result;
}
std::vector<ProjectSession::CompCrossfade> ProjectSession::compCrossfades(const juce::ValueTree& part) const
{
    std::vector<CompCrossfade> result;
    auto* host = findAudioHost(part);
    if (!host) return result;
    const auto state = at::read(host->state);
    const auto geometry = hostGeometry(*host);
    const auto fitted = at::fittedFades(state.comp, geometry.from, geometry.to, compCrossfadeDefault());
    const double origin = contentOrigin(*host);
    size_t k = 0;
    for (size_t i = 1; i < state.comp.size(); ++i)
    {
        const auto& section = state.comp[i];
        if (!(section.start > geometry.from + at::epsilon && section.start < geometry.to - at::epsilon)) continue;
        result.push_back({ edit->tempoSequence.toBeats(te::TimePosition::fromSeconds(origin + section.start)).inBeats(),
                           k < fitted.size() ? fitted[k] : 0.0, section.fade >= 0, section.equalGain });
        ++k;
    }
    return result;
}
double ProjectSession::compCrossfadeDefault() const
{
    if (!edit) return at::defaultFade;
    return std::clamp(at::number(edit->state, at::defaultFadeID, at::defaultFade), 0.0, at::maximumFade);
}
double ProjectSession::takeSlip(const juce::ValueTree& part, int take) const
{
    auto* host = findAudioHost(part);
    if (!host) return 0;
    const auto state = at::read(host->state);
    return take >= 0 && take < static_cast<int>(state.takes.size()) ? state.takes[static_cast<size_t>(take)].slip : 0.0;
}
double ProjectSession::takeGain(const juce::ValueTree& track, int take) const
{
    const auto gains = laneGains(track);
    return take >= 0 && take < static_cast<int>(gains.size()) ? gains[static_cast<size_t>(take)] : 0.0;
}
std::optional<int> ProjectSession::soloTake(const juce::ValueTree& track) const
{
    const auto found = takeSolos.find(track[te::IDs::id].toString());
    return found != takeSolos.end() ? std::optional<int>(found->second) : std::nullopt;
}
int ProjectSession::takeGroupSize(const juce::ValueTree& part) const
{
    auto* host = findAudioHost(part);
    if (!host || host->state[at::groupID].toString().isEmpty()) return 0;
    const auto size = static_cast<int>(groupOf(*host).size());
    return size >= 2 ? size : 0;
}

// ---- Edits -------------------------------------------------------------------------------------------
namespace
{
// The section of the comp starting at content time `at`, if any.
int sectionAt(const at::Comp& comp, double time)
{
    for (size_t i = 1; i < comp.size(); ++i)
        if (std::abs(comp[i].start - time) <= 1.0e-6) return static_cast<int>(i);
    return -1;
}
}
juce::Result ProjectSession::setCompCrossfade(const juce::ValueTree& part, double beat, double length)
{
    auto* host = findAudioHost(part);
    if (!host) return juce::Result::fail("Part no longer has takes.");
    if (isRecording()) return juce::Result::fail("Stop recording before comping.");
    endTakeSolos();
    auto state = at::read(host->state);
    const double content = secondsAtBeat(beat) - contentOrigin(*host);
    const int i = sectionAt(state.comp, content);
    if (i < 0) return juce::Result::fail("No comp cut there.");
    length = std::clamp(length, 0.0, at::maximumFade);
    if (state.comp[static_cast<size_t>(i)].fade >= 0 && std::abs(state.comp[static_cast<size_t>(i)].fade - length) < 1.0e-9) return juce::Result::ok();
    state.comp[static_cast<size_t>(i)].fade = length;
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Comp crossfade");
    writeHost(*host, state, history);
    reconcileAudioTakes(&history);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::setCompCrossfadeShape(const juce::ValueTree& part, double beat, bool equalGain)
{
    auto* host = findAudioHost(part);
    if (!host) return juce::Result::fail("Part no longer has takes.");
    if (isRecording()) return juce::Result::fail("Stop recording before comping.");
    endTakeSolos();
    auto state = at::read(host->state);
    const int i = sectionAt(state.comp, secondsAtBeat(beat) - contentOrigin(*host));
    if (i < 0) return juce::Result::fail("No comp cut there.");
    if (state.comp[static_cast<size_t>(i)].equalGain == equalGain) return juce::Result::ok();
    state.comp[static_cast<size_t>(i)].equalGain = equalGain;
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(equalGain ? "Crossfade shape: Equal gain" : "Crossfade shape: Equal power");
    writeHost(*host, state, history);
    reconcileAudioTakes(&history);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::setCompCrossfadeDefault(double length)
{
    if (!edit) return juce::Result::fail("No document is open.");
    length = std::clamp(length, 0.0, at::maximumFade);
    if (std::abs(compCrossfadeDefault() - length) < 1.0e-9) return juce::Result::ok();
    endTakeSolos();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Comp crossfade default");
    edit->state.setProperty(at::defaultFadeID, length, &history);
    reconcileAudioTakes(&history);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::slipTake(const juce::ValueTree& part, int take, double delta)
{
    auto* host = findAudioHost(part);
    if (!host) return juce::Result::fail("Part no longer has takes.");
    if (isRecording()) return juce::Result::fail("Stop recording before slipping a take.");
    auto state = at::read(host->state);
    if (take < 0 || take >= static_cast<int>(state.takes.size())) return juce::Result::fail("This part has no Take " + juce::String(take + 1) + ".");
    if (std::abs(delta) < 1.0e-9) return juce::Result::ok();
    endTakeSolos();
    state.takes[static_cast<size_t>(take)].slip += delta;
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Slip take");
    writeHost(*host, state, history, false);
    reconcileAudioTakes(&history);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::setTakeGain(const juce::ValueTree& identity, int take, double db)
{
    auto* track = resolveTrack(identity);
    if (!track) return juce::Result::fail("Track no longer exists.");
    if (take < 0 || take >= trackTakeCount(identity)) return juce::Result::fail("This track has no Take " + juce::String(take + 1) + ".");
    db = std::clamp(std::round(db * 10.0) / 10.0, at::minimumGain, at::maximumGain);
    if (std::abs(takeGain(identity, take) - db) < 1.0e-9) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Take gain");
    auto list = track->state.getChildWithName(takes::laneListID);
    if (!list.isValid()) { list = juce::ValueTree(takes::laneListID); track->state.appendChild(list, &history); }
    while (list.getNumChildren() <= take) list.appendChild(juce::ValueTree(takes::laneID), &history);
    auto lane = list.getChild(take);
    if (std::abs(db) < 1.0e-9) lane.removeProperty(at::laneGainID, &history);
    else lane.setProperty(at::laneGainID, db, &history);
    reconcileAudioTakes(*track, &history);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::setSoloTake(const juce::ValueTree& identity, std::optional<int> take)
{
    auto* track = resolveTrack(identity);
    if (!track) return juce::Result::fail("Track no longer exists.");
    const auto id = identity[te::IDs::id].toString();
    if (take && (*take < 0 || *take >= trackTakeCount(identity))) return juce::Result::fail("This track has no Take " + juce::String(*take + 1) + ".");
    if (soloTake(identity) == take) return juce::Result::ok();
    if (take) takeSolos[id] = *take; else takeSolos.erase(id);
    reconcileAudioTakes(*track, nullptr); // view state: outside the history, the document unchanged
    return juce::Result::ok();
}
juce::Result ProjectSession::unlinkTakes(const std::vector<juce::ValueTree>& parts)
{
    std::set<juce::String> groups;
    for (const auto& part : parts)
        if (auto* host = findAudioHost(part); host && takeGroupSize(part) > 0) groups.insert(host->state[at::groupID].toString());
    if (groups.empty()) return juce::Result::fail("No selected part is linked to other tracks.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Unlink takes");
    for (auto* track : channelTracks(*edit))
        for (auto* host : audioHosts(*track))
            if (groups.count(host->state[at::groupID].toString())) host->state.removeProperty(at::groupID, &history);
    modified = true;
    return juce::Result::ok();
}

// ---- Building hosts ----------------------------------------------------------------------------------
// An ordinary audio part becomes a host whose take 1 is its own audio.
te::WaveAudioClip* ProjectSession::makeAudioHost(te::WaveAudioClip& part)
{
    if (at::isHost(part.state)) return &part;
    auto& history = edit->getUndoManager();
    const auto position = part.getPosition();
    at::Region region { part.state[te::IDs::source].toString(), position.getOffset().inSeconds(), position.getLength().inSeconds(),
                        position.getOffset().inSeconds(), part.getGainDB(), part.getFadeIn().inSeconds(), part.getFadeOut().inSeconds(),
                        static_cast<int>(part.getFadeInType()), static_cast<int>(part.getFadeOutType()) };
    at::State state;
    state.takes.push_back({ { region }, 0 });
    state.comp = { { at::origin, 0 } };
    at::write(part.state, state, &history);
    // The part's gain now lives in its region; the host's own gain stays for the whole comp.
    if (std::abs(part.getGainDB()) > 1.0e-6) part.setGainDB(0.0f);
    return &part;
}
// The host grows to hold [start, end) project seconds; its content keeps its place (a leftward growth past the
// file's start shifts the content times instead of the offset going negative). A grown edge loses its fade.
void ProjectSession::coverHostRange(te::WaveAudioClip& host, double start, double end)
{
    auto& history = edit->getUndoManager();
    const auto position = host.getPosition();
    const double oldStart = position.getStart().inSeconds(), oldEnd = position.getEnd().inSeconds();
    const double newStart = std::min(oldStart, std::max(0.0, start)), newEnd = std::max(oldEnd, end);
    if (newStart >= oldStart - epsilon && newEnd <= oldEnd + epsilon) return;
    double offset = position.getOffset().inSeconds() - (oldStart - newStart);
    if (offset < 0)
    {
        writeHost(host, at::shiftedState(at::read(host.state), -offset), history, false);
        offset = 0;
    }
    if (newStart < oldStart - epsilon) host.setFadeIn({});
    if (newEnd > oldEnd + epsilon) host.setFadeOut({});
    host.setPosition({ { te::TimePosition::fromSeconds(newStart), te::TimePosition::fromSeconds(newEnd) }, te::TimeDuration::fromSeconds(offset) });
}
// One host from the touched audio parts of a track (sorted by start): the first becomes the host; ordinary parts
// join take 1 as regions, other hosts bring their takes by index and their comp over their own range.
te::WaveAudioClip* ProjectSession::joinAudioParts(std::vector<te::WaveAudioClip*> parts)
{
    if (parts.empty()) return nullptr;
    std::sort(parts.begin(), parts.end(), [](auto* a, auto* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
    // A host among them is preferred, so its lanes keep their names.
    auto first = std::find_if(parts.begin(), parts.end(), [](auto* p) { return at::isHost(p->state); });
    auto* target = makeAudioHost(first != parts.end() ? **first : *parts.front());
    auto& history = edit->getUndoManager();
    for (auto* other : parts)
    {
        if (other == target) continue;
        const auto range = other->getPosition();
        coverHostRange(*target, range.getStart().inSeconds(), range.getEnd().inSeconds());
        auto state = at::bakedSlip(at::read(target->state));
        const double delta = contentOrigin(*other) - contentOrigin(*target);
        if (at::isHost(other->state))
        {
            const auto incoming = at::shiftedState(at::bakedSlip(at::read(other->state)), delta);
            const double from = range.getOffset().inSeconds() + delta, to = from + range.getLength().inSeconds();
            while (state.takes.size() < incoming.takes.size()) state.takes.push_back({});
            for (size_t t = 0; t < incoming.takes.size(); ++t)
                for (const auto& region : incoming.takes[t].regions)
                {
                    // Only what lies inside the joined part's range.
                    const double s = std::max(from, region.start), e = std::min(to, region.start + region.length);
                    if (!(e > s + epsilon)) continue;
                    auto piece = region;
                    piece.offset += s - region.start;
                    piece.start = s;
                    piece.length = e - s;
                    state.takes[t].regions.push_back(piece);
                }
            for (size_t i = 0; i < incoming.comp.size(); ++i)
            {
                const double a = std::max(from, incoming.comp[i].start), b = std::min(to, i + 1 < incoming.comp.size() ? incoming.comp[i + 1].start : to);
                if (b > a + epsilon) state.comp = at::with(state.comp, a, b, incoming.comp[i].take);
            }
        }
        else
        {
            const auto position = other->getPosition();
            state.takes.front().regions.push_back({ other->state[te::IDs::source].toString(), position.getStart().inSeconds() - contentOrigin(*target),
                position.getLength().inSeconds(), position.getOffset().inSeconds(), other->getGainDB(), other->getFadeIn().inSeconds(),
                other->getFadeOut().inSeconds(), static_cast<int>(other->getFadeInType()), static_cast<int>(other->getFadeOutType()) });
        }
        writeHost(*target, state, history, false);
        other->removeFromParent();
    }
    return target;
}
juce::Result ProjectSession::flattenAudioHost(te::WaveAudioClip& host, juce::UndoManager& history)
{
    auto* track = dynamic_cast<te::AudioTrack*>(host.getTrack());
    if (!track) return juce::Result::fail("Track no longer exists.");
    endTakeSolos();
    reconcileAudioTakes(*track, &history);
    // The segments stay where they play, as ordinary parts; their overlaps are remembered crossfades (D70), so
    // their length and shape stay as the comp had them.
    const auto id = host.itemID.toString();
    std::vector<te::WaveAudioClip*> pieces;
    for (auto* item : track->getClips())
        if (auto* wave = dynamic_cast<te::WaveAudioClip*>(item); wave && wave->state[at::segmentOfID].toString() == id) pieces.push_back(wave);
    std::sort(pieces.begin(), pieces.end(), [](auto* a, auto* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
    for (size_t i = 0; i < pieces.size(); ++i)
    {
        auto& v = pieces[i]->state;
        v.removeProperty(at::segmentOfID, &history);
        if (i > 0)
            if (const double overlap = pieces[i - 1]->getPosition().getEnd().inSeconds() - pieces[i]->getPosition().getStart().inSeconds(); overlap > epsilon)
            {
                v.setProperty("composerCrossfadeIn", overlap, &history);
                pieces[i - 1]->state.setProperty("composerCrossfadeOut", overlap, &history);
            }
    }
    host.removeFromParent();
    return juce::Result::ok();
}
juce::Result ProjectSession::compAudioTake(te::AudioTrack& track, int take, double from, double to, bool inStep)
{
    auto& history = edit->getUndoManager();
    bool begun = inStep, changed = false;
    for (auto* host : audioHosts(track))
    {
        const double origin = contentOrigin(*host);
        const auto range = host->getPosition();
        const double a = std::max(secondsAtBeat(from), range.getStart().inSeconds()), b = std::min(secondsAtBeat(to), range.getEnd().inSeconds());
        auto state = at::read(host->state);
        if (!(b > a + epsilon) || take >= static_cast<int>(state.takes.size())) continue;
        if (!begun) history.beginNewTransaction("Comp take");
        if (!changed) endTakeSolos();
        begun = changed = true;
        state.comp = at::with(state.comp, a - origin, b - origin, take);
        writeHost(*host, state, history);
    }
    if (!changed) return juce::Result::fail("No part on this track holds Take " + juce::String(take + 1) + " there.");
    reconcileAudioTakes(&history);
    modified = true;
    return juce::Result::ok();
}
// The take's audio, as ordinary parts at the same times, on a new audio track below the owner.
juce::Result ProjectSession::audioTakeToNewTrack(const std::vector<juce::ValueTree>& parts, int take)
{
    std::vector<te::WaveAudioClip*> sources;
    for (const auto& identity : parts)
        if (auto* host = findAudioHost(identity); host && static_cast<int>(at::read(host->state).takes.size()) > take) sources.push_back(host);
    if (sources.empty()) return juce::Result::fail("No part holds Take " + juce::String(take + 1) + ".");
    auto* owner = dynamic_cast<te::AudioTrack*>(sources.front()->getTrack());
    if (!owner) return juce::Result::fail("Track no longer exists.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Take to new track");
    auto* track = insertChannel(owner->getName() + " " + takeLaneName(owner->state, take), TrackRole::hybrid, {}, TrackKind::audio);
    if (!track) { history.undoCurrentTransactionOnly(); return juce::Result::fail("Unable to create the track."); }
    edit->moveTrack(track, te::TrackInsertPoint(*owner, false));
    if (const auto folder = owner->state[trackFolder::trackProperty].toString(); folder.isNotEmpty())
        track->state.setProperty(trackFolder::trackProperty, folder, &history);
    reconcileRouting();
    for (auto* host : sources)
    {
        const double origin = contentOrigin(*host);
        const auto lane = takeGain(owner->state, take);
        for (const auto& region : at::slipped(at::read(host->state).takes[static_cast<size_t>(take)]))
        {
            const auto file = projectPackage::resolve(mediaRoot(), region.source);
            const auto start = te::TimePosition::fromSeconds(std::max(0.0, origin + region.start));
            auto wave = track->insertWaveClip(file.getFileNameWithoutExtension(), file,
                { { start, start + te::TimeDuration::fromSeconds(region.length) }, te::TimeDuration::fromSeconds(region.offset) }, false);
            if (!wave) continue;
            wave->state.setProperty(te::IDs::source, region.source, &history);
            wave->sourceMediaChanged();
            wave->setGainDB(static_cast<float>(region.gainDb + lane));
            writeAudioFades(*wave, region.fadeIn, region.fadeOut);
        }
    }
    reconcileCrossfades();
    setActiveTrack(track->state);
    modified = true;
    return juce::Result::ok();
}
}
