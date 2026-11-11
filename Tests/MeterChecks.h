#pragma once
#include "MeterMap.h"
// D43 — any meter, and any sequence of meter changes, in one document.
// The map is pure arithmetic; the session checks prove the Tracktion settings and the MIDI
// interchange agree with it.
namespace meter = composer::meter;

static void requireBars(const std::vector<meter::Bar>& bars, const std::vector<std::tuple<int, double, double>>& expected,
                        const char* message)
{
    require(bars.size() == expected.size(), message);
    for (size_t i = 0; i < bars.size(); ++i)
    {
        require(bars[i].number == std::get<0>(expected[i])
                    && std::abs(bars[i].start - std::get<1>(expected[i])) < 1.0e-9
                    && std::abs(bars[i].length - std::get<2>(expected[i])) < 1.0e-9, message);
    }
}

static void checkMeterMap()
{
    require(meter::isValid(4, 4) && meter::isValid(6, 8) && meter::isValid(64, 32), "Common and compound meters are valid");
    require(!meter::isValid(0, 4) && !meter::isValid(4, 0) && !meter::isValid(4, 3) && !meter::isValid(65, 4),
            "Invalid numerators and denominators are refused");
    require(std::abs(meter::barLength({0, 3, 4}) - 3.0) < 1.0e-9, "3/4 is three quarter-note beats");
    require(std::abs(meter::barLength({0, 6, 8}) - 3.0) < 1.0e-9, "6/8 is three quarter-note beats");
    require(std::abs(meter::barLength({0, 5, 8}) - 2.5) < 1.0e-9, "5/8 is two and a half quarter-note beats");
    require(std::abs(meter::barLength({0, 12, 8}) - 6.0) < 1.0e-9, "12/8 is six quarter-note beats");

    const std::vector<meter::Change> fourFour { {0, 4, 4} };
    requireBars(meter::barsBetween(fourFour, 0, 12), {{1, 0, 4}, {2, 4, 4}, {3, 8, 4}}, "4/4 bars are four beats apart");
    requireBars(meter::barsBetween({ {0, 3, 4} }, 0, 12), {{1, 0, 3}, {2, 3, 3}, {3, 6, 3}, {4, 9, 3}},
                "3/4 bars are three beats apart");
    // A range that starts mid-bar must not renumber: the ruler still shows bar 2 starting at beat 4.
    requireBars(meter::barsBetween(fourFour, 5, 10), {{2, 4, 4}, {3, 8, 4}}, "A mid-bar range keeps bar numbers");

    // A change inside a bar shortens that bar and starts a new one where it sits.
    requireBars(meter::barsBetween({ {0, 4, 4}, {6, 3, 4} }, 0, 12), {{1, 0, 4}, {2, 4, 2}, {3, 6, 3}, {4, 9, 3}},
                "A 3/4 change shortens the bar it interrupts");
    // 5/8 can start on a half beat; the grid follows the map, not whole beats.
    requireBars(meter::barsBetween({ {0, 5, 8} }, 0, 7.5), {{1, 0, 2.5}, {2, 2.5, 2.5}, {3, 5, 2.5}},
                "5/8 bars land on half beats");

    meter::Bar bar;
    const std::vector<meter::Change> mixed { {0, 4, 4}, {6, 3, 4} };
    require(meter::barAt(mixed, 7, bar) && bar.number == 3, "barAt finds the bar that contains the beat");
    require(std::abs(meter::changeAt(mixed, 5)->startBeat) < 1.0e-9, "changeAt returns the meter in force");
    require(std::abs(meter::changeAt(mixed, 6)->startBeat - 6) < 1.0e-9, "changeAt switches exactly on the change");
}

