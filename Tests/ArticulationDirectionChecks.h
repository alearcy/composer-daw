#pragma once
#include "RackPerformanceChecks.h"

namespace composer
{
inline void checkArticulationDirections(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("D63Directions"));
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D63 data: rack");
    const auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D63 data: Split");
    auto node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    const auto part = session.selectedPart();
    require(session.resizePart(part, 8).wasOk(), "D63 data: source bounds");
    const auto make = [&](double beat, int row) { return directions::Direction { {}, beat, rack, node.id, node.outputs[static_cast<size_t>(row)].via }; };
    juce::String first, second;
    const auto inserted = session.setArticulationDirection(part, make(0, 0), &first);
    require(inserted.wasOk(), ("D63 data: first direction: " + inserted.getErrorMessage()).toRawUTF8());
    require(session.setArticulationDirection(part, make(4, 1), &second).wasOk(), "D63 data: second direction");
    require(session.articulationDirections(part).size() == 2 && session.articulationDirections(part)[1].available,
            "D63 data: directions use actual outlet identities");
    auto moved = make(2, 1); moved.id = second;
    require(session.setArticulationDirection(part, moved).wasOk() && session.undo()
            && session.articulationDirections(part)[1].beat == 4 && session.redo()
            && session.articulationDirections(part)[1].id == second, "D63 data: move is one stable-ID undo step");
    auto replacement = make(0, 1); replacement.id = second;
    require(session.setArticulationDirection(part, replacement).wasOk() && session.articulationDirections(part).size() == 1
            && session.articulationDirections(part).front().id == second && session.undo(), "D63 data: move replaces destination atomically");
    require(session.setArticulationDirection(part, make(std::numeric_limits<double>::quiet_NaN(), 0)).failed()
            && session.setArticulationDirection(part, make(8, 0)).failed(), "D63 data: reject invalid positions");
    require(session.addPart(0, 0, 8).wasOk(), "D63 data: overlapping ordinary part");
    const auto overlap = session.selectedPart();
    const auto before = RackMidiChecks::liveEdit().state.createCopy();
    const auto undoBefore = RackMidiChecks::liveEdit().getUndoManager().getUndoDescription();
    require(session.setArticulationDirection(overlap, make(0, 0)).failed()
            && before.isEquivalentTo(RackMidiChecks::liveEdit().state)
            && undoBefore == RackMidiChecks::liveEdit().getUndoManager().getUndoDescription(), "D63 data: conflicting effective span is refused without state/history mutation");
    require(session.movePart(overlap, 0, 8).wasOk() && session.setArticulationDirection(overlap, make(0, 0)).wasOk(),
            "D63 data: separate target span");
    const auto beforeMove = RackMidiChecks::liveEdit().state.createCopy();
    require(session.movePart(overlap, 0, 1).failed() && beforeMove.isEquivalentTo(RackMidiChecks::liveEdit().state),
            "D63 data: part move conflict rejected atomically");
    require(session.copyPart(part).wasOk() && session.pastePart(0, 16).wasOk(), "D63 data: part clipboard");
    const auto pasted = session.selectedPart();
    require(session.articulationDirections(pasted).size() == 2 && session.articulationDirections(pasted)[0].id != first,
            "D63 data: independent clipboard IDs");
    require(session.setRackNodeValue(rack, node.id, "rows", 3).wasOk(), "D63 data: extra row");
    node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    const auto stableRow = node.outputs[2].via;
    require(session.setArticulationDirection(pasted, { {}, 6, rack, node.id, stableRow }).wasOk(), "D63 data: last stable row");
    require(session.removeArticulationRow(rack, node.id, 1).wasOk(), "D63 data: remove preceding row");
    const auto shiftedRows = session.articulationDirections(pasted);
    require(shiftedRows.back().row == stableRow && shiftedRows.back().available
            && !shiftedRows[1].available, "D63 data: row shift never rebinds removed identity");
    require(session.undo(), "D63 data: restore removed row");
    {
        auto all = directions::parts(RackMidiChecks::liveEdit());
        auto target = directions::targets(RackMidiChecks::liveEdit()).front();
        auto source = *std::find_if(all.begin(), all.end(), [&](const auto& p) { return p.identity == part; });
        std::vector<directions::Span> spans;
        std::vector<directions::Part> sameRows(1000, source);
        require(directions::compile(sameRows, { target }, RackMidiChecks::liveEdit().tempoSequence, spans).wasOk(),
                "D63 compiler: dense same-row overlaps are allowed");
        auto a = source, b = source;
        a.start = 0; a.end = 1; a.changes.resize(1);
        b.start = 1; b.end = 2; b.changes = { source.changes[1] }; b.changes[0].beat = 0;
        require(directions::compile({ a, b }, { target }, RackMidiChecks::liveEdit().tempoSequence, spans).wasOk(),
                "D63 compiler: adjacent different-row spans do not conflict");
        b.start = 0.5; b.end = 1.5;
        require(directions::compile({ a, b }, { target }, RackMidiChecks::liveEdit().tempoSequence, spans).failed(),
                "D63 compiler: overlapping different rows conflict");
        auto loop = source;
        loop.start = 0; loop.end = 4; loop.offsetSeconds = 0; loop.loopStart = 2; loop.loopLength = 2;
        loop.changes[1].beat = 3;
        target.initialRow = target.rows[1];
        require(directions::compile({ loop }, { target }, RackMidiChecks::liveEdit().tempoSequence, spans).wasOk()
                && spans.size() == 4 && spans[0].row == target.rows[0] && spans[1].row == target.rows[1]
                && spans[2].row == target.rows[0] && spans[3].row == target.rows[1],
                "D63 compiler: each loop inherits its source-window initial state, then resets");
        loop.changes[0].rowToken = juce::Uuid().toString();
        require(directions::compile({ loop }, { target }, RackMidiChecks::liveEdit().tempoSequence, spans).wasOk()
                && !spans.front().available && spans.front().row == target.rows[0],
                "D63 compiler: unavailable inherited loop state is retained");
        loop.offsetSeconds = 1.0e100; loop.loopLength = 1.0e-100;
        require(directions::compile({ loop }, { target }, RackMidiChecks::liveEdit().tempoSequence, spans).failed(),
                "D63 compiler: huge offset and tiny loop mapping cannot hang validation");
        double beat = 0;
        require(directions::finiteBeat("1.25e+2", beat) && beat == 125
                && !directions::finiteBeat("1junk", beat) && !directions::finiteBeat("NaN", beat)
                && !directions::finiteBeat("Inf", beat) && !directions::finiteBeat("1e999", beat),
                "D63 parser: XML numbers are strict, finite and locale-independent");
    }
    {
        auto& edit = RackMidiChecks::liveEdit();
        auto* trackObject = te::findAudioTrackForID(edit, te::EditItemID::fromID(track));
        juce::MidiMessageSequence recorded;
        recorded.addEvent(juce::MidiMessage::noteOn(1, 70, (juce::uint8) 100));
        auto off = juce::MidiMessage::noteOff(1, 70); off.setTimeStamp(1.0); recorded.addEvent(off);
        recorded.updateMatchedPairs();
        const auto beforeRecording = part.createCopy();
        auto& history = edit.getUndoManager(); history.beginNewTransaction();
        const auto actions = history.getNumActionsInCurrentTransaction();
        require(!trackObject->mergeInMidiSequence(recorded, te::TimePosition::fromSeconds(3.5), nullptr, te::MidiList::NoteAutomationType::none)
                && beforeRecording.isEquivalentTo(part) && actions == history.getNumActionsInCurrentTransaction(),
                "D63 recording: conflicting merge rejected before bounds, notes or history mutation");
        te::VirtualMidiInputDevice input(edit.engine, "D63 Recording", te::InputDevice::virtualMidiDevice, "d63-recording-test", false);
        input.mergeRecordings = true; input.replaceExistingClips = false;
        auto* captured = dynamic_cast<te::MidiClip*>(input.addMidiAsTransaction(edit, trackObject->itemID, nullptr, recorded,
            { te::TimePosition::fromSeconds(3.5), te::TimePosition::fromSeconds(4.5) }, te::MidiInputDevice::MergeMode::optional, te::MidiChannel(1)));
        require(captured && captured->getSequence().getNotes().size() == 1
                && captured->getSequence().getNotes()[0]->getNoteNumber() == 70
                && captured->state.getChildWithName(directions::listType).getNumChildren() == 0
                && beforeRecording.isEquivalentTo(part), "D63 recording: actual fallback preserves capture in an ordinary clip");
        require(trackObject->mergeInMidiSequence(recorded, te::TimePosition::fromSeconds(3.5), captured, te::MidiList::NoteAutomationType::none),
                "D63 recording: ordinary merge remains unchanged");
    }
    const auto file = directory.getChildFile("Directions.composer");
    require(session.save(file).wasOk(), "D63 data: schema-three save");
    const auto reopened = session.open(file);
    require(reopened.wasOk(), ("D63 data: reopen: " + reopened.getErrorMessage()).toRawUTF8());
    require(session.articulationDirections(session.selectedPart()).size() == 3, "D63 data: saved directions reopen");
    auto xml = juce::XmlDocument::parse(projectPackage::editFile(file));
    auto malformed = juce::ValueTree::fromXml(*xml);
    std::function<bool(juce::ValueTree)> corrupt = [&](juce::ValueTree tree)
    {
        if (tree.hasType(directions::itemType)) { tree.setProperty(directions::beatKey, "not a number", nullptr); return true; }
        for (auto child : tree) if (corrupt(child)) return true;
        return false;
    };
    require(corrupt(malformed), "D63 data: malformed fixture");
    const auto bad = directory.getChildFile("BadDirections.composer");
    require(malformed.createXml()->writeTo(bad), "D63 data: malformed fixture write");
    const auto current = RackMidiChecks::liveEdit().state;
    require(session.open(bad).failed() && RackMidiChecks::liveEdit().state == current, "D63 data: malformed reopen preserves current document");
    require(session.copyPart(session.selectedPart()).wasOk() && session.newComposition().wasOk(), "D63 identity: preserve clipboard across independent documents");
    const auto freshTrack = session.trackIdentity(0);
    require(session.addInstrumentRack(freshTrack).wasOk(), "D63 identity: independent rack");
    const auto freshRack = session.instrumentRack(freshTrack);
    require(session.addRackNode(freshRack, rackNode::articulationType, {}).wasOk(), "D63 identity: independent Split");
    const auto freshNode = *RackMidiChecks::node(*session.rack(freshRack), rackNode::articulationType);
    require(freshRack == rack && freshNode.id == node.id && freshNode.outputs[0].via == node.outputs[0].via,
            "D63 identity: independent edits really reuse raw target IDs");
    require(session.pastePart(0, 32).wasOk(), "D63 identity: cross-document paste");
    const auto foreignPart = session.selectedPart();
    const auto foreignDirections = session.articulationDirections(foreignPart);
    require(!foreignDirections.empty() && std::none_of(foreignDirections.begin(), foreignDirections.end(), [](const auto& d) { return d.available; }),
            "D63 identity: foreign raw-ID collisions never rebind");
    require(session.setArticulationDirection(foreignPart, { {}, 0, freshRack, freshNode.id, freshNode.outputs[0].via }).wasOk()
            && session.articulationDirections(foreignPart).size() == foreignDirections.size() + 1,
            "D63 identity: new local target at same beat preserves foreign unavailable record");
    const auto foreignFile = directory.getChildFile("ForeignDirections.composer");
    require(session.save(foreignFile).wasOk() && session.open(foreignFile).wasOk(), "D63 identity: owner identity roundtrip");
    const auto reopenedDirections = session.articulationDirections(session.selectedPart());
    require(std::count_if(reopenedDirections.begin(), reopenedDirections.end(), [](const auto& d) { return d.available; }) == 1,
            "D63 identity: only explicitly selected local target is available after reopen");
}

