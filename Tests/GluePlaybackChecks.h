#pragma once
// D79: glue. MIDI parts join with their notes, controllers, gaps, region automation and one undo step. Audio parts,
// and MIDI with audio, are rendered: the glued part must play what the originals played through the same channel
// (insert, fader), so a render of the track before and after differs by rounding only, which also proves the
// channel is not in the file (it would be heard twice). Cancelling leaves no history and no file. Included after
// GainCurvePlaybackChecks.h and TrackKindPlaybackChecks.h, whose render, tone, import and instrument helpers it reuses.
#include "ProjectPackage.h"

namespace
{
// The largest sample difference between two renders, relative to the reference's peak, in dB.
double residualDb(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from, int to)
{
    float worst = 0, peak = 0;
    for (int c = 0; c < 2; ++c)
        for (int i = std::max(0, from); i < std::min({ to, a.getNumSamples(), b.getNumSamples() }); ++i)
        {
            worst = std::max(worst, std::abs(a.getSample(c, i) - b.getSample(c, i)));
            peak = std::max(peak, std::abs(a.getSample(c, i)));
        }
    if (peak <= 0) return -200;
    return worst <= 0 ? -200.0 : 20.0 * std::log10(worst / peak);
}
std::vector<juce::ValueTree> partsOn(composer::ProjectSession& session, int track)
{
    std::vector<juce::ValueTree> result;
    for (const auto& p : session.parts()) if (p.track == track) result.push_back(p.identity);
    return result;
}
std::vector<std::pair<double, int>> projectNotes(te::Edit& edit)
{
    std::vector<std::pair<double, int>> notes;
    for (auto* track : te::getAudioTracks(edit))
        for (auto* item : track->getClips())
            if (auto* midi = dynamic_cast<te::MidiClip*>(item))
                for (auto* note : midi->getSequence().getNotes())
                {
                    const auto beat = midi->getContentStartBeat().inBeats() + note->getStartBeat().inBeats();
                    const auto start = midi->getStartBeat().inBeats(), end = midi->getEndBeat().inBeats();
                    if (beat >= start - 1.0e-6 && beat < end - 1.0e-6) notes.push_back({ std::round(beat * 960.0) / 960.0, note->getNoteNumber() });
                }
    std::sort(notes.begin(), notes.end());
    return notes;
}

void checkMidiGlue(const juce::File& folder)
{
    composer::ProjectSession session(folder.getChildFile("GlueMidi"));
    auto& edit = *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
    for (const auto& p : partsOn(session, 0)) check(session.deleteParts({ p }).wasOk(), "D79 a clean MIDI track");
    check(session.addParts({ { 0, 0, 4 }, { 0, 4, 4 }, { 0, 12, 4 } }).wasOk(), "D79 three MIDI parts, a gap before the last");
    auto parts = partsOn(session, 0);
    check(parts.size() == 3, "D79 three parts");
    std::vector<juce::ValueTree> added;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        check(session.selectPart(parts[i]), "D79 select a part");
        check(session.addNotes({ { 1.0, 0.5, 60 + static_cast<int>(i), 100 }, { 3.5, 0.25, 67, 90 } }, added).wasOk(), "D79 notes in each part");
    }
    // An overlapping note at the same pitch and beat stays (no merge of duplicates).
    check(session.selectPart(parts[1]) && session.addNotes({ { 1.0, 0.5, 61, 80 } }, added).wasOk(), "D79 a duplicate note");
    const juce::String volume { "channel/volume" };
    check(session.setRegionAutomationPoints(parts[2], volume, { { 1.0, 0.2, 0 }, { 3.0, 0.8, 0 } }).wasOk(), "D79 region automation on the last part");
    const auto before = projectNotes(edit);
    check(session.glueParts({ parts[0], parts[2] }).wasOk(), "D79 glue the first and last MIDI parts");
    auto now = partsOn(session, 0);
    check(now.size() == 2, "D79 the middle part, not glued, stays");
    check(session.undoDescription() == "Glue", "D79 one undo step named Glue");
    const auto glued = std::find_if(now.begin(), now.end(), [&](const auto& p) { return p == parts[0]; });
    check(glued != now.end(), "D79 the first part is the glued one (its name, colour and routing)");
    check(projectNotes(edit) == before, "D79 every note keeps its project time, overlaps included");
    const auto points = session.regionAutomationPoints(*glued, volume);
    check(points.size() == 2 && std::abs(points[0].beat - 13.0) < 1.0e-6 && std::abs(points[1].beat - 15.0) < 1.0e-6,
          "D79 the region automation moves into the glued part at its project time");
    check(session.undo() && partsOn(session, 0).size() == 3 && projectNotes(edit) == before
          && session.regionAutomationPoints(parts[2], volume).size() == 2, "D79 one undo restores the three parts");
    check(session.glueParts({ parts[0], parts[1], parts[2] }).wasOk() && partsOn(session, 0).size() == 1
          && projectNotes(edit) == before, "D79 glue all three, the gap included");
    const auto listed = session.parts();
    const auto all = *std::find_if(listed.begin(), listed.end(), [](const auto& p) { return p.track == 0; });
    check(std::abs(all.start) < 1.0e-6 && std::abs(all.length - 16.0) < 1.0e-6,
          ("D79 the glued part spans first start to last end: " + juce::String(all.start) + " + " + juce::String(all.length)).toRawUTF8());
    // A single part glues to nothing: no history.
    const auto steps = session.undoDescription();
    check(session.glueParts({ all.identity }).wasOk() && session.undoDescription() == steps, "D79 one part: nothing, no history");
    std::cout << "D79 MIDI glue PASS\n";
}