static void checkMeterSession(const juce::File& directory)
{
    composer::ProjectSession session(directory.getChildFile("Meters"));
    require(session.newComposition().wasOk(), "Reset meter fixture");
    require(session.timeSignatures().size() == 1 && session.timeSignatureAt(0).numerator == 4, "A new document is 4/4");

    require(session.setTimeSignature(0, 3, 4).wasOk(), "Set a 3/4 project");
    require(session.timeSignatureAt(0).numerator == 3 && session.timeSignatureAt(0).denominator == 4, "3/4 is in force");
    requireBars(session.barsInRange(0, 12), {{1, 0, 3}, {2, 3, 3}, {3, 6, 3}, {4, 9, 3}}, "Session reports 3/4 bars");

    require(session.setTimeSignature(6, 6, 8).wasOk(), "Add a 6/8 change");
    require(session.timeSignatures().size() == 2, "The change is a second meter entry");
    requireBars(session.barsInRange(0, 12), {{1, 0, 3}, {2, 3, 3}, {3, 6, 3}, {4, 9, 3}},
                "6/8 keeps three-beat bars after the change");
    require(session.setTimeSignature(9, 5, 4).wasOk(), "Add a 5/4 change");
    requireBars(session.barsInRange(0, 20), {{1, 0, 3}, {2, 3, 3}, {3, 6, 3}, {4, 9, 5}, {5, 14, 5}, {6, 19, 5}},
                "The map mixes all three meters");

    require(session.undo() && session.timeSignatures().size() == 2, "Undo removes the last change in one step");
    require(session.redo() && session.timeSignatures().size() == 3, "Redo restores the change");

    require(session.setTimeSignature(-1, 4, 4).failed(), "A negative position is refused");
    require(session.setTimeSignature(0, 0, 4).failed(), "A zero numerator is refused");
    require(session.setTimeSignature(0, 4, 3).failed(), "A third-based denominator is refused");
    require(session.removeTimeSignature(0).failed(), "The first meter cannot be removed");
    require(session.removeTimeSignature(3).failed(), "There is no change to remove in that bar");

    const auto file = directory.getChildFile("Meters.composer");
    require(session.save(file).wasOk(), "Save a project with a meter map");
    const auto before = session.timeSignatures();
    require(session.newComposition().wasOk() && session.timeSignatureAt(0).numerator == 4, "New document is 4/4 again");
    require(session.open(file).wasOk(), "Reopen the project");
    const auto after = session.timeSignatures();
    require(before.size() == after.size() && before.size() == 3, "Reopen keeps every meter change");
    for (size_t i = 0; i < before.size(); ++i)
        require(std::abs(before[i].startBeat - after[i].startBeat) < 1.0e-9 && before[i].numerator == after[i].numerator
                    && before[i].denominator == after[i].denominator, "Reopen keeps meter positions and values");
    require(session.removeTimeSignature(9).wasOk() && session.timeSignatures().size() == 2, "Remove a change");
    require(session.undo() && session.timeSignatures().size() == 3, "Undo restores the removed change");
}

static void checkMeterMapInSession(const juce::File& directory)
{
    // The bar that contains a change ends where the change sits, so the previous meter keeps a short
    // bar instead of being stretched over the new one.
    composer::ProjectSession session(directory.getChildFile("MeterBars"));
    require(session.newComposition().wasOk(), "Reset the interrupted-bar fixture");
    require(session.setTimeSignature(0, 3, 4).wasOk() && session.setTimeSignature(5, 4, 4).wasOk(),
            "Set 3/4 with a 4/4 change inside its second bar");
    requireBars(session.barsInRange(0, 9), {{1, 0, 3}, {2, 3, 2}, {3, 5, 4}}, "An interrupted bar ends where the change is");
}

