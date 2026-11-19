#pragma once
#include "ProjectSession.h"
#include <tracktion_graph/tracktion_graph.h>
#include <tracktion_engine/../3rd_party/crill/seqlock_object.h>
#include <tracktion_engine/playback/graph/tracktion_TracktionEngineNode.h>
#include <tracktion_engine/playback/graph/tracktion_EditNodeBuilder.h>
#include <stdexcept>
#include <iostream>

// D76: audio takes recorded through the hosted software device (the D106 fixture's ramps, so each pass holds
// different values and the render shows which take plays where), rendered offline and checked sample by sample.
// Included after AudioRecordingChecks.h.
namespace composer
{
namespace audioTakesChecks
{
namespace te = tracktion;
inline void require(bool ok, const juce::String& message) { if (!ok) throw std::runtime_error(("D76 " + message).toStdString()); }

inline juce::AudioBuffer<float> render(te::Edit& edit, double rate, int block, double seconds)
{
    edit.dispatchPendingUpdatesSynchronously();
    te::graph::PlayHead playHead;
    te::graph::PlayHeadState state {playHead};
    te::ProcessState process {state, edit.tempoSequence};
    te::CreateNodeParams params {process}; params.sampleRate = rate; params.blockSize = block;
    params.forRendering = true;
    te::graph::NodePlayer player;
    player.setNode(te::createNodeForEdit(edit, params), rate, block);
    require(player.getNode() != nullptr, "edit graph allocated");
    playHead.playSyncedToRange({});
    const auto total = static_cast<int>(rate * seconds);
    juce::AudioBuffer<float> result(2, total + block);
    result.clear();
    choc::buffer::ChannelArrayBuffer<float> audio(2, static_cast<choc::buffer::FrameCount>(block));
    te::MidiMessageArray midi;
    for (int64_t position = 0; position < total; position += block)
    {
        audio.clear(); midi.clear();
        juce::Range<int64_t> range(position, position + block);
        playHead.setReferenceSampleRange(range);
        process.update(rate, range, te::ProcessState::UpdateContinuityFlags::yes);
        player.process({static_cast<choc::buffer::FrameCount>(block), range, {audio, midi}});
        auto buffer = te::graph::toAudioBuffer(audio.getView());
        for (int c = 0; c < 2; ++c) result.copyFrom(c, static_cast<int>(position), buffer, c, 0, block);
    }
    result.setSize(2, total, true);
    return result;
}

// The pure model: comp steps, fitted crossfades and the segments a comp plays.
inline void checkModel()
{
    namespace at = audioTakes;
    at::State state;
    state.takes = { { { { "A", 0, 4, 0 } }, 0 }, { { { "B", 0, 4, 10 } }, 0 } };
    state.comp = at::with({ { at::origin, 0 } }, 1, 2, 1);
    require(state.comp.size() == 3 && at::at(state.comp, 1.5) == 1 && at::at(state.comp, 2.5) == 0, "comp by range");
    state.comp[1].fade = 0.1;
    const auto kept = at::with(state.comp, 1, 3, 1);
    require(kept[1].start == 1 && kept[1].fade == 0.1, "a cut left in place keeps its own crossfade");
    const at::Host host { 0, 4 };
    const auto segments = at::segments(state, host, 0.02, {});
    require(segments.size() == 3, "one segment per section");
    require(std::abs(segments[0].end - 1.05) < 1.0e-9 && std::abs(segments[1].start - 0.95) < 1.0e-9, "an own crossfade centred on its cut");
    require(std::abs(segments[1].end - 2.01) < 1.0e-9 && std::abs(segments[2].start - 1.99) < 1.0e-9, "the default crossfade on the other cut");
    require(std::abs(segments[1].offset - 10.95) < 1.0e-9 && segments[1].fadeIn == 0.1 && segments[1].fadeOut == 0.02, "the segment reads its take's file");
    require(segments[0].fadeIn == 0 && segments[2].fadeOut == 0, "no crossfade at the part's edges");
    // A crossfade longer than a neighbouring section shortens to fit.
    auto narrow = at::with({ { at::origin, 0 } }, 1, 1.05, 1);
    narrow[1].fade = 0.1;
    const auto fitted = at::fittedFades(narrow, 0, 4, 0.2);
    require(fitted.size() == 2 && std::abs(fitted[0] - 0.05) < 1.0e-9 && std::abs(fitted[1] - 0.05) < 1.0e-9, "crossfades fit between their neighbours");
    // Slip, lane gain and solo.
    state = { { { { { "A", 0, 4, 0 } }, 0 }, { { { "B", 0, 4, 10 } }, 0.5 } }, at::with({ { at::origin, 0 } }, 1, 2, 1) };
    const auto slipped = at::segments(state, host, 0, { 0, -6 });
    require(std::abs(slipped[1].offset - 10.5) < 1.0e-9 && std::abs(slipped[1].gainDb + 6) < 1.0e-9, "slip moves the file under the section; lane gain");
    const auto solo = at::segments(state, host, 0, {}, 0);
    require(solo.size() == 1 && solo[0].source == "A" && solo[0].start == 0 && solo[0].end == 4, "solo plays one take over the whole part");
    const auto without = at::without(state, 0);
    require(without.takes.size() == 1 && at::at(without.comp, 1.5) == 0, "deleting a take passes its sections on");
    require(at::read([&] { juce::ValueTree v("AUDIOCLIP"); v.appendChild(at::toTree(state), nullptr); return v; }()) == state, "state round trip");
}

inline void checkAudioTakes(const juce::File& directory)
{
    checkModel();
    ProjectSession session(directory.getChildFile("AudioTakes"));
    auto& engine = *te::Engine::getEngines()[0];
    auto& devices = engine.getDeviceManager();
    auto& io = devices.getHostedAudioDeviceInterface();
    te::HostedAudioDeviceInterface::Parameters params;
    params.inputChannels = 4; params.outputChannels = 4;
    params.sampleRate = 48000; params.blockSize = 128;
    io.initialise(params); io.prepareToPlay(params.sampleRate, params.blockSize);
    require(session.initialisePlayback().wasOk(), "initialise the software device");
    devices.setAllWaveInputsToNumChannels(2);
    devices.dispatchPendingUpdates();
    auto inputs = session.audioInputs();
    require(session.setAudioInputChannels(inputs[0].identifier, 1).wasOk(), "mono inputs");
    inputs = session.audioInputs();
    const auto mono = inputs[0], stereo = inputs.back();
    require(session.setCountIn(ProjectSession::CountIn::off).wasOk(), "no count-in");
    require(session.addAudioTrack().wasOk(), "Violin track");
    const auto violin = session.selectedTrackIdentity();
    require(session.renameTrack(violin, "Violin").wasOk() && session.setAudioInput(mono.identifier, violin).wasOk(), "Violin input");
    require(session.addAudioTrack().wasOk(), "Room track");
    const auto room = session.selectedTrackIdentity();
    require(session.renameTrack(room, "Room").wasOk() && session.setAudioInput(stereo.identifier, room).wasOk(), "Room input");
    require(session.toggleRecordArm(violin).wasOk() && session.toggleRecordArm(room).wasOk(), "both armed");
    require(session.setRecordMode(takes::Mode::newTake).wasOk() && session.effectiveRecordMode(room) == takes::Mode::newTake, "global New take");

    const int blockSize = params.blockSize;
    juce::int64 rendered = 0;
    juce::AudioBuffer<float> buffer(4, blockSize);
    juce::MidiBuffer noMidi;
    const auto feed = [&](double seconds)
    {
        const auto blocks = static_cast<int>(std::ceil(seconds * params.sampleRate / blockSize));
        for (int b = 0; b < blocks; ++b)
        {
            for (int c = 0; c < 4; ++c)
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto v = static_cast<float>(static_cast<double>((rendered + i) % 192000) / 192000.0);
                    buffer.setSample(c, i, c == 0 ? 0.5f * v : c == 1 ? 0.0f : c == 2 ? -0.5f * v : 0.25f * v);
                }
            io.processBlock(buffer, noMidi);
            rendered += blockSize;
        }
    };
    const auto partsOn = [&](const juce::ValueTree& track)
    {
        std::vector<PartInfo> result;
        int index = 0;
        while (session.trackIdentity(index).isValid() && session.trackIdentity(index) != track) ++index;
        for (const auto& part : session.parts()) if (part.track == index) result.push_back(part);
        return result;
    };
    const auto take = [&](double seconds) { require(session.seek(0).wasOk() && session.record().wasOk(), "record"); feed(seconds); session.stop(); };