void checkAudioGlue(const juce::File& folder)
{
    composer::ProjectSession session(folder.getChildFile("GlueAudio"));
    auto& engine = *te::Engine::getEngines()[0];
    auto& edit = *engine.getActiveEdits().getEdits()[0];
    const auto device = engine.getDeviceManager().getSampleRate();
    const double rate = device > 0 ? device : 48000.0;
    check(session.addAudioTrack().wasOk(), "D79 an audio track");
    const auto track = session.selectedTrackIdentity();
    check(session.importAudio({ writeToneWave(folder.getChildFile("tone.wav"), rate, 4.0, 220, 0.3f) }, track, 0).wasOk(), "D79 import a tone");
    finishImport(session);
    const auto whole = onlyAudioPart(session);
    const auto beats = edit.tempoSequence.toBeats(te::TimePosition::fromSeconds(1.0)).inBeats();
    check(session.splitParts({ whole }, { beats, 2 * beats }, true).wasOk(), "D79 three audio pieces");
    std::vector<juce::ValueTree> pieces;
    for (const auto& p : session.parts()) if (p.audio) pieces.push_back(p.identity);
    check(pieces.size() == 3, "D79 three audio parts");
    // Each piece plays differently: gain, a gain curve, fades, a crossfade-free gap and a reversed piece.
    check(session.setAudioPartGains({ { pieces[0], -6.0 }, { pieces[2], 3.0 } }).wasOk(), "D79 part gains");
    check(session.setAudioFade(pieces[0], true, 0.2).wasOk() && session.setAudioFade(pieces[2], false, 0.3).wasOk(), "D79 fades");
    check(session.setGainCurve(pieces[1], { { 1.2, 0.0, 0.0 }, { 1.8, -12.0, 0.0 } }).wasOk(), "D79 a gain curve");
    const auto listed = session.parts();
    const auto audioRow = std::find_if(listed.begin(), listed.end(), [](const auto& p) { return p.audio; })->track;
    check(session.movePart(pieces[2], audioRow, edit.tempoSequence.toBeats(te::TimePosition::fromSeconds(2.5)).inBeats()).wasOk(),
          "D79 a gap before the last piece");
    // The channel: an insert that delays and a fader at -6 dB. Both stay out of the file.
    juce::PluginDescription effect;
    LatencyTestEffect().fillInPluginDescription(effect);
    engine.getPluginManager().createPluginInstance = [](const juce::PluginDescription&, double, int, juce::String&)
        -> std::unique_ptr<juce::AudioPluginInstance> { return std::make_unique<LatencyTestEffect>(); };
    check(session.loadEffect(effect, track).wasOk(), "D79 an insert");
    check(session.setTrackGainDb(track, -6.0).wasOk(), "D79 the fader at -6 dB");
    session.syncGainStages();
    const auto seconds = 4.5;
    const auto reference = renderBuffer(edit, rate, 512, seconds);

    // Cancel: no file, no history.
    const auto steps = session.undoDescription();
    const auto audioFolder = session.mediaRoot().getChildFile(composer::projectPackage::audioFolder);
    const auto filesBefore = audioFolder.findChildFiles(juce::File::findFiles, false, "*Glue*.wav").size();
    check(session.glueParts(pieces, [](float) { return false; }).failed(), "D79 a cancelled glue fails");
    check(session.undoDescription() == steps && session.parts().size() >= 3, ("D79 cancel leaves no history and the parts: '" + steps + "' -> '"
          + session.undoDescription() + "', " + juce::String(static_cast<int>(session.parts().size())) + " parts").toRawUTF8());
    check(audioFolder.findChildFiles(juce::File::findFiles, false, "*Glue*.wav").size() == filesBefore, "D79 cancel leaves no file");

    float last = -1;
    bool rising = true;
    check(session.glueParts(pieces, [&](float p) { rising = rising && p >= last - 1.0e-6f; last = p; return true; }).wasOk(), "D79 glue the audio parts");
    check(rising && last >= 0, "D79 progress is reported and never goes back");
    std::vector<juce::ValueTree> after;
    for (const auto& p : session.parts()) if (p.audio) after.push_back(p.identity);
    check(after.size() == 1 && session.undoDescription() == "Glue", ("D79 one audio part, one undo step: " + juce::String(static_cast<int>(after.size()))
          + " parts, " + session.undoDescription()).toRawUTF8());
    const auto view = session.audioPart(after.front());
    check(view && std::abs(view->gainDb) < 1.0e-6 && view->fadeInSeconds == 0 && view->fadeOutSeconds == 0, "D79 the new part is neutral");
    check(audioFolder.findChildFiles(juce::File::findFiles, false, "*Glue.wav").size() == filesBefore + 1, "D79 one Glue file in the project's Audio folder");
    session.syncGainStages();
    const auto glued = renderBuffer(edit, rate, 512, seconds);
    const auto residual = residualDb(reference, glued, 0, static_cast<int>(rate * seconds));
    check(residual < -90.0, ("D79 the glued audio plays what the parts played (residual " + juce::String(residual, 1) + " dB)").toRawUTF8());
    check(session.undo(), "D79 undo the glue");
    std::vector<juce::ValueTree> restored;
    for (const auto& p : session.parts()) if (p.audio) restored.push_back(p.identity);
    check(restored.size() == 3, "D79 undo restores the three parts");
    session.syncGainStages();
    check(residualDb(reference, renderBuffer(edit, rate, 512, seconds), 0, static_cast<int>(rate * seconds)) < -120.0, "D79 and they play as before");
    // A crossfade with a part outside the glue stays a fade on the new part's edge, so the overlap still crossfades.
    check(session.movePart(restored[2], audioRow, edit.tempoSequence.toBeats(te::TimePosition::fromSeconds(1.8)).inBeats()).wasOk(),
          "D79 the last piece overlaps the second");
    const auto crossfade = session.audioPart(restored[1])->fadeOutSeconds;
    check(crossfade > 0.1, "D79 the overlap crossfades");
    session.syncGainStages();
    const auto crossed = renderBuffer(edit, rate, 512, seconds);
    check(session.glueParts({ restored[0], restored[1] }).wasOk(), "D79 glue the two pieces before the overlap");
    std::optional<composer::ProjectSession::AudioPartView> edge;
    for (const auto& p : session.parts())
        if (p.audio && p.identity != restored[2]) edge = session.audioPart(p.identity);
    check(edge && std::abs(edge->fadeOutSeconds - crossfade) < 1.0e-6 && edge->fadeInSeconds == 0,
          ("D79 the outer crossfade stays a fade on the glued part, the first part's fade in is in the file: in "
           + juce::String(edge ? edge->fadeInSeconds : -1) + ", out " + juce::String(edge ? edge->fadeOutSeconds : -1) + " of " + juce::String(crossfade)).toRawUTF8());
    session.syncGainStages();
    const auto crossedResidual = residualDb(crossed, renderBuffer(edit, rate, 512, seconds), 0, static_cast<int>(rate * seconds));
    check(crossedResidual < -90.0, ("D79 the crossfade plays as before (residual " + juce::String(crossedResidual, 1) + " dB)").toRawUTF8());
    engine.getPluginManager().createPluginInstance = {};
    std::cout << "D79 audio glue PASS (residual " << residual << " dB, crossfade " << crossedResidual << " dB)\n";
}

