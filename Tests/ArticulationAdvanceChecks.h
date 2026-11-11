#pragma once
#include "ArticulationPlaybackChecks.h"

namespace composer
{
class AdvanceTimingReceiver final : public PresetTestEffect
{
public:
    bool acceptsMidi() const override { return true; }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& events) override
    {
        audio.clear();
        for (const auto event : events)
        {
            const auto message = event.getMessage();
            if ((message.isNoteOn() || message.isNoteOff()) && message.getNoteNumber() >= 60)
                for (int ch = 0; ch < audio.getNumChannels(); ++ch)
                    if (juce::isPositiveAndBelow(event.samplePosition, audio.getNumSamples()))
                        audio.setSample(ch, event.samplePosition, message.isNoteOn() ? .75f : .25f);
        }
        events.clear();
    }
};

inline void checkArticulationAdvanceRender(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("D63AdvanceRender"));
    auto& edit = RackMidiChecks::liveEdit();
    const auto track = session.trackIdentity(0);
    te::Engine::getEngines()[0]->getPluginManager().createPluginInstance = [](const juce::PluginDescription& d, double, int, juce::String&) -> std::unique_ptr<juce::AudioPluginInstance>
    { return d.name == "D59.5 test effect" ? std::make_unique<AdvanceTimingReceiver>() : nullptr; };
    require(session.addInstrumentRack(track).wasOk(), "D63 Advance render: rack");
    const auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk()
        && session.addRackPlugin(rack, RackPresetChecks::testEffect(), {}).wasOk(), "D63 Advance render: Split and hosted receiver");
    const auto model = *session.rack(rack);
    const auto split = *RackMidiChecks::node(model, rackNode::articulationType);
    const auto host = std::find_if(model.nodes.begin(), model.nodes.end(), [](const auto& n) { return n.plugin; })->id;
    require(session.connectRack(rack, { ProjectSession::rackInput, 0, split.id, 0 }).wasOk()
        && session.connectRack(rack, { split.id, 0, host, 0 }).wasOk()
        && session.connectRack(rack, { host, 0, ProjectSession::rackOutput, 1 }).wasOk(), "D63 Advance render: actual MIDI/audio graph");
    const auto part = session.selectedPart();
    require(session.resizePart(part, 6).wasOk()
        && session.setArticulationDirection(part, { {}, 0, rack, split.id, split.outputs[0].via }).wasOk()
        && session.setRackNodeValue(rack, split.id, "advance1", 100).wasOk()
        && session.setRackNodeValue(rack, split.id, "skipFirst1", 1).wasOk(), "D63 Advance render: directed phrase configuration");
    std::vector<juce::ValueTree> notes;
    require(session.addNotes({ { 1.2, .7, 60, 90 }, { 1.8, .6, 62, 90 }, { 2.4, .4, 64, 90 } }, notes).wasOk(), "D63 Advance render: overlapping and adjacent notes");
    const auto file = directory.getChildFile("D63AdvanceTiming.wav");
    require(te::Renderer::renderToFile(edit, file, false), "D63 Advance render: real clip feed and hosted plugin render");
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    require(reader != nullptr, "D63 Advance render: output file");
    juce::AudioBuffer<float> audio(2, static_cast<int>(reader->lengthInSamples));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    for (double time : { .6, .8, 1.2 })
    {
        const int sample = static_cast<int>(std::llround(time * reader->sampleRate));
        require(audio.getMagnitude(0, sample - 2, 5) > .5f, "D63 Advance render: first and adjacent attacks on time, overlap 100 ms early");
    }
    for (double time : { .5, .9, 1.1 })
    {
        const int sample = static_cast<int>(std::llround(time * reader->sampleRate));
        require(audio.getMagnitude(0, sample - 2, 5) < .1f, "D63 Advance render: no normal-time duplicate or wrongly advanced phrase start");
    }
    require(session.takeArticulationPlaybackError().isEmpty(), "D63 Advance render: no hidden playback fault");
    te::Engine::getEngines()[0]->getPluginManager().createPluginInstance = {};
}

// D28 follow-up through the Articulation Split feed: a hosted receiver turns the CC1 it receives into
// a held audio level, so the render shows the ramp values that reached the plugin.
class ControllerLevelReceiver final : public PresetTestEffect
{
public:
    bool acceptsMidi() const override { return true; }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& events) override
    {
        int from = 0;
        const auto fill = [&](int to) { for (int ch = 0; ch < audio.getNumChannels(); ++ch) for (int i = from; i < to; ++i) audio.setSample(ch, i, level); from = to; };
        for (const auto event : events)
            if (const auto message = event.getMessage(); message.isController() && message.getControllerNumber() == 1)
            {
                fill(juce::jlimit(from, audio.getNumSamples(), event.samplePosition));
                level = static_cast<float>(message.getControllerValue()) / 127.0f;
            }
        fill(audio.getNumSamples());
        events.clear();
    }
    float level = 0;
};