    // Pass 1 on empty space: ordinary parts. Pass 2 over them: one part with two takes per track, linked.
    take(2.0);
    require(partsOn(violin).size() == 1 && !session.isAudioTakePart(partsOn(violin)[0].identity), "a single pass on empty space is an ordinary part");
    feed(0.37); // the next pass records other ramp values
    take(2.0);
    auto violinParts = partsOn(violin), roomParts = partsOn(room);
    require(violinParts.size() == 1 && roomParts.size() == 1, "New take keeps one part per track: " + juce::String(static_cast<int>(violinParts.size())));
    const auto vPart = violinParts[0].identity, rPart = roomParts[0].identity;
    require(session.isAudioTakePart(vPart) && session.partTakeCount(vPart) == 2 && session.trackTakeCount(violin) == 2, "two takes");
    require(session.takeGroupSize(vPart) == 2 && session.takeGroupSize(rPart) == 2, "recorded together: linked");
    const double start = violinParts[0].start, end = start + violinParts[0].length;
    require(session.takeRanges(vPart, 1).size() == 1 && session.takeRanges(vPart, 0).empty(), "the new take plays over its range");
    require(session.undo() && !session.isAudioTakePart(partsOn(violin)[0].identity) && session.redo() && session.isAudioTakePart(partsOn(violin)[0].identity),
        "one undo step for the pass");

