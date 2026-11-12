#pragma once
// D65 Capture MIDI: phrase choice and placement (pure), then a native software-MIDI regression.

static void checkCaptureSelection()
{
    using composer::capture::Segment;
    using composer::capture::select;
    const auto on = [](double t, int n, int v = 90) { auto m = juce::MidiMessage::noteOn(1, n, (juce::uint8) v); m.setTimeStamp(t); return m; };
    const auto off = [](double t, int n) { auto m = juce::MidiMessage::noteOff(1, n); m.setTimeStamp(t); return m; };
    const auto cc = [](double t, int value) { auto m = juce::MidiMessage::controllerEvent(1, 1, value); m.setTimeStamp(t); return m; };
    const auto near = [](double a, double b) { return std::abs(a - b) < 1.0e-6; };
    const auto noteAt = [](const juce::MidiMessageSequence& s, int index) -> const juce::MidiMessageSequence::MidiEventHolder*
    {
        int found = 0;
        for (auto* e : s) if (e->message.isNoteOn() && found++ == index) return e;
        return nullptr;
    };

    // Stopped: the last phrase after a 2 s silence lands at the playhead; held notes end now.
    const std::vector<Segment> stopped { Segment { 0.0 } };
    juce::Array<juce::MidiMessage> played { on(10.0, 60), cc(10.2, 5), off(10.5, 60), on(10.6, 64), off(11.0, 64),
                                            cc(12.0, 77), on(14.0, 67, 70), off(14.25, 67), on(14.5, 69) };
    auto phrase = select(played, stopped, 0, 15.0, 8.0);
    require(phrase && phrase->notes == 2 && near(phrase->editStart, 8.0), "D65 stopped phrase starts at the playhead");
    auto* g = noteAt(phrase->sequence, 0); auto* a = noteAt(phrase->sequence, 1);
    require(g && a && g->message.getNoteNumber() == 67 && g->message.getVelocity() == 70 && near(g->message.getTimeStamp(), 0.0)
            && g->noteOffObject && near(g->noteOffObject->message.getTimeStamp(), 0.25), "D65 keeps pitch, velocity and length");
    require(near(a->message.getTimeStamp(), 0.5) && a->noteOffObject && near(a->noteOffObject->message.getTimeStamp(), 1.0),
            "D65 a held note ends at capture time");
    int controllers = 0;
    for (auto* e : phrase->sequence)
        if (e->message.isController()) { ++controllers; require(e->message.getControllerValue() == 77 && near(e->message.getTimeStamp(), 0.0), "D65 gap controller lands on the first attack"); }
    require(controllers == 1, "D65 controllers of the earlier phrase are not carried");
    require(!select(played, stopped, 14.6, 15.0, 8.0), "D65 consumed material is not offered again");
    require(!select(played, stopped, 0, 75.0, 8.0), "D65 material older than the window is dropped");
    require(!select(played, { Segment { 20.0 } }, 0, 21.0, 0.0), "D65 material played before the transport was observed is not placed");

    auto pedal = select({ on(1.0, 60), off(1.5, 60), cc(2.0, 0) }, stopped, 0, 3.0, 0.0);
    require(pedal && near(pedal->editEnd, 1.0), "D65 a controller after the last note-off extends the part");

    // Retrigger without note-off closes the previous note.
    auto retrigger = select({ on(1.0, 60), on(1.5, 60), off(2.0, 60) }, stopped, 0, 3.0, 0.0);
    require(retrigger && retrigger->notes == 2 && noteAt(retrigger->sequence, 0)->noteOffObject
            && near(noteAt(retrigger->sequence, 0)->noteOffObject->message.getTimeStamp(), 0.5), "D65 retrigger closes the earlier note");

    // Playing: notes land where they were played, also when capturing after Stop; other segments are excluded.
    Segment playing { 20.0, true, -15.0 };
    juce::Array<juce::MidiMessage> withTransport { on(18.0, 50), off(18.2, 50), on(21.0, 60), off(21.5, 60), on(22.0, 62), off(22.5, 62) };
    for (const auto& segments : { std::vector<Segment> { Segment { 0.0 }, playing }, std::vector<Segment> { Segment { 0.0 }, playing, Segment { 24.0 } } })
    {
        auto p = select(withTransport, segments, 0, 25.0, 99.0);
        require(p && p->notes == 2 && near(p->editStart, 6.0) && near(noteAt(p->sequence, 1)->message.getTimeStamp(), 1.0),
                "D65 playing phrase keeps its musical position, before and after Stop");
    }

    // Loop 0-4 s: only the most recent pass; a note held over the loop end is clipped there.
    Segment loop { 30.0, true, -30.0, true, 0.0, 4.0 };
    auto lastPass = select({ on(30.5, 60), off(31.0, 60), on(33.8, 62), off(34.3, 62), on(34.5, 64), off(34.7, 64), on(35.0, 65), off(35.2, 65) },
                           { loop }, 0, 36.0, 0.0);
    require(lastPass && lastPass->notes == 2 && near(lastPass->editStart, 0.5) && noteAt(lastPass->sequence, 0)->message.getNoteNumber() == 64
            && near(noteAt(lastPass->sequence, 1)->message.getTimeStamp(), 0.5), "D65 loop keeps only the last pass, folded into the loop");
    auto clipped = select({ on(32.0, 60), off(32.5, 60), on(33.8, 62), off(34.3, 62) }, { loop }, 0, 34.4, 0.0);
    require(clipped && clipped->notes == 2 && near(clipped->editStart, 2.0)
            && near(noteAt(clipped->sequence, 1)->noteOffObject->message.getTimeStamp(), 2.0), "D65 a note held over the loop end is clipped");
    std::cout << "D65 capture selection PASS\n";
}

