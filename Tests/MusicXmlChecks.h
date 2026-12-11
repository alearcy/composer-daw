#pragma once
// D117: the MusicXML writer and the export of a project.
#include "MusicXml.h"
#include "MusicXmlExportView.h"

namespace composer
{
struct MusicXmlChecks
{
    static void run(const juce::File& directory, const juce::File& images)
    {
        writer();
        project(directory, images);
    }

    // Every measure of every part: each voice fills the bar exactly.
    static std::unique_ptr<juce::XmlElement> wellFormed(const juce::String& text)
    {
        auto root = juce::parseXML(text);
        require(root != nullptr && root->hasTagName("score-partwise"), "D117: the file parses");
        int measures = -1;
        for (auto* part : root->getChildWithTagNameIterator("part"))
        {
            require(measures < 0 || measures == part->getNumChildElements(), "D117: parts have the same measures");
            measures = part->getNumChildElements();
            int divisions = 0, beats = 4, beatType = 4;
            for (auto* measure : part->getChildIterator())
            {
                if (auto* attributes = measure->getChildByName("attributes"))
                {
                    if (auto* d = attributes->getChildByName("divisions")) divisions = d->getAllSubText().getIntValue();
                    if (auto* time = attributes->getChildByName("time"))
                    {
                        beats = time->getChildByName("beats")->getAllSubText().getIntValue();
                        beatType = time->getChildByName("beat-type")->getAllSubText().getIntValue();
                    }
                }
                const int length = divisions * 4 * beats / beatType;
                int cursor = 0;
                for (auto* element : measure->getChildIterator())
                {
                    const auto* duration = element->getChildByName("duration");
                    if (element->hasTagName("backup"))
                    {
                        require(cursor == length, "D117: a voice fills its bar");
                        cursor = 0;
                    }
                    else if (element->hasTagName("note") && element->getChildByName("chord") == nullptr)
                        cursor += duration->getAllSubText().getIntValue();
                }
                require(cursor == length, "D117: the last voice fills its bar");
            }
        }
        return root;
    }

    static int count(const juce::XmlElement& element, const juce::String& tag, const juce::String& text = {})
    {
        int result = element.hasTagName(tag) && (text.isEmpty() || element.getAllSubText() == text) ? 1 : 0;
        for (auto* child : element.getChildIterator()) result += count(*child, tag, text);
        return result;
    }

    static void writer()
    {
        musicxml::Document document;
        document.title = "Writer & <check>";
        musicxml::Part strings;
        strings.name = "Violins";
        strings.input.length = 8;
        // Two legato-played notes, a staccato, a pizzicato, then arco; a triplet in bar 2.
        const double starts[] { 0, 1, 2, 3, 4, 4 + 1.0 / 3, 4 + 2.0 / 3, 5 };
        const double lengths[] { 1.1, 1, 0.5, 1, 1.0 / 3, 1.0 / 3, 1.0 / 3, 3 };
        for (int i = 0; i < 8; ++i) strings.input.notes.push_back({ i, starts[i], lengths[i], 72 + i, 80 });
        strings.articulations = { { 0, {} }, { 2, "Staccato" }, { 3, "Pizzicato" }, { 4, "Legato" } };
        strings.dynamics = { { 0, 0, 3 }, { 1, 3, 0 } };
        strings.slurs = true;
        musicxml::Part horn = strings;
        horn.name = "Horn in F";
        horn.transposition = 7;
        horn.articulations.clear();
        horn.dynamics.clear();
        horn.input.keys = { { 1, { 2, false } } };
        document.parts = { strings, horn };
        document.tempos = { { 0, 90, true }, { 4, 60, false } };
        document.harmony = { { 0, 3, 0, -1, 0, "minor-seventh", "m7" } };
        const auto root = wellFormed(musicxml::write(document));
        require(count(*root, "part-name") == 2 && count(*root, "work-title", "Writer & <check>") == 1, "D117: names are escaped");
        require(count(*root, "staccato") == 1 && count(*root, "words", "Pizzicato") == 1 && count(*root, "words", "arco") == 1,
                "D117: marks, text and arco");
        require(count(*root, "slur") >= 4, "D117: slurs from playing and from legato");
        require(count(*root, "words", "rallentando") == 1 && count(*root, "per-minute", "90") == 1 && count(*root, "per-minute", "60") == 1,
                "D117: tempo and ramp");
        require(count(*root, "harmony") == 1 && count(*root, "wedge") == 2 && count(*root, "mf") == 0 && count(*root, "mp") == 1,
                "D117: chords and dynamics");
        require(count(*root, "tuplet") >= 4 && count(*root, "time-modification") >= 6, "D117: triplets");
        // A drawn curve: steps down every eighth of a quarter, then a quick return.
        document.tempos = { { 0, 85 } };
        for (int i = 0; i <= 16; ++i) document.tempos.push_back({ 2 + i * 0.125, 84.0 - i * 0.25 });
        document.tempos.push_back({ 4.125, 82 });
        document.tempos.push_back({ 4.25, 85 });
        const auto curve = wellFormed(musicxml::write(document));
        require(count(*curve, "words", "rallentando") == 1 && count(*curve, "words", "accelerando") == 0
                    && count(*curve, "per-minute") == 3 && count(*curve, "per-minute", "80") == 1,
                "D117: a drawn tempo curve is its two ends and a word");
        require(count(*root, "transpose") == 1 && count(*root, "chromatic", "-7") == 1 && count(*root, "diatonic", "-4") == 1,
                "D117: transposition declared");
        require(count(*root, "key") == 3, "D117: a key change is written");
    }