    // Comp: take 1 over the middle on Violin; Room follows.
    const double a = start + (end - start) * 0.25, b = start + (end - start) * 0.6;
    require(session.compTake(violin, 0, a, b).wasOk(), "comp by range");
    require(session.takeRanges(rPart, 0).size() == 1 && std::abs(session.takeRanges(rPart, 0)[0].first - a) < 1.0e-6, "the group follows the comp");
    auto cuts = session.compCrossfades(vPart);
    require(cuts.size() == 2 && std::abs(cuts[0].seconds - 0.010) < 1.0e-9 && !cuts[0].own && !cuts[0].equalGain, "each cut crossfades at the 10 ms default");

    // Render Violin alone and compare with its takes' files.
    require(session.setTrackState({ room }, false, true).wasOk(), "mute Room");
    auto& edit = *engine.getActiveEdits().getEdits()[0];
    const double rate = params.sampleRate;
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    const auto samples = [&](int t)
    {
        const auto audio = session.takeAudio(vPart, t);
        require(audio.size() == 1, "one region per take");
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(audio[0].file));
        require(reader != nullptr, "read the take");
        juce::AudioBuffer<float> file(1, static_cast<int>(reader->lengthInSamples));
        reader->read(&file, 0, file.getNumSamples(), 0, true, false);
        const double offset = audio[0].fileOffset - session.secondsAtBeat(audio[0].start);
        return std::function<float(double)>([file, offset, rate](double t) mutable
        {
            const auto i = static_cast<int>(std::llround((t + offset) * rate));
            return i >= 0 && i < file.getNumSamples() ? file.getSample(0, i) : 0.0f;
        });
    };
    const auto takeA = samples(0), takeB = samples(1);
    const auto check = [&](const juce::String& what, double tolerance, std::function<float(double)> expected, juce::AudioBuffer<float>& audio,
                           std::initializer_list<double> times)
    {
        for (const auto t : times)
        {
            const auto got = audio.getSample(0, static_cast<int>(std::llround(t * rate)));
            require(std::abs(got - expected(t)) <= tolerance,
                what + " at " + juce::String(t, 4) + " s: " + juce::String(got, 6) + " vs " + juce::String(expected(t), 6));
        }
    };
    const double cut = session.secondsAtBeat(a), cutOut = session.secondsAtBeat(b), partStart = session.secondsAtBeat(start);
    auto audio = render(edit, rate, 512, session.secondsAtBeat(end) + 0.2);
    // The track's pan law sets the level: measured in the middle of a section.
    const double inB = partStart + (cut - partStart) * 0.5;
    const float unity = audio.getSample(0, static_cast<int>(std::llround(inB * rate))) / takeB(inB);
    require(unity > 0.3f && unity < 1.5f, "a level to compare with: " + juce::String(unity));
    const auto convex = [](double alpha) { return te::AudioFadeCurve::alphaToGainForType(te::AudioFadeCurve::convex, static_cast<float>(juce::jlimit(0.0, 1.0, alpha))); };
    const auto comp = [&](double fade, bool equalGain) -> std::function<float(double)>
    {
        return [&, fade, equalGain](double t)
        {
            const auto curve = [&](double alpha) { return equalGain ? static_cast<float>(juce::jlimit(0.0, 1.0, alpha)) : convex(alpha); };
            if (t < cut - fade / 2) return unity * takeB(t);
            if (t < cut + fade / 2) { const auto alpha = (t - (cut - fade / 2)) / fade; return unity * (takeB(t) * curve(1 - alpha) + takeA(t) * curve(alpha)); }
            return unity * takeA(t);
        };
    };
    check("before, across and after the first cut", 2.0e-3, comp(0.010, false), audio,
          { partStart + 0.1, cut - 0.004, cut - 0.001, cut, cut + 0.002, cut + 0.0045, cut + 0.05 });
    check("the second cut back to take 2", 2.0e-3, [&](double t) { return unity * takeB(t); }, audio, { cutOut + 0.01, cutOut + 0.2 });