inline void checkArticulationLifecycle(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("D63Lifecycle"));
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D63 lifecycle: rack");
    const auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D63 lifecycle: Split");
    auto node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    const auto original = session.selectedPart();
    require(session.resizePart(original, 8).wasOk()
            && session.setArticulationDirection(original, { {}, 1, rack, node.id, node.outputs[1].via }).wasOk()
            && session.setArticulationDirection(original, { {}, 6, rack, node.id, node.outputs[0].via }).wasOk(), "D63 lifecycle: source directions");
    require(session.splitParts({ original }, { 4 }, true).wasOk(), "D63 lifecycle: split");
    const auto pieces = session.parts();
    const auto right = std::find_if(pieces.begin(), pieces.end(), [](const auto& p) { return std::abs(p.start - 4) < 1.0e-8; });
    require(right != pieces.end(), "D63 lifecycle: right split exists");
    const auto rightDirections = session.articulationDirections(right->identity);
    require(rightDirections.size() == 2 && rightDirections[0].beat == 0 && rightDirections[0].row == node.outputs[1].via
            && rightDirections[1].beat == 2, "D63 lifecycle: right split carries held articulation and rebases changes");
    require(session.undo() && session.parts().size() == 1 && session.articulationDirections(original)[0].beat == 1,
            "D63 lifecycle: split is one undo step");
    require(session.duplicatePart(original).wasOk(), "D63 lifecycle: independent duplicate");
    const auto duplicate = session.selectedPart();
    const auto duplicateChanges = session.articulationDirections(duplicate);
    require(duplicateChanges.size() == 2 && duplicateChanges[0].id != session.articulationDirections(original)[0].id,
            "D63 lifecycle: duplicate owns its direction IDs");
    require(session.deleteArticulationDirections(duplicate, { duplicateChanges[0].id }).wasOk()
            && session.articulationDirections(original).size() == 2, "D63 lifecycle: duplicate edits do not affect source");
    require(session.undo() && session.undo(), "D63 lifecycle: restore single source");
    auto* midi = dynamic_cast<te::MidiClip*>(te::findClipForID(RackMidiChecks::liveEdit(), te::EditItemID::fromID(original)));
    require(midi != nullptr, "D63 lifecycle: native source clip");
    auto& history = RackMidiChecks::liveEdit().getUndoManager();
    history.beginNewTransaction("Scale articulation part");
    midi->rescale(te::TimePosition(), 2.0);
    history.beginNewTransaction();
    const auto scaled = session.articulationDirections(original);
    require(scaled.size() == 2 && scaled[0].beat == 2 && scaled[1].beat == 12
            && std::abs(session.parts().front().length - 16) < 1.0e-8, "D63 lifecycle: native scale carries source directions");
    require(session.undo() && session.articulationDirections(original)[0].beat == 1, "D63 lifecycle: scale undo");
    int block = 0;
    require(session.addArrangementBlock(0, 8, "Theme", &block).wasOk()
            && session.moveArrangementBlock(block, 16, true).wasOk(), "D63 lifecycle: welded arrangement copy");
    auto copies = session.parts();
    const auto copied = std::find_if(copies.begin(), copies.end(), [](const auto& p) { return std::abs(p.start - 16) < 1.0e-8; });
    require(copied != copies.end() && session.articulationDirections(copied->identity).size() == 2,
            "D63 lifecycle: arrangement copy retains directions");
    require(session.undo(), "D63 lifecycle: arrangement copy undo");
    auto preset = session.trackPreset(track);
    // Exported track presets omit parts; imported states containing parts still need exact remapping.
    preset.getChildWithName(te::IDs::TRACK).appendChild(original.createCopy(), nullptr);
    std::vector<juce::ValueTree> imported;
    require(session.loadTrackPreset(preset, 0, {}, nullptr, &imported).wasOk() && imported.size() == 1,
            "D63 lifecycle: track preset clone");
    const auto clonedParts = session.parts();
    const auto cloned = std::find_if(clonedParts.begin(), clonedParts.end(), [&](const auto& p)
        { return p.identity != original && session.articulationDirections(p.identity).size() == 2; });
    require(cloned != clonedParts.end(), "D63 lifecycle: cloned part exists");
    const auto clonedChanges = session.articulationDirections(cloned->identity);
    require(clonedChanges[0].available && clonedChanges[0].nodeToken != session.articulationDirections(original)[0].nodeToken,
            "D63 lifecycle: preset remaps exact cloned owners and renews their identities");
    const auto sourceChanges = session.articulationDirections(original);
    require(session.deleteArticulationDirections(original, { sourceChanges.back().id }).wasOk()
            && session.selectPart(original) && session.addPart(session.selectedTrackIndex(), 8, 4).wasOk()
            && session.setArticulationDirection(session.selectedPart(), { {}, 0, rack, node.id, node.outputs[0].via }).wasOk(),
            "D63 lifecycle: following part with a different held row");
    require(session.selectPart(original), "D63 lifecycle: select growth source");
    auto& live = RackMidiChecks::liveEdit();
    const auto beforeGrowth = live.state.createCopy();
    midi = dynamic_cast<te::MidiClip*>(te::findClipForID(live, te::EditItemID::fromID(original)));
    midi->rescale(te::TimePosition(), 2.0);
    std::vector<juce::ValueTree> added;
    require(beforeGrowth.isEquivalentTo(live.state) && session.addNotes({ { 9, 1, 60, 100 } }, added).failed()
            && beforeGrowth.isEquivalentTo(live.state), "D63 lifecycle: scale and note-driven growth refuse conflicts before mutation");
}

