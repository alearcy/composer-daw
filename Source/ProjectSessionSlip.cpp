#include "ProjectSession.h"
#include "ArticulationDirections.h"
#include "MidiTakes.h"

// D104 slip editing. A part's content slides under its fixed edges. An audio part changes only its offset into
// the file (in its stretched time, D71), so its start, length, fades, crossfades, stretch, gain and reverse stay.
// A MIDI part's content (notes, controllers, takes and comp, articulation directions, region automation) moves
// in its own beats: the editor and the previews read a MIDI part's content from its start, not its offset, so
// the offset stays as it is (as the D37 trims do). Message thread only; every slip is one undo step.
namespace composer
{
namespace te = tracktion;

namespace
{
constexpr double epsilon = 1.0e-9, maximumBeats = 1000000;
}

double ProjectSession::secondsPerBeatAt(double seconds) const
{
    const auto beat = beatAtSeconds(seconds);
    return std::max(1.0e-6, secondsAtBeat(beat + 1.0) - secondsAtBeat(beat));
}

ProjectSession::SlipLimits ProjectSession::slipLimits(const std::vector<juce::ValueTree>& identities) const
{
    // The delta is in beats; an audio part converts it to seconds at the tempo at its start.
    SlipLimits limits { -maximumBeats, maximumBeats, {} };
    const auto refuse = [&limits](const juce::String& reason) { limits = { 0, 0, reason }; return limits; };
    if (!edit) return refuse("No composition is open.");
    if (isRecording()) return refuse("Parts cannot be slipped while recording.");
    if (identities.empty()) return refuse("Select a part to slip.");
    for (const auto& identity : identities)
    {
        if (auto* wave = findAudioPart(identity))
        {
            if (mediaMissing(wave->state[te::IDs::source].toString())) return refuse("A missing audio part cannot be slipped; relink it first.");
            const auto position = wave->getPosition();
            const auto start = position.getStart().inSeconds(), length = position.getLength().inSeconds();
            const auto offset = position.getOffset().inSeconds(), source = playedLength(*wave).inSeconds();
            // Later content lowers the offset to the file's start; earlier content raises it to the file's end.
            const auto perBeat = secondsPerBeatAt(start);
            limits.high = std::min(limits.high, offset / perBeat);
            limits.low = std::max(limits.low, -std::max(0.0, source - length - offset) / perBeat);
            continue;
        }
        auto* clip = findPart(identity);
        if (!clip) return refuse("Part no longer exists.");
        if (clip->isLooping()) return refuse("A looped MIDI part cannot be slipped.");
        // Tracktion keeps a part's events at or after its own start, so content slips earlier only until its
        // first event (a note, a controller, a parked take's event) reaches the part's start.
        auto earliest = maximumBeats;
        auto& sequence = clip->getSequence();
        for (auto* note : sequence.getNotes()) earliest = std::min(earliest, note->getStartBeat().inBeats());
        for (auto* event : sequence.getControllerEvents()) earliest = std::min(earliest, event->getBeatPosition().inBeats());
        for (auto* event : sequence.getSysexEvents()) earliest = std::min(earliest, event->getBeatPosition().inBeats());
        for (int take = 0; take < takes::count(clip->state); ++take)
            for (const auto& event : takes::park(clip->state, take)) earliest = std::min(earliest, takes::beatOf(event));
        limits.low = std::max(limits.low, -earliest);
    }
    if (limits.high < limits.low) return refuse("These parts cannot be slipped together.");
    return limits;
}

juce::Result ProjectSession::slipParts(const std::vector<juce::ValueTree>& identities, double beats)
{
    if (const auto refused = refuseAudioTakes(identities); refused.failed()) return refused; // D76
    const auto limits = slipLimits(identities);
    if (limits.refusal.isNotEmpty()) return juce::Result::fail(limits.refusal);
    if (!std::isfinite(beats) || beats < limits.low - 1.0e-6 || beats > limits.high + 1.0e-6)
        return juce::Result::fail("An audio part slips only as far as its file.");
    if (std::abs(beats) < epsilon) return juce::Result::ok();
    std::vector<te::MidiClip*> midi;
    std::vector<te::WaveAudioClip*> audio;
    std::vector<directions::Part> replacements;
    for (const auto& identity : identities)
    {
        if (auto* wave = findAudioPart(identity)) { audio.push_back(wave); continue; }
        auto* clip = findPart(identity);
        midi.push_back(clip);
        // D63: the directions move with the notes; the slipped part must still compile with its track.
        auto part = directions::describe(*clip);
        for (auto& change : part.changes) change.beat += beats;
        replacements.push_back(std::move(part));
    }
    if (!replacements.empty())
        if (auto result = directions::preflight(*edit, replacements); result.failed()) return result;
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction(identities.size() > 1 ? "Slip parts" : audio.empty() ? "Slip MIDI part" : "Slip audio part");
    for (auto* clip : midi)
    {
        const auto changes = directions::describe(*clip).changes;
        clip->getSequence().moveAllBeatPositions(te::BeatDuration::fromBeats(beats), &undo);
        takes::shift(clip->state, beats, &undo); // D66: comp sections and parked takes move with the notes
        if (!changes.empty()) directions::write(clip->state, directions::shifted(changes, beats, false, 0, 0), &undo);
        moveRegionAutomation(*clip, beats, false, undo);
    }
    for (auto* wave : audio)
    {
        const auto position = wave->getPosition();
        const auto start = position.getStart().inSeconds();
        const auto seconds = beats * secondsPerBeatAt(start);
        const auto source = playedLength(*wave).inSeconds(), length = position.getLength().inSeconds();
        const auto offset = std::clamp(position.getOffset().inSeconds() - seconds, 0.0, std::max(0.0, source - length));
        wave->setPosition({ position.time, te::TimeDuration::fromSeconds(offset) });
    }
    modified = true;
    return juce::Result::ok();
}
}