    // A cut's own length and shape; the default for the other.
    require(session.setCompCrossfade(vPart, cuts[0].beat, 0.1).wasOk() && session.setCompCrossfadeShape(vPart, cuts[0].beat, true).wasOk(), "own crossfade");
    cuts = session.compCrossfades(vPart);
    require(cuts[0].own && std::abs(cuts[0].seconds - 0.1) < 1.0e-9 && cuts[0].equalGain && !cuts[1].own, "the cut keeps its own length and shape");
    audio = render(edit, rate, 512, session.secondsAtBeat(end) + 0.2);
    check("a 100 ms Equal gain crossfade", 2.0e-3, comp(0.1, true), audio, { cut - 0.06, cut - 0.04, cut - 0.01, cut, cut + 0.03, cut + 0.049, cut + 0.07 });
    require(session.setCompCrossfadeDefault(0).wasOk() && session.compCrossfades(vPart)[1].seconds == 0 && session.compCrossfades(vPart)[0].seconds > 0.09,
        "the default reaches only the cuts without their own length");
    require(session.undo() && std::abs(session.compCrossfadeDefault() - 0.010) < 1.0e-9, "the default is undoable");

    // Slip and take gain.
    require(session.slipTake(vPart, 0, 0.05).wasOk() && std::abs(session.takeSlip(vPart, 0) - 0.05) < 1.0e-9, "slip take 1 by 50 ms");
    audio = render(edit, rate, 512, session.secondsAtBeat(end) + 0.2);
    check("the slipped take plays its audio 50 ms later", 2.0e-3, [&](double t) { return unity * takeA(t - 0.05); }, audio, { cut + 0.2, cut + 0.4 });
    require(session.undo() && session.takeSlip(vPart, 0) == 0, "slip undone");

    // D77: the host's gain curve plays on every comp segment (content seconds), over take 2 and take 1 alike.
    require(session.canEditGainCurve(vPart) && session.setGainCurve(vPart, { { 0.0, -6.0, 0.0 } }).wasOk(), "D77 a -6 dB curve on the part with takes");
    session.syncGainStages();
    audio = render(edit, rate, 512, session.secondsAtBeat(end) + 0.2);
    const auto down = static_cast<float>(gainCurve::gainOf(-6.0));
    check("D77 the curve over take 2", 2.0e-3, [&](double t) { return unity * down * takeB(t); }, audio, { partStart + 0.1, inB });
    check("D77 the curve over take 1", 2.0e-3, [&](double t) { return unity * down * takeA(t); }, audio, { cut + 0.2, cut + 0.3 });
    require(session.undo() && session.gainCurvePoints(vPart).empty(), "D77 the curve is one undo step");
    session.syncGainStages();
    require(session.setTakeGain(violin, 0, -6).wasOk() && std::abs(session.takeGain(violin, 0) + 6) < 1.0e-9, "take gain");
    audio = render(edit, rate, 512, session.secondsAtBeat(end) + 0.2);
    check("take 1 at -6 dB", 2.0e-3, [&](double t) { return unity * takeA(t) * juce::Decibels::decibelsToGain(-6.0f); }, audio, { cut + 0.2, cut + 0.4 });
    check("take 2 unchanged", 2.0e-3, [&](double t) { return unity * takeB(t); }, audio, { partStart + 0.1 });
    require(session.undo() && session.takeGain(violin, 0) == 0, "gain undone");

