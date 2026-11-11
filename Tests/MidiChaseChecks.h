#pragma once
#include "MidiChaseState.h"
// D31 — MIDI state chase on locate: message-thread model checks.
// The render proof lives in TrackStatePlaybackTests.cpp, which steps the real track graph.
namespace chase = composer::chase;

static double chaseEditSeconds (te::Edit& edit, double beat)
{
    return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (beat)).inSeconds();
}

static std::vector<chase::Event> chaseResolveAt (const chase::Snapshot& snapshot, double time)
{
    std::vector<chase::Event> events;
    chase::resolve (snapshot, time, [&events] (const chase::Event& event) { events.push_back (event); });
    return events;
}

static const chase::Event* chaseFind (const std::vector<chase::Event>& events, chase::Kind kind,
                                      int channel, int number)
{
    for (const auto& event : events)
        if (event.kind == kind && event.channel == channel && event.number == number) return &event;
    return nullptr;
}

static te::MidiClip* chaseClipAt (te::AudioTrack& track, double beat)
{
    for (auto* item : track.getClips())
        if (auto* midi = dynamic_cast<te::MidiClip*> (item))
            if (midi->getPosition().time.getStart() <= track.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (beat))
                && midi->getPosition().time.getEnd() > track.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (beat)))
                return midi;
    return nullptr;
}

