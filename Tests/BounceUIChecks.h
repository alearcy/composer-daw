#pragma once
#include "FreezeUIChecks.h"

namespace composer
{
// D82 in the real window: the two commands (registry, default key, availability, Commands search), the dialog on the
// selected parts and, from a track's menu, on the selected tracks (the unavailable signals of Replace part, the
// skipped targets, the sends note), the bounce behind the card to a new track and in place, Bounce in Place Again,
// and the refusal that opens no dialog.
struct BounceUIChecks
{
    using UI = AudioEditingUIChecks;
    static void run(const juce::File& directory, const juce::File& renders)
    {
        const auto sources = directory.getChildFile("BounceUISources");
        sources.createDirectory();
        MainComponent main(directory.getChildFile("BounceUI"));
        main.setSize(1400, 900);
        auto& session = main.session;
        require(session.newComposition().wasOk(), "D82 UI fixture");
        require(main.commands.find(command::bounceInPlace) != nullptr && main.commands.find(command::bounceAgain) != nullptr, "D82 UI: the bounce commands are registered");
        require(main.commands.shortcut(command::bounceInPlace).isNotEmpty() && main.commands.shortcut(command::bounceAgain).isEmpty(),
                ("D82 UI: Bounce in Place has a default key, Bounce in Place Again none: " + main.commands.shortcut(command::bounceInPlace)).toRawUTF8());
        require(main.commands.search("bounce").size() >= 2, "D82 UI: Commands search finds both");

        const auto indexOf = [&](const juce::ValueTree& t) { for (int i = 0; i < session.trackNames().size(); ++i) if (session.trackIdentity(i) == t) return i; return -1; };
        const auto partsOf = [&](const juce::ValueTree& t)
        {
            std::vector<juce::ValueTree> found;
            for (const auto& p : session.parts()) if (session.trackIdentity(p.track) == t) found.push_back(p.identity);
            return found;
        };
        const auto audioTrack = [&](const juce::String& name, juce::Colour colour, double start) {
            require(session.addAudioTrack().wasOk() && session.renameTrack(session.selectedTrackIdentity(), name).wasOk()
                    && session.setTrackColour(session.selectedTrackIdentity(), colour).wasOk(), "D82 UI: a track");
            const auto t = session.selectedTrackIdentity();
            main.importAudioFiles({ AudioEditingChecks::writeWave(sources.getChildFile(name + ".wav"), 48000, 2, 3.0, 0.3f) }, t, start);
            UI::settle(main);
            return t;
        };
        const auto violins = audioTrack("Violins I", juce::Colour(0xff2e7d6e), 0), harp = audioTrack("Harp", juce::Colour(0xffa8703a), 0);
        require(session.addTrack().wasOk() && session.renameTrack(session.selectedTrackIdentity(), "Choir").wasOk(), "D82 UI: a MIDI track with no instrument");
        const auto choir = session.selectedTrackIdentity();
        require(session.addParts({ { indexOf(choir), 0, 4 } }).wasOk(), "D82 UI: a MIDI part on it");
        const auto celli = audioTrack("Celli", juce::Colour(0xff4a6ba8), 0);
        require(session.sendToNewChannel({ violins }, trackRole::Role::fx).wasOk(), "D82 UI: a send on Violins I");
        require(session.freezeTracks({ harp }).wasOk(), "D82 UI: Harp frozen");
        main.refresh();
        UI::pump(50);
        // A click is a posted message: a slow machine needs more than one short pump to deliver it and lay out.
        // A click is a posted message: a slow machine may take much longer than one short pump to deliver it.
        const auto click = [](juce::Button& button, const std::function<bool()>& delivered)
        {
            button.triggerClick();
            for (int i = 0; i < 500 && !delivered(); ++i) UI::pump(20);
            UI::pump(50);
        };
        const auto waitForBounce = [&]
        {
            for (int i = 0; i < 200 && (main.bounceWindow != nullptr || !main.rendering); ++i) { UI::pump(20); if (main.bounceWindow == nullptr && !main.rendering && i > 10) break; }
            for (int i = 0; i < 1500 && main.rendering; ++i) UI::pump(20);
            UI::pump(50);
        };
        const auto snapshot = [&](const char* name)
        {
            if (renders == juce::File()) return;
            renders.createDirectory();
            auto* dialog = main.bounceDialogContent();
            UI::write(dialog->createComponentSnapshot(dialog->getLocalBounds()), renders.getChildFile(name));
        };

        // On the selected part: the dialog on the defaults, Replace part with its unavailable signals.
        require(session.selectPart(partsOf(violins).front()), "D82 UI: select the Violins part");
        main.refresh();
        require(main.commands.enabled(command::bounceInPlace) && !main.commands.enabled(command::bounceAgain), "D82 UI: Bounce in Place is available; Again waits for a first bounce");
        require(main.commands.invoke(command::bounceInPlace) && main.bounceWindow != nullptr && main.bounceDialogContent() != nullptr, "D82 UI: the dialog opens");
        {
            auto* dialog = main.bounceDialogContent();
            require(dialog->summaryText() == "1 part on 1 track" && dialog->skippedText().isEmpty(), ("D82 UI: the summary: " + dialog->summaryText()).toRawUTF8());
            require(dialog->settings().newTrack && dialog->settings().signal == ProjectSession::BounceSignal::postInsert && std::abs(dialog->settings().tailSeconds - 2.0) < 0.01
                    && dialog->destinationButton(1).getToggleState() && dialog->signalButton(1).getToggleState(), "D82 UI: New track, Post-insert, 2 s by default");
            snapshot("bounce-dialog-new-track.png");
            const int plain = dialog->preferredHeight();
            click(dialog->signalButton(2), [&] { return dialog->preferredHeight() > plain && main.bounceWindow->getContentComponent()->getHeight() == dialog->preferredHeight(); });
            require(dialog->settings().signal == ProjectSession::BounceSignal::postFader && dialog->preferredHeight() > plain
                    && main.bounceWindow->getContentComponent()->getHeight() == dialog->preferredHeight(), "D82 UI: Post-fader shows the sends note and the window grows");
            click(dialog->destinationButton(0), [&] { return !dialog->settings().newTrack && dialog->preferredHeight() == plain; });
            require(!dialog->settings().newTrack && dialog->signalButton(0).getToggleState() && dialog->signalButton(0).isEnabled()
                    && !dialog->signalButton(1).isEnabled() && !dialog->signalButton(2).isEnabled() && dialog->signalButton(1).getTooltip().contains("New track")
                    && dialog->preferredHeight() == plain, "D82 UI: Replace part prints the instrument only; the other signals say why");
            snapshot("bounce-dialog-replace.png");
            click(dialog->destinationButton(1), [&] { return dialog->settings().newTrack; });
            require(dialog->settings().signal == ProjectSession::BounceSignal::postFader && dialog->signalButton(2).getToggleState(), "D82 UI: the signal chosen for New track is kept");
            click(dialog->signalButton(1), [&] { return dialog->settings().signal == ProjectSession::BounceSignal::postInsert; });
            const int tracks = session.trackNames().size();
            dialog->bounceButton().triggerClick();
            waitForBounce();
            require(main.bounceWindow == nullptr && main.renderStatus == nullptr && session.trackNames().size() == tracks + 1
                    && session.trackName(session.trackIdentity(indexOf(violins) + 1)) == "Violins I Bounce", "D82 UI: Bounce closes the dialog and makes the track below");
            require(session.undoDescription() == "Bounce in Place" && session.partMuted(partsOf(violins).front()), "D82 UI: one undo step; the source part is muted");
        }

        // Again, from another part, with no dialog.
        require(session.selectPart(partsOf(celli).front()), "D82 UI: select the Celli part");
        main.refresh();
        {
            const int tracks = session.trackNames().size();
            require(main.commands.enabled(command::bounceAgain) && main.commands.invoke(command::bounceAgain), "D82 UI: Bounce in Place Again runs");
            waitForBounce();
            require(main.bounceWindow == nullptr && session.trackNames().size() == tracks + 1 && session.partMuted(partsOf(celli).front()), "D82 UI: it bounces with the last choices and no dialog");
        }
        main.refresh();
        UI::pump(50);
        if (renders != juce::File())
            UI::write(main.arrangement.createComponentSnapshot(main.arrangement.getLocalBounds().withTrimmedTop(150).withHeight(330).withWidth(1000)), renders.getChildFile("bounce-new-track.png"));

        // From a track's menu: the selected tracks whole; the ones that cannot be bounced are named.
        require(session.undo() && session.undo(), "D82 UI: both bounces undone");
        main.refresh();
        require(session.selectTrack(indexOf(violins)) && session.selectTrack(indexOf(choir), true), "D82 UI: Violins I to Choir selected");
        main.refresh();
        main.arrangement.onTrackCommand(command::bounceInPlace, violins);
        require(main.bounceDialogContent() != nullptr, "D82 UI: the dialog opens from the track menu");
        {
            auto* dialog = main.bounceDialogContent();
            require(dialog->summaryText() == "1 part on 1 track" && dialog->skippedText().contains("Harp (frozen)") && dialog->skippedText().contains("Choir (no instrument)"),
                    ("D82 UI: the skipped targets are named: " + dialog->skippedText()).toRawUTF8());
            click(dialog->signalButton(2), [&] { return dialog->settings().signal == ProjectSession::BounceSignal::postFader; });
            snapshot("bounce-dialog-post-fader.png");
            require(dialog->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)), "D82 UI: Escape cancels");
            for (int i = 0; i < 100 && main.bounceWindow != nullptr; ++i) UI::pump(20);
            require(main.bounceWindow == nullptr && session.undoDescription() != "Bounce in Place", "D82 UI: cancel changes nothing");
        }