static void checkNativeCapture(const juce::File& directory)
{
    Receiver receiver;
    const auto name = "Composer capture " + juce::Uuid().toString();
    auto destination = juce::MidiInput::createNewDevice(name + " destination", &receiver);
    auto source = juce::MidiOutput::createNewDevice(name + " source");
    require(destination && source, "D65 software MIDI ports");
    destination->start();
    ProjectSession session(directory.getChildFile("Capture"));
    require(session.initialisePlayback().wasOk(), "D65 native clock");
    pump(1400);
    juce::String inputID, outputID;
    for (auto d : session.midiInputs()) if (d.name == name + " source") inputID = d.identifier;
    for (auto d : session.midiOutputs()) if (d.name == name + " destination") outputID = d.identifier;
    require(inputID.isNotEmpty() && outputID.isNotEmpty(), "D65 discover ports");
    session.setAutoMonitoring(ProjectSession::AutoMonitoring::manual); // D65 Monitor off semantics
    require(session.setMidiInput(inputID).wasOk() && session.setMidiOutput(outputID).wasOk() && !session.monitoring(), "D65 input, monitor off");
    session.updateMidiInputs(); pump(300);
    const auto tick = [&](int ms) { for (int t = 0; t < ms; t += 30) { pump(30); session.updateCaptureClock(); } };
    const auto note = [&](int pitch, int velocity, int heldMs, int afterMs)
    {
        source->sendMessageNow(juce::MidiMessage::noteOn(1, pitch, (juce::uint8) velocity)); tick(heldMs);
        source->sendMessageNow(juce::MidiMessage::noteOff(1, pitch)); tick(afterMs);
    };
    tick(200);
    // A new composition already holds an empty part at the start; count from it.
    const auto base = session.parts().size();
    require(!session.pendingCapture() && session.captureMidi().failed() && session.parts().size() == base, "D65 nothing to capture yet");

    // Stopped, Monitor off: an earlier phrase, a silence over 2 s, then the phrase that is captured.
    note(55, 60, 150, 2300);
    require(session.seek(24).wasOk(), "D65 move the playhead");
    const auto playhead = session.positionInBeats();
    note(60, 90, 400, 100); note(64, 80, 200, 150);
    require(session.pendingCapture() && session.pendingCapture()->notes == 2, "D65 the last phrase is pending");
    const auto captured = session.captureMidi();
    require(captured.wasOk() && session.parts().size() == base + 1, captured.wasOk() ? "D65 capture creates a part" : captured.getErrorMessage().toRawUTF8());
    const auto capturedParts = session.parts(); // parts() returns a copy: iterate one of them
    require(std::any_of(capturedParts.begin(), capturedParts.end(), [&](const auto& p)
                { return p.identity == session.selectedPart() && std::abs(p.start - playhead) < 1.0e-6; }), "D65 stopped capture starts at the playhead and is selected");
    auto notes = session.notes();
    require(notes.size() == 2 && notes[0].value.pitch == 60 && notes[0].value.velocity == 90 && notes[1].value.pitch == 64
            && notes[0].value.duration > 0.6 && notes[0].value.duration < 1.0 && notes[1].value.start > notes[0].value.start + 0.8,
            "D65 notes keep pitch, velocity and played timing (120 BPM)");
    require(!session.pendingCapture() && session.captureMidi().failed() && session.parts().size() == base + 1, "D65 capturing twice does not duplicate");
    require(session.undo() && session.parts().size() == base && session.redo() && session.parts().size() == base + 1,
            "D65 one undo step");

    // Overlap: a phrase captured at the same playhead merges into the existing part, as Record does.
    tick(2200);
    require(session.seek(24).wasOk(), "D65 back to the part");
    note(67, 70, 150, 100);
    require(session.captureMidi().wasOk() && session.parts().size() == base + 1 && session.notes().size() == 3, "D65 overlapping capture merges");

    // A take is never offered to Capture.
    require(session.seek(40).wasOk() && session.record().wasOk(), "D65 start a take");
    note(72, 90, 150, 100);
    session.stop(); tick(150);
    require(!session.pendingCapture(), "D65 the take's notes are not capturable");

    // Playing: the phrase lands where it was heard, also when captured after Stop.
    const auto partsBefore = session.parts().size();
    require(session.seek(64).wasOk() && session.play().wasOk(), "D65 play");
    tick(600);
    const auto heard = session.positionInBeats();
    note(62, 100, 200, 100);
    session.stop(); tick(150);
    require(session.captureMidi().wasOk() && session.parts().size() == partsBefore + 1, "D65 capture after playing");
    double start = -1;
    for (const auto& part : session.parts()) if (part.start > 60) start = part.start;
    // 30 Hz sampling, MIDI scheduling and graph latency: within a sixteenth at 120 BPM.
    require(start > 0 && std::abs(start - heard) < 0.25, "D65 playing capture keeps the musical position");
    // Armed track on Any while another track is selected: only the armed track receives the phrase.
    juce::String anyID;
    for (auto d : session.midiInputs()) if (d.name == "Any") anyID = d.identifier;
    require(anyID.isNotEmpty() && session.addTrack().wasOk(), "D65 a second track");
    const auto anyTrack = session.selectedTrackIdentity();
    require(session.setMidiInput(anyID, anyTrack).wasOk() && session.toggleRecordArm(anyTrack).wasOk() && session.selectTrack(0),
            "D65 arm the Any track, select the first");
    session.updateMidiInputs(); tick(2400);
    const auto countOn = [&](int track) { const auto all = session.parts(); return std::count_if(all.begin(), all.end(), [&](const auto& p) { return p.track == track; }); };
    const auto first = countOn(0), second = countOn(1);
    // Sustain down before the note, released 0.5 beats after its note-off (120 BPM).
    source->sendMessageNow(juce::MidiMessage::controllerEvent(1, 64, 127)); tick(100);
    note(48, 64, 150, 250);
    source->sendMessageNow(juce::MidiMessage::controllerEvent(1, 64, 0)); tick(100);
    require(session.captureMidi().wasOk() && countOn(1) == second + 1 && countOn(0) == first && session.selectedTrackIndex() == 0,
            "D65 Any input captures to the armed track only; selection is unchanged");
    double pedalPart = 0;
    for (const auto& part : session.parts()) if (part.track == 1) pedalPart = std::max(pedalPart, part.length);
    require(pedalPart > 0.6, "D65 the sustain release after the last note stays inside the part");
    std::cout << "D65 native software MIDI capture PASS (heard " << heard << ", placed " << start
              << "); listening and physical timing NOT VERIFIED\n";
}