static void checkMeterMidi(const juce::File& directory)
{
    composer::ProjectSession session(directory.getChildFile("MeterMidi"));
    const auto source = directory.getChildFile("ThreeFour.mid");
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(480);
    juce::MidiMessageSequence conductor;
    conductor.addEvent(juce::MidiMessage::timeSignatureMetaEvent(3, 4));
    auto compound = juce::MidiMessage::timeSignatureMetaEvent(6, 8);
    compound.setTimeStamp(6 * 480);
    conductor.addEvent(compound);
    midi.addTrack(conductor);
    juce::MidiMessageSequence notes;
    for (int bar = 0; bar < 3; ++bar)
    {
        auto on = juce::MidiMessage::noteOn(1, 60 + bar, static_cast<juce::uint8>(90));
        on.setTimeStamp(bar * 3 * 480);
        notes.addEvent(on);
        auto off = juce::MidiMessage::noteOff(1, 60 + bar);
        off.setTimeStamp(bar * 3 * 480 + 240);
        notes.addEvent(off);
    }
    midi.addTrack(notes);
    { juce::FileOutputStream out(source); require(midi.writeTo(out, 1), "Write the 3/4 fixture"); }

    require(session.importMidi(source).wasOk(), "Import a 3/4 file with a 6/8 change");
    const auto imported = session.timeSignatures();
    require(imported.size() >= 2, "Both meter changes of the file reach the document");
    require(imported[0].startBeat == 0 && imported[0].numerator == 3 && imported[0].denominator == 4,
            "The 3/4 meter is imported at beat 0");
    bool foundCompound = false;
    for (const auto& change : imported)
        if (std::abs(change.startBeat - 6) < 1.0e-9)
            foundCompound = change.numerator == 6 && change.denominator == 8;
    require(foundCompound, "The 6/8 change keeps its position");
    requireBars(session.barsInRange(0, 12), {{1, 0, 3}, {2, 3, 3}, {3, 6, 3}, {4, 9, 3}},
                "The imported map drives the bar grid");

    // The part is rounded to the end of a bar of the imported meter: the last note is at 6.25 beats,
    // inside the third bar, so a 3/4-then-6/8 bar grid ends the part at beat 9 and not at 4 or 8.
    require(!session.parts().empty(), "The meter fixture imports a part");
    for (const auto& part : session.parts())
        require(std::abs(part.length - 9.0) < 1.0e-9, "An imported part ends on a bar of its own meter");

    const auto exported = directory.getChildFile("ThreeFour-export.mid");
    require(session.exportMidi(exported).wasOk(), "Export the imported meters");
    juce::FileInputStream in(exported);
    juce::MidiFile roundtrip;
    require(roundtrip.readFrom(in), "Read the exported meters");
    juce::MidiMessageSequence signatures;
    roundtrip.findAllTimeSigEvents(signatures);
    require(signatures.getNumEvents() >= 2, "Every meter is exported");
    int threeFour = 0, sixEight = 0;
    for (int i = 0; i < signatures.getNumEvents(); ++i)
    {
        int numerator = 0, denominator = 0;
        signatures.getEventPointer(i)->message.getTimeSignatureInfo(numerator, denominator);
        const auto beat = signatures.getEventPointer(i)->message.getTimeStamp() / roundtrip.getTimeFormat();
        if (numerator == 3 && denominator == 4 && std::abs(beat) < 1.0e-6) ++threeFour;
        if (numerator == 6 && denominator == 8 && std::abs(beat - 6) < 1.0e-6) ++sixEight;
    }
    require(threeFour == 1 && sixEight == 1, "Export writes each meter where it happens, never a fixed 4/4");

    // An impossible denominator in the file is refused atomically, leaving the current project alone.
    // The denominator byte of a MIDI time signature is a power of two, so 0x07 means 1/128.
    const auto current = session.selectedPart();
    const juce::uint8 impossible[] { 0xFF, 0x58, 0x04, 4, 7, 24, 8 };
    juce::MidiMessageSequence broken;
    broken.addEvent(juce::MidiMessage(impossible, static_cast<int>(sizeof(impossible)), 0.0));
    broken.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(80)));
    auto off = juce::MidiMessage::noteOff(1, 60); off.setTimeStamp(120); broken.addEvent(off);
    juce::MidiFile bad; bad.setTicksPerQuarterNote(480); bad.addTrack(broken);
    const auto badFile = directory.getChildFile("BadMeter.mid");
    { juce::FileOutputStream out(badFile); require(bad.writeTo(out), "Write the invalid-meter fixture"); }
    require(session.importMidi(badFile).failed() && session.selectedPart() == current,
            "An impossible meter is rejected without touching the project");
}

static void checkMeters(const juce::File& directory)
{
    checkMeterMap();
    checkMeterSession(directory);
    checkMeterMapInSession(directory);
    checkMeterMidi(directory);
}