// MIDI and audio on a MIDI track: the instrument (with latency) and the audio part become one audio part.
void checkHybridGlue(const juce::File& folder, int latency)
{
    composer::ProjectSession session(folder.getChildFile("GlueHybrid" + juce::String(latency)));
    auto& engine = *te::Engine::getEngines()[0];
    auto& edit = *engine.getActiveEdits().getEdits()[0];
    const auto device = engine.getDeviceManager().getSampleRate();
    const double rate = device > 0 ? device : 48000.0;
    engine.getPluginManager().createPluginInstance = [latency](const juce::PluginDescription& d, double, int, juce::String&)
        -> std::unique_ptr<juce::AudioPluginInstance>
    {
        if (d.isInstrument) return std::make_unique<LatentImpulseInstrument>(latency);
        return std::make_unique<LatencyTestEffect>();
    };
    juce::PluginDescription synth, effect;
    LatentImpulseInstrument().fillInPluginDescription(synth);
    LatencyTestEffect().fillInPluginDescription(effect);
    const auto track = session.trackIdentity(0);
    for (const auto& p : partsOn(session, 0)) check(session.deleteParts({ p }).wasOk(), "D79 a clean hybrid track");
    check(session.addParts({ { 0, 0, 4 } }).wasOk(), "D79 a MIDI part");
    std::vector<juce::ValueTree> added;
    check(session.selectPart(partsOn(session, 0).front()) && session.addNotes({ { 1, 0.25, 60, 100 }, { 3.75, 0.25, 62, 100 } }, added).wasOk(),
          "D79 two notes, the last right before the part ends");
    // No instrument yet: refused, no history.
    const auto start = edit.tempoSequence.toTime(te::BeatPosition::fromBeats(4.0)).inSeconds();
    const auto wave = writeImpulseWave(folder.getChildFile("impulse" + juce::String(latency) + ".wav"), rate, 0.25, 0.5f, 1.0);
    check(te::getAudioTracks(edit)[0]->insertWaveClip("Impulse", wave, { { te::TimePosition::fromSeconds(start), te::TimeDuration::fromSeconds(1.0) }, {} }, false)
          != nullptr, "D79 an audio part after the MIDI part");
    const auto parts = partsOn(session, 0);
    check(parts.size() == 2, "D79 a MIDI and an audio part");
    const auto groups = session.glueGroups(parts);
    check(groups.size() == 1 && groups[0].kind == composer::ProjectSession::GlueKind::hybrid, "D79 a hybrid group");
    check(session.glueRefusal(groups).contains("no instrument"), "D79 a hybrid track without an instrument is refused");
    const auto steps = session.undoDescription();
    check(session.glueParts(parts).failed() && session.undoDescription() == steps, "D79 a refusal leaves no history");
    check(session.loadInstrument(synth).wasOk() && session.loadEffect(effect, track).wasOk() && session.setTrackGainDb(track, -6.0).wasOk(),
          "D79 an instrument with latency, an insert and the fader");
    check(session.glueGroups(parts)[0].instrument.isNotEmpty() && session.glueRefusal(session.glueGroups(parts)).isEmpty(), "D79 now it can glue");
    const auto end = start + 1.0;
    const auto before = renderPeaks(edit, rate, 512, end + 0.5);
    check(before.size() == 3, "D79 two instrument impulses and the audio impulse");
    check(session.glueParts(parts).wasOk(), "D79 glue MIDI and audio");
    const auto now = session.parts();
    check(now.size() == 1 && now.front().audio, "D79 one audio part");
    const auto after = renderPeaks(edit, rate, 512, end + 0.5);
    bool same = after.size() == before.size();
    for (size_t i = 0; same && i < before.size(); ++i)
        same = after[i].at == before[i].at && std::abs(after[i].level - before[i].level) < 1.0e-5f;
    check(same, ("D79 the glued part plays the instrument and the audio at the same samples and levels (latency "
                 + juce::String(latency) + ")").toRawUTF8());
    check(session.undo() && partsOn(session, 0).size() == 2, "D79 undo restores the MIDI and the audio part");
    engine.getPluginManager().createPluginInstance = {};
    std::cout << "D79 hybrid glue PASS (latency " << latency << ")\n";
}
}

