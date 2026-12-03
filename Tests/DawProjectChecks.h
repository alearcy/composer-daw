#pragma once
#include "AudioEditingChecks.h"
#include "ChordMap.h"

namespace composer
{
// D85: DAWproject export and import. A rich document is exported, its XML validated against the pinned schema,
// and imported back; a hand-written archive shaped like another DAW's is imported; malformed archives are refused
// and leave the open document as it was.
struct DawProjectChecks
{
    static bool near(double a, double b, double tolerance = 1.0e-3) { return std::abs(a - b) <= tolerance; }

    static int indexOf(ProjectSession& session, const juce::String& name)
    {
        const auto names = session.trackNames();
        return names.indexOf(name);
    }

    static std::vector<PartInfo> partsOn(ProjectSession& session, int track)
    {
        std::vector<PartInfo> result;
        for (const auto& part : session.parts()) if (part.track == track) result.push_back(part);
        return result;
    }

    static bool hasItem(const dawproject::Report& report, const juce::String& kind, bool lost)
    {
        return std::any_of(report.items.begin(), report.items.end(), [&](const auto& i) { return i.kind == kind && i.lost == lost; });
    }

    // xmllint against the schema in the pinned dawproject checkout.
    static void validate(const juce::File& archive, const juce::File& schemas, const juce::File& scratch)
    {
        juce::ZipFile zip(archive);
        for (const auto& [entry, schema] : { std::pair { "project.xml", "Project.xsd" }, std::pair { "metadata.xml", "MetaData.xsd" } })
        {
            const auto* found = zip.getEntry(entry);
            require(found != nullptr, "D85 the archive holds project.xml and metadata.xml");
            std::unique_ptr<juce::InputStream> in(zip.createStreamForEntry(*found));
            const auto file = scratch.getChildFile(entry);
            require(in != nullptr && file.replaceWithText(in->readEntireStreamAsString()), "D85 the XML can be read back");
            const auto xsd = schemas.getChildFile(schema);
            require(xsd.existsAsFile(), "D85 the pinned schema is present (cmake/fetch-dependencies.sh)");
            juce::ChildProcess lint;
            require(lint.start(juce::StringArray { "xmllint", "--noout", "--schema", xsd.getFullPathName(), file.getFullPathName() }), "D85 xmllint runs");
            const auto output = lint.readAllProcessOutput();
            if (lint.getExitCode() != 0) std::cerr << output << "\n";
            require(lint.getExitCode() == 0, "D85 the exported XML is valid against the DAWproject schema");
        }
    }

    static juce::File archive(const juce::File& file, const juce::String& projectXml, const juce::File& audio = {})
    {
        juce::ZipFile::Builder builder;
        builder.addEntry(new juce::MemoryInputStream(projectXml.toRawUTF8(), projectXml.getNumBytesAsUTF8(), true), 9, "project.xml", juce::Time::getCurrentTime());
        if (audio.existsAsFile()) builder.addFile(audio, 0, "audio/" + audio.getFileName());
        file.deleteFile();
        juce::FileOutputStream out(file);
        require(out.openedOk() && builder.writeToStream(out, nullptr), "D85 fixture archive written");
        return file;
    }

