#include "ProjectSession.h"
#include "AudioRecordQueue.h"
#include "ProjectPackage.h"
#include "TrackRouting.h"

// D106 audio recording to disk. Tracktion records each armed audio track's input through its wave input
// instance; its blocks go through composer::recording::Queue (capture separate from disk writing, see
// Source/AudioRecordQueue.h). This file prepares a take, places its parts at Stop (package reference, name,
// punch, the last complete loop pass, muted covered pieces of older parts), shows its live waveform and
// turns a disk stop into a notice. Message thread only.
namespace composer
{
namespace te = tracktion;

namespace
{
constexpr double epsilon = 1.0e-6;

juce::String legalStem(const juce::String& name)
{
    auto stem = juce::File::createLegalFileName(name.replaceCharacters("/\\:", "---").trim());
    return stem.isEmpty() ? juce::String("Audio") : stem;
}
juce::String clock(double seconds)
{
    const auto whole = static_cast<int>(seconds);
    return juce::String::formatted("%d:%02d:%06.3f", whole / 3600, (whole / 60) % 60, seconds - (whole / 60) * 60);
}
}

bool ProjectSession::canRecord() const
{
    if (isRecording()) return false;
    if (chordLaneArmed() || !armedAudioTracks().empty()) return true;
    const auto target = recordingTarget();
    if (!target.isValid()) return false;
    if (trackKind::isAudio(target)) return true;
    const auto id = midiInputID(target);
    for (const auto& device : midiInputs()) if (device.identifier == id && id.isNotEmpty()) return true;
    return false;
}

juce::Result ProjectSession::checkAudioTargets(const std::vector<juce::ValueTree>& targets) const
{
    const auto available = targets.empty() ? std::vector<juce::MidiDeviceInfo>() : audioInputs();
    for (const auto& target : targets)
    {
        auto* track = resolveTrack(target);
        if (!track) return juce::Result::fail("A track to record no longer exists.");
        const auto id = track->state["composerAudioInput"].toString();
        if (id.isEmpty()) return juce::Result::fail(track->getName() + ": choose an audio input. Nothing was recorded.");
        if (std::none_of(available.begin(), available.end(), [&](const auto& d) { return d.identifier == id; }))
            return juce::Result::fail(track->getName() + ": input " + track->state["composerAudioInputName"].toString()
                + " unavailable. Choose an audio input or disarm the track. Nothing was recorded.");
    }
    return juce::Result::ok();
}

void ProjectSession::prepareAudioTake(const std::vector<juce::ValueTree>& targets)
{
    recordingAudioTracks = targets;
    audioClipsBeforeTake.clear();
    recordingThumbnails.clear();
    lastAudioTakeParts.clear();
    audioTakeLoop.reset();
    if (targets.empty()) return;
    for (const auto& target : targets)
    {
        std::vector<juce::ValueTree> before;
        if (auto* track = resolveTrack(target))
            for (auto* item : track->getClips()) before.push_back(item->state);
        audioClipsBeforeTake.push_back(std::move(before));
    }
    if (loopEnabled)
    {
        const auto loop = loopRangeInBeats();
        audioTakeLoop = locator::Range { loop.startBeats, loop.endBeats };
    }
    // WAV 24-bit, overlaying (Stop places the part over older ones): machine settings of each input device.
    auto& devices = engine->getDeviceManager();
    const auto wav = engine->getAudioFileFormatManager().getWavFormat()->getFormatName();
    for (int i = 0; i < devices.getNumWaveInDevices(); ++i)
        if (auto* wave = devices.getWaveInDevice(i))
        {
            if (wave->getOutputFormat() != wav) wave->setOutputFormat(wav);
            wave->setBitDepth(24);
            if (wave->getMergeMode() != te::WaveInputDevice::getMergeModes()[0]) wave->setMergeMode(te::WaveInputDevice::getMergeModes()[0]);
        }
    auto& queue = recording::Queue::instance();
    queue.reserve(static_cast<int>(targets.size()), devices.getSampleRate(), devices.getBlockSize());
    queue.beginTake();
    audioTakeDevice = deviceFingerprint();
}

juce::String ProjectSession::deviceFingerprint() const
{
    auto& manager = engine->getDeviceManager().deviceManager;
    auto* device = manager.getCurrentAudioDevice();
    if (!device || !device->isOpen()) return "closed";
    return manager.getCurrentAudioDeviceType() + "|" + device->getName() + "|" + juce::String(device->getCurrentSampleRate())
        + "|" + juce::String(device->getCurrentBufferSizeSamples()) + "|" + device->getActiveInputChannels().toString(2);
}

juce::File ProjectSession::newRecordingFile(te::Track& track, const juce::String& extension) const
{
    const auto folder = mediaRoot().getChildFile(projectPackage::audioFolder);
    if (!folder.createDirectory()) return {};
    const auto stem = legalStem(track.getName());
    for (int n = 1;; ++n)
        if (const auto file = folder.getChildFile(stem + " " + juce::String(n) + extension); !file.exists()) return file;
}

std::vector<juce::ValueTree> ProjectSession::finishAudioTake()
{
    auto& history = edit->getUndoManager();
    const auto audio = mediaRoot().getChildFile(projectPackage::audioFolder);
    const auto reference = [&](const juce::File& file)
    { return file.isAChildOf(audio) ? projectPackage::reference(file.getFileName()) : file.getFullPathName(); };
    std::vector<juce::ValueTree> placed;
    for (size_t i = 0; i < recordingAudioTracks.size(); ++i)
    {
        auto* track = resolveTrack(recordingAudioTracks[i]);
        if (!track) continue;
        const auto& before = i < audioClipsBeforeTake.size() ? audioClipsBeforeTake[i] : std::vector<juce::ValueTree>();
        std::vector<te::WaveAudioClip*> fresh, older;
        for (auto* item : track->getClips())
            if (auto* wave = dynamic_cast<te::WaveAudioClip*>(item))
                (std::find(before.begin(), before.end(), wave->state) == before.end() ? fresh : older).push_back(wave);
        std::vector<te::WaveAudioClip*> kept;
        for (auto* wave : fresh)
        {
            auto file = wave->getSourceFileReference().getFile();
            // A loop take: Tracktion cut each pass into its own file and listed them as takes. The part plays
            // the last complete pass; the other passes stay in Audio/ for takes (D76).
            if (const auto takesTree = wave->state.getChildWithName(te::IDs::TAKES); takesTree.isValid())
            {
                std::vector<juce::File> passes { file };
                for (auto take : takesTree)
                {
                    const auto pass = te::SourceFileReference(*edit, take, te::IDs::source).getFile();
                    if (pass != juce::File() && std::find(passes.begin(), passes.end(), pass) == passes.end()) passes.push_back(pass);
                }
                if (audioTakeLoop)
                {
                    const auto loopSeconds = (edit->tempoSequence.toTime(te::BeatPosition::fromBeats(audioTakeLoop->end))
                        - edit->tempoSequence.toTime(te::BeatPosition::fromBeats(audioTakeLoop->start))).inSeconds();
                    for (const auto& pass : passes)
                        if (te::AudioFile(*engine, pass).getLength() >= loopSeconds - 0.01) file = pass;
                }
                wave->state.removeChild(takesTree, &history);
            }
            wave->state.setProperty(te::IDs::source, reference(file), &history);
            wave->sourceMediaChanged();
            wave->setName(file.getFileNameWithoutExtension());
            // D90: only the punch range is kept, as for a MIDI take.
            if (takePunch)
            {
                const auto from = edit->tempoSequence.toTime(te::BeatPosition::fromBeats(takePunch->start));
                const auto to = edit->tempoSequence.toTime(te::BeatPosition::fromBeats(takePunch->end));
                const auto range = wave->getPosition().time;
                const auto start = std::max(range.getStart(), from), end = std::min(range.getEnd(), to);
                if ((end - start).inSeconds() <= 1.0e-3) { wave->removeFromParent(); continue; }
                if (start > range.getStart()) wave->setStart(start, true, false);
                if (end < range.getEnd()) wave->setEnd(end, true);
            }
            kept.push_back(wave);
        }
        // The new part is on top: in the stretch of every older part it covers, the older part is split at the
        // new part's edges and the covered piece muted (kept in place, never deleted).
        for (auto* wave : kept)
        {
            const auto range = wave->getPosition().time;
            for (auto* old : older)
            {
                if (old->isMuted()) continue;
                auto oldRange = old->getPosition().time;
                if (oldRange.getEnd().inSeconds() <= range.getStart().inSeconds() + epsilon
                    || oldRange.getStart().inSeconds() >= range.getEnd().inSeconds() - epsilon) continue;
                te::Clip* covered = old;
                if (oldRange.getStart().inSeconds() < range.getStart().inSeconds() - epsilon)
                    covered = track->splitClip(*old, range.getStart());
                if (covered && covered->getPosition().getEnd().inSeconds() > range.getEnd().inSeconds() + epsilon)
                {
                    auto* after = dynamic_cast<te::WaveAudioClip*>(track->splitClip(*covered, range.getEnd()));
                    if (after) older.push_back(after);
                }
                if (covered) covered->setMuted(true);
            }
            placed.push_back(wave->state);
        }
    }
    if (!placed.empty()) reconcileCrossfades();
    recording::Queue::instance().endTake();
    recordingAudioTracks.clear();
    audioClipsBeforeTake.clear();
    recordingThumbnails.clear();
    audioTakeLoop.reset();
    lastAudioTakeParts = placed;
    return placed;
}

std::vector<ProjectSession::AudioRecordingPreview> ProjectSession::audioRecordingPreviews() const
{
    std::vector<AudioRecordingPreview> result;
    if (recordingAudioTracks.empty() || !isRecording()) return result;
    const auto tracks = channelTracks(*edit);
    const auto now = positionInBeats();
    for (const auto& target : recordingAudioTracks)
    {
        const auto index = std::find_if(tracks.begin(), tracks.end(), [&](auto* t) { return t->state == target; });
        if (index == tracks.end()) continue;
        auto* track = *index;
        juce::File file;
        for (auto* input : edit->getAllInputDevices())
            if (input->owner.getDeviceType() == te::InputDevice::waveDevice)
                if (const auto recorded = input->getRecordingFile(track->itemID); recorded != juce::File()) file = recorded;
        if (file == juce::File()) continue;
        auto& thumbnail = recordingThumbnails[file.getFullPathName()];
        if (thumbnail == nullptr) thumbnail = engine->getRecordingThumbnailManager().getThumbnailFor(file);
        if (thumbnail == nullptr || thumbnail->thumb == nullptr) continue;
        const auto startBeat = edit->tempoSequence.toBeats(thumbnail->punchInTime).inBeats();
        // The file time at the pass's first beat comes from the transport, never from the file's written length,
        // which grows a disk block at a time: the waveform stays put while it grows. A loop take's file runs on
        // across passes; the pass is the one whose start best matches what has been written.
        auto passBeat = startBeat;
        double passFile = 0;
        if (audioTakeLoop && now >= audioTakeLoop->start)
        {
            const auto first = secondsAtBeat(audioTakeLoop->end) - secondsAtBeat(startBeat);
            const auto loop = secondsAtBeat(audioTakeLoop->end) - secondsAtBeat(audioTakeLoop->start);
            const auto written = thumbnail->thumb->getTotalLength();
            const auto inPass = secondsAtBeat(now) - secondsAtBeat(audioTakeLoop->start);
            // Pass 0 runs from the record start to the loop end; pass k >= 1 starts at first + (k - 1) * loop.
            const auto pass = loop > 0 && first > 0 ? std::round((written - inPass - first) / loop) + 1.0 : 0.0;
            if (pass >= 1.0)
            {
                passBeat = audioTakeLoop->start;
                passFile = first + (pass - 1.0) * loop;
            }
        }
        // D90: with punch on, only what the take keeps is drawn; the file still runs from the record start.
        auto from = passBeat, to = now;
        if (takePunch) { from = std::max(from, takePunch->start); to = std::min(to, takePunch->end); }
        if (to - from <= 0) continue; // the count-in or the lead-in before punch in
        AudioRecordingPreview preview;
        preview.part = { track->state, file.getFileNameWithoutExtension(), static_cast<int>(index - tracks.begin()), from, to - from, true };
        preview.fileStart = passFile + secondsAtBeat(from) - secondsAtBeat(passBeat);
        preview.thumbnail = thumbnail;
        preview.channels = std::max(1, thumbnail->thumb->getNumChannels());
        result.push_back(std::move(preview));
    }
    return result;
}

std::optional<ProjectSession::AudioRecordingStop> ProjectSession::checkAudioRecording()
{
    if (recordingAudioTracks.empty() || !isRecording()) return {};
    const auto reason = recording::Queue::instance().stopReason();
    if (reason == recording::Stop::none) return {};
    const auto midi = recordingTrack;
    const auto midiName = midi.isValid() ? trackName(midi) : juce::String();
    stop();
    AudioRecordingStop notice;
    double endBeat = recordingStartBeat;
    for (const auto& identity : lastAudioTakeParts)
        if (auto* wave = findAudioPart(identity))
        {
            const auto range = wave->getPosition().time;
            const auto from = edit->tempoSequence.toBarsAndBeats(range.getStart()).bars + 1;
            const auto to = edit->tempoSequence.toBarsAndBeats(range.getEnd()).bars + 1;
            endBeat = std::max(endBeat, edit->tempoSequence.toBeats(range.getEnd()).inBeats());
            notice.rows.push_back({ wave->getClipTrack()->getName(),
                projectPackage::resolve(mediaRoot(), wave->state[te::IDs::source].toString()).getFileName(),
                clock(range.getLength().inSeconds()) + juce::String::fromUTF8(" · bars ") + juce::String(from)
                    + juce::String::fromUTF8(" – ") + juce::String(to) });
        }
    const auto bar = edit->tempoSequence.toBarsAndBeats(edit->tempoSequence.toTime(te::BeatPosition::fromBeats(endBeat))).bars + 1;
    if (midi.isValid()) notice.rows.push_back({ midiName, "MIDI", "every note up to bar " + juce::String(bar) });
    notice.heading = "Recording stopped at bar " + juce::String(bar);
    notice.cause = reason == recording::Stop::diskFull ? "The disk is full. Audio up to there was kept."
                 : reason == recording::Stop::writeFailed ? "Writing to the disk failed. Audio up to there was kept."
                 : "The disk could not keep up. Audio up to there was kept.";
    return notice;
}

bool ProjectSession::partMuted(const juce::ValueTree& identity) const
{
    auto* part = findAnyPart(identity);
    return part && part->isMuted();
}

juce::Result ProjectSession::setPartsMuted(const std::vector<juce::ValueTree>& identities, bool muted)
{
    if (isRecording()) return juce::Result::fail("Stop recording before muting parts.");
    std::vector<te::Clip*> parts;
    for (const auto& identity : identities)
        if (auto* part = findAnyPart(identity); part && part->isMuted() != muted) parts.push_back(part);
    if (parts.empty()) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction(muted ? "Mute parts" : "Unmute parts");
    for (auto* part : parts) part->setMuted(muted);
    reconcileCrossfades(); // an unmuted part overlaps again; a muted one no longer does
    modified = true;
    return juce::Result::ok();
}
}