// A sine at each held note's own pitch: what the instrument plays tells which MIDI pitch reached it.
struct SineNoteInstrument : composer::HeldNoteInstrument
{
    void prepareToPlay(double rate, int) override { sampleRate = rate; }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        audio.clear();
        int from = 0;
        const auto play = [&](int to)
        {
            if (note < 0) return;
            const auto step = juce::MathConstants<double>::twoPi * juce::MidiMessage::getMidiNoteInHertz(note) / sampleRate;
            for (int i = from; i < to; ++i, phase += step)
                for (int c = 0; c < audio.getNumChannels(); ++c) audio.setSample(c, i, 0.25f * static_cast<float>(std::sin(phase)));
        };
        for (const auto event : midi)
        {
            play(event.samplePosition);
            from = event.samplePosition;
            const auto message = event.getMessage();
            if (message.isNoteOn()) note = message.getNoteNumber();
            else if (message.isNoteOff() && message.getNoteNumber() == note) note = -1;
        }
        play(audio.getNumSamples());
    }
    double sampleRate = 48000, phase = 0;
    int note = -1;
};

// D78: parts under a transposition glue to a file at their written pitch; the glued part follows the lane, so the
// offset is heard once (not baked in and applied again).
void checkTransposedGlue(const juce::File& folder)
{
    composer::ProjectSession session(folder.getChildFile("GlueTransposed"));
    auto& engine = *te::Engine::getEngines()[0];
    auto& edit = *engine.getActiveEdits().getEdits()[0];
    const auto device = engine.getDeviceManager().getSampleRate();
    const double rate = device > 0 ? device : 48000.0;
    engine.getPluginManager().createPluginInstance = [](const juce::PluginDescription&, double, int, juce::String&)
        -> std::unique_ptr<juce::AudioPluginInstance> { return std::make_unique<SineNoteInstrument>(); };
    juce::PluginDescription synth;
    SineNoteInstrument().fillInPluginDescription(synth);
    const auto up3 = [](double hz) { return hz * std::pow(2.0, 3.0 / 12.0); };
    const auto near = [](double got, double wanted) { return std::abs(got - wanted) < wanted * 0.01; };

    // Audio alone: two tone pieces at 220 Hz under +3.
    check(session.addAudioTrack().wasOk(), "D79 D78 an audio track");
    const auto audioTrack = session.selectedTrackIdentity();
    check(session.importAudio({ writeToneWave(folder.getChildFile("tone220.wav"), rate, 2.0, 220, 0.3f) }, audioTrack, 0).wasOk(), "D79 D78 a tone");
    finishImport(session);
    const auto tone = onlyAudioPart(session);
    check(session.splitParts({ tone }, { edit.tempoSequence.toBeats(te::TimePosition::fromSeconds(1.0)).inBeats() }, true).wasOk(), "D79 D78 two pieces");
    check(session.addTransposition(0.0, 3).wasOk(), "D79 D78 +3 from bar 1");
    std::vector<juce::ValueTree> pieces;
    for (const auto& p : session.parts()) if (p.audio) pieces.push_back(p.identity);
    for (const auto& p : pieces) waitForStretch(session, p);
    auto audio = renderBuffer(edit, rate, 512, 2.2);
    check(near(frequencyOf(audio, rate, 0.2, 1.8), up3(220)), "D79 D78 the pieces sound +3 before the glue");
    check(session.glueParts(pieces).wasOk(), "D79 D78 glue the transposed pieces");
    std::vector<juce::ValueTree> glued;
    for (const auto& p : session.parts()) if (p.audio) glued.push_back(p.identity);
    check(glued.size() == 1, "D79 D78 one audio part");
    waitForStretch(session, glued.front());
    audio = renderBuffer(edit, rate, 512, 2.2);
    auto hertz = frequencyOf(audio, rate, 0.2, 1.8);
    check(near(hertz, up3(220)), ("D79 D78 the glued audio sounds +3 once: " + juce::String(hertz, 1) + " Hz").toRawUTF8());
    check(session.setFollowsTransposition({ audioTrack }, {}, false).wasOk(), "D79 D78 play the track as written");
    waitForStretch(session, glued.front());
    audio = renderBuffer(edit, rate, 512, 2.2);
    hertz = frequencyOf(audio, rate, 0.2, 1.8);
    check(near(hertz, 220), ("D79 D78 the file holds the written pitch: " + juce::String(hertz, 1) + " Hz").toRawUTF8());
    check(session.deleteTracks({ audioTrack }).wasOk(), "D79 D78 remove the audio track");

    // MIDI with audio: A4 through the instrument, then the 220 Hz tone, both under +3.
    const auto track = session.trackIdentity(0);
    for (const auto& p : partsOn(session, 0)) check(session.deleteParts({ p }).wasOk(), "D79 D78 a clean hybrid track");
    check(session.selectTrack(0) && session.loadInstrument(synth).wasOk(), "D79 D78 a sine instrument");
    const auto beat = edit.tempoSequence.toBeats(te::TimePosition::fromSeconds(1.0)).inBeats();
    check(session.addParts({ { 0, 0, beat } }).wasOk(), "D79 D78 a MIDI part over the first second");
    std::vector<juce::ValueTree> added;
    check(session.selectPart(partsOn(session, 0).front()) && session.addNotes({ { 0, beat, 69, 100 } }, added).wasOk(), "D79 D78 A4 for a second");
    check(te::getAudioTracks(edit)[0]->insertWaveClip("Tone", folder.getChildFile("tone220.wav"),
          { { te::TimePosition::fromSeconds(1.0), te::TimeDuration::fromSeconds(1.0) }, {} }, false) != nullptr, "D79 D78 the tone after it");
    for (const auto& p : partsOn(session, 0)) if (session.isAudioPart(p)) waitForStretch(session, p);
    audio = renderBuffer(edit, rate, 512, 2.2);
    check(near(frequencyOf(audio, rate, 0.1, 0.9), up3(440)) && near(frequencyOf(audio, rate, 1.1, 1.9), up3(220)), "D79 D78 MIDI and audio sound +3 before the glue");
    check(session.glueParts(partsOn(session, 0)).wasOk() && partsOn(session, 0).size() == 1, "D79 D78 glue MIDI and audio");
    waitForStretch(session, partsOn(session, 0).front());
    audio = renderBuffer(edit, rate, 512, 2.2);
    const auto midiHz = frequencyOf(audio, rate, 0.1, 0.9), audioHz = frequencyOf(audio, rate, 1.1, 1.9);
    check(near(midiHz, up3(440)) && near(audioHz, up3(220)),
          ("D79 D78 the glued hybrid sounds +3 once: " + juce::String(midiHz, 1) + " Hz and " + juce::String(audioHz, 1) + " Hz").toRawUTF8());
    juce::ignoreUnused(track);
    engine.getPluginManager().createPluginInstance = {};
    std::cout << "D79 transposed glue PASS\n";
}

void checkGluePlayback()
{
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D79Glue-" + juce::Uuid().toString());
    folder.createDirectory();
    checkMidiGlue(folder);
    checkAudioGlue(folder);
    for (const int latency : { 0, 300 }) checkHybridGlue(folder, latency);
    checkTransposedGlue(folder);
    folder.deleteRecursively();
}
