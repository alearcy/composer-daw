#pragma once
#include "AudioFadeChecks.h"
#include "MidiTakes.h"

namespace composer
{
// D71: part-edge time stretch in the session model. MIDI: notes, controllers, articulation directions, region
// automation, takes and comp boundaries scale from the anchored edge; the limits; one undo step. Audio: the speed
// ratio with the same audio over the new length, scaled fades, the total 25–400 % limit, crossfades that follow
// the overlap, a multi-selection, Reset Stretch, the prepared proxy, save and reopen. The rendered checks are
// TransportTests --stretch.
struct StretchChecks
{
    static bool near(double a, double b, double tolerance = 1.0e-6) { return std::abs(a - b) <= tolerance; }
    static PartInfo info(ProjectSession& session, const juce::ValueTree& identity)
    {
        for (const auto& p : session.parts()) if (p.identity == identity) return p;
        require(false, "D71 the part exists");
        return {};
    }
    static std::vector<NoteValue> notes(ProjectSession& session, const juce::ValueTree& part)
    {
        std::vector<NoteValue> result;
        for (const auto& n : session.notes(part)) result.push_back(n.value);
        std::sort(result.begin(), result.end(), [](const NoteValue& a, const NoteValue& b) { return a.start < b.start; });
        return result;
    }
    static ProjectSession::AudioPartView view(ProjectSession& session, const juce::ValueTree& part) { return *session.audioPart(part); }
    static void waitPrepared(ProjectSession& session, const juce::ValueTree& part)
    {
        const auto until = juce::Time::getMillisecondCounterHiRes() + 30000;
        // D75: the previous copy plays (warpPending) until the stretched one is prepared.
        const auto pending = [&] { const auto v = session.audioPart(part); return v->preparing || v->warpPending; };
        while (pending() && juce::Time::getMillisecondCounterHiRes() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        require(!pending(), "D71 the stretched audio is prepared");
    }

    static void run(const juce::File& directory)
    {
        directory.createDirectory();
        midi(directory);
        audio(directory);
        std::cout << "PASS: D71 part-edge time stretch (session)\n";
    }

    static void midi(const juce::File& directory)
    {
        ProjectSession session(directory.getChildFile("StretchMidi"));
        const auto track = session.trackIdentity(0);
        // D63 directions need an articulation Split on the track's rack.
        require(session.addInstrumentRack(track).wasOk(), "D71 a rack");
        const auto rack = session.instrumentRack(track);
        require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D71 an articulation Split");
        auto node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
        const auto part = session.selectedPart();
        require(session.resizePart(part, 8).wasOk() && session.setActivePart(part), "D71 an eight-beat MIDI part");
        std::vector<juce::ValueTree> added;
        require(session.addNotes({ { 0, 1, 60, 80 }, { 2, 2, 62, 80 }, { 6, 2, 64, 80 } }, added).wasOk(), "D71 three notes");
        require(session.setControllerPoints(part, 1, { { 2, 64 }, { 6, 100 } }).wasOk(), "D71 two CC1 points");
        const auto make = [&](double beat, int row) { return directions::Direction { {}, beat, rack, node.id, node.outputs[static_cast<size_t>(row)].via }; };
        require(session.setArticulationDirection(part, make(0, 0)).wasOk() && session.setArticulationDirection(part, make(4, 1)).wasOk(), "D71 two directions");
        const juce::String volume { "channel/volume" };
        require(session.setRegionAutomationPoints(part, volume, { { 2, 0.5, 0 }, { 6, 0.8, 0 } }).wasOk(), "D71 two region points");
        const auto start = info(session, part).start;

        // ---- Limits ----
        auto limits = session.stretchLimits({ part }, false);
        require(limits.refusal.isEmpty() && near(limits.low, 0.25) && near(limits.high, 4.0), "D71 a MIDI part stretches 25-400 % per gesture");
        require(session.stretchParts({ part }, 4.5, false).failed() && session.stretchParts({ part }, 0.2, false).failed(), "D71 beyond the limits is refused");
        require(session.stretchParts({ part }, 1.0, false).wasOk() && near(info(session, part).length, 8), "D71 a 100 % stretch changes nothing");

        // ---- Right edge, 150 %: everything inside scales from the start ----
        require(session.stretchParts({ part }, 1.5, false).wasOk(), "D71 stretch to 150 %");
        {
            const auto p = info(session, part);
            const auto n = notes(session, part);
            require(near(p.start, start) && near(p.length, 12), "D71 the start stays, the part is twelve beats");
            require(n.size() == 3 && near(n[0].start, 0) && near(n[0].duration, 1.5) && near(n[1].start, 3) && near(n[1].duration, 3)
                    && near(n[2].start, 9) && near(n[2].duration, 3) && n[2].pitch == 64 && n[2].velocity == 80,
                    "D71 note starts and lengths scale; pitch and velocity stay");
            const auto cc = session.controllerPoints(part, 1);
            require(cc.size() == 2 && near(cc[0].beat, 3) && near(cc[1].beat, 9) && cc[1].value == 100, "D71 controller points scale");
            const auto d = session.articulationDirections(part);
            require(d.size() == 2 && near(d[0].beat, 0) && near(d[1].beat, 6), "D71 articulation directions scale");
            const auto r = session.regionAutomationPoints(part, volume);
            require(r.size() == 2 && near(r[0].beat, 3) && near(r[1].beat, 9) && near(r[1].value, 0.8, 1.0e-4), "D71 region automation scales");
        }
        require(session.undo() && near(info(session, part).length, 8) && near(notes(session, part)[2].start, 6)
                && near(session.controllerPoints(part, 1)[1].beat, 6) && near(session.articulationDirections(part)[1].beat, 4)
                && near(session.regionAutomationPoints(part, volume)[1].beat, 6), "D71 the stretch is one undo step");
        require(session.redo() && near(info(session, part).length, 12), "D71 redo");

        // ---- Left edge, 50 %: the end stays ----
        require(session.movePart(part, 0, 8).wasOk(), "D71 the part starts at beat 8");
        limits = session.stretchLimits({ part }, true);
        require(near(limits.high, 20.0 / 12.0), "D71 a left-edge stretch never starts before beat 0");
        require(session.stretchParts({ part }, 0.5, true).wasOk(), "D71 a left-edge stretch to 50 %");
        {
            const auto p = info(session, part);
            const auto n = notes(session, part);
            require(near(p.start, 14) && near(p.length, 6), "D71 the end stays at beat 20");
            require(near(n[0].start, 0) && near(n[1].start, 1.5) && near(n[2].start, 4.5) && near(n[2].duration, 1.5), "D71 notes follow the start");
        }

        // ---- Takes: every take and the comp boundaries scale ----
        require(session.addPart(0, 40, 8).wasOk(), "D71 a second part");
        juce::ValueTree takePart;
        for (const auto& p : session.parts()) if (!p.audio && near(p.start, 40)) takePart = p.identity;
        require(session.setActivePart(takePart) && session.addNotes({ { 0, 1, 60, 80 }, { 4, 1, 62, 80 } }, added).wasOk(), "D71 take 1 notes");
        auto* clip = session.findPart(takePart);
        juce::ValueTree note(te::IDs::NOTE);
        note.setProperty(te::IDs::p, 67, nullptr); note.setProperty(te::IDs::b, 1.0, nullptr); note.setProperty(te::IDs::l, 1.0, nullptr);
        note.setProperty(te::IDs::v, 90, nullptr); note.setProperty(te::IDs::c, 0, nullptr);
        takes::addTake(*clip, { note }, 0, 4, &session.edit->getUndoManager());
        require(session.partTakeCount(takePart) == 2, "D71 two takes");
        require(session.stretchParts({ takePart }, 2.0, false).wasOk(), "D71 stretch a part with takes to 200 %");
        {
            const auto comp = takes::comp(clip->state);
            require(comp.size() == 3 && comp[1].take == 1 && near(comp[1].start, 0) && comp[2].take == 0 && near(comp[2].start, 8),
                    "D71 the comp boundary moves from beat 4 to 8");
            const auto n = notes(session, takePart);
            require(n.size() == 2 && n[0].pitch == 67 && near(n[0].start, 2) && near(n[0].duration, 2) && n[1].pitch == 62 && near(n[1].start, 8),
                    "D71 the playing notes of both takes scale");
            const auto parked = takes::park(clip->state, 0);
            require(parked.getNumChildren() == 1 && near(static_cast<double>(parked.getChild(0)[te::IDs::b]), 0)
                    && near(static_cast<double>(parked.getChild(0)[te::IDs::l]), 2), "D71 a parked note of a take scales too");
        }
    }

    static void audio(const juce::File& directory)
    {
        const auto sources = directory.getChildFile("StretchSources");
        sources.createDirectory();
        const auto wave = AudioEditingChecks::writeWave(sources.getChildFile("Cue.wav"), 48000, 2, 8.0);
        ProjectSession session(directory.getChildFile("StretchAudio"));
        require(session.newComposition().wasOk() && session.addAudioTrack().wasOk(), "D71 audio fixture");
        const auto track = session.selectedTrackIdentity();
        require(session.importAudio({ wave }, track, 0.0).wasOk(), "D71 import");
        AudioEditingChecks::finish(session);
        const auto part = AudioEditingChecks::audioParts(session).front().identity;
        const auto bps = session.beatAtSeconds(1.0);
        require(session.resizePart(part, 4.0 * bps).wasOk() && session.setAudioFade(part, true, 0.5).wasOk()
                && session.setAudioFade(part, false, 1.0).wasOk(), "D71 a four-second part with fades");
        require(near(view(session, part).stretch, 1.0) && !session.canResetStretch({ part }), "D71 an imported part plays at 100 %");

        // ---- Right edge, 125 %: the same audio over five seconds, fades scaled ----
        require(session.stretchParts({ part }, 1.25, false).wasOk(), "D71 stretch the audio part to 125 %");
        {
            const auto v = view(session, part);
            require(near(v.startSeconds, 0) && near(v.lengthSeconds, 5.0) && near(v.stretch, 1.25) && near(v.offsetSeconds, 0),
                    "D71 five seconds at 125 %, start fixed");
            require(near(v.fadeInSeconds, 0.625) && near(v.fadeOutSeconds, 1.25), "D71 the fades stretch with the part");
            require(near(v.sourceSeconds, 10.0), "D71 the file is ten seconds long in the part's stretched time");
            require(session.canResetStretch({ part }), "D71 a stretched part can be reset");
        }
        waitPrepared(session, part);

        // ---- The total stays within 25-400 % ----
        auto limits = session.stretchLimits({ part }, false);
        require(near(limits.low, 0.2) && near(limits.high, 3.2), "D71 an audio part at 125 % can go from 25 % to 400 % in total");
        require(session.stretchParts({ part }, 3.3, false).failed(), "D71 past 400 % in total is refused");
        require(session.stretchParts({ part }, 3.2, false).wasOk() && near(view(session, part).stretch, 4.0) && near(view(session, part).lengthSeconds, 16.0),
                "D71 exactly 400 %");
        require(session.undo() && near(view(session, part).stretch, 1.25), "D71 undo the 400 %");

        // ---- Reset Stretch: back to 100 %, start fixed, fades scaled back ----
        require(session.selectPart(part) && session.resetStretch({ part }).wasOk(), "D71 Reset Stretch");
        {
            const auto v = view(session, part);
            require(near(v.stretch, 1.0) && near(v.lengthSeconds, 4.0) && near(v.fadeInSeconds, 0.5) && near(v.fadeOutSeconds, 1.0)
                    && !session.canResetStretch({ part }), "D71 the part is four seconds at 100 % again");
        }
        require(session.resetStretch({ part }).failed(), "D71 nothing to reset is refused");
        require(session.undo() && near(view(session, part).stretch, 1.25), "D71 Reset Stretch is one undo step");
        require(session.undo() && near(view(session, part).stretch, 1.0) && near(view(session, part).fadeInSeconds, 0.5), "D71 undo the stretch");

        // ---- Left edge with an offset: the end and the audio under it stay ----
        require(session.trimPartStart(part, session.beatAtSeconds(1.0)).wasOk() && near(view(session, part).offsetSeconds, 1.0), "D71 trimmed to start at 1 s");
        limits = session.stretchLimits({ part }, true);
        require(near(limits.high, 4.0 / 3.0), "D71 a left-edge stretch never starts before zero");
        require(session.stretchParts({ part }, 1.25, true).wasOk(), "D71 a left-edge stretch to 125 %");
        {
            const auto v = view(session, part);
            require(near(v.startSeconds + v.lengthSeconds, 4.0) && near(v.lengthSeconds, 3.75) && near(v.startSeconds, 0.25)
                    && near(v.offsetSeconds, 1.25) && near(v.offsetSeconds / v.stretch, 1.0), "D71 the end stays; the part still starts 1 s into its file");
        }
        require(session.undo() && session.undo(), "D71 back to the untrimmed part");

        // ---- Crossfades follow the overlap; a multi-selection stretches by one ratio in one step ----
        require(session.copyPart(part).wasOk() && session.pastePart(AudioEditingChecks::indexOf(session, track), session.beatAtSeconds(4.5)).wasOk(), "D71 a second part at 4.5 s");
        const auto second = session.selectedArrangementParts().front();
        require(session.stretchParts({ part }, 1.25, false).wasOk(), "D71 stretch the first part into the second");
        require(near(view(session, part).fadeOutSeconds, 0.5) && near(view(session, second).fadeInSeconds, 0.5) && near(view(session, second).overlapInSeconds, 0.5),
                "D71 stretching into a neighbour crossfades the new overlap");
        require(session.undo() && near(view(session, second).overlapInSeconds, 0), "D71 undo ends it");
        require(session.stretchParts({ part, second }, 0.5, false).wasOk(), "D71 stretch both to 50 %");
        require(near(view(session, part).lengthSeconds, 2.0) && near(view(session, second).startSeconds, 4.5) && near(view(session, second).lengthSeconds, 2.0)
                && near(view(session, second).stretch, 0.5), "D71 each part keeps its start and halves");
        require(session.undo() && near(view(session, part).lengthSeconds, 4.0) && near(view(session, second).lengthSeconds, 4.0), "D71 one undo step for both");

        // ---- A mixed selection is limited by the audio part's total ----
        require(session.stretchParts({ part }, 2.0, false).wasOk(), "D71 the first part at 200 %");
        require(near(session.stretchLimits({ part, second }, false).high, 2.0), "D71 the stretched part bounds the selection");

        // ---- Save and reopen keep the ratio and the mode ----
        const auto song = directory.getChildFile("Stretched.composer");
        require(session.save(song).wasOk(), "D71 save");
        {
            ProjectSession reopened(directory.getChildFile("StretchReopen"));
            require(reopened.open(song).wasOk(), "D71 reopen");
            const auto parts = AudioEditingChecks::audioParts(reopened);
            require(parts.size() == 2, "D71 both parts reopen");
            const auto v = *reopened.audioPart(parts.front().identity);
            require(near(v.stretch, 2.0) && near(v.lengthSeconds, 8.0), "D71 the stretch reopens");
            // D75: the ratio is the part's own; it plays a prepared copy at Tracktion's speed 1, Polyphonic by default.
            auto* clip = reopened.findAudioPart(parts.front().identity);
            require(near(static_cast<double>(clip->state["composerStretch"]), 2.0) && near(clip->getSpeedRatio(), 1.0)
                    && v.stretchMode == composer::stretch::Mode::polyphonic, "D71 the part stores its ratio and plays at speed 1");
        }
    }
};
}
