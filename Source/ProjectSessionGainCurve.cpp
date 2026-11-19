#include "ProjectSession.h"
#include "AudioTakes.h"
#include "PartGainPlugin.h"
#include <set>

// D77 gain-trim curves (Specs/D77-Gain-Trim-Automation.md). The points live in a GAINCURVE child of the part's clip,
// anchored to its original file's seconds (content seconds for a part with takes), so Tracktion's undo, copy, split
// and save carry them and no move, trim, stretch or reverse rewrites them. A part with a curve has a composerPartGain
// stage in its clip plugin list (every comp segment of a part with takes too); the session hands each stage the
// curve as the part plays it whenever the edit changes. Message thread only.
namespace composer
{
namespace te = tracktion;
namespace gc = gainCurve;
namespace at = audioTakes;

namespace
{
bool isSegment(const juce::ValueTree& clip) { return clip.hasProperty(at::segmentOfID); }

partGain::PartGainPlugin* stageOf(te::Clip& clip)
{
    if (auto* list = clip.getPluginList())
        for (auto* plugin : *list)
            if (auto* stage = dynamic_cast<partGain::PartGainPlugin*>(plugin)) return stage;
    return nullptr;
}

// The stage joins the clip's own plugin list (Tracktion creates it through the host behaviour).
void ensureStage(te::Edit& edit, juce::ValueTree clip, juce::UndoManager* undo)
{
    for (const auto& child : clip)
        if (child.hasType(te::IDs::PLUGIN) && child[te::IDs::type].toString() == partGain::xmlTypeName) return;
    auto plugin = te::createValueTree(te::IDs::PLUGIN, te::IDs::type, partGain::xmlTypeName);
    edit.createNewItemID().writeID(plugin, nullptr);
    clip.appendChild(plugin, undo);
}
}

bool ProjectSession::canEditGainCurve(const juce::ValueTree& part) const
{
    if (!edit || isRecording()) return false;
    auto* wave = findAudioPart(part);
    if (!wave || isSegment(wave->state)) return false;
    if (at::isHost(wave->state)) return true;
    // D87: Tracktion plays an ARA part through the plugin, past the clip's own plugin list.
    return !wave->isUsingARA() && !mediaMissing(wave->state[te::IDs::source].toString());
}

std::vector<gc::Point> ProjectSession::gainCurvePoints(const juce::ValueTree& part) const
{
    auto* wave = findAudioPart(part);
    return wave ? gc::read(wave->state) : std::vector<gc::Point> {};
}

std::optional<gc::Mapping> ProjectSession::gainCurveMapping(const juce::ValueTree& part) const
{
    auto* wave = findAudioPart(part);
    if (!wave) return std::nullopt;
    gc::Mapping mapping;
    if (at::isHost(wave->state))
    {
        mapping.origin = contentOrigin(*wave);
        return mapping;
    }
    const auto view = audioPart(part);
    if (!view) return std::nullopt;
    mapping.origin = view->startSeconds - view->offsetSeconds;
    mapping.stretch = view->stretch > 0 ? view->stretch : 1.0;
    mapping.whole = view->sourceSeconds / mapping.stretch;
    mapping.reversed = view->reversed;
    if (view->originalSeconds > 0) { mapping.markers = view->warpMarkers; mapping.whole = view->originalSeconds; }
    return mapping;
}

double ProjectSession::partGainDb(const juce::ValueTree& part) const
{
    auto* wave = findAudioPart(part);
    return wave && !at::isHost(wave->state) ? static_cast<double>(wave->getGainDB()) : 0.0;
}

juce::Result ProjectSession::setGainCurve(const juce::ValueTree& part, std::vector<gc::Point> points, const juce::String& undoName)
{
    if (!canEditGainCurve(part))
        return juce::Result::fail(isAraPart(part) ? "Render the part's ARA edits to audio before drawing its gain."
                                                  : "Select an online audio part to draw its gain.");
    auto* wave = findAudioPart(part);
    points = gc::normalised(std::move(points));
    if (points == gc::read(wave->state)) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    if (!automationBatch) history.beginNewTransaction(undoName); // a batch (several lanes at once) is one step
    gc::write(wave->state, points, &history);
    if (!points.empty())
    {
        ensureStage(*edit, wave->state, &history);
        // D76: every comp segment plays its slice of the host's curve.
        if (at::isHost(wave->state))
            if (auto* track = dynamic_cast<te::AudioTrack*>(wave->getTrack()))
                for (auto* item : track->getClips())
                    if (item->state[at::segmentOfID].toString() == wave->itemID.toString()) ensureStage(*edit, item->state, &history);
    }
    modified = true;
    syncGainStages();
    return juce::Result::ok();
}

bool ProjectSession::canResetGainCurve(const std::vector<juce::ValueTree>& parts) const
{
    return std::any_of(parts.begin(), parts.end(), [this](const auto& part) { return canEditGainCurve(part) && !gainCurvePoints(part).empty(); });
}

juce::Result ProjectSession::resetGainCurves(const std::vector<juce::ValueTree>& parts)
{
    if (!canResetGainCurve(parts)) return juce::Result::fail("No selected audio part has a gain curve.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Reset gain curve");
    for (const auto& part : parts)
        if (canEditGainCurve(part))
            if (auto* wave = findAudioPart(part)) gc::write(wave->state, {}, &history);
    modified = true;
    syncGainStages();
    return juce::Result::ok();
}

// ---- The D61 lane editor's view: part-local beats, the line's position 0…1 -----------------------------
std::vector<ProjectSession::AutomationPoint> ProjectSession::gainLanePoints(const juce::ValueTree& part, bool inSeconds) const
{
    std::vector<AutomationPoint> result;
    auto* wave = findAudioPart(part);
    const auto mapping = gainCurveMapping(part);
    if (!wave || !mapping) return result;
    const auto points = gc::read(wave->state);
    const auto position = wave->getPosition();
    const auto from = position.getStart().inSeconds(), to = position.getEnd().inSeconds();
    const auto startBeat = beatAtSeconds(from);
    const auto gain = partGainDb(part);
    const bool backwards = mapping->reversed;
    for (size_t i = 0; i < points.size(); ++i)
    {
        const auto t = mapping->editOf(points[i].time);
        if (t < from - 1.0e-9 || t > to + 1.0e-9) continue;
        // A reversed part meets its points last to first: a segment's bend moves to its other end, mirrored.
        const auto bend = backwards ? (i > 0 ? -points[i - 1].bend : 0.0) : points[i].bend;
        result.push_back({ inSeconds ? t - from : beatAtSeconds(t) - startBeat, gc::positionOf(gain + points[i].db), bend });
    }
    std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
    return result;
}

juce::Result ProjectSession::setGainLanePoints(const juce::ValueTree& part, const std::vector<AutomationPoint>& lane, const juce::String& undoName,
                                               bool inSeconds)
{
    auto* wave = findAudioPart(part);
    const auto mapping = gainCurveMapping(part);
    if (!wave || !mapping) return juce::Result::fail("Select an online audio part to draw its gain.");
    const auto position = wave->getPosition();
    const auto from = position.getStart().inSeconds(), to = position.getEnd().inSeconds();
    const auto startBeat = beatAtSeconds(from);
    const auto gain = partGainDb(part);
    // The points outside the visible region stay; the lane replaces those inside it.
    std::vector<gc::Point> points;
    for (const auto& p : gc::read(wave->state))
        if (const auto t = mapping->editOf(p.time); t < from - 1.0e-9 || t > to + 1.0e-9) points.push_back(p);
    auto sortedLane = lane;
    std::stable_sort(sortedLane.begin(), sortedLane.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
    const bool backwards = mapping->reversed;
    for (size_t i = 0; i < sortedLane.size(); ++i)
    {
        const auto& p = sortedLane[i];
        const auto t = juce::jlimit(from, to, inSeconds ? from + p.beat : secondsAtBeat(startBeat + p.beat));
        const auto total = gc::dbOf(juce::jlimit(0.0, 1.0, p.value));
        const auto db = total <= gc::silentDb ? gc::silentDb : total - gain;
        const auto bend = backwards ? (i > 0 ? -sortedLane[i - 1].curve : 0.0) : p.curve;
        points.push_back({ mapping->anchorOf(t), db, bend });
    }
    return setGainCurve(part, std::move(points), undoName);
}

// ---- Part gain as a gesture (the flat line's drag, the Part Gain call-out) --------------------------------
juce::Result ProjectSession::changeAudioPartGains(const std::vector<std::pair<juce::ValueTree, double>>& gains, bool continuing)
{
    if (!edit || isRecording()) return juce::Result::fail("Part gain cannot change while recording.");
    auto& history = edit->getUndoManager();
    if (!continuing) history.beginNewTransaction("Change part gain");
    for (const auto& [part, db] : gains)
    {
        auto* wave = findAudioPart(part);
        // D76: a part with takes keeps no gain of its own; missing and ARA parts are left as they are.
        if (!wave || at::isHost(wave->state) || isSegment(wave->state) || !canEditGainCurve(part) || !std::isfinite(db)) continue;
        const auto value = static_cast<float>(juce::jlimit(audioAnalysis::minimumGain, audioAnalysis::maximumGain, db));
        if (std::abs(wave->getGainDB() - value) > 1.0e-4f) wave->setGainDB(value);
    }
    modified = true;
    syncGainStages();
    return juce::Result::ok();
}

// ---- Playback ---------------------------------------------------------------------------------------------
void ProjectSession::ensureGainStages(te::AudioTrack& track, juce::UndoManager* history)
{
    for (auto* item : track.getClips())
    {
        auto* wave = dynamic_cast<te::WaveAudioClip*>(item);
        if (!wave || !isSegment(wave->state) || stageOf(*wave) != nullptr) continue;
        if (auto* host = te::findClipForID(*edit, te::EditItemID::fromVar(wave->state[at::segmentOfID])))
            if (!gc::read(host->state).empty()) ensureStage(*edit, wave->state, history);
    }
}

void ProjectSession::renewCopiedGainStages(juce::UndoManager* history)
{
    if (!edit) return;
    std::set<juce::String> seen;
    for (auto* track : channelTracks(*edit))
        for (auto* item : track->getClips())
        {
            auto clip = item->state;
            for (int i = 0; i < clip.getNumChildren(); ++i)
            {
                const auto child = clip.getChild(i);
                if (!child.hasType(te::IDs::PLUGIN) || child[te::IDs::type].toString() != partGain::xmlTypeName) continue;
                if (seen.insert(child[te::IDs::id].toString()).second) continue;
                auto fresh = child.createCopy();
                edit->createNewItemID().writeID(fresh, nullptr);
                clip.removeChild(i, history);
                clip.addChild(fresh, i, history);
                seen.insert(fresh[te::IDs::id].toString());
            }
        }
}

void ProjectSession::syncGainStages()
{
    if (!edit) return;
    gainStagesGeneration = editGeneration();
    for (auto* track : channelTracks(*edit))
        for (auto* item : track->getClips())
        {
            auto* wave = dynamic_cast<te::WaveAudioClip*>(item);
            auto* stage = wave ? stageOf(*wave) : nullptr;
            if (!stage) continue;
            const auto position = wave->getPosition();
            gc::Played played;
            if (isSegment(wave->state))
            {
                // A comp segment plays the host's curve on the host's content seconds, relative to no part gain
                // (a part with takes has none; the take gain is the segment's own clip level).
                if (auto* host = dynamic_cast<te::WaveAudioClip*>(te::findClipForID(*edit, te::EditItemID::fromVar(wave->state[at::segmentOfID]))))
                {
                    gc::Mapping mapping;
                    mapping.origin = contentOrigin(*host);
                    played = gc::played(gc::read(host->state), 0.0, mapping, position.getStart().inSeconds(), position.getEnd().inSeconds());
                    // The stage's gain is relative to the segment's own level, which the curve does not include.
                    played.partGainDb = 0.0;
                }
            }
            else if (const auto mapping = gainCurveMapping(wave->state))
                played = gc::played(gc::read(wave->state), wave->getGainDB(), *mapping, position.getStart().inSeconds(), position.getEnd().inSeconds());
            stage->setCurve(played);
        }
}

void ProjectSession::followGainStages()
{
    if (edit && editGeneration() != gainStagesGeneration) syncGainStages();
}
}