    // Solo take: the whole part plays take 1; no undo step; the comp comes back.
    const auto undoName = edit.getUndoManager().getUndoDescription();
    require(session.setSoloTake(violin, 0).wasOk() && session.soloTake(violin) == 0, "solo take 1");
    audio = render(edit, rate, 512, session.secondsAtBeat(end) + 0.2);
    check("solo plays take 1 everywhere", 2.0e-3, [&](double t) { return unity * takeA(t); }, audio, { partStart + 0.1, cut + 0.2, cutOut + 0.2 });
    require(edit.getUndoManager().getUndoDescription() == undoName && session.takeRanges(vPart, 0).size() == 1, "solo is no undo step");
    require(session.setSoloTake(violin, std::nullopt).wasOk(), "solo off");
    audio = render(edit, rate, 512, session.secondsAtBeat(end) + 0.2);
    check("the comp plays again", 2.0e-3, [&](double t) { return unity * takeB(t); }, audio, { partStart + 0.1, cutOut + 0.2 });
    require(session.setSoloTake(violin, 1).wasOk() && session.useWholeTake({ vPart }, 1).wasOk() && !session.soloTake(violin), "a comp edit ends the solo");
    require(session.undo(), "back to the comp");

    // Move a cut: its own crossfade goes with it.
    const double moved = a + (b - a) * 0.2;
    require(session.moveCompBoundary(vPart, cuts[0].beat, moved).wasOk() && std::abs(session.compCrossfades(vPart)[0].beat - moved) < 1.0e-6
        && session.compCrossfades(vPart)[0].own, "the cut moves with its crossfade");
    require(session.undo(), "cut back");

    // Flatten: ordinary parts with D70 crossfades rendering as the comp did.
    const auto beforeFlatten = render(edit, rate, 512, session.secondsAtBeat(end) + 0.2);
    require(session.flattenComp({ vPart }).wasOk(), "flatten");
    violinParts = partsOn(violin);
    require(violinParts.size() == 3 && std::none_of(violinParts.begin(), violinParts.end(), [&](const auto& p) { return session.isAudioTakePart(p.identity); }),
        "three ordinary parts: " + juce::String(static_cast<int>(violinParts.size())));
    require(partsOn(room).size() == 3, "the group flattens together");
    const auto afterFlatten = render(edit, rate, 512, session.secondsAtBeat(end) + 0.2);
    float worst = 0;
    for (int i = 0; i < afterFlatten.getNumSamples(); ++i) worst = std::max(worst, std::abs(afterFlatten.getSample(0, i) - beforeFlatten.getSample(0, i)));
    require(worst < 1.0e-5f, "the flattened parts render as the comp: " + juce::String(worst));
    std::cout << "D76 render level " << unity << ", flatten vs comp worst difference " << worst << std::endl;
    require(session.undo() && session.isAudioTakePart(partsOn(violin)[0].identity) && partsOn(violin).size() == 1, "flatten undone");

    // Unlink, then a pass on Violin alone keeps Room as it is.
    require(session.unlinkTakes({ vPart }).wasOk() && session.takeGroupSize(vPart) == 0 && session.takeGroupSize(rPart) == 0, "unlinked");
    require(session.compTake(violin, 1, start, end).wasOk() && session.takeRanges(rPart, 0).size() == 1, "comping Violin leaves Room");
    require(session.undo() && session.undo() && session.takeGroupSize(vPart) == 2, "linked again");
    require(session.toggleRecordArm(room).wasOk(), "disarm Room");
    feed(0.21);
    take(1.0);
    require(session.partTakeCount(partsOn(violin)[0].identity) == 3 && session.takeGroupSize(partsOn(violin)[0].identity) == 0
        && session.takeGroupSize(rPart) == 0, "a pass without Room unlinks Violin");
    const auto notice = session.takeTakeGroupNotice();
    require(notice && notice->startsWith("Violin: unlinked from its take group"), "the pass says so: " + notice.value_or("none"));
    require(!session.takeTakeGroupNotice(), "the notice is taken once");