        // Replace part, through the dialog.
        require(session.selectPart(partsOf(celli).front()), "D82 UI: select the Celli part again");
        main.refresh();
        require(main.commands.invoke(command::bounceInPlace) && main.bounceDialogContent() != nullptr, "D82 UI: the dialog again");
        {
            auto* dialog = main.bounceDialogContent();
            require(dialog->settings().newTrack && dialog->settings().signal == ProjectSession::BounceSignal::postInsert, "D82 UI: it opens on the last choices");
            click(dialog->destinationButton(0), [&] { return !dialog->settings().newTrack; });
            const int tracks = session.trackNames().size();
            const auto before = partsOf(celli).front();
            require(!dialog->settings().newTrack, "D82 UI: Replace part is chosen before Return");
            // Posted and timer work left by the fixture (track-name tidy-up, clip proxies) must not land above "Bounce in Place".
            UI::pump(1500);
            require(dialog->keyPressed(juce::KeyPress(juce::KeyPress::returnKey)), "D82 UI: Return bounces");
            waitForBounce();
            require(session.trackNames().size() == tracks && partsOf(celli).size() == 1 && partsOf(celli).front() != before && session.isAudioPart(partsOf(celli).front())
                    && session.undoDescription() == "Bounce in Place", "D82 UI: the part is replaced on its own track");
        }
        main.refresh();
        UI::pump(50);

        // A refusal opens no dialog.
        require(session.selectTrack(indexOf(harp)), "D82 UI: select Harp");
        main.refresh();
        main.arrangement.onTrackCommand(command::bounceInPlace, harp);
        UI::pump(50);
        require(main.bounceWindow == nullptr, "D82 UI: a frozen track opens no dialog");
        std::cout << "D82 bounce in the window PASS\n";
    }
};
}