inline void checkControllerRampAdvanceRender(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("D28RampAdvanceRender"));
    auto& edit = RackMidiChecks::liveEdit();
    const auto track = session.trackIdentity(0);
    te::Engine::getEngines()[0]->getPluginManager().createPluginInstance = [](const juce::PluginDescription& d, double, int, juce::String&) -> std::unique_ptr<juce::AudioPluginInstance>
    { return d.name == "D59.5 test effect" ? std::make_unique<ControllerLevelReceiver>() : nullptr; };
    require(session.addInstrumentRack(track).wasOk(), "D28 ramp Advance: rack");
    const auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk()
        && session.addRackPlugin(rack, RackPresetChecks::testEffect(), {}).wasOk(), "D28 ramp Advance: Split and hosted receiver");
    const auto model = *session.rack(rack);
    const auto split = *RackMidiChecks::node(model, rackNode::articulationType);
    const auto host = std::find_if(model.nodes.begin(), model.nodes.end(), [](const auto& n) { return n.plugin; })->id;
    require(session.connectRack(rack, { ProjectSession::rackInput, 0, split.id, 0 }).wasOk()
        && session.connectRack(rack, { split.id, 0, host, 0 }).wasOk()
        && session.connectRack(rack, { host, 0, ProjectSession::rackOutput, 1 }).wasOk(), "D28 ramp Advance: actual MIDI/audio graph");
    const auto part = session.selectedPart();
    require(session.resizePart(part, 6).wasOk()
        && session.setArticulationDirection(part, { {}, 0, rack, split.id, split.outputs[0].via }).wasOk()
        && session.setRackNodeValue(rack, split.id, "advance1", 100).wasOk(), "D28 ramp Advance: directed part with an Advance");
    std::vector<juce::ValueTree> notes;
    require(session.addNotes({ { 1.0, 2.0, 60, 90 } }, notes).wasOk()
        && session.setControllerPoints(part, 1, { { 1.0, 0 }, { 3.0, 127 } }).wasOk(), "D28 ramp Advance: a note under a CC1 ramp");
    const auto file = directory.getChildFile("D28RampAdvance.wav");
    require(te::Renderer::renderToFile(edit, file, false), "D28 ramp Advance: real clip feed and hosted plugin render");
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    require(reader != nullptr, "D28 ramp Advance: output file");
    juce::AudioBuffer<float> audio(2, static_cast<int>(reader->lengthInSamples));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    // 120 BPM: the ramp spans 0.5 s to 1.5 s (the existing D63 Advance moves the directed phrase, its
    // controllers included, 100 ms earlier). The level is normalised to its end, so the channel's pan law
    // does not matter; what matters is that many distinct values between the ends reached the plugin.
    const auto levelAt = [&](double seconds) { return audio.getSample(0, static_cast<int>(std::llround(seconds * reader->sampleRate))); };
    const auto top = levelAt(1.8);
    std::set<int> distinct;
    for (double t = .3; t < 1.6; t += .005) distinct.insert(juce::roundToInt(levelAt(t) / std::max(1.0e-6f, top) * 127.0f));
    require(top > .5f && levelAt(.3) < .01f && levelAt(.75) < levelAt(1.0) && levelAt(1.0) < levelAt(1.25)
        && std::abs(levelAt(1.0) / top - .5f) < .15f && distinct.size() > 100,
        "D28 ramp Advance: the hosted receiver gets the intermediate CC1 values");
    require(session.takeArticulationPlaybackError().isEmpty(), "D28 ramp Advance: no hidden playback fault");
    te::Engine::getEngines()[0]->getPluginManager().createPluginInstance = {};
}