    // Articulations travel as their Sends, transposition as the notes it plays.
    static void flattening(const juce::File& directory)
    {
        ProjectSession session(directory.getChildFile("Flatten"));
        require(session.newComposition(false).wasOk() && session.addTrack().wasOk(), "D85 flattening fixture");
        const auto track = session.selectedTrackIdentity();
        require(session.addInstrumentRack(track).wasOk(), "D85 a rack");
        const auto rack = session.instrumentRack(track);
        require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D85 an articulation Split");
        const auto model = *session.rack(rack);
        const auto split = std::find_if(model.nodes.begin(), model.nodes.end(), [](const auto& n) { return n.type == rackNode::articulationType; });
        require(split != model.nodes.end() && split->outputs.size() >= 2, "D85 the Split has rows");
        require(session.setRackNodeText(rack, split->id, "out2", "F0,CC58:13,CH2").wasOk(), "D85 row 2 sends a keyswitch, CC58 and channel 2");
        int index = 0;
        while (index < session.trackNames().size() && session.trackIdentity(index) != track) ++index;
        require(session.addPart(index, 0, 8).wasOk(), "D85 a part");
        const auto part = session.selectedPart();
        std::vector<juce::ValueTree> added;
        require(session.addNotes({ { 1, 1, 60, 90 }, { 5, 1, 62, 90 } }, added).wasOk(), "D85 two notes");
        require(session.setArticulationDirection(part, { {}, 0, rack, split->id, split->outputs[1].via }).wasOk(), "D85 the part plays row 2");
        require(session.addTransposition(4, 2).wasOk(), "D85 up a tone from beat 4");
        const auto file = directory.getChildFile("Flatten.dawproject");
        dawproject::Report report;
        require(session.exportDawProject(file, report).wasOk(), "D85 export with articulations");
        require(hasItem(report, "Articulations", false) && hasItem(report, "Transposition", false), "D85 the report names both conversions");
        dawproject::Project project;
        require(dawproject::read(file, project, directory.getChildFile("FlattenRead")).wasOk(), "D85 read back");
        const dawproject::Clip* clip = nullptr;
        for (const auto& lane : project.lanes) for (const auto& c : lane.clips) if (!c.notes.empty()) clip = &c;
        require(clip != nullptr, "D85 the part is a clip");
        const auto keyswitch = std::find_if(clip->notes.begin(), clip->notes.end(), [](const auto& n) { return n.key == 29; });
        require(keyswitch != clip->notes.end() && keyswitch->channel == 1 && keyswitch->time < 1.0, "D85 the keyswitch F0 sits before the first note, on channel 2");
        const auto first = std::find_if(clip->notes.begin(), clip->notes.end(), [](const auto& n) { return std::abs(n.time - 1) < 1.0e-6; });
        const auto second = std::find_if(clip->notes.begin(), clip->notes.end(), [](const auto& n) { return std::abs(n.time - 5) < 1.0e-6; });
        require(first != clip->notes.end() && first->key == 60 && first->channel == 1, "D85 the first note plays on the row's channel");
        require(second != clip->notes.end() && second->key == 64, "D85 the transposition raises the later note");
        require(std::any_of(clip->envelopes.begin(), clip->envelopes.end(), [](const auto& e)
                { return e.target == dawproject::Envelope::Target::controller && e.controller == 58 && e.channel == 1
                      && !e.points.empty() && std::abs(e.points.front().value * 127 - 13) < 0.5; }), "D85 CC58 = 13 travels with the part");
    }

