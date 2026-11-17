#pragma once
// D100: an audio part on a MIDI track plays beside the instrument, level and latency aligned, and goes
// through the track inserts. Included after LatencyPlaybackChecks.h, whose fixtures it reuses.

namespace
{
// An impulse per note-on, reported and rendered `samples` late, like a sampler with look-ahead.
struct LatentImpulseInstrument : composer::HeldNoteInstrument
{
    explicit LatentImpulseInstrument(int latency = 0) : samples(latency) { setLatencySamples(samples); }
    void prepareToPlay(double rate, int block) override
    {
        delay.setMaximumDelayInSamples(std::max(4096, samples));
        delay.prepare({rate, static_cast<juce::uint32>(block), 2}); delay.reset(); delay.setDelay(static_cast<float>(samples));
    }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        audio.clear();
        for (const auto event : midi)
            if (event.getMessage().isNoteOn())
                for (int c = 0; c < audio.getNumChannels(); ++c) audio.setSample(c, event.samplePosition, 0.25f);
        for (int c = 0; c < audio.getNumChannels(); ++c)
            for (int i = 0; i < audio.getNumSamples(); ++i)
            {
                delay.pushSample(c, audio.getSample(c, i));
                audio.setSample(c, i, delay.popSample(c));
            }
    }
    int samples;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> delay {8192};
};

juce::File writeImpulseWave(const juce::File& file, double rate, double atSeconds, float level, double lengthSeconds)
{
    file.deleteFile();
    juce::AudioBuffer<float> audio(2, static_cast<int>(rate * lengthSeconds));
    audio.clear();
    for (int c = 0; c < 2; ++c) audio.setSample(c, static_cast<int>(rate * atSeconds), level);
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream(file.createOutputStream().release());
    std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(stream.get(), rate, 2, 24, {}, 0));
    check(writer != nullptr, "D100 impulse wave writer");
    stream.release();
    check(writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "D100 impulse wave written");
    return file;
}

struct RenderedPeak { int64_t at; float level; };

std::vector<RenderedPeak> renderPeaks(te::Edit& edit, double rate, int block, double seconds)
{
    edit.dispatchPendingUpdatesSynchronously();
    te::graph::PlayHead playHead;
    te::graph::PlayHeadState state {playHead};
    te::ProcessState process {state, edit.tempoSequence};
    te::CreateNodeParams params {process}; params.sampleRate = rate; params.blockSize = block;
    params.forRendering = true;
    te::graph::NodePlayer player;
    player.setNode(te::createNodeForEdit(edit, params), rate, block);
    check(player.getNode() != nullptr, "D100 edit graph allocated");
    playHead.playSyncedToRange({});
    choc::buffer::ChannelArrayBuffer<float> audio(2, block);
    te::MidiMessageArray midi;
    std::vector<RenderedPeak> peaks;
    for (int64_t position = 0; position < static_cast<int64_t>(rate * seconds); position += block)
    {
        audio.clear(); midi.clear();
        juce::Range<int64_t> range(position, position + block);
        playHead.setReferenceSampleRange(range);
        process.update(rate, range, te::ProcessState::UpdateContinuityFlags::yes);
        player.process({static_cast<choc::buffer::FrameCount>(block), range, {audio, midi}});
        auto buffer = te::graph::toAudioBuffer(audio.getView());
        for (int i = 0; i < block; ++i)
            if (std::abs(buffer.getSample(0, i)) > 0.01f) peaks.push_back({position + i, std::abs(buffer.getSample(0, i))});
    }
    return peaks;
}

