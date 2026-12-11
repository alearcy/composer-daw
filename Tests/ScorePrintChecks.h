#pragma once
// D120: the printed score: the documents, the engraved layout rules, the PDF files and the Score Layout window.
#include "ScoreLayoutWindow.h"

namespace composer
{
struct ScorePrintChecks
{
    static void pump(const ScoreLayoutView& view)
    {
        for (int i = 0; i < 3000 && view.isLayingOut(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        require(!view.isLayingOut(), "D120: the layout finishes");
    }

    static void snapshot(juce::Component& component, const juce::File& file)
    {
        juce::FileOutputStream stream(file);
        stream.setPosition(0);
        stream.truncate();
        juce::PNGImageFormat().writeImageToStream(component.createComponentSnapshot(component.getLocalBounds(), true, 1.0f), stream);
    }

    static int occurrences(const juce::String& text, const char* wanted)
    {
        const auto all = text.toStdString();
        int count = 0;
        for (auto at = all.find(wanted); at != std::string::npos; at = all.find(wanted, at + 1)) ++count;
        return count;
    }

    // The bars that open a system, and those that open a page.
    static std::set<int> systemStarts(const print::Engraved& engraved)
    {
        std::set<int> result;
        for (const auto& page : engraved.pages)
        {
            float previous = -1.0e6f; // The top of the last bar's staves: a new one is a new system.
            for (const auto& bar : page.bars)
            {
                if (std::abs(bar.area.getY() - previous) > 100.0f) result.insert(bar.bar);
                previous = bar.area.getY();
            }
        }
        return result;
    }
    static std::set<int> pageStarts(const print::Engraved& engraved)
    {
        std::set<int> result;
        for (const auto& page : engraved.pages)
            if (!page.bars.empty()) result.insert(page.bars.front().bar);
        return result;
    }

    static void run(const juce::File& directory, const juce::File& images)
    {
        MainComponent main(directory.getChildFile("D120"));
        main.setSize(1440, 900);
        auto& s = main.session;

        const char* const names[] { "Flute", "Clarinet in Bb", "Horn in F", "Piano", "Violins I legato", "Violins I pizzicato", "Cello" };
        const int base[] { 79, 67, 55, 60, 74, 72, 43 };
        const int line[] { 0, 2, 3, 7, 5, 3, 2, -2 };
        std::vector<juce::ValueTree> added, tracks;
        for (int i = 0; i < 7; ++i)
        {
            require(s.addTrack().wasOk() && s.addPart(i + 1, 0, 128).wasOk(), "D120: a track and its part");
            std::vector<NoteValue> notes;
            const int perBar = i == 2 ? 1 : i == 6 ? 2 : 4;
            for (int b = 0; b < 32; ++b)
            {
                if ((i == 2 && b >= 4 && b < 24) || (i == 4 && b % 8 >= 4) || (i == 5 && b % 8 < 4)) continue;
                for (int n = 0; n < perBar; ++n)
                    notes.push_back({ b * 4.0 + n * 4.0 / perBar, 4.0 / perBar, base[i] + line[(b * 3 + n) % 8], 80 });
                if (i == 3) notes.push_back({ b * 4.0, 4.0, 36 + (b % 4) * 2, 70 });
            }
            require(s.addNotes(notes, added).wasOk(), "D120: notes");
            tracks.push_back(s.selectedPart().getParent());
            require(s.renameTrack(tracks.back(), names[i]).wasOk(), "D120: a named track");
        }
        for (const auto& [track, semitones] : { std::pair<int, int> { 1, 2 }, { 2, 7 } })
        {
            auto settings = s.scoreSettings(tracks[static_cast<size_t>(track)]);
            settings.transposition = semitones;
            require(s.setScoreSettings(tracks[static_cast<size_t>(track)], settings).wasOk(), "D120: a transposing instrument");
        }
        juce::String lane;
        require(s.addMarkerLane("Form", &lane).wasOk() && s.addMarker(lane, 32, 32, false).wasOk(), "D120: a marker at bar 9");

        require(s.save(directory.getChildFile("Adagio.clefproject")).wasOk(), "D120: saved");
        auto settings = s.scorePrintSettings();
        require(settings.instruments.size() == 7 && !s.isModified(), "D120: one instrument per track with notes, nothing written yet");

        main.openScoreLayout();
        require(main.scoreLayoutWindow != nullptr, "D120: the window opens");
        auto& view = main.scoreLayoutWindow->view();
        view.apply([](auto& p)
        {
            p.title = "Adagio";
            p.subtitle = "from the film";
            p.composer = "A. Composer";
            p.arranger = "orch. B. Arranger";
            p.date = "December 2026";
            p.cue = "1M3";
            p.copyright = "(c) 2026";
            p.footer = "Recording copy";
        });
        view.selectInstruments({ 4, 5 });
        view.mergeSelected();
        require(view.settings().instruments.size() == 6 && view.settings().instruments[4].name == "Violins I"
                    && view.settings().instruments[4].tracks.size() == 2, "D120: two tracks become one instrument");
        settings = s.scorePrintSettings();
        require(settings == view.settings() && s.isModified(), "D120: the settings are saved with the project");

        const auto full = s.scorePrintSource(settings, -1);
        require(full.document.parts.size() == 6 && full.document.brackets == std::vector<std::pair<int, int>> { { 0, 1 }, { 4, 5 } },
                "D120: six staves, woodwinds and strings bracketed");
        for (const auto& staff : full.document.parts)
            require(staff.input.key && staff.input.key->fifths == full.document.parts[0].input.key->fifths, "D120: one key in the score");
        require(full.document.parts[2].transposition == 0 && full.document.rehearsals.size() == 1, "D120: concert score with the marker");
        const auto horn = s.scorePrintSource(settings, 2);
        require(horn.document.parts.size() == 1 && horn.document.parts[0].transposition == 7 && horn.document.multiRests,
                "D120: the part is transposed");
        auto transposed = settings;
        transposed.transposedScore = true;
        require(s.scorePrintSource(transposed, -1).document.parts[2].transposition == 7, "D120: a transposed score");

        const auto title = print::titleBlockHeight(settings, -1);
        auto engraved = print::engrave(full, settings.score, {}, title);
        require(engraved.error.isEmpty() && engraved.pages.size() > 1 && !engraved.pages[0].svg.contains("pgHead"),
                "D120: the full score is engraved");
        require(engraved.pages[0].bars.front().bar == 1 && engraved.pages[0].bars.front().area.getY() > settings.score.margin * 10 + title,
                "D120: the first system leaves room for the title");
        const auto part = print::engrave(horn, settings.parts, {}, print::titleBlockHeight(settings, 2));
        int written = 0;
        for (const auto& page : part.pages) written += static_cast<int>(page.bars.size());
        require(part.error.isEmpty() && written > 8 && written < 20, "D120: empty bars of a part are one rest");
        const auto svgText = [](const print::Engraved& e) { juce::String all; for (const auto& page : e.pages) all << page.svg; return all; };
        require(svgText(part).contains("Marker 1"), "D120: the rehearsal mark survives a part's long rests");

        // Layout rules.
        auto rules = settings.score;
        engraved = print::engrave(full, rules, { { 7 }, { 13 } }, title);
        require(systemStarts(engraved).count(7) == 1 && pageStarts(engraved).count(13) == 1, "D120: forced system and page breaks");
        rules.barsPerSystem = 4;
        engraved = print::engrave(full, rules, {}, title);
        const auto starts = systemStarts(engraved);
        require(starts.count(1) == 1 && starts.count(5) == 1 && starts.count(9) == 1 && starts.count(3) == 0, "D120: four bars per system");
        engraved = print::engrave(horn, settings.parts, { {}, { 29 } }, 0);
        require(engraved.error.isEmpty() && pageStarts(engraved).count(29) == 1, "D120: a page break in a part with long rests");
        require(print::engrave({}, rules, {}, 0).error.isNotEmpty(), "D120: nothing to print is reported");

        // A system too tall for the page: a smaller staff, and a warning when even the smallest is not enough.
        auto low = settings.score;
        low.landscape = true;
        low.staff = 9.0;
        engraved = print::engrave(full, low, {}, title);
        require(!engraved.overflow && engraved.staff < 9.0 && engraved.staff >= print::smallestStaff, "D120: the staff shrinks to fit");
        auto crowd = full;
        for (int i = 0; i < 5; ++i)
            crowd.document.parts.insert(crowd.document.parts.end(), full.document.parts.begin(), full.document.parts.end());
        engraved = print::engrave(crowd, low, {}, title);
        require(engraved.overflow && engraved.staff == print::smallestStaff, "D120: staves off the page are reported");

        // Empty staves hidden: the flute rests where the cello plays, yet its marks stay on the page.
        auto hidden = settings;
        hidden.hideEmptyStaves = true;
        require(!s.scorePrintSource(hidden, 2).document.hideEmptyStaves, "D120: a part keeps its staff");
        auto sparse = s.scorePrintSource(hidden, -1);
        auto& flute = sparse.document.parts.front().input.notes;
        std::erase_if(flute, [](const auto& note) { return note.start >= 16.0; });
        sparse.document.tempos = { { 0, 90 }, { 64, 73 } };
        engraved = print::engrave(sparse, settings.score, {}, title);
        auto full6 = sparse;
        full6.document.hideEmptyStaves = false;
        const auto whole = print::engrave(full6, settings.score, {}, title);
        const auto staves = [&](const print::Engraved& e) { return occurrences(svgText(e), "class=\"staff"); };
        require(staves(engraved) < staves(whole), "D120: silent staves are left out");
        require(svgText(engraved).contains(">73<") || svgText(engraved).contains("= 73"), "D120: a tempo of a hidden staff remains");
        require(svgText(engraved).contains("Marker 1"), "D120: a rehearsal mark of a hidden staff remains");

        pump(view);
        require(view.pageCount() > 1, "D120: the preview shows the pages");
        const auto menu = view.breakMenu(9);
        require(menu.getNumItems() == 4, "D120: the bar's break menu");

        // A change of texts keeps the engraved pages; a change of layout does not.
        const auto engravedOnce = view.layoutCount();
        view.apply([](auto& p) { p.footer = "Recording copy 2"; });
        pump(view);
        require(view.layoutCount() == engravedOnce, "D120: a text is redrawn without a new layout");
        view.apply([](auto& p) { p.score.staff += 0.5; });
        pump(view);
        require(view.layoutCount() == engravedOnce + 1, "D120: a layout rule engraves again");

        const auto before = s.notes().size();
        require(s.save(directory.getChildFile("Adagio.clefproject")).wasOk(), "D120: saved again");
        const auto folder = directory.getChildFile("pdf");
        folder.createDirectory();
        require(view.writeAllPdfs(folder).wasOk(), "D120: the PDF files are written");
        const auto files = ScoreLayoutView::pdfNames(view.settings());
        require(files.size() == 7 && files[0] == "Adagio - Full score.pdf", "D120: one file for the score and one per part");
        for (const auto& name : files)
        {
            juce::FileInputStream stream(folder.getChildFile(name));
            require(stream.openedOk() && stream.getTotalLength() > 2000 && stream.readString().startsWith("%PDF"), "D120: a PDF");
        }
        require(!s.isModified() && s.notes().size() == before, "D120: exporting changes nothing");

        view.apply([](auto& p) { p.breaks["score"] = { { 9 }, { 17 } }; p.score.margin = 15; p.chords = true; });
        require(s.save(directory.getChildFile("Adagio.clefproject")).wasOk()
                    && s.open(directory.getChildFile("Adagio.clefproject")).wasOk(), "D120: reopened");
        const auto reopened = s.scorePrintSettings();
        require(reopened.title == "Adagio" && reopened.score.margin == 15 && reopened.chords && reopened.instruments.size() == 6
                    && reopened.breaks.at("score").page == std::set<int> { 17 }, "D120: the layout reopens with the project");

        if (!images.isDirectory()) return;
        main.openScoreLayout();
        auto& shown = main.scoreLayoutWindow->view();
        shown.setSize(1440, 860);
        const auto shot = [&](const char* name)
        {
            pump(shown);
            snapshot(shown, images.getChildFile(name));
        };
        shown.apply([](auto& p) { p.timecode = true; });
        shot("score-layout.png");
        shown.selectDocument(2);
        shown.selectTab(1);
        shot("score-layout-part.png");
        shown.selectDocument(-1);
        shown.selectTab(2);
        pump(shown);
        shown.showPage(1);
        shot("score-layout-show.png");
        for (const auto& name : files) folder.getChildFile(name).copyFileTo(images.getChildFile(name));
    }
};
}