static void checkMidiChase (const juce::File& directory)
{
    composer::ProjectSession session (directory.getChildFile ("MidiChase"));
    require (session.midiChaseEnabled(), "Chase is on by default");
    require (session.addPart (0, 16, 8).wasOk(), "Create the second chase part");
    auto& engine = *te::Engine::getEngines()[0];
    auto& edit = *engine.getActiveEdits().getEdits()[0];
    auto* track = te::getAudioTracks (edit)[0];
    require (track->getClips().size() == 2, "Two parts on the chase track");
    auto* first = chaseClipAt (*track, 2.0);
    auto* second = chaseClipAt (*track, 18.0);
    require (first != nullptr && second != nullptr && first != second, "Locate the two chase parts");

    auto& sequence = first->getSequence();
    const auto beat = [] (double value) { return te::BeatPosition::fromBeats (value); };
    sequence.addNote (60, beat (0), te::BeatDuration::fromBeats (4), 100, 0, nullptr);
    sequence.addControllerEvent (beat (1), 1, 64 << 7, nullptr);
    sequence.addControllerEvent (beat (2), 64, 127 << 7, nullptr);
    sequence.addControllerEvent (beat (3), te::MidiControllerEvent::pitchWheelType, 9000, nullptr);
    sequence.addControllerEvent (beat (4), te::MidiControllerEvent::channelPressureType, 90 << 7, nullptr);
    sequence.addControllerEvent (beat (1), te::MidiControllerEvent::aftertouchType, 70 << 7, 60, nullptr);
    sequence.addControllerEvent (beat (1), te::MidiControllerEvent::aftertouchType, 33 << 7, 67, nullptr);
    sequence.addControllerEvent (beat (1), 6, 42 << 7, nullptr);                            // RPN data entry
    sequence.addControllerEvent (beat (1), te::MidiControllerEvent::programChangeType, 5 << 7, nullptr);
    auto& secondSequence = second->getSequence();
    // Clip content is stored in clip-local beats; this part starts at edit beat 16.
    secondSequence.addNote (64, beat (1), te::BeatDuration::fromBeats (2), 100, 0, nullptr);
    secondSequence.addControllerEvent (beat (1), 7, 99 << 7, nullptr);

    session.refreshMidiChase();
    const auto slot = chase::Registry::instance().slotFor (track->itemID.getRawID());

    {
        const auto* published = chase::acquire (*slot);
        require (published != nullptr, "Chase state is published for the track");
        const auto located = chaseResolveAt (*published, chaseEditSeconds (edit, 18.0));
        chase::release (*slot);
        const auto* modulation = chaseFind (located, chase::Kind::controller, 1, 1);
        const auto* sustain = chaseFind (located, chase::Kind::controller, 1, 64);
        const auto* bend = chaseFind (located, chase::Kind::pitchBend, 1, 0);
        const auto* pressure = chaseFind (located, chase::Kind::channelPressure, 1, 0);
        require (modulation != nullptr && modulation->value == 64, "A controller from the earlier part is chased");
        require (sustain != nullptr && sustain->value == 127, "A pedal held from the earlier part is chased");
        require (bend != nullptr && bend->value == 9000, "Pitch bend from the earlier part is chased");
        require (pressure != nullptr && pressure->value == 90, "Channel pressure from the earlier part is chased");
        require (chaseFind (located, chase::Kind::polyAftertouch, 1, 60) == nullptr,
                 "Aftertouch is not carried into a part where no note is held");
        require (chaseFind (located, chase::Kind::controller, 1, 6) == nullptr,
                 "RPN data entry is never replayed as standalone state");
        require (chaseFind (located, chase::Kind::controller, 1, 7) == nullptr,
                 "State owned by the part being played is left to Tracktion");
        for (const auto& event : located)
            require (event.time <= chaseEditSeconds (edit, 18.0) + 1.0e-9, "Only past state is chased");
    }

    {
        // Inside the first part, Tracktion already replays its own controllers and bend; pressure is
        // never replayed by Tracktion, so it keeps being chased here.
        const auto* published = chase::acquire (*slot);
        require (published != nullptr, "Chase state stays published");
        const auto located = chaseResolveAt (*published, chaseEditSeconds (edit, 5.0));
        chase::release (*slot);
        require (chaseFind (located, chase::Kind::controller, 1, 1) == nullptr,
                 "A controller inside the playing part is not duplicated");
        require (chaseFind (located, chase::Kind::controller, 1, 64) == nullptr,
                 "A pedal inside the playing part is not duplicated");
        require (chaseFind (located, chase::Kind::channelPressure, 1, 0) != nullptr,
                 "Channel pressure is chased even inside the playing part");
    }

    {
        // Polyphonic aftertouch is per note: only a pitch that is actually held is restored, which
        // can only happen inside the part that owns the note.
        const auto* published = chase::acquire (*slot);
        require (published != nullptr, "Chase state stays published inside the first part");
        const auto held = chaseResolveAt (*published, chaseEditSeconds (edit, 3.0));
        chase::release (*slot);
        const auto* pressed = chaseFind (held, chase::Kind::polyAftertouch, 1, 60);
        require (pressed != nullptr && pressed->value == 70, "Aftertouch of a held note is chased");
        require (chaseFind (held, chase::Kind::polyAftertouch, 1, 67) == nullptr,
                 "Aftertouch of a pitch that is not held is not chased");
        require (chaseFind (held, chase::Kind::pitchBend, 1, 0) == nullptr,
                 "Pitch bend of the playing part is left to Tracktion");
    }

    first->setMuted (true);
    session.refreshMidiChase();
    {
        const auto* published = chase::acquire (*slot);
        require (published != nullptr, "A muted part still publishes a snapshot");
        const auto located = chaseResolveAt (*published, chaseEditSeconds (edit, 18.0));
        chase::release (*slot);
        require (located.empty(), "A muted part contributes no state");
    }
    first->setMuted (false);

    require (session.setMidiChaseEnabled (false).wasOk(), "Turn chase off");
    {
        bool raced = true;
        const auto* published = chase::acquire (*slot, &raced);
        chase::release (*slot);
        require (published == nullptr, "The setting publishes no chase state");
        require (! raced, "An empty slot is not mistaken for a racing publish, so no locate stays pending");
    }
    require (session.setMidiChaseEnabled (true).wasOk(), "Turn chase back on");
    {
        const auto* published = chase::acquire (*slot);
        chase::release (*slot);
        require (published != nullptr, "Turning the setting back on publishes the state again");
    }

    // The published snapshot survives the audio-thread hazard protocol: a republish retires the old
    // one and the sweep only frees what nobody is reading.
    chase::Registry::instance().sweep();
    session.refreshMidiChase();
    chase::Registry::instance().sweep();

    // The switch is an application setting: a later session reads it back.
    require (session.setMidiChaseEnabled (false).wasOk(), "Turn chase off for the persistence check");
    {
        composer::ProjectSession reopened (directory.getChildFile ("MidiChase"));
        require (! reopened.midiChaseEnabled(), "The chase setting survives the session as an application setting");
    }
    require (session.setMidiChaseEnabled (true).wasOk(), "Restore chase for later checks");
}
