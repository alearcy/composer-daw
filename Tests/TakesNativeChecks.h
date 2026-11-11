#pragma once
// D66 MIDI takes through a real take: software CoreMIDI ports, Tracktion capture, Stop placement.
// Needs CoreMIDI access (run outside the sandbox): TransportTests --takes.

static void checkNativeTakes(const juce::File& directory)
{
    using namespace composer;
    Receiver receiver;
    const auto name = "Composer takes " + juce::Uuid().toString();
    auto destination = juce::MidiInput::createNewDevice(name + " destination", &receiver);
    auto source = juce::MidiOutput::createNewDevice(name + " source");
    require(destination && source, "D66 software MIDI ports");
    destination->start();
    ProjectSession session(directory.getChildFile("Takes"));
    require(session.initialisePlayback().wasOk(), "D66 native clock");
    pump(1400);
    juce::String inputID, outputID;
    for (auto d : session.midiInputs()) if (d.name == name + " source") inputID = d.identifier;
    for (auto d : session.midiOutputs()) if (d.name == name + " destination") outputID = d.identifier;
    require(inputID.isNotEmpty() && outputID.isNotEmpty(), "D66 discover ports");
    require(session.setMidiInput(inputID).wasOk() && session.setMidiOutput(outputID).wasOk(), "D66 input and output");
    session.updateMidiInputs(); pump(300);
    const auto note = [&](int pitch, int heldMs, int afterMs)
    {
        source->sendMessageNow(juce::MidiMessage::noteOn(1, pitch, (juce::uint8) 90)); pump(heldMs);
        source->sendMessageNow(juce::MidiMessage::noteOff(1, pitch)); pump(afterMs);
    };
    const auto pitches = [&](const juce::ValueTree& part)
    {
        std::vector<int> result;
        auto notes = session.notes(part);
        std::sort(notes.begin(), notes.end(), [](auto& a, auto& b) { return a.value.start < b.value.start; });
        for (const auto& n : notes) result.push_back(n.value.pitch);
        return result;
    };
    const auto track = session.trackIdentity(0);
    const auto part = session.parts().front().identity;
    const auto take = [&](int pitch)
    {
        require(session.seek(0).wasOk() && session.record().wasOk(), "D66 start a take");
        pump(300); note(pitch, 200, 200);
        session.stop(); pump(250);
    };

    // Merge (default): the take joins the part, as D15.
    take(60);
    require(session.parts().size() == 1 && pitches(part) == std::vector<int> { 60 } && session.partTakeCount(part) == 0, "D66 Merge records as D15");
    // The track's New take wins over the global Merge: take 2 of the same part plays over the take's range.
    require(session.setTrackRecordMode(track, takes::Mode::newTake).wasOk(), "D66 track New take");
    take(62);
    require(session.parts().size() == 1 && session.partTakeCount(part) == 2 && pitches(part) == std::vector<int> { 62 },
            "D66 New take: one part, two takes, the new one playing");
    require(session.undo() && session.partTakeCount(part) == 0 && pitches(part) == std::vector<int> { 60 }
            && session.redo() && session.partTakeCount(part) == 2, "D66 the New take is one undo step");
    require(session.useWholeTake({ part }, 0).wasOk() && pitches(part) == std::vector<int> { 60 }, "D66 take 1 is kept");
    // Replace: what the range held leaves the comp's take there; the part and its takes stay.
    require(session.setTrackRecordMode(track, takes::Mode::replace).wasOk(), "D66 track Replace");
    take(64);
    require(session.parts().size() == 1 && pitches(part) == std::vector<int> { 64 } && session.partTakeCount(part) == 2, "D66 Replace replaces the range");
    require(session.useWholeTake({ part }, 1).wasOk() && pitches(part) == std::vector<int> { 62 }, "D66 Replace left the other take alone");

    // Loop New take: one take per pass, the last playing over the loop (Tracktion records loops over 2 s only:
    // 8-16 beats = 4 s at 120 BPM).
    require(session.setTrackRecordMode(track, takes::Mode::newTake).wasOk()
            && session.setLocators(locator::Kind::loop, locator::Range { 8, 16 }).wasOk() && session.setLooping(true).wasOk(), "D66 loop 8-16");
    require(session.seek(8).wasOk(), "D66 seek the loop");
    { const auto started = session.record(); if (started.failed()) std::cerr << started.getErrorMessage() << "\n"; require(started.wasOk(), "D66 loop take"); }
    pump(1000); note(70, 150, 3850);  // pass 1
    note(71, 150, 3850);              // pass 2
    note(72, 150, 1300);              // pass 3
    session.stop(); pump(250);
    const auto looped = part;
    require(session.parts().size() == 1 && session.partTakeCount(looped) == 5 && pitches(looped) == std::vector<int> { 62, 72 },
            "D66 loop New take: one take per pass in the part under the loop, the last plays there");
    const auto file = directory.getChildFile("Takes.composer");
    require(session.save(file).wasOk() && session.open(file).wasOk(), "D66 save/reopen recorded takes");
    require(session.parts().size() == 1 && session.partTakeCount(session.parts().front().identity) == 5
            && pitches(session.parts().front().identity) == std::vector<int> { 62, 72 }, "D66 recorded takes persist");
    // The user's report: global New take on an armed track, with the UI timer refreshing the inputs during the take
    // (as MainComponent does). The earlier take must not sound while recording, and Stop must add a take.
    {
        auto& fresh = session;
        require(fresh.setLooping(false).wasOk() && fresh.setTrackRecordMode(fresh.trackIdentity(0), std::nullopt).wasOk()
                && fresh.addTrack().wasOk(), "D66 armed: a second track");
        const auto armed = fresh.selectedTrackIdentity();
        require(fresh.setMidiInput(inputID, armed).wasOk() && fresh.setMidiOutput("", fresh.trackIdentity(0)).wasOk()
                && fresh.setMidiOutput(outputID, armed).wasOk(), "D66 armed: input and output on the new track");
        require(fresh.setRecordMode(takes::Mode::newTake).wasOk() && fresh.toggleRecordArm(armed).wasOk() && fresh.selectTrack(0),
                "D66 armed: global New take, armed, another track selected");
        fresh.updateMidiInputs(); pump(300);
        const auto heard = [&](int pitch)
        {
            std::lock_guard lock(receiver.mutex);
            return std::count_if(receiver.messages.begin(), receiver.messages.end(), [pitch](const auto& m) { return m.isNoteOn() && m.getNoteNumber() == pitch; });
        };
        const auto recordWithTimer = [&](int pitch)
        {
            require(fresh.seek(0).wasOk() && fresh.record().wasOk(), "D66 armed: record");
            for (int i = 0; i < 4; ++i) { pump(100); fresh.updateMidiInputs(); }
            source->sendMessageNow(juce::MidiMessage::noteOn(1, pitch, (juce::uint8) 90));
            for (int i = 0; i < 3; ++i) { pump(100); fresh.updateMidiInputs(); }
            source->sendMessageNow(juce::MidiMessage::noteOff(1, pitch));
            for (int i = 0; i < 6; ++i) { pump(100); fresh.updateMidiInputs(); }
            fresh.stop(); pump(250);
        };
        recordWithTimer(57);
        juce::ValueTree firstPart;
        int armedParts = 0;
        for (const auto& p : fresh.parts()) if (fresh.trackIdentity(p.track) == armed) { firstPart = p.identity; ++armedParts; }
        require(armedParts == 1 && fresh.notes(firstPart).size() == 1, "D66 armed: the first take is a part on the armed track");
        const auto before = heard(57);
        recordWithTimer(59);
        require(heard(57) == before, "D66 armed: the earlier take is silent while the new one records");
        armedParts = 0;
        for (const auto& p : fresh.parts()) if (fresh.trackIdentity(p.track) == armed) ++armedParts;
        require(armedParts == 1 && fresh.partTakeCount(firstPart) == 2 && pitches(firstPart) == std::vector<int> { 59 },
                "D66 armed: Stop adds take 2 despite the input refreshes");
        require(!static_cast<bool>(firstPart[tracktion::IDs::mute]), "D66 armed: the part is unmuted after the take");
        require(fresh.undo() && fresh.partTakeCount(firstPart) == 0 && !static_cast<bool>(firstPart[tracktion::IDs::mute])
                && pitches(firstPart) == std::vector<int> { 57 }, "D66 armed: undo leaves the first take, unmuted");
    }
    std::cout << "D66 native takes: PASS\n";
}