inline void checkArticulationAdvance(const juce::File& directory)
{
    midi::ArticulationPhrases phrases;
    require(!phrases.attack(1, 0, 1, 2) && !phrases.attack(1, 0, 1, 2.5)
        && phrases.attack(1, 0, 1.5, 3), "D63 phrase: chord starts are on time; strictly later overlaps connect");
    require(!phrases.attack(1, 0, 3, 4) && !phrases.attack(1, 0, 5, 6), "D63 phrase: adjacent notes and gaps restart");
    require(!phrases.attack(2, 0, 5.1, 6) && !phrases.attack(1, 1, 5.2, 6)
        && !phrases.attack(1, 0, 5.3, 6), "D63 phrase: channels are independent and a row change restarts");
    require(!phrases.attack(1, 0, 1, 2), "D63 phrase: loop wrap restarts");

    ProjectSession session(directory.getChildFile("D63SkipFirst"));
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D63 Advance: instrument rack");
    const auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D63 Advance: Split");
    const auto node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    require(session.rackNodeValue(rack, node.id, "skipFirst1") == 0, "D63 Advance: legacy state defaults off");
    require(session.setRackNodeValue(rack, node.id, "skipFirst1", 1).wasOk()
        && session.undo() && session.rackNodeValue(rack, node.id, "skipFirst1") == 0
        && session.redo() && session.rackNodeValue(rack, node.id, "skipFirst1") == 1,
        "D63 Advance: checkbox has one undo step");
    require(session.setRackNodeValue(rack, node.id, "skipFirst1", 2).failed(), "D63 Advance: invalid setting rejected");
    auto& split = dynamic_cast<rackNode::ArticulationSplitNode&>(*RackMidiChecks::plugin(rack, node.id));
    struct Heard { int pitch; bool on; std::int64_t sample; };
    const auto run = [&](bool directed, bool enabled, double locate, bool editHeld, double rate)
    {
        require(session.setRackNodeValue(rack, node.id, "advance1", 100).wasOk()
            && session.setRackNodeValue(rack, node.id, "skipFirst1", enabled ? 1 : 0).wasOk()
            && session.setRackNodeValue(rack, node.id, "advance2", 100).wasOk()
            && session.setRackNodeValue(rack, node.id, "skipFirst2", 1).wasOk()
            && session.setRackNodeValue(rack, node.id, "articulation", 0).wasOk(), "D63 Advance: configuration");
        split.initialise({ {}, rate, 480 });
        midi::DirectionSnapshot snapshot; snapshot.target = 123; snapshot.epoch = 1;
        snapshot.parts.push_back({ 99, 0, 100, { { 0, 100, 0, 100, 0 } } });
        advance::Timeline timeline;
        const auto note = [&](int pitch, double start, double end)
        {
            midi::AttackContext context; context.part = 99; context.target = 123; context.epoch = 1;
            context.directed = directed; context.position = midi::AttackContext::Position::editSeconds; context.sourceTime = start;
            timeline.push_back({ start, end, juce::MidiMessage::noteOn(1, pitch, (juce::uint8) 90), context });
            timeline.push_back({ end, 0, juce::MidiMessage::noteOff(1, pitch), context });
        };
        note(60, .6, .95); note(62, .9, 1.2); note(64, 1.2, 1.4);
        note(65, 1.6, 1.9); note(67, 1.6, 1.9); note(69, 1.8, 2.1); note(71, 2.2, 2.5);
        note(72, 2.55, 2.8); note(74, 2.6, 2.9);
        std::stable_sort(timeline.begin(), timeline.end(), [](const auto& a, const auto& b)
        { return a.time != b.time ? a.time < b.time : a.message.isNoteOff() && !b.message.isNoteOff(); });
        auto& feed = *split.feed;
        double readTo = locate;
        std::vector<Heard> heard;
        for (int block = 0; block < static_cast<int>(rate * 3.1 / 480); ++block)
        {
            const auto reference = static_cast<std::int64_t>(block) * 480;
            const double time = locate + static_cast<double>(reference) / rate;
            ++feed.serial; feed.blockStart = reference; feed.blockSamples = 480; feed.sampleRate = rate;
            feed.reset = block == 0; feed.rebuilt = enabled && locate == 0 && block == 80;
            feed.resetTime = feed.rebuilt ? time : locate; feed.advanced = true;
            if (feed.rebuilt) readTo = time;
            feed.directions = &snapshot; feed.timeline = &timeline; feed.events.clear();
            const auto due = [&](double t) { return static_cast<std::int64_t>(std::llround((t - locate) * rate)); };
            if (block == 0)
                for (const auto& event : timeline)
                    if (event.message.isNoteOn() && event.time < locate && event.offTime > locate)
                        feed.events.push_back({ 0, event.message, event.context, event.time, event.offTime });
            const auto readEnd = time + 480 / rate + advance::readAhead;
            for (const auto& event : timeline)
                if (event.time >= readTo && event.time < readEnd)
                    feed.events.push_back({ due(event.time), event.message, event.context, event.time, event.offTime });
            readTo = readEnd;
            if (editHeld && block == 65)
            {
                snapshot.parts[0].spans[0].row = 1;
                require(session.setRackNodeValue(rack, node.id, "advance1", 200).wasOk()
                    && session.setRackNodeValue(rack, node.id, "skipFirst1", 0).wasOk()
                    && session.setRackNodeValue(rack, node.id, "articulation", 1).wasOk(), "D63 Advance: edit during held notes");
            }
            te::MidiMessageArray output; output.reserve(midi::eventCapacity);
            juce::AudioBuffer<float> audio(2, 480);
            te::PluginRenderContext context(&audio, 0, 480, &output, 0, {}, true, false, false, false);
            split.applyToBuffer(context);
            for (const auto& message : output)
                if ((message.isNoteOn() || message.isNoteOff()) && message.getNoteNumber() >= 60)
                    heard.push_back({ message.getNoteNumber(), message.isNoteOn(), reference + static_cast<std::int64_t>(std::llround(message.getTimeStamp() * rate)) });
        }
        require(!split.directionOverflow.exchange(false), "D63 Advance: no capacity failure");
        split.feed->timeline = nullptr; split.feed->directions = nullptr;
        return heard;
    };
    for (bool directed : { false, true }) for (bool enabled : { false, true })
    {
        const auto heard = run(directed, enabled, 0, false, 48000);
        require(heard.size() == 18, "D63 Advance: exactly one attack and release per note");
        for (const auto& event : heard)
        {
            const int i = event.pitch == 60 ? 0 : event.pitch == 62 ? 1 : event.pitch == 64 ? 2 : event.pitch == 65 ? 3 : event.pitch == 67 ? 4 : event.pitch == 69 ? 5 : event.pitch == 71 ? 6 : event.pitch == 72 ? 7 : 8;
            const double on[] { .6, .9, 1.2, 1.6, 1.6, 1.8, 2.2, 2.55, 2.6 }, off[] { .95, 1.2, 1.4, 1.9, 1.9, 2.1, 2.5, 2.8, 2.9 };
            const auto shift = !enabled || i == 1 || i == 5 ? .1 : i == 8 ? .05 : 0;
            require(event.sample == std::llround(((event.on ? on[i] : off[i]) - shift) * 48000),
                "D63 Advance: first/chord/gap/adjacent on time, only overlaps early; releases retain effective shift");
        }
    }
    for (bool directed : { false, true })
    {
        const auto heard = run(directed, true, .92, false, 44100);
        int resumed = 0;
        for (const auto& event : heard)
        {
            if (event.on && event.sample == 0 && (event.pitch == 60 || event.pitch == 62)) ++resumed;
            if (!event.on && (event.pitch == 60 || event.pitch == 62))
                require(event.sample == std::llround(((event.pitch == 60 ? .95 : 1.1) - .92) * 44100),
                    "D63 Advance: chase preserves original first/transition release at another sample rate");
        }
        require(resumed == 2, "D63 Advance: locate resumes both original attacks once");
        const auto changed = run(directed, true, 0, true, 48000);
        for (const auto& event : changed)
        {
            if (!event.on && event.pitch == 60) require(event.sample == 45600, "D63 Advance: editing while held cannot retime the first note release");
            if (event.on && event.pitch == 62) require(event.sample == 43200, "D63 Advance: rebuild uses held row ownership; another row starts a new phrase");
        }
    }
    require(session.setRackNodeValue(rack, node.id, "skipFirst2", 1).wasOk()
        && session.removeArticulationRow(rack, node.id, 0).wasOk()
        && session.rackNodeValue(rack, node.id, "skipFirst1") == 1
        && session.rackNodeValue(rack, node.id, "skipFirst2") == 0,
        "D63 Advance: row deletion moves the option and clears the unused row");
    require(session.undo() && session.rackNodeValue(rack, node.id, "skipFirst2") == 1, "D63 Advance: row deletion undo restores option");
    const auto document = directory.getChildFile("SkipFirst.composer");
    require(session.save(document).wasOk() && session.open(document).wasOk()
        && session.rackNodeValue(rack, node.id, "skipFirst2") == 1, "D63 Advance: document round trip");
    const auto preset = session.rackPreset(rack);
    juce::String replacement;
    require(session.loadRackPreset(session.trackIdentity(0), preset, {}, true, &replacement).wasOk(), "D63 Advance: preset import");
    const auto restored = *RackMidiChecks::node(*session.rack(replacement), rackNode::articulationType);
    require(session.rackNodeValue(replacement, restored.id, "skipFirst2") == 1, "D63 Advance: preset preserves option");
}
}
