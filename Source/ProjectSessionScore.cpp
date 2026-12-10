// D86: the data the score lane writes. Display only: nothing here changes playback, and the one path back to the
// MIDI is applyWrittenTiming.
#include "ProjectSession.h"
#include <map>
#include <set>

namespace te = tracktion;

namespace composer
{
namespace
{
const juce::Identifier scoreState("SCORE"), faithful("faithful"), smallest("smallest"), tuplets("tuplets"),
    removeShort("removeShort"), removeOverlaps("removeOverlaps"), clefChoice("clef"), handSplit("handSplit"),
    transposition("transposition");

// The key signature of a scale: sharps (positive) or flats of its relative major.
int fifthsOf(const chord::Scale& scale)
{
    static const int offsets[] { 0, 9, 9, 9, 2, 4, 5, 7, 11 };
    const auto major = chord::wrap(scale.key - offsets[static_cast<int>(scale.mode)]);
    const auto fifths = chord::wrap(major * 7);
    return fifths > 6 ? fifths - 12 : fifths;
}

bool isMinor(chord::Mode mode)
{
    return mode == chord::Mode::naturalMinor || mode == chord::Mode::harmonicMinor || mode == chord::Mode::melodicMinor;
}

// A transposed key stays within seven accidentals.
int transposedFifths(int fifths, int semitones)
{
    auto result = fifths + chord::wrap(semitones * 7);
    while (result > 6) result -= 12;
    while (result < -6) result += 12;
    return result;
}

// The degree a chord's interval stands for, so its tone takes that letter.
int degreeOf(const chord::Chord& c, int interval)
{
    switch (interval)
    {
        case 0: return 1;
        case 2: return 2;
        case 3: return c.quality == chord::Quality::minor || c.quality == chord::Quality::diminished ? 3 : 9;
        case 4: return 3;
        case 5: return 4;
        case 6: return 5;
        case 7: return 5;
        case 8: return 5;
        case 9: return c.quality == chord::Quality::diminished && c.extension != chord::Extension::sixth ? 7 : 6;
        case 10: case 11: return 7;
        case 13: case 14: case 15: return 9;
        case 17: case 18: return 11;
        case 20: case 21: return 13;
        default: return 1;
    }
}

score::ChordSymbol symbolOf(const chord::Event& event, const chord::Scale& scale, int semitones)
{
    auto chord = event.chord;
    chord.root = chord::wrap(chord.root + semitones);
    auto key = scale;
    key.key = chord::wrap(key.key + semitones);
    const auto name = chord::noteName(chord.root, key);
    score::ChordSymbol symbol;
    symbol.start = event.start;
    symbol.end = event.end;
    symbol.rootStep = juce::String("CDEFGAB").indexOfChar(name[0]);
    symbol.rootAlter = name.endsWithChar('#') ? 1 : name.length() > 1 ? -1 : 0;
    for (const auto interval : chord::intervals(chord))
        symbol.tones.emplace_back(interval % 12, degreeOf(chord, interval));
    return symbol;
}
}

ProjectSession::ScoreTrackSettings ProjectSession::scoreSettings(const juce::ValueTree& track) const
{
    ScoreTrackSettings result;
    const auto state = track.getChildWithName(scoreState);
    if (!state.isValid()) return result;
    auto& s = result.display;
    s.faithful = juce::jlimit(0.0, 1.0, static_cast<double>(state.getProperty(faithful, s.faithful)));
    const int value = state.getProperty(smallest, s.smallestValue);
    if (value == 4 || value == 8 || value == 16 || value == 32 || value == 64) s.smallestValue = value;
    s.tuplets = state.getProperty(tuplets, s.tuplets);
    s.removeShortNotes = state.getProperty(removeShort, s.removeShortNotes);
    s.removeOverlaps = state.getProperty(removeOverlaps, s.removeOverlaps);
    s.clef = static_cast<score::ClefChoice>(juce::jlimit(0, static_cast<int>(score::ClefChoice::rhythm),
                                                         static_cast<int>(state[clefChoice])));
    s.handSplit = juce::jlimit(0, 127, static_cast<int>(state[handSplit]));
    result.transposition = juce::jlimit(-36, 36, static_cast<int>(state[transposition]));
    return result;
}

juce::Result ProjectSession::setScoreSettings(const juce::ValueTree& identity, const ScoreTrackSettings& settings)
{
    for (auto* track : te::getAudioTracks(*edit))
    {
        if (track->state != identity) continue;
        const auto& s = settings.display;
        auto state = track->state.getOrCreateChildWithName(scoreState, nullptr);
        state.setProperty(faithful, juce::jlimit(0.0, 1.0, s.faithful), nullptr);
        state.setProperty(smallest, s.smallestValue, nullptr);
        state.setProperty(tuplets, s.tuplets, nullptr);
        state.setProperty(removeShort, s.removeShortNotes, nullptr);
        state.setProperty(removeOverlaps, s.removeOverlaps, nullptr);
        state.setProperty(clefChoice, static_cast<int>(s.clef), nullptr);
        state.setProperty(handSplit, s.handSplit, nullptr);
        state.setProperty(transposition, settings.transposition, nullptr);
        modified = true;
        return juce::Result::ok();
    }
    return juce::Result::fail("The track of these score settings no longer exists.");
}

std::vector<dynamics::Mark> ProjectSession::scoreDynamics(const juce::ValueTree& identity) const
{
    return dynamics::read(identity);
}

juce::Result ProjectSession::setScoreDynamics(const juce::ValueTree& identity, std::vector<dynamics::Mark> marks,
                                              const juce::String& undoName)
{
    auto* part = findPart(identity);
    if (part == nullptr) return juce::Result::fail("Select a MIDI part before writing dynamics.");
    for (const auto& mark : marks)
        if (!dynamics::isValid(mark) || mark.beat < 0) return juce::Result::fail("A dynamic is outside the part.");
    std::stable_sort(marks.begin(), marks.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
    if (marks == dynamics::read(part->state)) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(undoName);
    dynamics::write(part->state, marks, &history);
    modified = true;
    return juce::Result::ok();
}

std::vector<ProjectSession::ScoreTrack> ProjectSession::scoreTracks() const
{
    const auto origin = editorOriginInBeats();
    std::map<juce::String, std::vector<NoteEdit>> byPart;
    for (const auto& note : notes())
        byPart[partOfNote(note.identity)[te::IDs::id].toString()].push_back(note);
    std::set<te::Track*> open;
    const auto parts = editorParts(false);
    for (auto* part : parts)
        if (auto* track = part->getTrack()) open.insert(track);
    if (open.empty()) return {};

    std::vector<score::MeterChange> meters;
    for (const auto& change : timeSignatures())
    {
        meter::Bar bar;
        if (meter::barAt(timeSignatures(), change.startBeat, bar))
            meters.push_back({ bar.number - 1, change.numerator, change.denominator });
    }
    const bool hasKey = !scaleChanges().empty();
    const auto scale = scaleAt(origin);
    const auto harmony = chords();
    const auto length = origin + editorLengthInBeats();

    std::vector<ScoreTrack> result;
    for (auto* track : te::getAudioTracks(*edit))
    {
        if (!open.contains(track)) continue;
        ScoreTrack written;
        written.track = track->state;
        written.name = track->getName();
        written.settings = scoreSettings(track->state);
        const auto shift = scoreRollView().transposed ? written.settings.transposition : 0;
        auto& input = written.input;
        input.meters = meters;
        input.length = length;
        if (hasKey) input.key = score::KeySignature { transposedFifths(fifthsOf(scale), shift), isMinor(scale.mode) };
        for (const auto& event : harmony)
            input.chords.push_back(symbolOf(event, scaleAt(event.start), shift));
        for (auto* part : parts)
        {
            if (part->getTrack() != track) continue;
            for (const auto& note : byPart[part->state[te::IDs::id].toString()])
            {
                input.notes.push_back({ static_cast<int>(written.notes.size()), note.value.start + origin,
                                        note.value.duration, juce::jlimit(0, 127, note.value.pitch + shift),
                                        note.value.velocity });
                written.notes.push_back(note.identity);
            }
        }
        for (auto* part : parts)
        {
            if (part->getTrack() != track) continue;
            const auto start = partStartInBeats(*part), length = editorLengthInBeats();
            for (auto mark : dynamics::read(part->state))
                if (mark.beat >= 0 && mark.beat < length)
                {
                    mark.beat += start;
                    written.dynamics.push_back(mark);
                }
        }
        std::map<juce::String, juce::String> names;
        for (const auto& rack : racks(track->state))
            for (const auto& node : rack.nodes)
                for (const auto& output : node.outputs)
                    if (output.via.isNotEmpty()) names[output.via] = output.name;
        for (auto* part : parts)
            if (part->getTrack() == track)
                for (const auto& direction : articulationDirections(part->state))
                    if (const auto found = names.find(direction.row); found != names.end())
                        written.directions.emplace_back(articulationSourceOrigin(part->state) + direction.beat, found->second);
        // An inferred key of a transposed part is the concert one moved, not a fresh estimate.
        if (!hasKey && shift != 0 && !input.notes.empty())
        {
            auto concert = input.notes;
            for (auto& note : concert) note.pitch = juce::jlimit(0, 127, note.pitch - shift);
            auto inferred = score::inferKey(concert);
            inferred.fifths = transposedFifths(inferred.fifths, shift);
            input.key = inferred;
        }
        result.push_back(std::move(written));
    }
    return result;
}

juce::Result ProjectSession::applyWrittenTiming(const std::vector<juce::ValueTree>& selected)
{
    const auto origin = editorOriginInBeats();
    std::vector<NoteEdit> changes;
    const auto current = notes();
    for (const auto& track : scoreTracks())
    {
        auto input = track.input;
        const auto spans = score::writtenSpans(score::transcribe(input, track.settings.display));
        for (const auto& [id, span] : spans)
        {
            if (id < 0 || id >= static_cast<int>(track.notes.size())) continue;
            const auto& identity = track.notes[static_cast<size_t>(id)];
            if (!selected.empty() && std::find(selected.begin(), selected.end(), identity) == selected.end()) continue;
            for (auto note : current)
            {
                if (note.identity != identity) continue;
                note.value.start = static_cast<double>(span.first) / score::ticksPerQuarter - origin;
                note.value.duration = static_cast<double>(span.second - span.first) / score::ticksPerQuarter;
                changes.push_back(note);
                break;
            }
        }
    }
    if (changes.empty()) return juce::Result::fail("There are no written notes to apply.");
    return editNotes(changes, "Apply written timing");
}
}