inline void checkArticulationIdentityAndBase(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("D63Identity"));
    auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D63 identity: rack");
    auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D63 identity: Split");
    auto node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    require(session.setRackNodeValue(rack, node.id, "rows", 3).wasOk(), "D63 identity: last row");
    auto part = session.selectedPart();
    node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    const auto removedID = node.outputs[2].via;
    require(session.setArticulationDirection(part, { {}, 0, rack, node.id, removedID }).wasOk()
            && session.removeArticulationRow(rack, node.id, 2).wasOk(), "D63 identity: remove referenced last row");
    require(!session.articulationDirections(part).front().available && session.undo()
            && session.articulationDirections(part).front().available && session.redo(), "D63 identity: undo restores original owner token");
    const auto file = directory.getChildFile("RemovedRow.composer");
    require(session.save(file).wasOk() && session.open(file).wasOk(), "D63 identity: reopen removed owner");
    track = session.trackIdentity(0); rack = session.instrumentRack(track); part = session.selectedPart();
    node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    require(session.setRackNodeValue(rack, node.id, "rows", 3).wasOk(), "D63 identity: recreate row after reopen");
    node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    require(node.outputs[2].via == removedID && !session.articulationDirections(part).front().available,
            "D63 identity: reused raw row ID cannot rebind a removed owner");

    require(session.newComposition().wasOk(), "D63 base: fresh document");
    track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D63 base: rack");
    rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D63 base: Split");
    node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    const auto macro = session.macros(rack).front().id;
    require(session.mapMacro(rack, macro, node.id, "articulation").wasOk(), "D63 base: map before directions");
    part = session.selectedPart();
    require(session.resizePart(part, 4).wasOk()
            && session.setArticulationDirection(part, { {}, 2, rack, node.id, node.outputs[1].via }).wasOk()
            && session.addPart(0, 0, 2).wasOk()
            && session.setArticulationDirection(session.selectedPart(), { {}, 0, rack, node.id, node.outputs[0].via }).wasOk(),
            "D63 base: matching default overlap");
    auto& edit = RackMidiChecks::liveEdit();
    const auto before = edit.state.createCopy();
    const auto undo = edit.getUndoManager().getUndoDescription();
    require(session.setRackNodeValue(rack, node.id, "articulation", 1).failed()
            && before.isEquivalentTo(edit.state) && undo == edit.getUndoManager().getUndoDescription(),
            "D63 base: conflicting configured default is rejected atomically");
    require(session.setMacroValue(rack, macro, 1).wasOk(), "D63 base: current modifier can move");
    std::vector<directions::Span> spans;
    require(session.compiledArticulationSpans(spans).wasOk(), "D63 base: current macro value does not change configured default");
    const auto mapped = edit.state.createCopy();
    require(session.unmapMacro(rack, macro, 0).failed() && mapped.isEquivalentTo(edit.state)
            && session.setMacroCount(rack, 0).failed() && mapped.isEquivalentTo(edit.state),
            "D63 base: releasing macro cannot introduce conflicting base spans");
}
}
