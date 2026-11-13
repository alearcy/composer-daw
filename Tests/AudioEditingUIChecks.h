#pragma once
#include "MainComponent.h"
#include "AudioImportViews.h"
#include "AudioEditingChecks.h"

namespace composer
{
// D05 in the real window: audio parts in the arrangement (waveform, stereo, selection, missing), the left
// trim, Finder and Browser drops with their ghosts and refusals, the pending import and its call-out, the
// missing-audio notice, the Browser's Audio segment, the part menu, keys and commands; and the
// real-component snapshots compared with the approved boards.
struct AudioEditingUIChecks
{
    static juce::MouseEvent event(juce::Component& target, juce::Point<float> point, juce::ModifierKeys mods, int clicks = 1)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), point, mods, 1.0f, 0, 0, 0, 0,
                                &target, &target, juce::Time::getCurrentTime(), point, juce::Time::getCurrentTime(), clicks, false);
    }
    static void settle(MainComponent& main)
    {
        const auto until = juce::Time::getMillisecondCounterHiRes() + 20000;
        while (main.session.importing() && juce::Time::getMillisecondCounterHiRes() < until)
        {
            main.updateAudioImport();
            juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
        }
        require(!main.session.importing(), "D05 UI: the import completes");
        main.refresh();
    }
    static void pump(int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); }
    // Paints once so every visible waveform starts loading, then waits for them.
    static void loadWaveforms(MainComponent& main)
    {
        main.arrangement.createComponentSnapshot(main.arrangement.getLocalBounds());
        for (int i = 0; i < 300 && !main.arrangement.audioThumbnailsReady(); ++i) pump(10);
    }
    static void write(const juce::Image& image, const juce::File& file)
    {
        juce::PNGImageFormat png;
        file.deleteFile();
        juce::FileOutputStream stream(file);
        require(stream.openedOk() && png.writeImageToStream(image, stream), "D05 UI: snapshot written");
    }
    static int indexOf(ProjectSession& session, const juce::ValueTree& track)
    {
        for (int i = 0; i < session.trackNames().size(); ++i) if (session.trackIdentity(i) == track) return i;
        return -1;
    }
    static std::vector<PartInfo> audioOn(ProjectSession& session, const juce::ValueTree& track)
    {
        std::vector<PartInfo> result;
        for (const auto& part : session.parts()) if (part.audio && session.trackIdentity(part.track) == track) result.push_back(part);
        return result;
    }
    // The timeline area of the given rows, in the arrangement's coordinates.
    static juce::Rectangle<int> rowsArea(MainComponent& main, const std::vector<juce::ValueTree>& tracks, int width = 1240)
    {
        auto& view = main.arrangement.timelineView();
        juce::Rectangle<int> area;
        for (const auto& track : tracks)
        {
            const int row = main.arrangement.rowOfTrackIndex(indexOf(main.session, track));
            const auto r = main.arrangement.getLocalArea(&view, juce::Rectangle<int>(0, main.arrangement.rowTop(row), width, main.arrangement.rowHeight(row)));
            area = area.isEmpty() ? r : area.getUnion(r);
        }
        return area.getIntersection(main.arrangement.getLocalBounds());
    }

    static void run(const juce::File& directory, const juce::File& renders)
    {
        const auto sources = directory.getChildFile("UISources");
        sources.getChildFile("Scene 12").createDirectory();
        const auto temp = AudioEditingChecks::writeWave(sources.getChildFile("Scene 12/Temp mix v3.wav"), 48000, 2, 12.0, 0.6f);
        const auto bounce = AudioEditingChecks::writeWave(sources.getChildFile("Scene 12/Strings bounce.wav"), 48000, 2, 6.0, 0.5f);
        const auto cello = AudioEditingChecks::writeWave(sources.getChildFile("Scene 12/Cello take 3.wav"), 48000, 1, 9.0, 0.7f);
        const auto room = AudioEditingChecks::writeWave(sources.getChildFile("Room take 2.wav"), 48000, 2, 8.0, 0.4f);
        const auto horn = AudioEditingChecks::writeFlac(sources.getChildFile("Scene 12/Horn ref.flac"), 44100, 9.0);
        const auto big = AudioEditingChecks::writeWave(sources.getChildFile("Long cue.wav"), 48000, 2, 120.0, 0.3f);

        MainComponent main(directory.getChildFile("AudioEditingUI"));
        main.setSize(1400, 900);
        auto& session = main.session;
        require(session.newComposition().wasOk(), "D05 UI fixture");
        const auto strings = session.trackIdentity(0);
        require(session.renameTrack(strings, "Strings").wasOk(), "D05 UI: Strings");
        require(session.addAudioTrack().wasOk() && session.renameTrack(session.selectedTrackIdentity(), juce::String::fromUTF8("Temp — Scene 12")).wasOk(), "D05 UI: Temp");
        const auto tempTrack = session.selectedTrackIdentity();
        require(session.addAudioTrack().wasOk() && session.renameTrack(session.selectedTrackIdentity(), "Solo cello").wasOk(), "D05 UI: cello");
        const auto celloTrack = session.selectedTrackIdentity();
        require(session.addAudioTrack().wasOk() && session.renameTrack(session.selectedTrackIdentity(), "Room mics").wasOk(), "D05 UI: room");
        const auto roomTrack = session.selectedTrackIdentity();
        require(session.addFxTrack().wasOk(), "D05 UI: an FX track");
        const auto fxTrack = session.selectedTrackIdentity();
        require(session.setTrackColour(tempTrack, juce::Colour(0xff6e9ab8)).wasOk() && session.setTrackColour(celloTrack, juce::Colour(0xffa8703a)).wasOk()
                && session.setTrackColour(roomTrack, juce::Colour(0xff5e8f62)).wasOk(), "D05 UI: track colours");
        require(session.setTrackHeights({ { tempTrack, trackHeight::presets[3] }, { strings, 56 }, { celloTrack, 56 }, { roomTrack, 56 } }).wasOk(),
                "D05 UI: heights");
        main.refresh();

        // ---- Imports through the window: the target track, at the beat, one undo step each ----
        main.importAudioFiles({ temp }, tempTrack, 0);
        settle(main);
        main.importAudioFiles({ bounce }, strings, 20);
        settle(main);
        main.importAudioFiles({ cello }, celloTrack, 4);
        settle(main);
        main.importAudioFiles({ room }, roomTrack, 2);
        settle(main);
        require(audioOn(session, tempTrack).size() == 1 && audioOn(session, strings).size() == 1 && audioOn(session, celloTrack).size() == 1
                && audioOn(session, roomTrack).size() == 1, "D05 UI: one part on each target, the MIDI track included");
        const auto celloPart = audioOn(session, celloTrack).front();
        require(session.splitParts({ celloPart.identity }, { 12.0 }, false).wasOk() && audioOn(session, celloTrack).size() == 2, "D05 UI: split the cello");
        // The room take goes missing.
        require(session.audioPart(audioOn(session, roomTrack).front().identity)->file.deleteFile(), "D05 UI: delete the room take");
        juce::Thread::sleep(510); // the arrangement checks a file's presence at most twice a second
        main.refresh();
        require(audioOn(session, roomTrack).front().missing, "D05 UI: the room part is drawn missing");

        auto& timeline = main.arrangement.timelineView();
        const auto partRect = [&](const PartInfo& part) { return main.arrangement.partBounds(part); };

        // ---- The part menu: the arrangement's actions only; double-click opens no editor ----
        const auto bouncePart = audioOn(session, strings).front();
        {
            const auto menu = main.arrangement.partMenu(bouncePart.identity);
            juce::StringArray rows;
            for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
                if (!it.getItem().isSeparator) rows.add(it.getItem().text);
            require(rows == juce::StringArray { "Copy", "Rename Part...", "Duplicate", "Delete", "Paste" },
                    "D05 UI: an audio part's menu: Copy, Rename, Duplicate, Delete, Paste");
        }
        int opened = 0;
        const auto previousOpen = main.arrangement.onOpenEditor;
        main.arrangement.onOpenEditor = [&opened] { ++opened; };
        timeline.mouseDoubleClick(event(timeline, partRect(bouncePart).getCentre(), juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 2));
        require(opened == 0 && session.selectedArrangementParts() == std::vector<juce::ValueTree> { bouncePart.identity },
                "D05 UI: double-clicking an audio part selects it and opens no editor");
        main.arrangement.onOpenEditor = previousOpen;

        // ---- Keys act on the selected audio part ----
        timeline.mouseDown(event(timeline, partRect(bouncePart).getCentre(), juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier)));
        timeline.mouseUp(event(timeline, partRect(bouncePart).getCentre(), {}));
        require(main.commands.enabled(command::duplicate) && main.commands.enabled(command::renamePart), "D05 UI: part commands are available for an audio part");
        require(timeline.keyPressed(juce::KeyPress('D', juce::ModifierKeys::commandModifier, 0)) && audioOn(session, strings).size() == 2,
                "D05 UI: Cmd-D duplicates the audio part");
        require(timeline.keyPressed(juce::KeyPress(juce::KeyPress::backspaceKey)) && audioOn(session, strings).size() == 1
                && session.musicalTrackCount() >= 5, "D05 UI: Backspace deletes the audio part, not its track");
        main.refresh();

        // ---- Snapshot 1: audio parts in the arrangement, the first cello piece selected ----
        const auto firstCello = audioOn(session, celloTrack).front();
        require(session.selectPart(firstCello.identity), "D05 UI: select a cello piece");
        main.refresh();
        if (renders != juce::File())
        {
            renders.createDirectory();
            loadWaveforms(main);
            write(main.arrangement.createComponentSnapshot(rowsArea(main, { strings, tempTrack, celloTrack, roomTrack }).expanded(0, 2)),
                  renders.getChildFile("audio-parts.png"));
        }

        // ---- The left trim: the readout and the cut-away audio while dragging; one undo step ----
        {
            const auto piece = audioOn(session, celloTrack)[1];
            const auto before = *session.audioPart(piece.identity);
            const auto rect = partRect(piece);
            const juce::Point<float> edge { rect.getX() + 2.0f, rect.getCentreY() };
            require(main.arrangement.audioTrimBandAt(edge) && !main.arrangement.audioTrimBandAt({ rect.getCentreX(), rect.getCentreY() }),
                    "D05 UI: the left 6 px of an audio part are its trim band");
            timeline.mouseDown(event(timeline, edge, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier)));
            timeline.mouseDrag(event(timeline, edge.translated(static_cast<float>(main.arrangement.timelineScale() * 2.0), 0), juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier)));
            require(main.arrangement.trimmingAudioPart() == piece.identity && main.arrangement.audioTrimPreview() > piece.start, "D05 UI: the trim previews a later start");
            if (renders != juce::File())
            {
                loadWaveforms(main);
                write(main.arrangement.createComponentSnapshot(rowsArea(main, { celloTrack }).expanded(0, 24)), renders.getChildFile("audio-trim.png"));
            }
            require(main.arrangement.audioTrimReadout().startsWith("Start ") && main.arrangement.audioTrimReadout().contains("offset +"), "D05 UI: the readout gives the start and the offset");
            timeline.mouseUp(event(timeline, edge.translated(static_cast<float>(main.arrangement.timelineScale() * 2.0), 0), {}));
            const auto after = *session.audioPart(piece.identity);
            require(after.offsetSeconds > before.offsetSeconds && std::abs(after.startSeconds + after.lengthSeconds - before.startSeconds - before.lengthSeconds) < 1.0e-6,
                    "D05 UI: the trim moved the start and the offset, the end stayed");
            require(session.undo() && std::abs(session.audioPart(piece.identity)->offsetSeconds - before.offsetSeconds) < 1.0e-9, "D05 UI: one undo restores the trim");
            main.refresh();
        }

        // ---- Finder drops: ghosts over a track, new-track rows below, refusals ----
        auto* files = &main.arrangement.fileDropTarget();
        require(files != nullptr && files->isInterestedInFileDrag({ horn.getFullPathName() }), "D05 UI: the timeline takes Finder drops");
        {
            const auto stringsRow = main.arrangement.rowOfTrackIndex(indexOf(session, strings));
            const int y = main.arrangement.rowTop(stringsRow) + main.arrangement.rowHeight(stringsRow) / 2;
            const int x = juce::roundToInt(main.arrangement.timelineX(24.3));
            files->fileDragMove({ horn.getFullPathName(), bounce.getFullPathName(), cello.getFullPathName() }, x, y);
            const auto drop = main.arrangement.audioDropState();
            require(drop.active && drop.track == strings && drop.files == 3
                    && std::abs(drop.beat - session.snapToGrid(24.3, main.arrangement.timelineScale())) < 1.0e-9 && drop.refusal.isEmpty(),
                    "D05 UI: a drop over a track targets it at the snapped beat");
            if (renders != juce::File())
                write(main.arrangement.createComponentSnapshot(rowsArea(main, { strings }).withHeight(main.arrangement.rowHeight(stringsRow) + 2 * trackHeight::normal + 30)),
                      renders.getChildFile("audio-drop.png"));
            files->fileDragExit({});
            require(!main.arrangement.audioDropState().active, "D05 UI: leaving clears the ghosts");
            const auto fxRow = main.arrangement.rowOfTrackIndex(indexOf(session, fxTrack));
            juce::String error;
            const auto previousError = main.arrangement.onError;
            main.arrangement.onError = [&error](const juce::String& text) { error = text; };
            files->filesDropped({ horn.getFullPathName() }, x, main.arrangement.rowTop(fxRow) + 4);
            require(error == "FX tracks don't hold audio parts." && !session.importing(), "D05 UI: a drop on an FX track is refused with its reason");
            main.arrangement.onError = previousError;
        }

        // ---- A long import: the pending part and its call-out; Cancel removes what it wrote ----
        {
            const int partsBefore = static_cast<int>(session.parts().size());
            ImportProgressView::showAfterMs = 0; // the fixture's files copy faster than the half second
            main.importAudioFiles({ big, horn }, tempTrack, 40);
            require(session.importing(), "D05 UI: a long import runs");
            main.arrangement.updatePendingImport();
            ImportProgressView::showAfterMs = 500.0;
            require(main.arrangement.importProgressView().isVisible() && main.arrangement.importProgressView().shown().items.size() == 2, "D05 UI: the call-out shows after half a second");
            if (renders != juce::File())
                write(main.arrangement.createComponentSnapshot(rowsArea(main, { tempTrack }).withHeight(main.arrangement.rowHeight(main.arrangement.rowOfTrackIndex(indexOf(session, tempTrack))) + 160)),
                      renders.getChildFile("audio-import-progress.png"));
            main.arrangement.importProgressView().cancelButton().onClick();
            require(!session.importing() && !main.arrangement.importProgressView().isVisible() && static_cast<int>(session.parts().size()) == partsBefore,
                    "D05 UI: Cancel stops the import and leaves nothing");
        }

        // ---- Refused files after an import ----
        {
            const auto surround = AudioEditingChecks::writeWave(sources.getChildFile("Surround stem.wav"), 48000, 6, 0.2);
            main.importAudioFiles({ horn, surround }, celloTrack, 30);
            settle(main);
            require(main.refusedCallout != nullptr, "D05 UI: the refused files show in a call-out");
            if (renders != juce::File())
            {
                RefusedFilesView view({ { "Surround stem.wav", "6 channels: only mono and stereo files import" }, { "Cue notes.pdf", "Not an audio file" } }, 3, {});
                juce::Image image(juce::Image::ARGB, view.getWidth(), view.getHeight(), true);
                juce::Graphics g(image);
                g.fillAll(palette::surface);
                view.paintEntireComponent(g, true);
                write(image, renders.getChildFile("audio-refused.png"));
            }
            main.refusedCallout->dismiss();
            pump(20);
        }

        // ---- The missing-audio notice; Relink is a command ----
        require(main.commands.enabled(command::relinkMissingAudio) && main.commands.enabled(command::importAudio)
                && !main.commands.enabled(command::cancelAudioImport), "D05 UI: Relink is available while a file is missing; Cancel only while importing");
        main.showMissingAudioNotice();
        require(main.missingAudioNotice != nullptr && main.missingAudioNotice->content().rows.size() == 1
                && main.missingAudioNotice->content().rows[0][0] == "Room take 2.wav"
                && main.missingAudioNotice->content().rows[0][1].contains("Room mics"), "D05 UI: the notice lists the missing file, its parts and track");
        if (renders != juce::File())
            write(main.createComponentSnapshot(main.missingAudioNotice->box().expanded(8).getIntersection(main.getLocalBounds())), renders.getChildFile("audio-missing-notice.png"));
        require(main.missingAudioNotice->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)), "D05 UI: Escape closes the notice");
        pump(20);
        require(main.missingAudioNotice == nullptr, "D05 UI: the notice is gone");

        // ---- The Browser's Audio segment ----
        {
            require(session.addAudioFolder(sources).wasOk(), "D05 UI: add a folder");
            require(main.commands.invoke(command::browserAudio), "D05 UI: Browser: Audio");
            auto& list = main.browser.audioFiles();
            list.rescan();
            require(list.rows().size() >= 2 && list.rows()[1].kind == AudioFileList::Row::Kind::folder && !list.rows()[1].open, "D05 UI: the folder is listed folded");
            list.toggleFolder(1);
            int sceneRow = -1;
            for (int i = 0; i < static_cast<int>(list.rows().size()); ++i)
                if (list.rows()[static_cast<size_t>(i)].kind == AudioFileList::Row::Kind::folder && list.rows()[static_cast<size_t>(i)].file.getFileName() == "Scene 12") sceneRow = i;
            require(sceneRow > 0, "D05 UI: the subfolder shows");
            list.toggleFolder(sceneRow);
            int hornRow = -1;
            for (int i = 0; i < static_cast<int>(list.rows().size()); ++i)
                if (list.rows()[static_cast<size_t>(i)].file == horn) hornRow = i;
            require(hornRow > 0 && list.captionFor(horn) == juce::String::fromUTF8("0:09 · FLAC") && list.tooltipFor(horn).contains("44.1 kHz"),
                    "D05 UI: a file row shows length and format; rate and channels in the tooltip");
            list.selectRow(hornRow);
            require(AudioFileList::filesFor(AudioFileList::dragDescription(list.selectedFiles())) == juce::Array<juce::File> { horn },
                    "D05 UI: a row drags its file");
            list.setSearch("cello");
            int matches = 0;
            for (const auto& row : list.rows()) if (row.kind == AudioFileList::Row::Kind::file) ++matches;
            require(matches == 1, "D05 UI: the search filters file names and opens their folders");
            list.setSearch("");
            list.rescan(); // the opened folders stay open
            for (int i = 0; i < static_cast<int>(list.rows().size()); ++i)
                if (list.rows()[static_cast<size_t>(i)].file == horn) list.selectRow(i);
            if (renders != juce::File())
            {
                main.browser.setSize(248, 520);
                write(main.browser.createComponentSnapshot(main.browser.getLocalBounds()), renders.getChildFile("browser-audio.png"));
            }
            require(list.targetFolder() == sources && main.commands.enabled(command::browserRemoveAudioFolder), "D05 UI: the folder commands target the row's folder");
            require(session.selectTrack(indexOf(session, celloTrack)), "D05 UI: select the cello track");
            require(list.activateSelected() && session.importing(), "D05 UI: Return imports the selection onto the selected track");
            settle(main);
            require(main.commands.invoke(command::browserRemoveAudioFolder) && session.audioFolders().isEmpty() && horn.existsAsFile(),
                    "D05 UI: removing the folder touches no file");
        }
        std::cout << "PASS: D05 window (parts, menu, keys, trim, drops, refusals, pending import, missing notice, Browser Audio)\n";
    }
};
}

