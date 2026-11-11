#include "ProjectSession.h"

// D65 Capture MIDI. Tracktion's per-input retrospective buffer holds what was played; this file
// decides which phrase to take and where it lands. Message thread only; nothing here is saved.
namespace composer
{
namespace te = tracktion;

std::optional<double> ProjectSession::captureStreamNow(te::MidiInputDevice* preferred) const
{
    // Buffered timestamps are wall clock plus the device's stream adjustment; read "now" the same way.
    const auto clock = [](te::MidiInputDevice& d) { return juce::Time::getMillisecondCounterHiRes() * 0.001 + d.getAdjustSecs(); };
    if (preferred) return clock(*preferred);
    if (!engine) return std::nullopt;
    for (auto& device : engine->getDeviceManager().getMidiInDevices())
        if (device && device->isEnabled()) return clock(*device);
    return std::nullopt;
}
std::shared_ptr<te::MidiInputDevice> ProjectSession::captureInput(const juce::ValueTree& target) const
{
    const auto id = midiInputID(target);
    return id.isEmpty() || !engine ? nullptr : engine->getDeviceManager().findMidiInputDeviceForID(id);
}
void ProjectSession::resetCapture()
{
    captureSegments.clear();
    captureConsumed.clear();
    captureCacheKey = {};
    captureCache.reset();
    captureLastSample = 0;
    captureNotBefore = captureStreamNow().value_or(0.0);
}
void ProjectSession::updateCaptureClock()
{
    if (!edit) return;
    const auto now = captureStreamNow();
    if (!now) return;
    if (isRecording())
    {
        // A take owns what is played during it; Capture never offers it again.
        captureNotBefore = *now;
        captureSegments.clear();
        captureLastSample = *now;
        return;
    }
    capture::Segment segment;
    // shortcut: a change is seen at the next 30 Hz sample, so the boundary is up to one tick early.
    segment.start = captureLastSample > 0 ? captureLastSample : *now;
    auto& transport = edit->getTransport();
    if (auto* context = transport.getCurrentPlaybackContext(); context && isPlaying() && context->isPlaybackGraphAllocated())
    {
        segment.playing = true;
        // As Tracktion's recording does: what was heard is late by the graph latency.
        const double latency = context->getLatencySamples() / std::max(1.0, engine->getDeviceManager().getSampleRate());
        segment.offset = context->globalStreamTimeToEditTimeUnlooped(*now).inSeconds() - *now - latency;
        segment.looping = transport.looping;
        const auto loop = transport.getLoopRange();
        segment.loopStart = loop.getStart().inSeconds();
        segment.loopEnd = loop.getEnd().inSeconds();
    }
    if (captureSegments.empty() || !captureSegments.back().sameMapping(segment)) captureSegments.push_back(segment);
    captureLastSample = *now;
    while (captureSegments.size() > 1 && captureSegments[1].start < *now - capture::windowSeconds)
        captureSegments.erase(captureSegments.begin());
}
std::optional<capture::Phrase> ProjectSession::computeCapture(te::MidiInputDevice& device, double now)
{
    auto messages = te::composerRetrospectiveMessages(device);
    if (const double adjust = device.getManualAdjustmentMs() * 0.001; adjust != 0.0)
        for (auto& m : messages) m.addToTimeStamp(adjust);
    const auto consumed = captureConsumed.find(device.getDeviceID());
    const double notBefore = std::max(captureNotBefore, consumed != captureConsumed.end() ? consumed->second : 0.0);
    return capture::select(messages, captureSegments, notBefore, now, edit->getTransport().getPosition().inSeconds());
}
const std::optional<capture::Phrase>& ProjectSession::pendingCapture()
{
    const auto target = recordingTarget();
    auto* track = resolveTrack(target);
    auto device = captureInput(target);
    const auto now = device ? captureStreamNow(device.get()) : std::nullopt;
    if (!edit || isRecording() || !track || !trackRole::acceptsClips(trackRole::read(track->state)) || !device || !now)
    {
        captureCacheKey = {};
        captureCache.reset();
        return captureCache;
    }
    const auto summary = te::composerRetrospectiveSummary(*device);
    const auto consumed = captureConsumed.find(device->getDeviceID());
    // Whole seconds keep held notes and the 60 s window current without copying the buffer every tick.
    // The playhead only places a phrase played while stopped, so it joins the key only when stopped: each copy
    // holds the buffer's lock, and the MIDI thread drops incoming messages it cannot try-lock.
    auto& transport = edit->getTransport();
    const auto key = target.getProperty(te::IDs::id).toString() + "|" + device->getDeviceID() + "|"
        + juce::String(summary.size) + "|" + juce::String(summary.last, 6) + "|" + juce::String(captureNotBefore, 6) + "|"
        + juce::String(consumed != captureConsumed.end() ? consumed->second : 0.0, 6) + "|"
        + juce::String(captureSegments.size()) + "|" + juce::String((int) *now) + "|"
        + (transport.isPlaying() ? juce::String("playing") : juce::String(transport.getPosition().inSeconds(), 6));
    if (key != captureCacheKey)
    {
        captureCacheKey = key;
        captureCache = computeCapture(*device, *now);
    }
    return captureCache;
}
juce::Result ProjectSession::captureMidi()
{
    if (isRecording()) return juce::Result::fail("Stop recording before capturing MIDI.");
    const auto target = recordingTarget();
    auto* track = resolveTrack(target);
    if (!track || !trackRole::acceptsClips(trackRole::read(track->state)))
        return juce::Result::fail("Choose a hybrid MIDI track to capture into.");
    if (midiInputID(target).isEmpty()) return juce::Result::fail("Choose a MIDI input for the record track.");
    auto device = captureInput(target);
    if (!device) return juce::Result::fail("MIDI input disconnected. Choose an available input.");
    updateCaptureClock();
    const auto now = captureStreamNow(device.get());
    auto phrase = now ? computeCapture(*device, *now) : std::nullopt;
    if (!phrase) return juce::Result::fail("Nothing to capture. Play a phrase on the record track's MIDI input first.");
    const te::TimeRange range { te::TimePosition::fromSeconds(phrase->editStart), te::TimePosition::fromSeconds(phrase->editEnd) };
    edit->getUndoManager().beginNewTransaction("Capture MIDI");
    // As Record (D15, D66): Merge joins an overlapping part, else a new part; Replace and New take place the
    // phrase as a recording in that mode does, the phrase being the recorded range.
    const auto mode = effectiveRecordMode(track->state);
    std::vector<juce::ValueTree> before;
    for (auto* item : track->getClips()) before.push_back(item->state);
    device->addMidiAsTransaction(*edit, track->itemID, nullptr, std::move(phrase->sequence), range,
                                 mode == takes::Mode::merge ? te::MidiInputDevice::MergeMode::always
                                                            : te::MidiInputDevice::MergeMode::never,
                                 device->getChannelToUse());
    if (mode != takes::Mode::merge) applyRecordMode(*track, mode, before, std::nullopt);
    edit->getUndoManager().beginNewTransaction();
    captureConsumed[device->getDeviceID()] = *now;
    captureCacheKey = {};
    captureCache.reset();
    modified = true;
    // As after a take: the part is selected when the target is the selected track.
    if (activeTrack == track->state)
        for (auto* item : track->getClips())
            if (auto* midi = dynamic_cast<te::MidiClip*>(item); midi && midi->getPosition().time.contains(range.getStart()))
                selectPart(midi->state);
    edit->dispatchPendingUpdatesSynchronously();
    return juce::Result::ok();
}
}