    static void run(const juce::File& directory, const juce::File& schemas)
    {
        directory.createDirectory();
        const auto sources = directory.getChildFile("Sources");
        sources.createDirectory();
        const auto wave = AudioEditingChecks::writeWave(sources.getChildFile("Cue.wav"), 48000, 2, 6.0);

        // ---- A rich document ----
        ProjectSession session(directory.getChildFile("Rich"));
        require(session.newComposition(false).wasOk() && session.addTrack().wasOk(), "D85 fixture");
        const auto violins = session.selectedTrackIdentity();
        require(session.renameTrack(violins, "Violins").wasOk(), "D85 rename");
        const int violinIndex = indexOf(session, "Violins");
        require(session.addPart(violinIndex, 4, 8).wasOk(), "D85 a MIDI part at beat 4");
        const auto part = session.selectedPart();
        std::vector<juce::ValueTree> added;
        require(session.addNotes({ { 0, 1, 60, 100 }, { 1, 0.5, 64, 64 }, { 2, 2, 67, 127 } }, added).wasOk() && added.size() == 3, "D85 three notes");
        require(session.setControllerPoints(part, 1, { { 0, 10 }, { 2, 100 } }).wasOk(), "D85 a CC1 curve");
        require(session.setControllerPoints(part, controller::pitchBendType, { { 1, 12000 } }).wasOk(), "D85 a pitch bend");
        require(session.setTempoPoints({ { 0, 100, 1.0f }, { 16, 140, 1.0f } }, "Tempo").wasOk(), "D85 two tempos");
        require(session.setTimeSignature(8, 3, 4).wasOk(), "D85 a 3/4 change at beat 8");
        juce::String lane;
        require(session.addMarkerLane("Cues", &lane).wasOk() && session.addMarker(lane, 12, 0, false).wasOk()
                && session.addMarker(lane, 20, 24, true).wasOk(), "D85 a marker and a range");
        require(session.addArrangementBlock(0, 8, "Intro").wasOk(), "D85 an arrangement section");
        require(session.addChord(0, 4, *chord::parse("C")).wasOk(), "D85 a chord");
        require(session.setTrackGainDb(violins, -3.0).wasOk() && session.setTrackPan(violins, -0.5).wasOk(), "D85 gain and pan");
        require(session.setAutomationPoints(violins, "channel/pan", { { 0, 0.25, 0 }, { 8, 0.75, 0 } }).wasOk(), "D85 pan automation");
        require(session.addFxTrack().wasOk(), "D85 an FX track");
        const auto fx = session.selectedTrackIdentity();
        require(session.renameTrack(fx, "Hall").wasOk(), "D85 rename the FX track");
        int bus = -1;
        for (const auto& b : session.fxBuses()) if (b.track == fx) bus = b.bus;
        require(bus >= 0 && session.setSend(violins, bus, true, -6.0, false).wasOk(), "D85 a send to the FX track");
        require(session.addAudioTrack().wasOk(), "D85 an audio track");
        const auto choir = session.selectedTrackIdentity();
        require(session.renameTrack(choir, "Choir").wasOk() && session.setTrackState({ choir }, false, true).wasOk(), "D85 a muted audio track");
        require(session.importAudio({ wave }, choir, 0.0).wasOk(), "D85 audio import");
        AudioEditingChecks::finish(session);
        const auto audioParts = AudioEditingChecks::audioParts(session);
        require(audioParts.size() == 1 && session.setAudioFade(audioParts[0].identity, true, 0.5).wasOk(), "D85 an audio part with a fade in");
        require(session.createFolder("Strings", { violins }).wasOk(), "D85 a folder");

        const auto exported = directory.getChildFile("Rich.dawproject");
        const auto modifiedBefore = session.isModified();
        const auto fileBefore = session.file();
        const auto namesBefore = session.trackNames();
        dawproject::Report report;
        require(session.exportDawProject(exported, report).wasOk() && exported.existsAsFile(), "D85 export");
        require(session.isModified() == modifiedBefore && session.file() == fileBefore && session.trackNames() == namesBefore,
                "D85 export leaves the open document as it was");
        require(hasItem(report, "Chord track", false) && hasItem(report, "Range markers", false)
                && hasItem(report, "Arrangement sections", false), "D85 the export report names what was flattened");
        require(!report.text().isEmpty(), "D85 the report reads as text");
        const auto scratch = directory.getChildFile("Lint");
        scratch.createDirectory();
        validate(exported, schemas, scratch);

        // ---- Round trip ----
        dawproject::Report back;
        require(session.importDawProject(exported, back).wasOk(), "D85 import of our own export");
        require(session.isModified() && session.file() == juce::File(), "D85 the import opens as a new untitled, modified project");
        const int v = indexOf(session, "Violins"), h = indexOf(session, "Hall"), c = indexOf(session, "Choir"), chords = indexOf(session, "Chords");
        require(v >= 0 && h >= 0 && c >= 0 && chords >= 0, "D85 the tracks come back by name, with the chord track as Chords");
        const auto violinsBack = session.trackIdentity(v);
        auto violinParts = partsOn(session, v);
        require(violinParts.size() == 1 && near(violinParts[0].start, 4) && near(violinParts[0].length, 8), "D85 the MIDI part keeps its place");
        auto notes = session.notes(violinParts[0].identity);
        std::sort(notes.begin(), notes.end(), [](const auto& a, const auto& b) { return a.value.start < b.value.start; });
        require(notes.size() == 3 && notes[0].value.pitch == 60 && notes[0].value.velocity == 100 && near(notes[1].value.duration, 0.5)
                && notes[2].value.pitch == 67 && notes[2].value.velocity == 127, "D85 the notes come back");
        const auto cc = session.controllerPoints(violinParts[0].identity, 1);
        require(cc.size() >= 2 && cc.front().value == 10 && cc.back().value == 100, "D85 CC1 comes back");
        require(!session.controllerPoints(violinParts[0].identity, controller::pitchBendType).empty(), "D85 pitch bend comes back");
        const auto tempos = session.tempoPoints();
        require(tempos.size() == 2 && near(tempos[0].bpm, 100) && near(tempos[1].beat, 16) && near(tempos[1].bpm, 140), "D85 the tempo map comes back");
        const auto meters = session.timeSignatures();
        require(std::any_of(meters.begin(), meters.end(), [](const auto& m) { return near(m.startBeat, 8) && m.numerator == 3 && m.denominator == 4; }),
                "D85 the meter change comes back");
        const auto markers = session.markers();
        require(std::any_of(markers.begin(), markers.end(), [](const auto& m) { return m.name == "Intro" && near(m.start, 0); })
                && std::any_of(markers.begin(), markers.end(), [](const auto& m) { return near(m.start, 12); })
                && std::any_of(markers.begin(), markers.end(), [](const auto& m) { return near(m.start, 20); }), "D85 markers and sections come back as markers");
        require(near(session.trackGainDb(violinsBack), -3.0, 0.05) && near(session.trackPan(violinsBack), -0.5, 0.01), "D85 gain and pan come back");
        require(session.automationPoints(violinsBack, "channel/pan").size() == 2, "D85 the pan automation comes back");
        const auto sends = session.sends(violinsBack);
        require(sends.size() == 1 && near(sends[0].levelDb, -6.0, 0.05) && sends[0].destination == "Hall", "D85 the send comes back to Hall");
        require(session.trackMuted(session.trackIdentity(c)), "D85 the mute comes back");
        const auto choirParts = partsOn(session, c);
        require(choirParts.size() == 1 && choirParts[0].audio && !choirParts[0].missing, "D85 the audio part comes back with its file");
        const auto view = session.audioPart(choirParts[0].identity);
        require(view && near(view->fadeInSeconds, 0.5, 0.01) && view->reference.startsWith(projectPackage::audioFolder), "D85 the fade comes back; the file is in Audio/");
        const auto folders = session.folders();
        require(std::any_of(folders.begin(), folders.end(), [](const auto& f) { return f.name == "Strings"; })
                && session.folder(session.trackFolder(violinsBack)).name == "Strings", "D85 the folder comes back holding Violins");
        require(!session.canUndo(), "D85 an imported project starts with no undo history");

        // ---- A file shaped like another DAW's ----
        const auto aah = AudioEditingChecks::writeWave(sources.getChildFile("Aah.wav"), 48000, 2, 8.0);
        const auto other = archive(directory.getChildFile("Other.dawproject"), juce::String(R"XML(<?xml version="1.0" encoding="UTF-8"?>
<Project version="1.0">
  <Application name="Other DAW" version="5.0"/>
  <Transport>
    <Tempo id="tempo" unit="bpm" value="90.0"/>
    <TimeSignature id="ts" numerator="6" denominator="8"/>
  </Transport>
  <Structure>
    <Track id="t1" name="Horn" color="#a0b0c0" contentType="notes" loaded="true">
      <Channel id="c1" role="regular" audioChannels="2" destination="master" solo="false">
        <Mute id="m1" value="false"/>
        <Pan id="p1" unit="normalized" value="0.25" min="0.0" max="1.0"/>
        <Volume id="v1" unit="linear" value="0.5" min="0.0" max="2.0"/>
      </Channel>
    </Track>
    <Track id="t2" name="Choir" contentType="audio" loaded="true">
      <Channel id="c2" role="regular" audioChannels="2" destination="master" solo="false">
        <Volume id="v2" unit="linear" value="1.0"/>
      </Channel>
    </Track>
    <Track id="tm" name="Master" contentType="audio notes" loaded="true">
      <Channel id="master" role="master" audioChannels="2" solo="false">
        <Devices>
          <Vst3Plugin id="d1" name="Imaginary Reverb" deviceName="Imaginary Reverb" deviceRole="audioFX" deviceID="00000000000000000000000000000000" loaded="true">
            <Enabled id="e1" value="true"/>
          </Vst3Plugin>
        </Devices>
        <Volume id="vm" unit="linear" value="1.0"/>
      </Channel>
    </Track>
  </Structure>
  <Arrangement id="a">
    <Lanes id="l0" timeUnit="beats">
      <Lanes id="l1" track="t1">
        <Clips id="cl1">
          <Clip time="2.0" duration="4.0" playStart="0.0" name="Phrase">
            <Lanes id="l2">
              <Notes id="n1">
                <Note time="0.0" duration="1.0" channel="0" key="60" vel="0.787402" rel="0.5"/>
                <Note time="1.0" duration="2.0" channel="0" key="67" vel="0.5" rel="0.5"/>
              </Notes>
              <Points id="pt1" unit="normalized">
                <Target expression="channelController" channel="0" controller="1"/>
                <RealPoint time="0.0" value="0.25"/>
                <RealPoint time="2.0" value="0.75"/>
              </Points>
            </Lanes>
          </Clip>
        </Clips>
      </Lanes>
      <Lanes id="l3" track="t2">
        <Clips id="cl2">
          <Clip time="4.0" duration="3.0" contentTimeUnit="seconds" playStart="0.5" fadeTimeUnit="seconds" fadeInTime="0.25" fadeOutTime="0.5" name="Aah">
            <Audio id="au1" algorithm="raw" channels="2" duration="8.0" sampleRate="48000">
              <File path="audio/Aah.wav"/>
            </Audio>
          </Clip>
        </Clips>
      </Lanes>
    </Lanes>
    <Markers id="mk">
      <Marker time="8.0" name="Verse" color="#ff0000"/>
    </Markers>
  </Arrangement>
  <Scenes>
    <Scene id="s1" name="Scene 1"/>
  </Scenes>
</Project>
)XML"), aah);
        require(session.importDawProject(other, back).wasOk(), "D85 import of another DAW's file");
        const int horn = indexOf(session, "Horn"), choirIndex = indexOf(session, "Choir");
        require(horn >= 0 && choirIndex >= 0, "D85 the other DAW's tracks");
        const auto hornParts = partsOn(session, horn);
        require(hornParts.size() == 1 && near(hornParts[0].start, 2) && near(hornParts[0].length, 4), "D85 the clip becomes a part");
        const auto hornNotes = session.notes(hornParts[0].identity);
        require(hornNotes.size() == 2 && std::any_of(hornNotes.begin(), hornNotes.end(), [](const auto& n) { return n.value.pitch == 60 && n.value.velocity == 100; }),
                "D85 notes, velocity 0..1 to 1..127");
        const auto hornCC = session.controllerPoints(hornParts[0].identity, 1);
        require(hornCC.size() >= 2 && std::abs(hornCC.front().value - 32) <= 1 && std::abs(hornCC.back().value - 95) <= 1, "D85 CC1 inside the clip");
        const auto hornTrack = session.trackIdentity(horn);
        require(near(session.trackGainDb(hornTrack), -6.02, 0.05) && near(session.trackPan(hornTrack), -0.5, 0.01), "D85 linear volume and normalized pan");
        require(near(session.tempoPoints().front().bpm, 90) && session.timeSignatureAt(0).numerator == 6 && session.timeSignatureAt(0).denominator == 8, "D85 transport");
        const auto otherMarkers = session.markers();
        require(otherMarkers.size() == 1 && otherMarkers[0].name == "Verse" && near(otherMarkers[0].start, 8), "D85 the marker");
        const auto aahParts = partsOn(session, choirIndex);
        require(aahParts.size() == 1 && aahParts[0].audio && !aahParts[0].missing, "D85 the audio clip");
        const auto aahView = session.audioPart(aahParts[0].identity);
        require(aahView && near(aahView->offsetSeconds, 0.5, 0.01) && near(aahView->fadeInSeconds, 0.25, 0.01) && near(aahView->fadeOutSeconds, 0.5, 0.01)
                && near(aahView->lengthSeconds, 2.0, 0.01), "D85 offset, length and fades of the audio clip");
        require(hasItem(back, "Plugins not installed", false), "D85 a missing plugin is reported");
        require(session.effectNames(session.masterTrackIdentity()).joinIntoString("|").contains("Imaginary Reverb"),
                "D85 a missing plugin stays on its channel, as on open");
        require(std::any_of(back.items.begin(), back.items.end(), [](const auto& i) { return i.kind.contains("Scenes"); }), "D85 scenes are reported");

        flattening(directory);

        // ---- Malformed archives fail and keep the open document ----
        const auto namesKept = session.trackNames();
        const auto notZip = directory.getChildFile("NotZip.dawproject");
        require(notZip.replaceWithText("not a zip"), "D85 not a zip");
        const auto empty = directory.getChildFile("Empty.dawproject");
        {
            juce::ZipFile::Builder builder;
            builder.addEntry(new juce::MemoryInputStream("x", 1, true), 0, "readme.txt", juce::Time::getCurrentTime());
            empty.deleteFile();
            juce::FileOutputStream out(empty);
            require(out.openedOk() && builder.writeToStream(out, nullptr), "D85 an archive without project.xml");
        }
        const auto future = archive(directory.getChildFile("Future.dawproject"), "<Project version=\"2.0\"><Structure/></Project>");
        const auto broken = archive(directory.getChildFile("Broken.dawproject"), "<Project version=\"1.0\"><Structure>");
        for (const auto& file : { notZip, empty, future, broken })
        {
            dawproject::Report refused;
            require(session.importDawProject(file, refused).failed(), "D85 a malformed archive is refused");
            require(session.trackNames() == namesKept, "D85 a refused import keeps the open document");
        }
        dawproject::Report versionReport;
        require(session.importDawProject(future, versionReport).getErrorMessage().contains("2.0"), "D85 the refusal names the version");
    }
};
}
