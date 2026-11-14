#pragma once
#include "StretchUIChecks.h"
#include "AudioProcessChecks.h"
#include "AudioProcessViews.h"

namespace composer
{
// D72 in the real window: the four commands (registry, Commands search, availability, live bindings in the audio part
// menu), Reverse through the registry with the reversed badge and the preparing bar, the gain badge and tooltip,
// the Normalise call-out (analysis, Peak and Loudness, Together, the value slider, Return applies, unavailable while
// open), the Strip Silence call-out (the arrangement's live preview, typed values, Escape clears the preview, Return
// strips in one undo step) and the real-component snapshots compared with the approved D72 boards.
struct AudioProcessUIChecks
{
    using UI = AudioEditingUIChecks;
    static void waitClosed(MainComponent& main)
    {
        for (int i = 0; i < 100 && main.arrangement.audioProcessOpen(); ++i) UI::pump(10);
        require(!main.arrangement.audioProcessOpen(), "D72 UI: the call-out closed");
    }
    static void snapshotBox(MainComponent& main, const juce::File& file)
    {
        auto* box = main.arrangement.processBox.getComponent();
        require(box != nullptr, "D72 UI: the call-out is open");
        UI::write(box->createComponentSnapshot(box->getLocalBounds()), file);
    }

    static void run(const juce::File& directory, const juce::File& renders)
    {
        const auto sources = directory.getChildFile("ProcessUISources");
        sources.createDirectory();
        const auto crash = AudioProcessChecks::writeFloat(sources.getChildFile("Crash 18 hit.wav"), 48000, 2, 5.0, [](int c, double t)
        { return 0.8f * static_cast<float>(std::exp(-t * 1.4) * std::sin(t * (1300.0 + 40.0 * c)) * (0.6 + 0.4 * std::sin(t * 97.0))); });
        const auto temp = AudioEditingChecks::writeWave(sources.getChildFile("Temp mix v3.wav"), 48000, 2, 12.0, 0.6f);
        const auto cello = AudioEditingChecks::writeWave(sources.getChildFile("Cello take 3.wav"), 48000, 1, 9.0, 0.45f);
        const auto room = AudioEditingChecks::writeWave(sources.getChildFile("Room take 2.wav"), 48000, 2, 8.0, 0.5f);
        const auto phrases = AudioProcessChecks::phrases(sources.getChildFile("Phrases.wav"));

        MainComponent main(directory.getChildFile("ProcessUI"));
        main.setSize(1400, 900);
        auto& session = main.session;
        require(session.newComposition().wasOk(), "D72 UI fixture");
        const auto add = [&](const juce::String& name, juce::Colour colour)
        {
            require(session.addAudioTrack().wasOk() && session.renameTrack(session.selectedTrackIdentity(), name).wasOk()
                    && session.setTrackColour(session.selectedTrackIdentity(), colour).wasOk(), "D72 UI: a track");
            return session.selectedTrackIdentity();
        };
        const auto crashTrack = add("Crash FX", juce::Colour(0xffa8703a));
        const auto tempTrack = add(juce::String::fromUTF8("Temp — Scene 12"), juce::Colour(0xff4a6ba8));
        const auto celloTrack = add("Solo cello", juce::Colour(0xff5e8f62));
        const auto roomTrack = add("Room take", juce::Colour(0xff6e9ab8));
        const auto big = trackHeight::presets[3];
        require(session.setTrackHeights({ { crashTrack, big }, { tempTrack, big }, { celloTrack, big }, { roomTrack, big } }).wasOk(), "D72 UI: Big rows");
        main.importAudioFiles({ crash }, crashTrack, 2);
        UI::settle(main);
        main.importAudioFiles({ crash }, crashTrack, 18);
        UI::settle(main);
        main.importAudioFiles({ temp }, tempTrack, 4);
        UI::settle(main);
        main.importAudioFiles({ cello }, celloTrack, 8);
        UI::settle(main);
        main.importAudioFiles({ room }, roomTrack, 2);
        UI::settle(main);
        main.importAudioFiles({ room }, roomTrack, 20);
        UI::settle(main);
        const auto crashes = UI::audioOn(session, crashTrack);
        const auto tempPart = UI::audioOn(session, tempTrack).front().identity;
        const auto celloPart = UI::audioOn(session, celloTrack).front().identity;
        const auto rooms = UI::audioOn(session, roomTrack);
        const auto bps = session.beatAtSeconds(1.0);
        require(session.resizePart(tempPart, 7.0 * bps).wasOk() && session.resizePart(celloPart, 6.0 * bps).wasOk()
                && session.resizePart(rooms[0].identity, 5.5 * bps).wasOk() && session.resizePart(rooms[1].identity, 5.5 * bps).wasOk()
                && session.setAudioFade(crashes[1].identity, true, 0.5).wasOk(), "D72 UI: lengths and a fade in");

        // ---- Commands: the registry, Commands search, availability, unbound ----
        const std::array<int, 4> ids { command::reverseAudio, command::normaliseAudio, command::resetPartGain, command::stripSilence };
        for (const auto& [query, id] : { std::pair { "reverse", command::reverseAudio }, std::pair { "normal", command::normaliseAudio },
                                         std::pair { "part gain", command::resetPartGain }, std::pair { "silence", command::stripSilence } })
        {
            const auto found = main.commands.search(query);
            require(std::find(found.begin(), found.end(), id) != found.end() && main.commands.shortcut(id).isEmpty(),
                    "D72 UI: Commands search finds each command; none is bound by default");
        }
        require(session.addTrack().wasOk() && session.addPart(UI::indexOf(session, session.selectedTrackIdentity()), 0, 4).wasOk(), "D72 UI: a MIDI part");
        juce::ValueTree midiPart;
        for (const auto& p : session.parts()) if (!p.audio) midiPart = p.identity;
        require(session.selectPart(midiPart) && !main.commands.enabled(command::reverseAudio) && !main.commands.enabled(command::normaliseAudio)
                && !main.commands.enabled(command::stripSilence), "D72 UI: a MIDI selection has nothing to process");

        // ---- The audio part menu: four rows with live bindings ----
        require(session.selectPart(crashes[1].identity), "D72 UI: the second crash selected");
        main.commands.manager.getKeyMappings()->addKeyPress(command::reverseAudio, juce::KeyPress('r', juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::altModifier, 0));
        {
            std::vector<int> listed;
            juce::String reverseKey;
            bool resetEnabled = true;
            const auto menu = main.arrangement.partMenu(crashes[1].identity);
            for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
            {
                const auto& item = it.getItem();
                if (std::find(ids.begin(), ids.end(), item.itemID) != ids.end()) listed.push_back(item.itemID);
                if (item.itemID == command::reverseAudio) reverseKey = item.shortcutKeyDescription;
                if (item.itemID == command::resetPartGain) resetEnabled = item.isEnabled;
            }
            require(listed == std::vector<int>(ids.begin(), ids.end()), "D72 UI: the menu lists Reverse, Normalise…, Reset Part Gain, Strip Silence… in order");
            require(reverseKey.isNotEmpty() && reverseKey == main.commands.shortcut(command::reverseAudio), "D72 UI: the menu shows the live binding");
            require(!resetEnabled, "D72 UI: Reset Part Gain is disabled at 0 dB");
        }

        // ---- The menu's rows run their commands (the result path of the part menu) ----
        {
            const auto info = UI::audioOn(session, crashTrack)[1];
            const auto track = session.trackIdentity(info.track);
            main.arrangement.performPartAction(command::reverseAudio, info.identity, track, info.start);
            require(session.audioPart(info.identity)->reversed, "D72 UI: Reverse from the part menu");
            AudioProcessChecks::waitPrepared(session, info.identity);
            main.arrangement.performPartAction(command::reverseAudio, info.identity, track, info.start);
            require(!session.audioPart(info.identity)->reversed, "D72 UI: Reverse again from the part menu");
            require(session.setAudioPartGains({ { info.identity, 3.0 } }).wasOk(), "D72 UI: a gain");
            main.arrangement.performPartAction(command::resetPartGain, info.identity, track, info.start);
            require(std::abs(session.audioPart(info.identity)->gainDb) < 1.0e-6, "D72 UI: Reset Part Gain from the part menu");
            require(session.stretchParts({ info.identity }, 1.5, false).wasOk(), "D72 UI: a stretch");
            main.arrangement.performPartAction(command::resetStretch, info.identity, track, info.start);
            require(std::abs(session.audioPart(info.identity)->stretch - 1.0) < 1.0e-9, "D71 Reset Stretch from the part menu");
            for (const auto id : { command::normaliseAudio, command::stripSilence })
            {
                main.arrangement.performPartAction(id, info.identity, track, info.start);
                require(main.arrangement.audioProcessOpen() && main.arrangement.audioProcessView() != nullptr, "D72 UI: the part menu opens the call-out");
                main.arrangement.audioProcessView()->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
                waitClosed(main);
            }
        }

        // ---- Reverse through the registry; the badge and the preparing bar ----
        require(main.commands.enabled(command::reverseAudio) && main.commands.invoke(command::reverseAudio) && session.audioPart(crashes[1].identity)->reversed,
                "D72 UI: Reverse through the registry");
        AudioProcessChecks::waitPrepared(session, crashes[1].identity);
        main.refresh();
        if (renders != juce::File()) UI::loadWaveforms(main); // before the reverse, so the snapshot catches it preparing
        require(session.selectPart(tempPart) && main.commands.invoke(command::reverseAudio), "D72 UI: reverse the temp mix");
        require(session.audioPart(tempPart)->preparing, "D72 UI: the reversed temp mix is being prepared");
        require(main.arrangement.audioPartTooltip(crashes[1].identity) == session.partName(crashes[1].identity) + juce::String::fromUTF8(" · Reversed"), "D72 UI: the tooltip names the reverse");
        main.refresh();
        if (renders != juce::File())
        {
            renders.createDirectory();
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { crashTrack, tempTrack }).expanded(0, 4)), renders.getChildFile("audio-reverse.png"));
        }

        // ---- Gain badges: every badge at once, below and above 0 dB ----
        require(session.stretchParts({ celloPart }, 1.25, false).wasOk() && session.reverseAudioParts({ celloPart }).wasOk()
                && session.setAudioPartGains({ { celloPart, 4.2 } }).wasOk() && session.setAudioPartGains({ { rooms[0].identity, -6.0 } }).wasOk()
                && session.setAudioPartGains({ { rooms[1].identity, 9.0 } }).wasOk(), "D72 UI: reverse, stretch and gain on the cello; two room gains");
        StretchChecks::waitPrepared(session, celloPart);
        AudioProcessChecks::waitPrepared(session, tempPart);
        require(main.arrangement.audioPartTooltip(celloPart) == session.partName(celloPart) + juce::String::fromUTF8(" · Reversed · Stretch 125 % · Gain +4.2 dB")
                && main.arrangement.audioPartTooltip(rooms[0].identity) == session.partName(rooms[0].identity) + juce::String::fromUTF8(" · Gain −6.0 dB")
                && main.arrangement.audioPartTooltip(crashes[0].identity).isEmpty(),
                "D72 UI: the tooltip spells out every badge, and a plain part has none");
        require(session.selectPart(rooms[0].identity) && main.commands.enabled(command::resetPartGain), "D72 UI: Reset Part Gain available with a gain");
        main.refresh();
        if (renders != juce::File())
        {
            UI::loadWaveforms(main);
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { celloTrack, roomTrack }).expanded(0, 4)), renders.getChildFile("audio-gain-badges.png"));
        }
        require(main.commands.invoke(command::resetPartGain) && std::abs(session.audioPart(rooms[0].identity)->gainDb) < 1.0e-6
                && !main.commands.enabled(command::resetPartGain), "D72 UI: Reset Part Gain through the registry");
        require(session.undo() && std::abs(session.audioPart(rooms[0].identity)->gainDb + 6.0) < 1.0e-4, "D72 UI: undo it");

        // ---- Normalise: the call-out on the room takes ----
        require(session.selectParts({ rooms[0].identity, rooms[1].identity }, rooms[0].identity), "D72 UI: both room takes selected");
        audioAnalysis::save(session.applicationSettings(), audioAnalysis::NormaliseSettings {});
        require(main.commands.invoke(command::normaliseAudio) && main.arrangement.audioProcessOpen(), "D72 UI: Normalise… opens the call-out");
        require(!main.commands.enabled(command::normaliseAudio) && !main.commands.enabled(command::stripSilence), "D72 UI: unavailable while a call-out is open");
        auto* normalise = dynamic_cast<NormaliseView*>(main.arrangement.audioProcessView());
        require(normalise != nullptr && !normalise->primaryButton().isEnabled(), "D72 UI: the Normalise view waits for its analysis");
        if (renders != juce::File()) snapshotBox(main, renders.getChildFile("normalise-analysing.png"));
        require(normalise->waitForAnalysis(10000) && normalise->primaryButton().isEnabled(), "D72 UI: analysed; Normalise is available");
        require(normalise->resultLines().size() >= 1 && normalise->resultLines()[0].startsWith("Gain ") && normalise->choice(2).isVisible()
                && normalise->choice(2).getToggleState() && normalise->choice(0).getToggleState(), "D72 UI: Peak, Each part, a gain range");
        require(normalise->targetSlider().getTextFromValue(normalise->targetSlider().getValue()) == juce::String::fromUTF8("−1.0 dBFS")
                && std::abs(normalise->targetSlider().getValueFromText(juce::String::fromUTF8("−3")) + 3.0) < 1.0e-9, "D72 UI: the target slider reads and types dBFS");
        // As D05's waveform zoom check: a headless CallOutBox dismisses itself once the message loop runs, so the
        // call-out is driven directly while it is open.
        normalise->choice(1).onClick();
        normalise->choice(3).onClick();
        require(normalise->current().mode == audioAnalysis::Mode::loudness && normalise->current().scope == audioAnalysis::Scope::together
                && normalise->targetSlider().getTextFromValue(normalise->targetSlider().getValue()) == juce::String::fromUTF8("−23.0 LUFS")
                && normalise->resultLines().size() >= 2 && normalise->resultLines()[1].endsWith("on every part"), "D72 UI: Loudness together, one gain");
        if (renders != juce::File()) snapshotBox(main, renders.getChildFile("normalise-callout.png"));
        const auto gains = normalise->gains();
        require(gains.size() == 2 && std::abs(gains[0].db - gains[1].db) < 1.0e-9, "D72 UI: Together gives both takes the same gain");
        require(normalise->keyPressed(juce::KeyPress(juce::KeyPress::returnKey)), "D72 UI: Return applies");
        waitClosed(main);
        require(std::abs(session.audioPart(rooms[0].identity)->gainDb - gains[0].db) < 1.0e-4 && std::abs(session.audioPart(rooms[1].identity)->gainDb - gains[1].db) < 1.0e-4,
                "D72 UI: both takes have the gain");
        require(audioAnalysis::loadNormalise(session.applicationSettings()).mode == audioAnalysis::Mode::loudness, "D72 UI: the call-out's values are remembered");
        require(session.undo() && std::abs(session.audioPart(rooms[1].identity)->gainDb - 9.0) < 1.0e-4, "D72 UI: Normalise is one undo step");

        // ---- Strip Silence: the live preview, typed values, Escape, Return ----
        main.importAudioFiles({ phrases }, celloTrack, 30);
        UI::settle(main);
        juce::ValueTree phrasesPart;
        for (const auto& p : UI::audioOn(session, celloTrack)) if (p.identity != celloPart) phrasesPart = p.identity;
        require(session.selectParts({ phrasesPart }, phrasesPart), "D72 UI: the phrases selected");
        audioAnalysis::save(session.applicationSettings(), audioAnalysis::StripSettings {});
        require(main.commands.invoke(command::stripSilence), "D72 UI: Strip Silence… opens the call-out");
        auto* strip = dynamic_cast<StripSilenceView*>(main.arrangement.audioProcessView());
        require(strip != nullptr && strip->waitForAnalysis(10000), "D72 UI: analysed");
        const auto& preview = main.arrangement.stripSilencePreview();
        require(preview && preview->parts.size() == 1 && preview->parts[0].second.size() == 3 && strip->countLine() == "3 pieces from 1 part"
                && strip->removalLine().isEmpty(), "D72 UI: the arrangement previews three pieces");
        auto& minimum = *strip->sliders()[1];
        require(std::abs(minimum.getValueFromText("250") - 0.25) < 1.0e-9 && std::abs(minimum.getValueFromText("1.2 s") - 1.2) < 1.0e-9
                && minimum.getTextFromValue(0.2) == "200 ms" && std::abs(minimum.proportionOfLengthToValue(0.5) - 0.3) < 1.0e-6,
                "D72 UI: a time types in ms or s and travels logarithmically");
        strip->sliders()[0]->setValue(-3.0, juce::sendNotificationSync);
        require(preview && preview->parts[0].second.empty() && strip->removalLine() == session.partName(phrasesPart) + " is entirely silent and will be removed",
                "D72 UI: a threshold above the audio removes the part, said in the count line");
        strip->sliders()[0]->setValue(-50.0, juce::sendNotificationSync);
        main.refresh();
        if (renders != juce::File())
        {
            UI::loadWaveforms(main);
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { celloTrack }).expanded(0, 4)), renders.getChildFile("strip-silence-preview.png"));
            snapshotBox(main, renders.getChildFile("strip-silence-callout.png"));
        }
        require(strip->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)), "D72 UI: Escape closes");
        waitClosed(main);
        require(!main.arrangement.stripSilencePreview() && UI::audioOn(session, celloTrack).size() == 2, "D72 UI: Escape changes nothing and clears the preview");
        require(main.commands.invoke(command::stripSilence), "D72 UI: open it again");
        strip = dynamic_cast<StripSilenceView*>(main.arrangement.audioProcessView());
        require(strip != nullptr && strip->waitForAnalysis(10000) && strip->keyPressed(juce::KeyPress(juce::KeyPress::returnKey)), "D72 UI: Return strips");
        waitClosed(main);
        require(UI::audioOn(session, celloTrack).size() == 4 && session.selectedArrangementParts().size() == 3 && !main.arrangement.stripSilencePreview(),
                "D72 UI: three pieces, selected, the preview gone");
        require(session.undo() && UI::audioOn(session, celloTrack).size() == 2, "D72 UI: one undo step");
        std::cout << "PASS: D72 strip silence, normalise, reverse (window)\n";
    }
};
}