void checkAudioPartBesideInstrument(double rate, int block, int instrumentLatency)
{
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D100Kinds-" + juce::Uuid().toString());
    composer::ProjectSession session(folder);
    auto& engine = *te::Engine::getEngines()[0];
    auto& edit = *engine.getActiveEdits().getEdits()[0];
    engine.getPluginManager().createPluginInstance = [instrumentLatency](const juce::PluginDescription& d, double, int, juce::String&)
        -> std::unique_ptr<juce::AudioPluginInstance>
    {
        if (d.isInstrument) return std::make_unique<LatentImpulseInstrument>(instrumentLatency);
        return std::make_unique<LatencyTestEffect>();
    };
    juce::PluginDescription synth, effect;
    LatentImpulseInstrument().fillInPluginDescription(synth);
    LatencyTestEffect().fillInPluginDescription(effect);
    const auto track = session.trackIdentity(0);
    check(composer::trackKind::isMidi(track), "D100 the first track is a MIDI track");
    check(session.loadInstrument(synth).wasOk(), "D100 instrument in the Plugin slot");
    std::vector<juce::ValueTree> added;
    check(session.addNotes({{1, 0.25, 60, 100}}, added).wasOk(), "D100 MIDI part note on beat 1");
    const auto noteSeconds = edit.tempoSequence.toTime(te::BeatPosition::fromBeats(1.0)).inSeconds();
    const double audioSeconds = noteSeconds / 2;
    const auto wave = writeImpulseWave(folder.getChildFile("impulse.wav"), rate, audioSeconds, 0.5f, noteSeconds * 2);
    auto* audioTrack = te::getAudioTracks(edit)[0];
    check(audioTrack->insertWaveClip("Reference", wave, {{te::TimePosition(), te::TimeDuration::fromSeconds(noteSeconds * 2)}, {}}, false)
        != nullptr, "D100 audio part on the MIDI track");
    const auto expectedGap = static_cast<int64_t>(std::llround((noteSeconds - audioSeconds) * rate));
    const auto verify = [&](const juce::String& stage)
    {
        const auto peaks = renderPeaks(edit, rate, block, noteSeconds * 2 + 0.2);
        const auto where = stage + " at " + juce::String(rate) + " Hz, block " + juce::String(block) + ", latency " + juce::String(instrumentLatency);
        check(peaks.size() == 2, ("D100 the audio part and the instrument both sound (" + where + "): "
            + juce::String(static_cast<int>(peaks.size())) + " impulses").toRawUTF8());
        check(peaks[1].at - peaks[0].at == expectedGap, ("D100 the audio part stays sample aligned with the instrument (" + where + ")").toRawUTF8());
        check(std::abs(peaks[0].level / peaks[1].level - 2.0f) < 1.0e-3f, ("D100 the audio part keeps its level beside the instrument (" + where + ")").toRawUTF8());
    };
    verify("Plugin slot only");
    check(session.loadEffect(effect, track).wasOk(), "D100 a delaying insert after the Plugin slot");
    verify("through the insert");
    check(session.setEffectBypassed(0, track, true).wasOk() && session.setEffectBypassed(0, track, false).wasOk(), "D100 insert bypass round trip");
    engine.getPluginManager().createPluginInstance = {};
}

// An instrument rack in the Plugin slot: the audio part bypasses it once, never doubled by the rack's own path.
void checkAudioPartBesideInstrumentRack(double rate, int block)
{
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D100Rack-" + juce::Uuid().toString());
    composer::ProjectSession session(folder);
    auto& engine = *te::Engine::getEngines()[0];
    auto& edit = *engine.getActiveEdits().getEdits()[0];
    const auto track = session.trackIdentity(0);
    const auto wave = writeImpulseWave(folder.getChildFile("impulse.wav"), rate, 0.25, 0.5f, 1.0);
    check(te::getAudioTracks(edit)[0]->insertWaveClip("Reference", wave, {{te::TimePosition(), te::TimeDuration::fromSeconds(1.0)}, {}}, false)
        != nullptr, "D100 audio part for the rack case");
    const auto plain = renderPeaks(edit, rate, block, 1.1);
    check(plain.size() == 1, "D100 the audio part plays on a MIDI track without an instrument");
    check(session.addInstrumentRack(track).wasOk(), "D100 an instrument rack in the Plugin slot");
    const auto racked = renderPeaks(edit, rate, block, 1.1);
    check(racked.size() == 1 && racked[0].at == plain[0].at && std::abs(racked[0].level - plain[0].level) < 1.0e-5f,
        "D100 the audio part bypasses the instrument rack once, at the same time and level");
}
}

void checkTrackKindPlayback()
{
    checkAudioPartBesideInstrumentRack(48000.0, 512);
    for (double rate : {44100.0, 48000.0})
        for (int block : {64, 512})
            for (int latency : {0, 300}) checkAudioPartBesideInstrument(rate, block, latency);
    std::cout << "D100 audio part beside the instrument, aligned and through inserts PASS: 2 rates x 2 blocks x 2 latencies\n";
}
