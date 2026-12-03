#pragma once
#include "ProjectSession.h"
#include "ProjectPackage.h"

namespace composer
{
// D05: audio import into the project package, audio parts in the arrangement model, missing media and
// relink, legacy migration and the real-time lock. The rendered checks are TransportTests --audio-editing.
struct AudioEditingChecks
{
    static juce::File writeWave(const juce::File& file, double rate, int channels, double seconds, float level = 0.5f, int bits = 24)
    {
        file.deleteFile();
        juce::AudioBuffer<float> audio(channels, static_cast<int>(rate * seconds));
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < audio.getNumSamples(); ++i)
            {
                // A phrase-like envelope, so a snapshot shows a waveform rather than a solid band.
                const auto t = static_cast<float>(i) / static_cast<float>(rate);
                const auto envelope = 0.25f + 0.75f * std::abs(std::sin(t * 1.7f + static_cast<float>(c))) * (0.6f + 0.4f * std::sin(t * 0.43f));
                audio.setSample(c, i, level * envelope * std::sin(static_cast<float>(i) * 0.01f * static_cast<float>(c + 1)));
            }
        std::unique_ptr<juce::OutputStream> stream(file.createOutputStream().release());
        require(stream != nullptr, "D05 fixture stream");
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(channels)
            .withBitsPerSample(bits).withSampleFormat(bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                                 : juce::AudioFormatWriterOptions::SampleFormat::integral));
        require(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "D05 fixture wave written");
        return file;
    }
    static juce::File writeFlac(const juce::File& file, double rate, double seconds)
    {
        file.deleteFile();
        juce::AudioBuffer<float> audio(2, static_cast<int>(rate * seconds));
        for (int i = 0; i < audio.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c) audio.setSample(c, i, 0.25f * std::sin(static_cast<float>(i) * 0.02f));
        std::unique_ptr<juce::OutputStream> stream(file.createOutputStream().release());
        juce::FlacAudioFormat flac;
        auto writer = flac.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
        require(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "D05 FLAC fixture written");
        return file;
    }
    static ProjectSession::ImportReport finish(ProjectSession& session)
    {
        const auto until = juce::Time::getMillisecondCounterHiRes() + 20000;
        while (juce::Time::getMillisecondCounterHiRes() < until)
        {
            if (auto report = session.updateAudioImport()) return *report;
            juce::Thread::sleep(2);
        }
        require(false, "D05 import finishes");
        return {};
    }
    static std::vector<PartInfo> audioParts(ProjectSession& session)
    {
        std::vector<PartInfo> result;
        for (const auto& part : session.parts()) if (part.audio) result.push_back(part);
        return result;
    }
    static int indexOf(ProjectSession& session, const juce::ValueTree& track)
    {
        for (int i = 0; i < session.trackNames().size(); ++i) if (session.trackIdentity(i) == track) return i;
        return -1;
    }
    static int filesIn(const juce::File& folder)
    {
        int n = 0;
        for (const auto& entry : juce::RangedDirectoryIterator(folder, false, "*", juce::File::findFiles))
            if (!entry.getFile().getFileName().startsWithChar('.')) ++n;
        return n;
    }

    static void run(const juce::File& directory)
    {
        directory.createDirectory();
        const auto sources = directory.getChildFile("Sources");
        sources.createDirectory();
        const auto reference = writeWave(sources.getChildFile("Temp mix.wav"), 48000, 2, 2.0);
        ProjectSession session(directory.getChildFile("AudioEditing"));
        require(session.newComposition().wasOk(), "D05 fixture composition");
        auto midiTrack = session.trackIdentity(0);
        require(session.addAudioTrack().wasOk(), "D05 audio track");
        const auto audioTrack = session.selectedTrackIdentity();

        // ---- Import into the untitled media folder, one undo step ----
        require(session.importAudio({ reference }, audioTrack, 4.0).wasOk() && session.importing(), "D05 import starts");
        require(session.pendingImport() && session.pendingImport()->items.size() == 1, "D05 a pending part shows while importing");
        require(session.save(directory.getChildFile("Busy.composer")).getErrorMessage().contains("audio import"), "D05 no save while importing");
        auto report = finish(session);
        require(report.imported == 1 && report.refused.empty() && !session.importing(), "D05 the import completes");
        auto imported = audioParts(session);
        require(imported.size() == 1 && imported[0].track == indexOf(session, audioTrack) && !imported[0].missing, "D05 one audio part on the target track");
        auto view = *session.audioPart(imported[0].identity);
        require(view.reference == "Audio/Temp mix.wav" && view.file.existsAsFile()
                && view.file.isAChildOf(session.mediaRoot()) && std::abs(view.lengthSeconds - 2.0) < 1.0e-6
                && std::abs(imported[0].start - 4.0) < 1.0e-6, "D05 stored relative to the media root, at the drop beat, as long as the file");
        require(session.selectedArrangementParts() == std::vector<juce::ValueTree> { imported[0].identity }
                && session.selectedParts().empty() && !session.selectedPart().isValid(), "D05 the imported part is selected; the MIDI editor shows none");
        require(reference.existsAsFile(), "D05 the original file is untouched");
        require(session.undo() && audioParts(session).empty() && session.redo() && audioParts(session).size() == 1,
                "D05 the import is one undo step; redo finds the file");

        // ---- Untitled media moves into the package at the first save ----
        const auto untitled = session.mediaRoot();
        const auto song = directory.getChildFile("Song.composer");
        require(session.save(song).wasOk(), "D05 first save");
        require(song.isDirectory() && song.getChildFile("Project.xml").existsAsFile()
                && song.getChildFile("Audio/Temp mix.wav").existsAsFile() && !untitled.exists(), "D05 a package with Project.xml and Audio/; the untitled folder is gone");
        require(session.mediaRoot() == song && !audioParts(session)[0].missing, "D05 the part now plays from the package");

        // ---- D05 refinement: the waveform zoom, a document view scale ----
        {
            require(session.waveformZoom() == 1.0, "D05 a new project draws waveforms at x1");
            const bool couldUndo = session.canUndo(), wasModified = session.isModified();
            std::vector<double> ups { session.waveformZoom() };
            while (session.waveformZoomStep(true) > session.waveformZoom()) { session.setWaveformZoom(session.waveformZoomStep(true)); ups.push_back(session.waveformZoom()); }
            require(ups == std::vector<double> { 1, 1.5, 2, 3, 4, 6, 8, 12, 16 }, "D05 Waveform Zoom In walks the steps up to x16");
            require(session.waveformZoomStep(true) == 16.0, "D05 In stops at x16");
            session.setWaveformZoom(5.0);
            require(session.waveformZoomStep(true) == 6.0 && session.waveformZoomStep(false) == 4.0, "D05 a fader value between steps moves to the neighbouring step");
            session.setWaveformZoom(1.0);
            require(session.waveformZoomStep(false) == 1.0, "D05 Out stops at x1");
            session.setWaveformZoom(40.0);
            require(session.waveformZoom() == 16.0, "D05 the scale clamps at x16");
            session.setWaveformZoom(0.25);
            require(session.waveformZoom() == 1.0, "D05 the scale clamps at x1");
            session.setWaveformZoom(std::numeric_limits<double>::quiet_NaN());
            require(session.waveformZoom() == 1.0, "D05 a non-finite scale falls back to x1");
            session.setWaveformZoom(4.0);
            require(session.canUndo() == couldUndo && session.isModified() == wasModified, "D05 the waveform zoom is no undo step and does not mark the project changed");
            require(session.save(song).wasOk(), "D05 save with the waveform zoom");
            ProjectSession reopened(directory.getChildFile("Zoom"));
            require(reopened.open(song).wasOk() && reopened.waveformZoom() == 4.0, "D05 the waveform zoom survives save and reopen");
            // A document from before the refinement has no attribute: it opens at x1.
            auto xml = juce::parseXML(song.getChildFile("Project.xml"));
            require(xml != nullptr && xml->hasAttribute("composerWaveformZoom"), "D05 the scale is saved as composerWaveformZoom");
            xml->removeAttribute("composerWaveformZoom");
            const auto older = directory.getChildFile("Before zoom.composer");
            require(xml->writeTo(older), "D05 a document without the attribute");
            require(reopened.open(older).wasOk() && reopened.waveformZoom() == 1.0, "D05 a document without the attribute opens at x1");
            session.setWaveformZoom(1.0);
            require(session.save(song).wasOk(), "D05 save back at x1");
        }

        // ---- Reopen, move the package, reopen ----
        {
            ProjectSession reopened(directory.getChildFile("Reopen"));
            require(reopened.open(song).wasOk(), "D05 reopen the package");
            const auto parts = audioParts(reopened);
            require(parts.size() == 1 && !parts[0].missing && std::abs(parts[0].start - 4.0) < 1.0e-6, "D05 the arrangement reopens intact");
            const auto clef = projectPackage::saveAsPath(song);
            const auto originalXml = song.getChildFile("Project.xml").loadFileAsString();
            require(projectPackage::hasProjectExtension(song) && projectPackage::hasProjectExtension(clef)
                    && clef == directory.getChildFile("Song.clefproject"), "Open both extensions and suggest the new extension on Save As");
            require(projectPackage::saveAsPath(directory.getChildFile("Song v0.1")) == directory.getChildFile("Song v0.1.clefproject")
                    && !projectPackage::hasProjectExtension(directory.getChildFile("Song.clef")), "Keep dots in the name and distinguish the other project format");
            require(reopened.save(clef).wasOk() && reopened.open(clef).wasOk(), "Save and reopen a Clef copy of the legacy package");
            const auto copiedParts = audioParts(reopened);
            require(copiedParts.size() == 1 && !copiedParts[0].missing
                    && clef.getChildFile("Audio/Temp mix.wav").existsAsFile()
                    && song.getChildFile("Audio/Temp mix.wav").existsAsFile()
                    && song.getChildFile("Project.xml").loadFileAsString() == originalXml,
                    "Save As includes project media and preserves the source package");
        }
        const auto moved = directory.getChildFile("Moved.composer");
        require(song.moveFileTo(moved), "D05 move the package in Finder");
        {
            ProjectSession reopened(directory.getChildFile("Moved"));
            require(reopened.open(moved).wasOk() && audioParts(reopened).size() == 1 && !audioParts(reopened)[0].missing,
                    "D05 a moved package keeps every part online");
        }
        require(session.open(moved).wasOk(), "D05 continue on the moved package");
        const auto track = session.trackIdentity(1);
        midiTrack = session.trackIdentity(0);

        // ---- Duplicate source reuse and name suffixing ----
        require(session.importAudio({ reference }, track, 12.0).wasOk(), "D05 import the same file again");
        report = finish(session);
        require(report.imported == 1 && filesIn(moved.getChildFile("Audio")) == 1, "D05 the same content reuses the existing copy");
        sources.getChildFile("Other").createDirectory();
        const auto other = writeWave(sources.getChildFile("Other").getChildFile("Temp mix.wav"), 48000, 1, 0.5);
        require(session.importAudio({ other }, track, 20.0).wasOk(), "D05 import a different file with the same name");
        report = finish(session);
        require(report.imported == 1 && moved.getChildFile("Audio/Temp mix 2.wav").existsAsFile(), "D05 a different file gets a numeric suffix");

        // ---- Refused files, conversion ----
        const auto surround = writeWave(sources.getChildFile("Surround stem.wav"), 48000, 6, 0.2);
        const auto notes = sources.getChildFile("Cue notes.pdf");
        notes.replaceWithText("not audio");
        const auto flac = writeFlac(sources.getChildFile("Horn ref.flac"), 44100, 1.0);
        require(session.importAudio({ surround, notes }, track, 0).failed(), "D05 nothing importable fails at once");
        const auto partsBefore = audioParts(session).size();
        require(session.importAudio({ surround, flac, notes }, {}, 0).wasOk(), "D05 a mixed drop imports what it can");
        report = finish(session);
        require(report.imported == 1 && report.refused.size() == 2
                && report.refused[0].second.contains("6 channels") && report.refused[1].second == "Not an audio file",
                "D05 refused files are reported with their reason");
        require(audioParts(session).size() == partsBefore + 1, "D05 the convertible file imported");
        const auto converted = moved.getChildFile("Audio/Horn ref.wav");
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> out(formats.createReaderFor(converted)), in(formats.createReaderFor(flac));
            require(out && in && out->bitsPerSample == 32 && out->usesFloatingPointData && out->lengthInSamples == in->lengthInSamples
                    && out->sampleRate == 44100, "D05 FLAC converts to 32-bit float WAV at its own rate");
            juce::AudioBuffer<float> a(2, static_cast<int>(in->lengthInSamples)), b(2, static_cast<int>(in->lengthInSamples));
            in->read(&a, 0, a.getNumSamples(), 0, true, true);
            out->read(&b, 0, b.getNumSamples(), 0, true, true);
            float worst = 0;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) worst = std::max(worst, std::abs(a.getSample(c, i) - b.getSample(c, i)));
            require(worst < 1.0e-6f, "D05 the conversion keeps every sample");
        }
        const auto newTrack = audioParts(session).back();
        require(trackKind::isAudio(session.trackIdentity(newTrack.track)) && session.trackName(session.trackIdentity(newTrack.track)) == "Horn ref",
                "D05 with no target, the file gets a new audio track named after it");
        require(session.importAudio({ flac }, {}, 0).wasOk() && finish(session).imported == 1
                && filesIn(moved.getChildFile("Audio")) == 3, "D05 the same compressed source reuses its conversion");

        // ---- Several files: the first on the target, the rest on new tracks directly below ----
        const auto a = writeWave(sources.getChildFile("A.wav"), 48000, 2, 0.5), b = writeWave(sources.getChildFile("B.wav"), 48000, 2, 0.5),
                   c = writeWave(sources.getChildFile("C.wav"), 48000, 2, 0.5);
        const auto tracksBefore = session.trackNames().size();
        require(session.importAudio({ a, b, c }, midiTrack, 8.0).wasOk(), "D05 three files onto the MIDI track");
        require(session.pendingImport()->items[1].row == 1 && session.pendingImport()->items[2].row == 2, "D05 pending rows below the target");
        report = finish(session);
        const int m = indexOf(session, midiTrack);
        require(report.imported == 3 && session.trackNames().size() == tracksBefore + 2
                && session.trackName(session.trackIdentity(m + 1)) == "B" && session.trackName(session.trackIdentity(m + 2)) == "C"
                && trackKind::isAudio(session.trackIdentity(m + 1)), "D05 the others land on new audio tracks below, in order");
        require(session.undo() && session.trackNames().size() == tracksBefore, "D05 one undo removes the parts and their new tracks");
        require(session.redo(), "D05 redo the three-file import");

        // ---- Cancel removes what the import wrote ----
        const auto big = writeWave(sources.getChildFile("Big.wav"), 48000, 2, 60.0);
        const int filesBefore = filesIn(moved.getChildFile("Audio"));
        require(session.importAudio({ big }, track, 0).wasOk(), "D05 a long import");
        session.cancelAudioImport();
        require(!session.importing() && filesIn(moved.getChildFile("Audio")) == filesBefore && !session.updateAudioImport(),
                "D05 cancel leaves nothing behind");

        // ---- Trim, resize, split, move, copy, duplicate, delete, rename ----
        juce::ValueTree temp;
        const auto audioIndex = indexOf(session, track);
        for (const auto& part : audioParts(session)) if (part.name == "Temp mix.wav" && std::abs(part.start - 4.0) < 1.0e-6) temp = part.identity;
        require(temp.isValid(), "D05 the reference part");
        const auto startSeconds = session.audioPart(temp)->startSeconds;
        const auto endSeconds = startSeconds + session.audioPart(temp)->lengthSeconds;
        require(session.trimPartStart(temp, 5.0).wasOk(), "D05 trim the left edge");
        view = *session.audioPart(temp);
        const auto delta = view.startSeconds - startSeconds;
        require(delta > 0 && std::abs(view.offsetSeconds - delta) < 1.0e-9 && std::abs(view.startSeconds + view.lengthSeconds - endSeconds) < 1.0e-9,
                "D05 the left trim moves the offset with the start: the audio stays in time");
        require(session.trimPartStart(temp, 0.0).wasOk() && std::abs(session.audioPart(temp)->offsetSeconds) < 1.0e-9
                && std::abs(session.audioPart(temp)->startSeconds - startSeconds) < 1.0e-9, "D05 the left edge stops at the file's start");
        require(session.resizePart(temp, 400.0).wasOk() && std::abs(session.audioPart(temp)->lengthSeconds - 2.0) < 1.0e-6,
                "D05 the right edge stops at the file's end");
        require(session.resizePart(temp, 2.0).wasOk() && session.audioPart(temp)->lengthSeconds < 2.0, "D05 the right edge trims");
        require(session.resizePart(temp, 400.0).wasOk(), "D05 back to full length");
        require(session.splitParts({ temp }, { 6.0 }, false).wasOk(), "D05 split an audio part");
        std::vector<PartInfo> halves;
        for (const auto& part : audioParts(session)) if (part.name == "Temp mix.wav" && part.track == audioIndex && part.start < 7.9) halves.push_back(part);
        require(halves.size() == 2, "D05 two pieces");
        const auto left = *session.audioPart(halves[0].identity), right = *session.audioPart(halves[1].identity);
        require(std::abs(left.startSeconds + left.lengthSeconds - right.startSeconds) < 1.0e-9
                && std::abs(right.offsetSeconds - (left.offsetSeconds + left.lengthSeconds)) < 1.0e-9,
                "D05 the pieces keep their places in the file");
        require(session.moveParts({ halves[1].identity }, -audioIndex + indexOf(session, midiTrack), 0).wasOk()
                && audioParts(session).size() > 0, "D05 an audio part moves onto a MIDI track");
        require(session.undo(), "D05 undo the move");
        require(session.addFxTrack().wasOk(), "D05 an FX track");
        const auto fx = indexOf(session, session.selectedTrackIdentity());
        require(session.moveParts({ halves[1].identity }, fx - audioIndex, 0).failed(), "D05 an FX track refuses audio parts");
        require(session.importAudio({ reference }, session.trackIdentity(fx), 0).getErrorMessage() == "FX tracks don't hold audio parts.",
                "D05 dropping on an FX track is refused with its reason");
        require(session.copyPart(halves[0].identity).wasOk() && session.pastePart(indexOf(session, midiTrack), 30.0).wasOk()
                && session.isAudioPart(session.selectedArrangementParts().front()), "D05 copy and paste an audio part onto a MIDI track");
        const auto pasted = *session.audioPart(session.selectedArrangementParts().front());
        require(std::abs(pasted.lengthSeconds - left.lengthSeconds) < 1.0e-9 && std::abs(pasted.offsetSeconds - left.offsetSeconds) < 1.0e-9,
                "D05 the pasted part keeps its length and offset");
        require(session.duplicatePart(halves[0].identity).wasOk(), "D05 duplicate");
        const auto copy = session.selectedArrangementParts().front();
        require(session.partName(copy) == "Temp mix.wav copy" && std::abs(session.audioPart(copy)->startSeconds - (left.startSeconds + left.lengthSeconds)) < 1.0e-9,
                "D05 the duplicate follows the part in time");
        require(session.renamePart(copy, "Temp A").wasOk() && session.partName(copy) == "Temp A", "D05 rename an audio part");
        require(session.deleteParts({ copy }).wasOk() && !session.isAudioPart(copy), "D05 delete an audio part");

        // ---- Real-time lock through tempo and meter edits ----
        const auto lockedStart = session.audioPart(halves[0].identity)->startSeconds;
        const auto lockedOffset = session.audioPart(halves[0].identity)->offsetSeconds;
        double midiStart = -1;
        for (const auto& part : session.parts()) if (!part.audio) { midiStart = part.start; break; }
        require(session.setTempoPoints({ { 0, 90 } }, "Change tempo").wasOk(), "D05 change the tempo track");
        require(std::abs(session.audioPart(halves[0].identity)->startSeconds - lockedStart) < 1.0e-9
                && std::abs(session.audioPart(halves[0].identity)->offsetSeconds - lockedOffset) < 1.0e-9, "D05 an audio part keeps its time through a tempo change");
        double midiAfter = -2;
        for (const auto& part : session.parts()) if (!part.audio) { midiAfter = part.start; break; }
        require(std::abs(midiAfter - midiStart) < 1.0e-9, "D05 a MIDI part keeps its beat");
        require(session.setTempo(140).wasOk() && std::abs(session.audioPart(halves[0].identity)->startSeconds - lockedStart) < 1.0e-9,
                "D05 the BPM field keeps audio parts in time");
        require(session.setTimeSignature(4, 3, 4).wasOk() && std::abs(session.audioPart(halves[0].identity)->startSeconds - lockedStart) < 1.0e-9,
                "D05 a meter change keeps audio parts in time");
        require(session.undo() && session.undo() && session.undo()
                && std::abs(session.audioPart(halves[0].identity)->startSeconds - lockedStart) < 1.0e-9, "D05 undoing the tempo edits keeps it there");

        // ---- Missing media, then relink ----
        require(session.save(moved).wasOk(), "D05 save in place");
        const auto mixFile = moved.getChildFile("Audio/Temp mix.wav");
        const auto twoFile = moved.getChildFile("Audio/Temp mix 2.wav");
        require(mixFile.deleteFile() && twoFile.deleteFile(), "D05 delete two files from Audio/");
        ProjectSession reopened(directory.getChildFile("Missing"));
        require(reopened.open(moved).wasOk(), "D05 a project with missing audio opens");
        auto missing = reopened.missingAudio();
        require(missing.size() == 2 && missing[0].fileName.startsWith("Temp mix"), "D05 the missing files are listed once each");
        int missingParts = 0;
        for (const auto& part : audioParts(reopened)) if (part.missing) ++missingParts;
        require(missingParts >= 2, "D05 their parts stay in place, marked missing");
        const auto found = directory.getChildFile("Found");
        found.createDirectory();
        reference.copyFileTo(found.getChildFile("Temp mix.wav"));
        writeWave(found.getChildFile("Temp mix 2.wav"), 48000, 1, 0.1);
        const auto mixReference = std::find_if(missing.begin(), missing.end(), [](const auto& m) { return m.fileName == "Temp mix.wav"; })->reference;
        require(reopened.relinkMissingAudio(mixReference, found.getChildFile("Temp mix.wav")).wasOk(), "D05 relink starts");
        report = finish(reopened);
        require(report.relink && report.imported == 2 && report.message.startsWith("Relinked 2 files.")
                && report.message.contains("shorter than its part"), "D05 the other file is found by name; a shorter one is reported");
        require(reopened.missingAudio().empty() && found.getChildFile("Temp mix.wav").existsAsFile()
                && moved.getChildFile("Audio/Temp mix.wav").existsAsFile(), "D05 relinked files are copied into the project");

        // ---- An audio part pasted into another project takes its media with it (D111) ----
        {
            juce::ValueTree any;
            for (const auto& part : audioParts(reopened)) any = part.identity;
            require(reopened.copyPart(any).wasOk() && reopened.pastePart(0, 40.0).wasOk(), "D05 paste in the same project");
            require(reopened.newComposition().wasOk() && reopened.pastePart(0, 0).wasOk()
                    && audioParts(reopened).size() == 1 && reopened.missingAudio().empty(),
                    "D05/D111 a paste into another project brings its media");
        }

        // ---- Legacy flat document: opens, saves as a package with a -legacy backup ----
        const auto legacy = directory.getChildFile("Old.composer");
        {
            ProjectSession flat(directory.getChildFile("Legacy"));
            require(flat.newComposition().wasOk(), "D05 legacy fixture");
            require(flat.save(directory.getChildFile("Seed.composer")).wasOk(), "D05 seed package");
            require(directory.getChildFile("Seed.composer/Project.xml").copyFileTo(legacy), "D05 a flat legacy document");
        }
        {
            ProjectSession flat(directory.getChildFile("Legacy2"));
            require(flat.open(legacy).wasOk() && legacy.existsAsFile(), "D05 a legacy flat file opens");
            require(flat.save(legacy).wasOk() && legacy.isDirectory() && directory.getChildFile("Old.composer-legacy").existsAsFile()
                    && legacy.getChildFile("Project.xml").existsAsFile(), "D05 the first save makes a package and keeps the -legacy backup");
            ProjectSession again(directory.getChildFile("Legacy3"));
            require(again.open(legacy).wasOk() && again.trackNames() == flat.trackNames(), "D05 the migrated package reopens identically");
        }
        {
            // A save that cannot complete leaves the legacy document where it was.
            const auto locked = directory.getChildFile("Locked");
            locked.createDirectory();
            const auto old = locked.getChildFile("Old.composer");
            directory.getChildFile("Old.composer-legacy").copyFileTo(old);
            ProjectSession flat(directory.getChildFile("Legacy4"));
            require(flat.open(old).wasOk(), "D05 open a legacy file in a read-only folder");
            locked.setReadOnly(true);
            require(flat.save(old).failed() && old.existsAsFile() && !locked.getChildFile("Old.composer-legacy").exists(),
                    "D05 a failed package creation leaves the legacy file untouched");
            locked.setReadOnly(false);
        }
        std::cout << "PASS: D05 audio editing (package, import, conversion, refusals, trim, split, time lock, missing, relink, migration)\n";
    }
};
}
