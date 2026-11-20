#pragma once
// D83: disable and enable. A hybrid track (a sine instrument on a MIDI part, an audio part, two inserts) and a second
// audio track: disabling the first leaves the second's audio exactly, unloads every hosted plugin and keeps the
// parts editable; enabling loads them again and the mix is as before; undo and redo flip it with the plugins
// following; a folder disables its members (and a bus folder its bus) and a member keeps its own flag; a track moved
// into a disabled folder is disabled; renders leave disabled tracks out and do not list them as stems; save and
// reopen keep the state without creating a plugin. Included after FreezePlaybackChecks.h, whose helpers it reuses.

void checkDisablePlayback()
{
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D83Disable-" + juce::Uuid().toString());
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
    for (const auto& p : partsOn(session, 0)) check(session.deleteParts({ p }).wasOk(), "D83 a clean track");
    check(session.selectTrack(0) && session.loadInstrument(synth).wasOk(), "D83 a sine instrument");
    const auto beat = freezeEdit().tempoSequence.toBeats(te::TimePosition::fromSeconds(1.0)).inBeats();
    check(session.addParts({ { 0, 0, beat } }).wasOk(), "D83 a MIDI part over the first second");
    std::vector<juce::ValueTree> added;
    check(session.selectPart(partsOn(session, 0).front()) && session.addNotes({ { 0, beat, 69, 100 } }, added).wasOk(), "D83 A4 for a second");
    const auto tone = writeToneWave(folder.getChildFile("tone220.wav"), rate, 2.0, 220, 0.3f);
    check(te::getAudioTracks(freezeEdit())[0]->insertWaveClip("Tone", tone, { { te::TimePosition::fromSeconds(1.0), te::TimeDuration::fromSeconds(1.0) }, {} }, false) != nullptr,
          "D83 an audio part after it");
    for (const auto& p : partsOn(session, 0)) if (session.isAudioPart(p)) waitForStretch(session, p);
    check(session.loadEffect(half, track).wasOk() && session.loadEffect(most, track).wasOk(), "D83 two inserts");
    check(session.addAudioTrack().wasOk(), "D83 a second track");
    const auto second = session.selectedTrackIdentity();
    check(session.importAudio({ writeToneWave(folder.getChildFile("tone330.wav"), rate, 1.0, 330, 0.2f) }, second, 0).wasOk(), "D83 a tone on it");
    finishImport(session);

    const double seconds = 2.4;
    const auto upTo = static_cast<int>(rate * seconds);
    const int declick = 64;
    const auto both = renderBuffer(freezeEdit(), rate, 512, seconds);
    check(session.setTrackState({ track }, false, true).wasOk(), "D83 mute the first track for the reference");
    const auto secondOnly = renderBuffer(freezeEdit(), rate, 512, seconds);
    check(session.setTrackState({ track }, false, false).wasOk(), "D83 unmute it");
    check(both.getMagnitude(0, upTo) > secondOnly.getMagnitude(0, upTo) + 0.01f, "D83 the first track sounds");
    const auto plays = [&](const juce::AudioBuffer<float>& expected, const char* what)
    {
        const auto now = renderBuffer(freezeEdit(), rate, 512, seconds);
        const auto db = residualDb(expected, now, declick, upTo);
        check(db < -90.0, (juce::String("D83 ") + what + ": residual " + juce::String(db, 1) + " dB").toRawUTF8());
    };
    const std::vector<bool> loaded { true, true, true }, unloaded { false, false, false };

    // Disable: silent, unloaded, one undo step, parts editable, plugins refused, arm off.
    check(session.toggleRecordArm(track).wasOk() && session.recordArmed(track), "D83 the track is armed");
    check(session.disableRefusal(track).isEmpty() && !session.trackDisabled(track), "D83 the track can be disabled");
    check(session.setTracksDisabled({ track }, {}, true).wasOk() && session.trackDisabled(track) && session.disabledOwn(track), "D83 disable");
    check(session.undoDescription() == "Disable track", ("D83 one undo step: " + session.undoDescription()).toRawUTF8());
    check(freezeLoaded() == unloaded, ("D83 every hosted plugin is unloaded: " + freezeText(freezeLoaded())).toRawUTF8());
    check(!session.recordArmed(track) && session.toggleRecordArm(track).failed(), "D83 a disabled track is disarmed and cannot arm");
    plays(secondOnly, "a disabled track is silent and the other plays exactly");
    {
        const auto part = partsOn(session, 0).front();
        check(session.selectPart(part) && session.movePart(part, 0, 0.5).wasOk() && session.undo(), "D83 parts stay editable");
    }
    check(session.showEffectEditor(0, track).getErrorMessage() == composer::trackDisable::message, "D83 an insert cannot be opened");
    check(session.selectTrack(0) && session.showInstrumentEditor().getErrorMessage() == composer::trackDisable::message, "D83 nor the instrument");
    check(session.loadEffect(half, track).getErrorMessage() == composer::trackDisable::message, "D83 no plugin is added");
    check(session.freezeRefusal(track).contains("disabled") && session.freezeTracks({ track }).failed(), "D83 a disabled track cannot be frozen");
    // Enable, undo, redo.
    check(session.setTracksDisabled({ track }, {}, false).wasOk() && !session.trackDisabled(track) && freezeLoaded() == loaded,
          ("D83 enable loads them again: " + freezeText(freezeLoaded())).toRawUTF8());
    plays(both, "enabled again, the mix is as before");
    check(session.undo() && session.trackDisabled(track) && freezeLoaded() == unloaded, "D83 undoing the enable disables, unloaded");
    plays(secondOnly, "disabled again by undo");
    {
        const auto step = session.undoDescription();
        const bool undone = session.undo();
        check(undone && !session.trackDisabled(track) && freezeLoaded() == loaded,
              ("D83 undoing the disable enables, loaded (" + step + ", " + juce::String(session.trackDisabled(track) ? "disabled" : "enabled")
               + ", " + freezeText(freezeLoaded()) + ")").toRawUTF8());
    }
    check(session.recordArmed(track), "D83 undoing the disable brings the arm back");
    check(session.redo() && session.trackDisabled(track) && !session.recordArmed(track) && freezeLoaded() == unloaded, "D83 redo disables");
    check(session.undo() && !session.trackDisabled(track) && freezeLoaded() == loaded, "D83 undo enables");
    check(session.toggleRecordArm(track).wasOk() && !session.recordArmed(track), "D83 disarm");
    plays(both, "live after undo");
    // Renders.
    check(session.setTracksDisabled({ track }, {}, true).wasOk(), "D83 disable for the render");
    {
        // Renders: the mix leaves it out; it is not offered as a stem.
        bool listed = false;
        for (const auto& source : session.renderSources()) listed = listed || source.id == te::getAudioTracks(freezeEdit())[0]->itemID.toString();
        check(!listed, "D83 a disabled track is not a stem");
        rx::Settings settings;
        settings.mix = true;
        settings.range = rx::RangeKind::project;
        settings.tailSeconds = 0.5;
        settings.sampleRate = rate;
        settings.bitDepth = 32;
        settings.folder = folder.getChildFile("Renders").getFullPathName();
        settings.pattern = "disabled";
        composer::ProjectSession::RenderOutcome outcome;
        const auto before = freezeInstances.load();
        const auto result = session.render(settings, session.renderPlan(settings), rx::lameExecutable({}), {}, outcome);
        check(result.wasOk() && outcome.files.size() == 1, ("D83 a render with a disabled track: " + result.getErrorMessage()).toRawUTF8());
        check(freezeInstances.load() == before && freezeLoaded() == unloaded, "D83 the render loads no plugin of it");
        const auto mix = readAudio(outcome.files.front().file);
        const auto db = residualDb(secondOnly, mix, declick, static_cast<int>(rate * 1.9));
        check(db < -90.0, ("D83 the rendered mix leaves the disabled track out: " + juce::String(db, 1) + " dB").toRawUTF8());
    }
    check(session.undoDescription() == "Disable track", ("D83 the render leaves the undo history: " + session.undoDescription()).toRawUTF8());
    check(session.setTracksDisabled({ track }, {}, false).wasOk() && freezeLoaded() == loaded, "D83 enable after the render");

    // Folders: a visual folder disables its members; a member keeps its own flag; a track moved in is disabled.
    check(session.createFolder("Strings", { track }).wasOk(), "D83 a folder around the first track");
    const auto strings = session.folders().front().id;
    check(session.setTracksDisabled({ track }, {}, true).wasOk() && session.disabledOwn(track), "D83 the member disabled on its own");
    check(session.setTracksDisabled({}, { strings }, true).wasOk() && session.folderDisabled(strings), "D83 disable the folder");
    check(session.disablingFolder(track) == strings && session.disableRefusal(track).contains("Strings"), "D83 the member is disabled by the folder");
    check(session.setTracksDisabled({ track }, {}, false).failed(), "D83 its own state cannot change inside a disabled folder");
    check(session.setTracksDisabled({}, { strings }, false).wasOk() && session.trackDisabled(track) && freezeLoaded() == unloaded,
          "D83 enabling the folder keeps a member disabled on its own");
    check(session.setTracksDisabled({ track }, {}, false).wasOk() && freezeLoaded() == loaded, "D83 enable the member");
    check(session.setTracksDisabled({}, { strings }, true).wasOk() && session.trackDisabled(track) && freezeLoaded() == unloaded, "D83 the folder unloads its member");
    plays(secondOnly, "a disabled folder silences its member");
    check(!session.trackDisabled(second) && session.moveTracksToFolder({ second }, strings).wasOk(), "D83 move the second track into the disabled folder");
    session.reconcileDisabled();
    check(session.trackDisabled(second) && session.disablingFolder(second) == strings, "D83 a track moved into a disabled folder is disabled");
    {
        const auto now = renderBuffer(freezeEdit(), rate, 512, seconds);
        check(now.getMagnitude(0, upTo) < 1.0e-6f, "D83 nothing plays: both tracks are in the disabled folder");
    }
    check(session.moveTracksToFolder({ second }, {}).wasOk(), "D83 move it out");
    session.reconcileDisabled();
    check(!session.trackDisabled(second), "D83 out of the folder it plays again");
    plays(secondOnly, "moved out of the disabled folder");
    check(session.setTracksDisabled({}, { strings }, false).wasOk() && freezeLoaded() == loaded, "D83 enable the folder");
    plays(both, "the folder enabled");

    // A bus: disabling it silences what is routed to it; a bus folder's bus row disables the folder.
    check(session.routeToNewBus({ second }).wasOk(), "D83 the second track feeds a bus");
    juce::ValueTree bus;
    for (auto* t : composer::channelTracks(freezeEdit())) if (session.role(t->state) == composer::trackRole::Role::bus) bus = t->state;
    check(bus.isValid() && session.setTracksDisabled({ bus }, {}, true).wasOk() && session.trackDisabled(bus) && !session.trackDisabled(second),
          "D83 disable the bus alone");
    {
        check(session.setTrackState({ second }, false, true).wasOk(), "D83 mute the second track for the reference");
        const auto firstOnly = renderBuffer(freezeEdit(), rate, 512, seconds);
        check(session.setTrackState({ second }, false, false).wasOk(), "D83 unmute it");
        plays(firstOnly, "a disabled bus silences what is routed to it");
    }
    check(session.setTracksDisabled({ bus }, {}, false).wasOk() && !session.trackDisabled(bus), "D83 enable the bus");
    for (int i = 0; i < session.trackNames().size(); ++i)
        if (session.role(session.trackIdentity(i)) == composer::trackRole::Role::master)
            check(session.setTracksDisabled({ session.trackIdentity(i) }, {}, true).failed(), "D83 the master cannot be disabled");

    // Save and reopen: disabled, nothing created, the same sound.
    check(session.setTracksDisabled({ track }, {}, true).wasOk(), "D83 disable before saving");
    const auto document = folder.getChildFile("Disable.composer");
    check(session.save(document).wasOk(), "D83 save");
    const auto created = freezeInstances.load();
    check(session.open(document).wasOk(), "D83 reopen");
    const auto reopened = session.trackIdentity(0);
    check(session.trackDisabled(reopened) && freezeLoaded() == unloaded && freezeInstances.load() == created,
          ("D83 the document reopens disabled and creates no plugin: " + juce::String(freezeInstances.load() - created) + " created").toRawUTF8());
    check(!session.isModified(), "D83 the reopened document is clean");
    check(session.setTracksDisabled({ reopened }, {}, false).wasOk() && freezeLoaded() == loaded, "D83 enable after reopen loads the plugins");
    plays(both, "enabled after reopen");

    engine.getPluginManager().createPluginInstance = {};
    folder.deleteRecursively();
    std::cout << "D83 disable PASS\n";
}
