#include "ProjectSession.h"
#include "ArticulationDirections.h"
#include "MidiTakes.h"

// D71 part-edge time stretch. A MIDI part's content is scaled in its own beats (notes, controllers, takes and
// comp, articulation directions, region automation), so the part keeps no ratio. An audio part plays its file
// at a speed ratio through Tracktion's stretcher (Signalsmith, pitch preserved), rendered into a proxy off the
// audio thread; its offset and fades scale with it so the same audio plays across the new length. Message
// thread only; every stretch is one undo step.
namespace composer
{
namespace te = tracktion;

namespace
{
constexpr double epsilon = 1.0e-9, minimumMidiBeats = 1.0 / 960.0, minimumAudioSeconds = 0.01, maximumBeats = 1000000;
double beatAt(te::Edit& edit, te::TimePosition time) { return edit.tempoSequence.toBeats(time).inBeats(); }
te::TimePosition timeAt(te::Edit& edit, double beat) { return edit.tempoSequence.toTime(te::BeatPosition::fromBeats(beat)); }
double stretchOf(const te::WaveAudioClip& wave) { return 1.0 / wave.getSpeedRatio(); }
// Tracktion waits 600 ms after a change before it renders the stretched proxy, and the clip's change callbacks
// re-arm that wait after the edit. On the next message-loop turn the edit is complete: a running wait is cut
// to 1 ms (beginRenderingNewProxyIfNeeded), or one is armed and cut at once.
void prepareNow(te::WaveAudioClip& wave)
{
    // A weak reference: a part or document gone by then is simply skipped.
    juce::MessageManager::callAsync([clip = te::SafeSelectable<te::AudioClipBase>(wave)]
    {
        if (auto* audio = clip.get())
        {
            audio->beginRenderingNewProxyIfNeeded();
            audio->beginRenderingNewProxyIfNeeded();
        }
    });
}

// Sequence beats times `ratio`, so a part-local position p becomes p × ratio from the anchored edge.
void stretchMidi(te::MidiClip& clip, double ratio, bool fromLeft)
{
    auto& edit = clip.edit;
    auto* undo = &edit.getUndoManager();
    const auto position = clip.getPosition();
    const auto start = beatAt(edit, position.getStart()), end = beatAt(edit, position.getEnd());
    const auto lead = start - clip.getContentStartBeat().inBeats(); // the part's start in its sequence beats
    const auto length = (end - start) * ratio;
    const auto newStart = fromLeft ? end - length : start;
    clip.getSequence().rescale(ratio, undo);
    for (auto* note : clip.getSequence().getNotes())
        if (note->getLengthBeats().inBeats() < minimumMidiBeats)
            note->setStartAndLength(note->getStartBeat(), te::BeatDuration::fromBeats(minimumMidiBeats), undo);
    takes::scale(clip.state, ratio, minimumMidiBeats, undo);
    std::vector<directions::Direction> changes;
    if (directions::read(clip.state, changes).wasOk() && !changes.empty())
    {
        for (auto& change : changes) change.beat *= ratio;
        directions::write(clip.state, changes, undo);
    }
    const auto startTime = timeAt(edit, newStart);
    const auto offset = std::abs(lead) <= epsilon ? te::TimeDuration() : startTime - timeAt(edit, newStart - lead * ratio);
    clip.setPosition({ { startTime, timeAt(edit, newStart + length) }, offset });
}
// Speed divided by `ratio`; the offset (in the part's time) and the fades scale so the same audio plays.
void stretchAudio(te::WaveAudioClip& wave, double ratio, bool fromLeft)
{
    const auto position = wave.getPosition();
    const auto start = position.getStart().inSeconds(), end = position.getEnd().inSeconds();
    const auto length = (end - start) * ratio;
    const auto newStart = fromLeft ? end - length : start;
    const auto fadeIn = wave.getFadeIn() * ratio, fadeOut = wave.getFadeOut() * ratio;
    if (!te::TimeStretcher::canProcessFor(wave.getTimeStretchMode()))
        wave.setTimeStretchMode(te::TimeStretcher::signalsmithDefault); // D75 will offer the choice per part
    wave.setSpeedRatio(wave.getSpeedRatio() / ratio);
    wave.setPosition({ { te::TimePosition::fromSeconds(newStart), te::TimePosition::fromSeconds(newStart + length) },
                       position.getOffset() * ratio });
    wave.setFadeIn(fadeIn);
    wave.setFadeOut(fadeOut);
}
}

void ProjectSession::prepareStretch(te::WaveAudioClip& wave) { prepareNow(wave); }
void ProjectSession::stretchAudioClip(te::WaveAudioClip& wave, double ratio, bool fromLeft) { stretchAudio(wave, ratio, fromLeft); } // D73 Slice

ProjectSession::StretchLimits ProjectSession::stretchLimits(const std::vector<juce::ValueTree>& identities, bool fromLeft) const
{
    // MIDI keeps no ratio, so 25–400 % bounds each gesture; an audio part's bound is its total stretch.
    StretchLimits limits { 0.0, std::numeric_limits<double>::max(), {} };
    const auto refuse = [&limits](const juce::String& reason) { limits = { 1, 1, reason }; return limits; };
    if (!edit) return refuse("No composition is open.");
    if (isRecording()) return refuse("Parts cannot be stretched while recording.");
    if (identities.empty()) return refuse("Select a part to stretch.");
    for (const auto& identity : identities)
    {
        if (auto* wave = findAudioPart(identity))
        {
            if (mediaMissing(wave->state[te::IDs::source].toString())) return refuse("A missing audio part cannot be stretched; relink it first.");
            const auto position = wave->getPosition();
            const auto start = position.getStart().inSeconds(), end = position.getEnd().inSeconds(), length = end - start;
            const auto stretch = stretchOf(*wave);
            limits.low = std::max({ limits.low, minimumStretch / stretch, minimumAudioSeconds / length });
            limits.high = std::min(limits.high, maximumStretch / stretch);
            limits.high = std::min(limits.high, fromLeft ? end / length : (te::Edit::getMaximumEditEnd().inSeconds() - start) / length);
            continue;
        }
        auto* clip = findPart(identity);
        if (!clip) return refuse("Part no longer exists.");
        if (clip->isLooping()) return refuse("A looped MIDI part cannot be stretched.");
        const auto start = beatAt(*edit, clip->getPosition().getStart()), end = beatAt(*edit, clip->getPosition().getEnd());
        const auto length = end - start;
        limits.low = std::max({ limits.low, minimumStretch, minimumMidiBeats / length });
        limits.high = std::min({ limits.high, maximumStretch, fromLeft ? end / length : (maximumBeats - start) / length });
    }
    if (limits.high < limits.low) return refuse("These parts cannot be stretched together.");
    return limits;
}

juce::Result ProjectSession::stretchParts(const std::vector<juce::ValueTree>& identities, double ratio, bool fromLeft)
{
    const auto limits = stretchLimits(identities, fromLeft);
    if (limits.refusal.isNotEmpty()) return juce::Result::fail(limits.refusal);
    if (!std::isfinite(ratio) || ratio < limits.low - 1.0e-6 || ratio > limits.high + 1.0e-6)
        return juce::Result::fail("A stretch stays between 25 % and 400 %, inside the project.");
    if (std::abs(ratio - 1.0) < 1.0e-6) return juce::Result::ok();
    std::vector<te::MidiClip*> midi;
    std::vector<te::WaveAudioClip*> audio;
    std::vector<directions::Part> replacements;
    for (const auto& identity : identities)
    {
        if (auto* wave = findAudioPart(identity)) { audio.push_back(wave); continue; }
        auto* clip = findPart(identity);
        midi.push_back(clip);
        // D63: the directions move with the notes; the stretched part must still compile with its track.
        auto part = directions::describe(*clip);
        const auto length = (part.end - part.start) * ratio;
        if (fromLeft) part.start = part.end - length; else part.end = part.start + length;
        for (auto& change : part.changes) change.beat *= ratio;
        replacements.push_back(std::move(part));
    }
    if (!replacements.empty())
        if (auto result = directions::preflight(*edit, replacements); result.failed()) return result;
    // A loop that covered one whole part follows it, as a resize does.
    const auto loop = loopRangeInBeats();
    bool loopFollows = false;
    if (identities.size() == 1 && loopEnabled)
        if (auto* item = findAnyPart(identities.front()))
        {
            const auto range = edit->tempoSequence.toBeats(item->getPosition().time);
            loopFollows = std::abs(loop.startBeats - range.getStart().inBeats()) < 1.0e-6
                       && std::abs(loop.endBeats - range.getEnd().inBeats()) < 1.0e-6;
        }
    edit->getUndoManager().beginNewTransaction(identities.size() > 1 ? "Stretch parts" : audio.empty() ? "Stretch MIDI part" : "Stretch audio part");
    for (auto* clip : midi)
    {
        stretchMidi(*clip, ratio, fromLeft);
        scaleRegionAutomation(*clip, ratio, edit->getUndoManager());
    }
    for (auto* wave : audio)
    {
        stretchAudio(*wave, ratio, fromLeft);
        scaleRegionAutomation(*wave, ratio, edit->getUndoManager());
    }
    if (!audio.empty()) reconcileCrossfades(); // D70: a stretch into a neighbour crossfades, away from it ends one
    for (auto* wave : audio) if (!wave->isUsingARA()) prepareNow(*wave); // D87: an ARA part's plugin stretches, no proxy
    if (loopFollows) applyLoopRange();
    modified = true;
    return juce::Result::ok();
}

bool ProjectSession::canResetStretch(const std::vector<juce::ValueTree>& identities) const
{
    if (!edit || isRecording()) return false;
    return std::any_of(identities.begin(), identities.end(), [this](const juce::ValueTree& identity)
    {
        const auto* wave = findAudioPart(identity);
        return wave && std::abs(stretchOf(*wave) - 1.0) > 1.0e-6 && !mediaMissing(wave->state[te::IDs::source].toString());
    });
}

juce::Result ProjectSession::resetStretch(const std::vector<juce::ValueTree>& identities)
{
    if (!canResetStretch(identities)) return juce::Result::fail("No stretched audio part is selected.");
    edit->getUndoManager().beginNewTransaction("Reset stretch");
    for (const auto& identity : identities)
    {
        auto* wave = findAudioPart(identity);
        if (!wave || std::abs(stretchOf(*wave) - 1.0) <= 1.0e-6 || mediaMissing(wave->state[te::IDs::source].toString())) continue;
        const auto ratio = 1.0 / stretchOf(*wave);
        stretchAudio(*wave, ratio, false);
        scaleRegionAutomation(*wave, ratio, edit->getUndoManager());
        // The unstretched length may run past the file's end: it stops there, and so do its fades.
        const auto position = wave->getPosition();
        const auto fileEnd = position.getStart() - position.getOffset() + wave->getSourceLength();
        if (fileEnd < position.getEnd())
        {
            const auto end = std::max(fileEnd, position.getStart() + te::TimeDuration::fromSeconds(minimumAudioSeconds));
            wave->setPosition({ { position.getStart(), end }, position.getOffset() });
            const auto length = (end - position.getStart()).inSeconds();
            const auto fadeIn = wave->getFadeIn().inSeconds(), fadeOut = wave->getFadeOut().inSeconds();
            if (fadeIn + fadeOut > length)
            {
                const auto scale = length / (fadeIn + fadeOut);
                wave->setFadeIn(te::TimeDuration::fromSeconds(fadeIn * scale));
                wave->setFadeOut(te::TimeDuration::fromSeconds(fadeOut * scale));
            }
        }
        if (!wave->isUsingARA()) prepareNow(*wave);
    }
    reconcileCrossfades();
    modified = true;
    return juce::Result::ok();
}
}