    static void project(const juce::File& directory, const juce::File& images)
    {
        MainComponent main(directory.getChildFile("D117"));
        main.setSize(1440, 900);
        auto& s = main.session;
        require(!s.hasScoreExportNotes() && s.scoreExportTracks().empty(), "D117: nothing to export");
        std::vector<juce::ValueTree> added;
        require(s.addNotes({ { 0, 2, 74, 80 }, { 2, 2, 76, 80 }, { 0, 4, 38, 70 }, { 0, 4, 45, 70 }, { 4, 4, 77, 80 } }, added).wasOk(),
                "D117: notes");
        const auto first = s.selectedPart().getParent();
        require(s.addTrack().wasOk(), "D117: a second track");
        require(s.addPart(1, 4, 8).wasOk(), "D117: a part later in the project");
        require(s.addNotes({ { 0, 1, 67, 80 }, { 1, 1, 69, 80 } }, added).wasOk(), "D117: its notes");
        const auto second = s.selectedPart().getParent();
        require(second != first, "D117: two tracks");
        auto settings = s.scoreSettings(second);
        settings.transposition = 2;
        require(s.setScoreSettings(second, settings).wasOk(), "D117: a B flat instrument");
        require(s.addScaleChange(0, { 5, chord::Mode::major }).wasOk() && s.addScaleChange(4, { 7, chord::Mode::major }).wasOk(),
                "D117: scales");
        require(s.addChord(0, 4, { 2, chord::Quality::minor }).wasOk(), "D117: a chord");

        const auto tracks = s.scoreExportTracks();
        require(tracks.size() == 2 && !tracks[0].slursAllowed && tracks[1].slursAllowed && tracks[1].slurs,
                "D117: grand staff without slurs, a single line with them");
        require(s.scoreExportBars(false) == std::pair<int, int>(1, 2), "D117: whole bars of the project");
        const auto document = directory.getChildFile("D117.clefproject");
        require(s.save(document).wasOk() && !s.isModified(), "D117: saved");
        const auto file = directory.getChildFile("D117.musicxml");
        require(s.exportMusicXml(file, { { first, false }, { second, true } }, false).wasOk(), "D117: export");
        require(!s.isModified(), "D117: exporting leaves the project unmodified");
        const auto root = wellFormed(file.loadFileAsString());
        require(count(*root, "score-part") == 2 && count(*root, "staves", "2") == 1 && count(*root, "harmony") == 1,
                "D117: one instrument per track, a grand staff, the chord once");
        require(count(*root, "chromatic", "-2") == 1 && count(*root, "key") == 4, "D117: transposition and key changes");
        // The B flat part is written a tone up: G4 sounding is A4 written.
        const auto* part = root->getChildByAttribute("id", "P2");
        juce::String pitches;
        for (auto* measure : part->getChildIterator())
            for (auto* note : measure->getChildWithTagNameIterator("note"))
                if (auto* pitch = note->getChildByName("pitch"))
                    pitches << pitch->getChildByName("step")->getAllSubText() << pitch->getChildByName("octave")->getAllSubText() << " ";
        require(pitches == "A4 B4 ", "D117: written pitches");
        require(s.exportMusicXml(file, {}, false).failed(), "D117: no track is refused");
        require(!s.exportMusicXml(directory, { { first, false } }, false).wasOk(), "D117: an unwritable file is reported");
        if (images.isDirectory())
        {
            file.copyFileTo(images.getChildFile("D117.musicxml"));
            auto view = std::make_shared<MusicXmlExportView>(tracks, std::vector<juce::ValueTree>(), s.scoreExportBars(false),
                                                             s.scoreExportBars(true));
            auto box = style::Dialog::showScopedAsync(style::Dialog::Options().withTitle("Export MusicXML")
                .withMessage("Written with each track's score settings. The project is not changed.")
                .withContent(view, view->preferredHeight()).withAssociatedComponent(&main)
                .withButton(juce::String::fromUTF8("Export\xe2\x80\xa6"), 1).withButton("Cancel", 0), [](const style::Dialog::Answer&) {});
            require(box.get() != nullptr && view->choices().size() == 2, "D117: the dialog opens with both tracks ticked");
            juce::FileOutputStream stream(images.getChildFile("musicxml-export.png"));
            stream.setPosition(0);
            stream.truncate();
            juce::PNGImageFormat().writeImageToStream(
                box.get()->createComponentSnapshot(box.get()->box().expanded(24), true, 2.0f), stream);
        }
    }
};
}
