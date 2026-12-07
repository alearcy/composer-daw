#pragma once
// D81: freeze. A hybrid track (a sine instrument on a MIDI part, then an audio part) with two inserts and the fader
// is frozen at each freeze-point position: the frozen track must play what the live one played (a render before
// and after differs by rounding only, which also proves no insert is applied twice or left out), the plugins before
// the point must be unloaded and come back on unfreeze, undo and redo must thaw and freeze by themselves, a tempo
// change must mark the freeze out of date, and the freeze must survive save, reopen and Save As. Included after
// RenderPlaybackChecks.h, whose helpers (and GluePlaybackChecks.h's sine instrument and residual) it reuses.

namespace
{
std::atomic<int> freezeInstances { 0 };

struct FreezeScaleEffect : composer::HeldNoteInstrument
{
    explicit FreezeScaleEffect(int id = 0xD811) : HeldNoteInstrument(true), uid(id) {}
    bool acceptsMidi() const override { return false; }
    void fillInPluginDescription(juce::PluginDescription& d) const override
    {
        HeldNoteInstrument::fillInPluginDescription(d);
        d.name = "D81 scale " + juce::String::toHexString(uid); d.isInstrument = false; d.numInputChannels = 2;
        d.fileOrIdentifier = "/test/D81-" + juce::String::toHexString(uid) + ".vst3"; d.uniqueId = uid; d.deprecatedUid = uid;
    }
    const juce::String getName() const override { return "D81 scale " + juce::String::toHexString(uid); }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override { audio.applyGain(uid == 0xD811 ? 0.5f : 0.8f); }
    int uid;
};

// A sine at the held note's pitch that starts each note at phase zero, so two renders of a part are the same
// samples (GluePlaybackChecks.h's sine keeps its phase from one render to the next).
struct FreezeSineInstrument : composer::HeldNoteInstrument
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
            if (message.isNoteOn()) { note = message.getNoteNumber(); phase = 0; }
            else if (message.isNoteOff() && message.getNoteNumber() == note) note = -1;
        }
        play(audio.getNumSamples());
    }
    double sampleRate = 48000, phase = 0;
    int note = -1;
};

te::Edit& freezeEdit() { return *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0]; }

// The hosted plugins of the first track, in chain order: loaded or not.
std::vector<bool> freezeLoaded()
{
    std::vector<bool> loaded;
    for (auto* plugin : te::getAudioTracks(freezeEdit())[0]->pluginList)
        if (auto* external = dynamic_cast<te::ExternalPlugin*>(plugin)) loaded.push_back(external->getAudioPluginInstance() != nullptr);
    return loaded;
}

juce::String freezeText(const std::vector<bool>& v) { juce::String s; for (bool b : v) s << (b ? "1" : "0"); return s; }
}

