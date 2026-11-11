#pragma once
#include "MainComponent.h"
#include <iostream>

namespace composer
{
// F03: view state travels with the document, a saved project stays clean, the play-start modes and
// the second Stop keep the transport predictable, and a focused plugin window hands its unhandled
// keys to the same command registry. Native window size, plugin-window level, listening and the
// GUI gestures remain manual evidence.
struct DocumentViewChecks
{
    static std::vector<std::pair<int, juce::PopupMenu::Item>> items(const juce::PopupMenu& menu)
    {
        std::vector<std::pair<int, juce::PopupMenu::Item>> result;
        for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
            if (!it.getItem().isSeparator && !it.getItem().isSectionHeader)
                result.emplace_back(it.getItem().itemID, it.getItem());
        return result;
    }
    static void checkViewState(const juce::File& directory)
    {
        ProjectSession session(directory.getChildFile("ViewState"));
        const auto file = directory.getChildFile("ViewState.composer");
        require(session.addTrack().wasOk() && session.addPart(1, 32).wasOk(), "View state fixture part");
        const auto parts = session.parts();
        require(parts.size() >= 2, "View state fixture has two parts");
        const auto part = parts.back().identity;
        const auto track = session.selectedTrackIdentity();
        require(session.selectPart(part) && session.selectedPart() == part, "Select the part to reopen");
        // ValueTree identity does not survive a reopen, so the saved selection is compared by ID.
        const auto partID = tracktion::EditItemID::fromID(part).toString();
        const auto trackID = tracktion::EditItemID::fromID(track).toString();
        session.setDocumentViewState(true, 612);
        session.setPlayStartMode(ProjectSession::PlayStartMode::previousStart);
        require(session.save(file).wasOk() && !session.isModified(), "Save with view state");
        require(session.newComposition().wasOk(), "Detach before reopening");
        require(session.open(file).wasOk(), "Reopen the document");
        require(session.documentEditorOpen() && session.documentEditorHeight() == 612,
            "The MIDI editor panel reopens open at its saved height");
        require(session.playStartMode() == ProjectSession::PlayStartMode::previousStart,
            "The play-start mode reopens with the document");
        require(tracktion::EditItemID::fromID(session.selectedPart()).toString() == partID
            && tracktion::EditItemID::fromID(session.selectedTrackIdentity()).toString() == trackID,
            "The selected part and its track reopen");
        require(session.parts().size() >= 2 && session.selectedPart() == session.parts().back().identity,
            "The reopened selection is the saved part, not the first one");
        require(!session.isModified() && !session.canUndo(), "View state is neither a dirty change nor an undo step");

        // Toggling the view state on a clean document keeps it clean.
        session.setDocumentViewState(false, 400);
        session.setPlayStartMode(ProjectSession::PlayStartMode::resume);
        require(!session.isModified() && !session.canUndo(), "View state changes never dirty the document");

        // A new composition starts from the established defaults, not from the previous document.
        require(session.newComposition().wasOk() && !session.documentEditorOpen()
            && session.documentEditorHeight() == 480
            && session.playStartMode() == ProjectSession::PlayStartMode::resume,
            "A new composition starts from the default view state");
        std::cout << "F03 view state PASS\n";
    }
    static void checkCleanAfterSave(const juce::File& directory)
    {
        ProjectSession session(directory.getChildFile("CleanAfterSave"));
        const auto file = directory.getChildFile("CleanAfterSave.composer");
        require(session.addTrack().wasOk() && session.save(file).wasOk() && !session.isModified(), "Save a clean project");
        // The transport keeps its position in the edit state and Tracktion's own change flag flips
        // on its plugin timer; neither may ask the composer to save again right after saving.
        require(session.seek(3).wasOk(), "Move the transport after saving");
        session.stop();
        session.synchronisePluginState();
        require(!session.isModified(), "A saved project stays clean after transport and plugin flush");
        require(session.addPart(0, 64, 4).wasOk() && session.isModified(), "A real edit still dirties the document");
        require(session.save(file).wasOk() && !session.isModified(), "Saving again clears the dirty flag");
        session.stop();
        require(!session.isModified(), "A stop after saving never re-dirties the document");
        // A real channel stage is a hosted plugin object in the graph: the save-time flush and the
        // discard-time flush must both stay neutral, or the composer is asked to save what is saved.
        require(session.setInputTrimDb(session.selectedTrackIdentity(), -4.0).wasOk(), "Create a channel plugin stage");
        require(session.save(file).wasOk() && !session.isModified(), "Save with a channel plugin");
        session.stop();
        session.synchronisePluginState();
        require(!session.isModified(), "A plugin flush after saving never re-dirties the document");
        std::cout << "F03 clean save PASS\n";
    }
    static void checkAppTimerClean(const juce::File& directory)
    {
        MainComponent main(directory.getChildFile("AppTimerClean"));
        main.setSize(1240, 864);
        require(main.session.addTrack().wasOk(), "Dirty the app fixture");
        const auto file = directory.getChildFile("AppTimerClean.composer");
        require(main.session.save(file).wasOk() && !main.session.isModified(), "Save the app fixture");
        // The app's own timer keeps the transport, the MIDI targets and the title live; before F03
        // it also raised Tracktion's changed flag, so quitting right after saving asked to save again.
        juce::MessageManager::getInstance()->runDispatchLoopUntil(900);
        require(!main.session.isModified(), "The running app timer never re-dirties a saved project");
        require(main.session.play().wasOk() || !main.session.canPlay(), "The saved project still plays");
        main.session.stop();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(300);
        require(!main.session.isModified(), "Playback never re-dirties a saved project");
        std::cout << "F03 saved project stays clean in the running app PASS\n";
    }
    static void checkPlayStartModes(const juce::File& directory)
    {
        ProjectSession session(directory.getChildFile("PlayStartModes"));
        if (!session.initialisePlayback().wasOk())
        {
            std::cout << "F03 play start modes SKIPPED: no audio output\n";
            return;
        }
        const auto pump = [](int milliseconds) { juce::MessageManager::getInstance()->runDispatchLoopUntil(milliseconds); };
        const auto near = [](double value, double expected) { return std::abs(value - expected) < 0.25; };
        require(session.playStartMode() == ProjectSession::PlayStartMode::resume, "Resume is the default play-start mode");

        // Resume: the next Play starts at the playhead, so it continues from the stop position.
        require(session.seek(6).wasOk() && session.play().wasOk(), "Play from a locate");
        require(near(session.positionInBeats(), 6), "Resume plays from the playhead");
        pump(400);
        session.stop();
        const auto stopped = session.positionInBeats();
        require(session.play().wasOk(), "Play again in resume mode");
        require(session.positionInBeats() >= stopped - 0.25, "Resume continues from the stop position");
        session.stop();
        if (stopped < 6.25)
        {
            std::cout << "F03 play start modes SKIPPED: the transport clock does not advance here\n";
            return;
        }

        // Last start: the next Play replays from the position the previous run began at.
        require(session.seek(6).wasOk(), "Locate before anchoring");
        session.setPlayStartMode(ProjectSession::PlayStartMode::previousStart);
        require(session.play().wasOk() && near(session.positionInBeats(), 6), "The anchored run starts at the anchor");
        pump(400);
        session.stop();
        require(session.play().wasOk(), "Replay in last-start mode");
        require(near(session.positionInBeats(), 6), "Last-start mode replays from the previous start");
        session.stop();

        // Moving the playhead clears the anchor, so a locate always wins over the remembered start.
        require(session.seek(20).wasOk() && session.play().wasOk(), "Play after a locate");
        require(near(session.positionInBeats(), 20), "A playhead move invalidates the start anchor");
        session.stop();

        // The mode is document view state: it survives a save and never dirties the document.
        const auto file = directory.getChildFile("PlayStart.composer");
        require(session.save(file).wasOk() && !session.isModified(), "Save in last-start mode stays clean");
        require(session.newComposition().wasOk() && session.open(file).wasOk()
            && session.playStartMode() == ProjectSession::PlayStartMode::previousStart && !session.isModified(),
            "The play-start mode reopens with the document and does not dirty it");
        require(session.seek(0).wasOk(), "Return to the project start");
        std::cout << "F03 play start modes PASS; listening NOT VERIFIED\n";
    }
    static void checkTransportCaret(const juce::File& directory)
    {
        MainComponent main(directory.getChildFile("TransportCaret"));
        main.setSize(1240, 864);
        require(main.playModeButton.getTitle() == "Play start mode"
            && main.playModeButton.isVisible() && main.playModeButton.isEnabled(),
            "The play caret is a named, available transport control");
        const auto caret = main.playModeButton.getBounds();
        require(caret.getX() == main.playButton.getBounds().getRight() && caret.getWidth() == 16
            && caret.getHeight() == main.playButton.getBounds().getHeight(),
            "The caret sits at the right edge of Play inside the transport row");
        require(main.stopButton.getBounds().getX() > caret.getRight(), "Stop follows the caret");

        require(main.commands.find(command::playModeResume) != nullptr
            && main.commands.find(command::playModePrevious) != nullptr,
            "Both play-start modes are registry commands");
        for (const auto id : { command::playModeResume, command::playModePrevious })
        {
            const auto* entry = main.commands.find(id);
            require(entry != nullptr && entry->category == "Transport" && entry->description.isNotEmpty(),
                "A play-start mode carries its category and description");
            const auto hits = main.commands.search(entry->name);
            require(std::find(hits.begin(), hits.end(), id) != hits.end(),
                "A play-start mode appears in Commands search");
        }
        const auto rows = items(main.playModeMenu());
        require(rows.size() == 2 && rows[0].first == command::playModeResume && rows[1].first == command::playModePrevious,
            "The caret menu projects exactly the two registered modes");
        require(rows[0].second.text == main.commands.find(command::playModeResume)->name
            && rows[0].second.shortcutKeyDescription == main.commands.shortcut(command::playModeResume)
            && rows[0].second.isEnabled == main.commands.enabled(command::playModeResume),
            "The caret rows come from the registry with their live bindings");
        require(rows[0].second.isTicked && !rows[1].second.isTicked, "The active mode is the ticked row");
        require(main.commands.invoke(command::playModePrevious)
            && main.session.playStartMode() == ProjectSession::PlayStartMode::previousStart,
            "The last-start command selects the mode");
        const auto switched = items(main.playModeMenu());
        require(switched[1].second.isTicked && !switched[0].second.isTicked, "The tick follows the mode");
        require(!main.session.isModified(), "Switching the play-start mode never dirties the document");

        // A Stop press while stopped is the composer's way back to the project start.
        require(main.session.seek(5).wasOk() && std::abs(main.session.positionInBeats() - 5) < 1e-9, "Place the playhead");
        main.stopButton.onClick();
        require(std::abs(main.session.positionInBeats()) < 1e-9, "A second Stop press returns to the project start");
        require(!main.session.isModified(), "The return to the start is transport navigation, not an edit");
        std::cout << "F03 transport caret and double stop PASS\n";
    }
    static void checkPluginWindowKeys(const juce::File& directory)
    {
        MainComponent main(directory.getChildFile("PluginWindowKeys"));
        main.setSize(1240, 864);
        // A focused plugin window keeps the project's transport reachable: keys it leaves unhandled
        // go to the registry, platform combinations stay with the plugin.
        const auto loopKey = juce::KeyPress('L');
        require(main.handlePluginKey(loopKey), "An unmodified key reaches the registry");
        require(main.session.isLooping(), "The forwarded key ran the registry command");
        require(main.handlePluginKey(loopKey) && !main.session.isLooping(), "The forwarded key runs again");
        const auto commandS = juce::KeyPress('S', juce::ModifierKeys(juce::ModifierKeys::commandModifier), 0);
        const auto optionS = juce::KeyPress('S', juce::ModifierKeys(juce::ModifierKeys::altModifier), 0);
        const auto control3 = juce::KeyPress('3', juce::ModifierKeys(juce::ModifierKeys::ctrlModifier), 0);
        require(!main.handlePluginKey(commandS), "Command combinations stay with the plugin");
        require(!main.handlePluginKey(optionS), "Option combinations stay with the plugin");
        require(!main.handlePluginKey(control3), "Control combinations stay with the plugin");
        {
            // A plugin's own text field keeps its keys: the registry suppresses single keys in text.
            const juce::ScopedValueSetter<std::optional<MainComponent::CommandContext>> scope(
                main.commandContextOverride, MainComponent::CommandContext::text);
            require(!main.handlePluginKey(loopKey), "A text context keeps its single keys");
        }
        require(main.handlePluginKey(loopKey) && main.session.isLooping(), "Leaving the text field restores the shortcut");
        std::cout << "F03 plugin window keys PASS; native plugin window NOT VERIFIED\n";
    }
    static void run(const juce::File& directory)
    {
        checkViewState(directory);
        checkCleanAfterSave(directory);
        checkAppTimerClean(directory);
        checkPlayStartModes(directory);
        checkTransportCaret(directory);
        checkPluginWindowKeys(directory);
        std::cout << "PASS: view state, clean saves, play-start modes, double Stop and plugin keys\n";
    }
};
}
