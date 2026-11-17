#pragma once
#include "StretchChecks.h"

namespace composer
{
// D75: stretch modes in the session model. Auto resolution (part → track → project), one undo step per choice,
// the copy a stretched part plays (its own file, the stretched length, speed 1), a default change re-preparing only
// the parts that follow it, Rhythmic waiting for its attacks, save and reopen, and a pre-D75 stretch adopted from
// Tracktion's speed. The rendered checks are TransportTests --stretch-modes.
struct StretchModeChecks
{
    static bool near(double a, double b, double tolerance = 1.0e-6) { return std::abs(a - b) <= tolerance; }
    static ProjectSession::AudioPartView view(ProjectSession& session, const juce::ValueTree& part) { return *session.audioPart(part); }
    static double fileSeconds(const juce::File& file)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        return reader ? reader->lengthInSamples / reader->sampleRate : 0.0;
    }
    static void pumpUntil(const std::function<bool()>& done, const char* what)
    {
        const auto until = juce::Time::getMillisecondCounterHiRes() + 30000;
        while (!done() && juce::Time::getMillisecondCounterHiRes() < until) juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        require(done(), what);
    }

    static void waitPrepared(ProjectSession& session, const juce::ValueTree& part)
    {
        StretchChecks::waitPrepared(session, part);
    }
    static void run(const juce::File& directory)
    {
        using stretch::Mode;
        directory.createDirectory();
        const auto sources = directory.getChildFile("StretchModeSources");
        sources.createDirectory();
        ProjectSession session(directory.getChildFile("StretchModes"));
        require(session.newComposition().wasOk() && session.addAudioTrack().wasOk(), "D75 an audio track");
        const auto strings = session.selectedTrackIdentity();
        require(session.importAudio({ AudioEditingChecks::writeWave(sources.getChildFile("Strings.wav"), 48000, 2, 4.0) }, strings, 0.0).wasOk(), "D75 import strings");
        AudioEditingChecks::finish(session);
        require(session.addAudioTrack().wasOk(), "D75 a second audio track");
        const auto taiko = session.selectedTrackIdentity();
        require(session.importAudio({ AudioEditingChecks::writeWave(sources.getChildFile("Taiko.wav"), 48000, 2, 4.0, 0.3f) }, taiko, 0.0).wasOk(), "D75 import taiko");
        AudioEditingChecks::finish(session);
        juce::ValueTree pad, loop;
        for (const auto& p : AudioEditingChecks::audioParts(session))
            (session.trackIdentity(p.track) == strings ? pad : loop) = p.identity;
        require(pad.isValid() && loop.isValid(), "D75 one part on each track");
        const auto original = view(session, pad).reference, loopOriginal = view(session, loop).reference;
        require(original != loopOriginal, "D75 two files");

        // ---- Defaults: Polyphonic everywhere, every level Auto ----
        require(session.projectStretchMode() == Mode::polyphonic && !session.partStretchMode(pad) && !session.trackStretchMode(strings)
                && session.effectiveStretchMode(pad) == Mode::polyphonic && view(session, pad).stretchMode == Mode::polyphonic && !view(session, pad).stretchModeOwn,
                "D75 a new project is Polyphonic, parts and tracks Auto");
        require(session.stretchModeRefusal({ pad }).isEmpty() && session.stretchModeRefusal({}).isNotEmpty(), "D75 an audio part takes a mode; nothing selected refuses");

        // ---- A part's own mode: one undo step; nothing is prepared while it is unstretched ----
        require(session.setPartStretchMode({ pad }, Mode::tape).wasOk() && session.partStretchMode(pad) == Mode::tape
                && session.effectiveStretchMode(pad) == Mode::tape && view(session, pad).stretchModeOwn, "D75 Tape on the pad");
        require(!view(session, pad).warpPending && view(session, pad).originalSeconds == 0 && view(session, pad).reference == original,
                "D75 an unstretched part plays its own file in any mode");
        require(session.undo() && !session.partStretchMode(pad) && session.redo() && session.partStretchMode(pad) == Mode::tape, "D75 undo and redo the mode");

        // ---- Stretched: a prepared copy, the stretched length, at Tracktion's speed 1 ----
        require(session.stretchParts({ pad }, 2.0, false).wasOk(), "D75 stretch the pad to 200 %");
        require(view(session, pad).warpPending && view(session, pad).reference == original, "D75 the original plays while the copy is prepared");
        waitPrepared(session, pad);
        {
            const auto v = view(session, pad);
            require(v.reference != original && v.reference.contains(" warp ") && near(fileSeconds(v.file), 8.0, 1.0e-3) && near(v.stretch, 2.0)
                    && near(session.findAudioPart(pad)->getSpeedRatio(), 1.0) && near(v.sourceSeconds, 8.0, 1.0e-3) && v.originalSeconds > 0,
                    "D75 the stretched pad plays its own copy, twice as long, at speed 1");
        }

        // ---- A track default: the pad keeps its own mode; the other track is untouched ----
        ProjectSession::StretchModeChange change;
        require(session.setTrackStretchMode({ strings }, Mode::rhythmic, &change).wasOk() && session.trackStretchMode(strings) == Mode::rhythmic
                && change.following == 0 && change.preparing == 0 && change.ownMode == 1 && session.effectiveStretchMode(pad) == Mode::tape
                && session.effectiveStretchMode(loop) == Mode::polyphonic, "D75 the track default leaves a part with its own mode");
        require(session.undo() && !session.trackStretchMode(strings) && session.redo(), "D75 the track default is one undo step");

        // ---- Auto follows the track: Rhythmic waits for the part's attacks, the previous copy playing ----
        const auto tapeCopy = view(session, pad).reference;
        require(session.setPartStretchMode({ pad }, std::nullopt).wasOk() && session.effectiveStretchMode(pad) == Mode::rhythmic
                && !view(session, pad).stretchModeOwn, "D75 Auto on the pad follows its track's Rhythmic");
        require(view(session, pad).warpPending && view(session, pad).reference == tapeCopy && session.detectingTransients(pad),
                "D75 Rhythmic detects the attacks first; the Tape copy plays meanwhile");
        waitPrepared(session, pad);
        require(view(session, pad).reference != tapeCopy && near(fileSeconds(view(session, pad).file), 8.0, 1.0e-3), "D75 the Rhythmic copy plays once ready");

        // ---- The project default: only parts that follow it prepare again ----
        require(session.stretchParts({ loop }, 1.5, false).wasOk(), "D75 stretch the loop to 150 %");
        waitPrepared(session, loop);
        const auto loopCopy = view(session, loop).reference;
        require(session.setProjectStretchMode(Mode::light, &change).wasOk() && session.projectStretchMode() == Mode::light
                && change.following == 1 && change.preparing == 1 && change.ownMode == 1 && session.effectiveStretchMode(loop) == Mode::light
                && session.effectiveStretchMode(pad) == Mode::rhythmic, "D75 Light for the project prepares the loop only");
        require(view(session, loop).warpPending && view(session, loop).reference == loopCopy, "D75 the Polyphonic copy plays until the Light one is ready");
        waitPrepared(session, loop);
        const auto lightCopy = view(session, loop).reference;
        require(lightCopy != loopCopy, "D75 the loop plays its Light copy");
        require(session.undo() && session.projectStretchMode() == Mode::polyphonic, "D75 undo the project default");
        waitPrepared(session, loop);
        require(view(session, loop).reference == loopCopy, "D75 undo plays the Polyphonic copy again, already on disk");
        require(session.redo() && session.projectStretchMode() == Mode::light, "D75 redo the project default");
        waitPrepared(session, loop);

        // ---- Save and reopen: every mode, every copy ----
        const auto song = directory.getChildFile("StretchModes.composer");
        require(session.save(song).wasOk(), "D75 save");
        {
            ProjectSession reopened(directory.getChildFile("StretchModesReopen"));
            require(reopened.open(song).wasOk(), "D75 reopen");
            juce::ValueTree a, b;
            for (const auto& p : AudioEditingChecks::audioParts(reopened))
                (near(reopened.audioPart(p.identity)->stretch, 2.0) ? a : b) = p.identity;
            require(a.isValid() && b.isValid() && reopened.projectStretchMode() == Mode::light && reopened.trackStretchMode(a.getParent()) == Mode::rhythmic
                    && !reopened.partStretchMode(a) && reopened.effectiveStretchMode(b) == Mode::light, "D75 the modes reopen");
            require(!reopened.audioPart(a)->warpPending && !reopened.audioPart(b)->warpPending && reopened.audioPart(b)->reference == lightCopy,
                    "D75 the saved copies play at once on reopen");
        }

        // ---- A pre-D75 document: the stretch was Tracktion's speed; it becomes the part's ratio ----
        {
            auto* clip = session.findAudioPart(loop);
            clip->state.removeProperty("composerStretch", nullptr);
            clip->state.removeProperty("composerWarpPlaying", nullptr);
            clip->state.removeProperty("composerWarpOriginal", nullptr);
            clip->state.setProperty(tracktion::IDs::source, loopOriginal, nullptr);
            clip->state.setProperty(tracktion::IDs::speed, 1.0 / 1.5, nullptr);
            session.edit->state.removeProperty("composerStretchMode", nullptr);
            const auto old = directory.getChildFile("PreD75.composer");
            require(session.save(old).wasOk(), "D75 save a document as before D75");
            ProjectSession reopened(directory.getChildFile("PreD75Reopen"));
            require(reopened.open(old).wasOk(), "D75 open it");
            juce::ValueTree adopted;
            for (const auto& p : AudioEditingChecks::audioParts(reopened))
                if (near(reopened.audioPart(p.identity)->stretch, 1.5)) adopted = p.identity;
            require(adopted.isValid() && near(reopened.findAudioPart(adopted)->getSpeedRatio(), 1.0) && reopened.projectStretchMode() == Mode::polyphonic,
                    "D75 the earlier speed is the part's ratio, played at speed 1, Polyphonic");
            waitPrepared(reopened, adopted);
            require(near(fileSeconds(reopened.audioPart(adopted)->file), 6.0, 1.0e-3), "D75 its copy is prepared at 150 %");
        }
        std::cout << "PASS: D75 stretch modes (session)\n";
    }
};
}