void checkFreezePlayback()
{
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D81Freeze-" + juce::Uuid().toString());
    folder.createDirectory();
    composer::ProjectSession session(folder.getChildFile("Settings"));
    auto& engine = *te::Engine::getEngines()[0];
    const auto device = engine.getDeviceManager().getSampleRate();
    const double rate = device > 0 ? device : 48000.0;
    engine.getPluginManager().createPluginInstance = [](const juce::PluginDescription& d, double, int, juce::String&)
        -> std::unique_ptr<juce::AudioPluginInstance>
    {
        ++freezeInstances;
        if (d.isInstrument) return std::make_unique<FreezeSineInstrument>();
        return std::make_unique<FreezeScaleEffect>(d.uniqueId);
    };
    juce::PluginDescription synth, half, most;
    FreezeSineInstrument().fillInPluginDescription(synth);
    FreezeScaleEffect(0xD811).fillInPluginDescription(half);
    FreezeScaleEffect(0xD812).fillInPluginDescription(most);

    const auto track = session.trackIdentity(0);
    for (const auto& p : partsOn(session, 0)) check(session.deleteParts({ p }).wasOk(), "D81 a clean track");
    check(session.freezeRefusal(track).contains("no parts"), "D81 a track without parts cannot be frozen");
    check(session.selectTrack(0) && session.loadInstrument(synth).wasOk(), "D81 a sine instrument");
    const auto beat = freezeEdit().tempoSequence.toBeats(te::TimePosition::fromSeconds(1.0)).inBeats();
    check(session.addParts({ { 0, 0, beat } }).wasOk(), "D81 a MIDI part over the first second");
    std::vector<juce::ValueTree> added;
    check(session.selectPart(partsOn(session, 0).front()) && session.addNotes({ { 0, beat, 69, 100 } }, added).wasOk(), "D81 A4 for a second");
    const auto tone = writeToneWave(folder.getChildFile("tone220.wav"), rate, 2.0, 220, 0.3f);
    check(te::getAudioTracks(freezeEdit())[0]->insertWaveClip("Tone", tone, { { te::TimePosition::fromSeconds(1.0), te::TimeDuration::fromSeconds(1.0) }, {} }, false) != nullptr,
          "D81 an audio part after it");
    for (const auto& p : partsOn(session, 0)) if (session.isAudioPart(p)) waitForStretch(session, p);
    check(session.loadEffect(half, track).wasOk() && session.loadEffect(most, track).wasOk() && session.setTrackGainDb(track, -6.0).wasOk(),
          "D81 two inserts and the fader");
    check(session.freezeRefusal(track).isEmpty(), ("D81 the track can be frozen: " + session.freezeRefusal(track)).toRawUTF8());
    check(session.freezePoint(track) == 2, "D81 the freeze point starts after the last insert");
    session.setFreezeTailSeconds(1.0);
    const double seconds = 2.4;
    const auto upTo = static_cast<int>(rate * seconds);
    const auto reference = renderBuffer(freezeEdit(), rate, 512, seconds);
    check(reference.getMagnitude(0, upTo) > 0.01f, "D81 the live track sounds");
    // A frozen track is a file: where playback starts or jumps, Tracktion's wave node fades its first 40 samples in
    // (as it does for every audio part), so the comparison starts after them.
    const int declick = 64;
    const auto frozenFolder = [&] { return session.mediaRoot().getChildFile("Frozen"); };
    const auto same = [&](const char* what)
    {
        const auto now = renderBuffer(freezeEdit(), rate, 512, seconds);
        const auto db = residualDb(reference, now, declick, upTo);
        check(db < -90.0, (juce::String("D81 ") + what + ": residual " + juce::String(db, 1) + " dB").toRawUTF8());
    };

    // Each position: nothing but the Plugin slot, one insert, both inserts.
    for (int point = 0; point <= 2; ++point)
    {
        const auto label = "point " + juce::String(point);
        check(session.setFreezePoint(track, point).wasOk() && session.freezePoint(track) == point, ("D81 move the freeze point: " + label).toRawUTF8());
        int done = 0;
        const auto result = session.freezeTracks({ track }, {}, &done);
        check(result.wasOk() && done == 1 && session.trackFrozen(track), ("D81 freeze, " + label + ": " + result.getErrorMessage()).toRawUTF8());
        check(session.undoDescription() == "Freeze track", ("D81 one undo step: " + session.undoDescription()).toRawUTF8());
        std::vector<bool> expected { false, point < 1, point < 2 };
        check(freezeLoaded() == expected, ("D81 the plugins before the point are unloaded, " + label + ": " + freezeText(freezeLoaded())).toRawUTF8());
        check(session.insertFrozen(track, -1) && session.insertFrozen(track, 0) == (point >= 1) && session.insertFrozen(track, 1) == (point >= 2)
              && session.freezePoint(track) == point, ("D81 the frozen slots, " + label).toRawUTF8());
        check(session.partFrozen(partsOn(session, 0).front()), "D81 its parts are frozen");
        same(("the frozen track plays as the live one, " + label).toRawUTF8());
        check(session.setFreezePoint(track, 0).failed(), "D81 the freeze point cannot move while frozen");
        // Locked: its parts, its frozen slots, recording into it. The live slots stay editable.
        {
            const auto part = partsOn(session, 0).front();
            const auto history = session.undoDescription();
            check(!session.selectPart(part) && session.selectedPart() != part, "D81 a frozen part is not selected");
            check(session.deleteParts({ part }).failed() && session.movePart(part, 0, 8.0).failed() && session.resizePart(part, 2.0).failed()
                  && session.splitParts({ part }, { 0.5 }, true).failed() && session.addParts({ { 0, 16, 4 } }).failed()
                  && session.importAudio({ tone }, track, 32).failed() && session.toggleRecordArm(track).failed(),
                  ("D81 parts of a frozen track are locked, " + label).toRawUTF8());
            check(session.deleteParts({ part }).getErrorMessage() == composer::ProjectSession::frozenMessage, "D81 the refusal says why");
            if (point >= 1) check(session.removeEffect(0, track).failed() && session.setEffectBypassed(0, track, true).failed(), "D81 frozen inserts are locked");
            if (point == 1) check(session.moveEffect(1, track, -1).failed(), "D81 a live insert cannot move before the freeze point");
            if (point <= 1)
            {
                check(session.setEffectBypassed(1, track, true).wasOk() && session.setEffectBypassed(1, track, false).wasOk(), "D81 a live insert can be bypassed");
                check(session.undo() && session.undo(), "D81 take the bypass back");
            }
            check(session.undoDescription() == history, ("D81 refusals leave no history: " + session.undoDescription()).toRawUTF8());
        }
        const auto files = frozenFolder().findChildFiles(juce::File::findFiles, false, "*.wav");
        check(files.size() == point + 1, ("D81 a new file per freeze: " + juce::String(files.size())).toRawUTF8());
        check(session.unfreezeTracks({ track }).wasOk() && !session.trackFrozen(track), "D81 unfreeze");
        check(freezeLoaded() == std::vector<bool> { true, true, true }, ("D81 unfreeze loads the plugins again: " + freezeText(freezeLoaded())).toRawUTF8());
        same(("the unfrozen track plays as before, " + label).toRawUTF8());
        check(session.undo() && session.trackFrozen(track) && freezeLoaded() == expected, "D81 undoing the unfreeze freezes again, with no render");
        same(("frozen again by undo, " + label).toRawUTF8());
        check(session.undo() && !session.trackFrozen(track) && freezeLoaded() == std::vector<bool> { true, true, true }, "D81 undoing the freeze thaws");
        check(session.redo() && session.trackFrozen(track), "D81 redo freezes");
        check(session.undo() && !session.trackFrozen(track), "D81 and undo again");
        same(("live after undo, " + label).toRawUTF8());
    }

    // Frozen whole: the file's length, the live fader, a second freeze of a frozen track.
    check(session.setFreezePoint(track, 2).wasOk() && session.freezeTracks({ track }).wasOk() && session.trackFrozen(track), "D81 freeze everything");
    {
        juce::File newest;
        for (const auto& f : frozenFolder().findChildFiles(juce::File::findFiles, false, "*.wav"))
            if (newest == juce::File() || f.getLastModificationTime() > newest.getLastModificationTime()) newest = f;
        double fileRate = 0;
        const auto audio = readAudio(newest, &fileRate);
        check(std::abs(audio.getNumSamples() / fileRate - 3.0) < 0.01 && audio.getNumChannels() == 2,
              ("D81 the file is the parts plus the tail long: " + juce::String(audio.getNumSamples() / fileRate, 3) + " s").toRawUTF8());
    }
    check(session.setTrackGainDb(track, -12.0).wasOk(), "D81 the fader moves while frozen");
    {
        const auto quieter = renderBuffer(freezeEdit(), rate, 512, seconds);
        const auto ratio = quieter.getMagnitude(0, upTo) / reference.getMagnitude(0, upTo);
        check(std::abs(ratio - 0.5012f) < 0.01f, ("D81 the fader acts on the frozen signal: " + juce::String(ratio, 3)).toRawUTF8());
    }
    check(session.setTrackGainDb(track, -6.0).wasOk(), "D81 the fader back");
    check(session.freezeTracks({ track }).wasOk() && session.trackFrozen(track) && freezeLoaded() == std::vector<bool> { false, false, false },
          "D81 a frozen track freezes again");
    same("frozen again");
    check(session.freezeTracks({ track }, [](const auto&) { return false; }).failed() && session.trackFrozen(track)
          && freezeLoaded() == std::vector<bool> { false, false, false }, "D81 a cancelled refreeze keeps the freeze it had");
    same("after a cancelled refreeze");

    // Out of date: a tempo change, reported once, cleared by undo.
    check(!session.freezeStale(track) && session.takeNewlyStaleFreezes().empty(), "D81 a fresh freeze is up to date");
    check(session.setTempo(session.tempo() + 12.0).wasOk(), "D81 a tempo change");
    check(session.freezeStale(track) && session.freezeStaleCause({ track }).contains("tempo"), "D81 the freeze is out of date, by the tempo");
    check(session.takeNewlyStaleFreezes().size() == 1 && session.takeNewlyStaleFreezes().empty(), "D81 reported once");
    check(session.frozenTracks(true).size() == 1, "D81 listed as stale");
    check(session.undo() && !session.freezeStale(track) && session.frozenTracks(true).empty(), "D81 undoing the change clears the mark");

    // A render of the project plays the frozen file (nothing is loaded for it).
    {
        rx::Settings settings;
        settings.mix = true;
        settings.range = rx::RangeKind::project;
        settings.tailSeconds = 0.5;
        settings.sampleRate = rate;
        settings.bitDepth = 32;
        settings.folder = folder.getChildFile("Renders").getFullPathName();
        settings.pattern = "frozen";
        composer::ProjectSession::RenderOutcome outcome;
        const auto before = freezeInstances.load();
        const auto result = session.render(settings, session.renderPlan(settings), rx::lameExecutable({}), {}, outcome);
        check(result.wasOk() && outcome.files.size() == 1, ("D81 a render with a frozen track: " + result.getErrorMessage()).toRawUTF8());
        check(freezeInstances.load() == before && freezeLoaded() == std::vector<bool> { false, false, false }, "D81 the render loads no frozen plugin");
        const auto mix = readAudio(outcome.files.front().file);
        const auto db = residualDb(reference, mix, declick, static_cast<int>(rate * 1.9));
        check(db < -90.0, ("D81 the rendered mix equals the live track: " + juce::String(db, 1) + " dB").toRawUTF8());
    }

    // Save, reopen: frozen, nothing loaded, the same sound. Save As carries the file.
    const auto document = folder.getChildFile("Freeze.composer");
    check(session.save(document).wasOk(), "D81 save");
    check(document.getChildFile("Frozen").findChildFiles(juce::File::findFiles, false, "*.wav").size() >= 1, "D81 the frozen files are in the package");
    auto created = freezeInstances.load();
    check(session.open(document).wasOk(), "D81 reopen");
    const auto reopened = session.trackIdentity(0);
    check(session.trackFrozen(reopened) && freezeInstances.load() == created && freezeLoaded() == std::vector<bool> { false, false, false },
          ("D81 the document reopens frozen and loads no frozen plugin: " + juce::String(freezeInstances.load() - created) + " loaded").toRawUTF8());
    check(document.getChildFile("Frozen").findChildFiles(juce::File::findFiles, false, "*.wav").size() == 1, "D81 files no track names are removed on open");
    check(!session.isModified() && session.takeMissingFreezes().empty(), "D81 the reopened document is clean");
    same("reopened frozen");
    const auto copy = folder.getChildFile("Freeze copy.composer");
    check(session.save(copy).wasOk() && copy.getChildFile("Frozen").findChildFiles(juce::File::findFiles, false, "*.wav").size() == 1, "D81 Save As copies the frozen file");
    same("after Save As");
    check(session.unfreezeTracks({ session.trackIdentity(0) }).wasOk() && freezeLoaded() == std::vector<bool> { true, true, true }, "D81 unfreeze after reopen loads the plugins");
    same("unfrozen after reopen");

    // A missing file: the track opens live and says so.
    for (const auto& f : document.getChildFile("Frozen").findChildFiles(juce::File::findFiles, false, "*.wav")) f.deleteFile();
    check(session.open(document).wasOk(), "D81 reopen without the frozen file");
    const auto missing = session.takeMissingFreezes();
    check(!session.trackFrozen(session.trackIdentity(0)) && missing.size() == 1 && freezeLoaded() == std::vector<bool> { true, true, true },
          "D81 a frozen track without its file opens live, reported once");
    same("opened without its file");

    // Routing channels are never frozen; several tracks freeze in one step and a cancel keeps the finished ones.
    check(session.addAudioTrack().wasOk(), "D81 a second track");
    const auto second = session.selectedTrackIdentity();
    check(session.importAudio({ writeToneWave(folder.getChildFile("tone330.wav"), rate, 1.0, 330, 0.2f) }, second, 0).wasOk(), "D81 a tone on it");
    finishImport(session);
    const auto first = session.trackIdentity(0);
    check(session.routeToNewBus({ second }).wasOk(), "D81 the second track feeds a bus");
    juce::ValueTree bus;
    for (auto* t : composer::channelTracks(freezeEdit())) if (session.role(t->state) == composer::trackRole::Role::bus) bus = t->state;
    check(bus.isValid() && session.freezeRefusal(bus).isNotEmpty() && session.freezeTracks({ bus }).failed(), "D81 a bus cannot be frozen");
    {
        // F08: the refusal agrees with Tracktion's input tracks, read live as ProjectSession::routeOutputTo resolves them.
        te::AudioTrack *to = nullptr, *from = nullptr;
        for (auto* t : te::getAudioTracks(freezeEdit())) { if (t->state == first) to = t; if (t->state == second) from = t; }
        check(to != nullptr && from != nullptr && session.freezeRefusal(first).isEmpty(), "F08 the first track can be frozen");
        const auto was = from->getOutput().getOutputDeviceID();
        from->getOutput().setOutputToTrack(to);
        from->getOutput().updateOutput();
        check(!to->getInputTracks().isEmpty() && session.freezeRefusal(first).contains("takes other tracks' output"),
              "F08 a track fed by another cannot be frozen");
        from->getOutput().setOutputToDeviceID(was);
        from->getOutput().updateOutput();
        check(to->getInputTracks().isEmpty() && session.freezeRefusal(first).isEmpty(), "F08 the refusal ends with the routing");
    }
    const auto both = renderBuffer(freezeEdit(), rate, 512, seconds);
    int done = 0;
    check(session.freezeTracks({ first, second, bus }, {}, &done).wasOk() && done == 2 && session.trackFrozen(first) && session.trackFrozen(second),
          "D81 two tracks freeze together, the bus is left out");
    check(session.undoDescription() == "Freeze tracks", "D81 one undo step for both");
    {
        const auto now = renderBuffer(freezeEdit(), rate, 512, seconds);
        const auto db = residualDb(both, now, declick, upTo);
        check(db < -90.0, ("D81 two frozen tracks, one through a bus, play as live: " + juce::String(db, 1) + " dB").toRawUTF8());
    }
    check(session.undo() && !session.trackFrozen(first) && !session.trackFrozen(second), "D81 one undo thaws both");
    int calls = 0;
    const auto cancelled = session.freezeTracks({ first, second }, [&](const composer::ProjectSession::FreezeProgress& p) { ++calls; return p.track == 0; }, &done);
    check(cancelled.failed() && done == 1 && session.trackFrozen(first) && !session.trackFrozen(second) && calls > 0,
          "D81 cancelling during the second track keeps the first frozen and the second live");
    engine.getPluginManager().createPluginInstance = {};
    folder.deleteRecursively();
    std::cout << "D81 freeze PASS\n";
}