    // Delete take: the lane's take goes; down to one take the part flattens.
    const auto vHost = partsOn(violin)[0].identity;
    require(session.deleteTake({ vHost }, 2).wasOk() && session.partTakeCount(vHost) == 2, "delete take 3");
    require(session.deleteTake({ vHost }, 1).wasOk() && !session.isAudioTakePart(partsOn(violin)[0].identity), "one take left: an ordinary part");
    require(session.undo() && session.undo() && session.partTakeCount(partsOn(violin)[0].identity) == 3, "deletes undone");

    // Take to new track: the take's audio on a new audio track.
    const int tracksBefore = session.trackNames().size();
    require(session.takeToNewTrack({ partsOn(violin)[0].identity }, 0).wasOk() && session.trackNames().size() == tracksBefore + 1, "take to new track");
    require(session.trackNames().contains("Violin Take 1"), "named after the take");
    require(session.undo(), "undo take to new track");

    // Save and reopen: takes, comp, cut lengths, gains and the group survive.
    require(session.setTakeGain(violin, 1, 3).wasOk() && session.setCompCrossfade(rPart, session.compCrossfades(rPart)[0].beat, 0.05).wasOk(), "gain and cut");
    const auto document = directory.getChildFile("AudioTakes.composer");
    require(session.save(document).wasOk() && session.open(document).wasOk(), "save and reopen");
    const auto reVolin = session.trackIdentity(1), reRoom = session.trackIdentity(2);
    const auto reV = partsOn(reVolin), reR = partsOn(reRoom);
    require(reV.size() == 1 && session.partTakeCount(reV[0].identity) == 3 && std::abs(session.takeGain(reVolin, 1) - 3) < 1.0e-9, "Violin reopened");
    require(reR.size() == 1 && session.partTakeCount(reR[0].identity) == 2 && session.compCrossfades(reR[0].identity)[0].own
        && std::abs(session.compCrossfades(reR[0].identity)[0].seconds - 0.05) < 1.0e-9, "Room reopened with its cut");

    // Replace: the covered piece goes instead of being muted.
    require(session.setRecordMode(takes::Mode::replace).wasOk(), "Replace");
    require(session.addAudioTrack().wasOk(), "Cello track");
    const auto cello = session.selectedTrackIdentity();
    require(session.setAudioInput(mono.identifier, cello).wasOk(), "Cello input");
    if (session.recordArmed(reVolin)) require(session.toggleRecordArm(reVolin).wasOk(), "disarm Violin");
    if (session.recordArmed(reRoom)) require(session.toggleRecordArm(reRoom).wasOk(), "disarm Room");
    require(session.toggleRecordArm(cello).wasOk(), "arm Cello");
    take(2.0);
    require(session.seek(1).wasOk() && session.record().wasOk(), "record from beat 2");
    feed(0.6);
    session.stop();
    const auto celloParts = partsOn(cello);
    require(celloParts.size() == 3 && std::none_of(celloParts.begin(), celloParts.end(), [](const auto& p) { return p.muted; }),
        "Replace: two pieces of the old part and the new one, nothing muted: " + juce::String(static_cast<int>(celloParts.size())));

    // Loop New take: one take per complete pass, the last playing.
    require(session.setTrackRecordMode(cello, takes::Mode::newTake).wasOk(), "Cello's own mode: New take");
    require(session.setLocators(locator::Kind::loop, locator::Range { 16, 24 }).wasOk() && session.setLooping(true).wasOk(), "loop");
    require(session.seek(16).wasOk() && session.record().wasOk(), "loop take");
    feed(2.0 * (session.secondsAtBeat(24) - session.secondsAtBeat(16)) + 0.5);
    session.stop();
    require(session.setLooping(false).wasOk(), "loop off");
    const auto celloNow = partsOn(cello);
    const auto loopPart = std::find_if(celloNow.begin(), celloNow.end(), [&](const auto& p) { return p.start >= 15.9; });
    require(loopPart != celloNow.end() && session.partTakeCount(loopPart->identity) == 2, "two complete passes, two takes");
    require(session.takeRanges(loopPart->identity, 1).size() == 1, "the last pass plays");
    std::cout << "D76 audio takes: every check passed" << std::endl;
    devices.deviceManager.closeAudioDevice();
}
}
using audioTakesChecks::checkAudioTakes;
}
