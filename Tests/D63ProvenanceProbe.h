#pragma once
#include "RackPerformanceChecks.h"
#include <tracktion_graph/tracktion_graph.h>
#include <tracktion_engine/playback/graph/tracktion_TracktionEngineNode.h>
#include <tracktion_engine/playback/graph/tracktion_MidiNode.h>
#include <tracktion_engine/playback/graph/tracktion_LoopingMidiNode.h>

namespace composer
{
// B1 feasibility diagnostic, explicitly invoked, not a test endorsing lost ownership.
// Exit 2 means the approved per-part contract needs replanning; exit 1 is a probe failure.
inline bool probeD63Provenance(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("D63Provenance"));
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D63 probe: instrument rack");
    const auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::arpeggiatorType, {}).wasOk(), "D63 probe: native arpeggiator");
    const auto id = RackMidiChecks::node(*session.rack(rack), rackNode::arpeggiatorType)->id;
    auto& arp = *RackMidiChecks::plugin(rack, id);
    arp.initialise({ {}, 48000.0, 512 });
    constexpr te::MPESourceID a = 0xD6300001u, b = 0xD6300002u;

    const auto firstStroke = [&](std::initializer_list<te::MPESourceID> sources, bool directed = false)
    {
        arp.reset();
        te::MidiMessageArray midi;
        for (const auto source : sources)
        {
            te::MidiMessageWithSource message(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), source);
            if (directed && source == a) message.composerAttack = { 11, 22, 33, -2.0, 0.0, true, false };
            midi.add(std::move(message), 0.0);
        }
        juce::AudioBuffer<float> audio(2, 512);
        te::PluginRenderContext context(&audio, 0, 512, &midi, 0.0, {}, false, false, false, false);
        arp.applyToBuffer(context);
        std::vector<te::MidiMessageWithSource> ons;
        for (const auto& message : midi) if (message.isNoteOn()) ons.push_back(message);
        return ons;
    };
    const auto fromA = firstStroke({ a });
    const auto fromB = firstStroke({ b });
    const auto together = firstStroke({ a, b });
    const auto reversed = firstStroke({ b, a });
    require(fromA.size() == 1 && fromB.size() == 1 && !together.empty(), "D63 probe: audible first strokes");
    const auto sameOutput = [](const te::MidiMessageWithSource& x, const te::MidiMessageWithSource& y)
    {
        return x.mpeSourceID == y.mpeSourceID && x.getTimeStamp() == y.getTimeStamp()
            && x.getRawDataSize() == y.getRawDataSize()
            && std::equal(x.getRawData(), x.getRawData() + x.getRawDataSize(), y.getRawData());
    };
    const bool indistinguishable = sameOutput(fromA.front(), fromB.front());
    const bool merged = together.size() == 1 && sameOutput(together.front(), fromA.front());
    require(reversed.size() == 1 && sameOutput(reversed.front(), together.front()),
            "D63 probe: mixed unison output is independent of contribution order");
    for (const auto& stroke : { firstStroke({ a, b }, true), firstStroke({ b, a }, true) })
    {
        require(stroke.size() == 1, "D63 context: one merged voice");
        const auto& context = stroke.front().composerAttack;
        require(context.isDirected() && context.part == 11 && context.target == 22 && context.epoch == 33
                && context.sourceTime == -2.0 && context.generated && context.generatedBeat == 0.0,
                "D63 context: opted-in contribution wins in either order without losing original attack");
    }

    const auto block = [&](std::initializer_list<te::MidiMessageWithSource> messages)
    {
        te::MidiMessageArray midi;
        for (const auto& message : messages) midi.add(message, 0.0);
        juce::AudioBuffer<float> audio(2, 512);
        te::PluginRenderContext context(&audio, 0, 512, &midi, 0.0, {}, false, false, false, false);
        arp.applyToBuffer(context);
        return midi;
    };
    const auto event = [&](te::MPESourceID source, bool on)
    {
        te::MidiMessageWithSource message(on ? juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100) : juce::MidiMessage::noteOff(1, 60), source);
        if (source == a) message.composerAttack = { 11, 22, 33, -2.0, 0.0, true, false };
        return message;
    };
    for (const auto released : { a, b })
    {
        firstStroke({ a, b }, true);
        block({ event(released, false) });
        bool sawNext = false, sawOff = false;
        for (int i = 0; i < 14; ++i)
            for (const auto& message : block({}))
            {
                if (message.isNoteOff())
                {
                    require(message.composerAttack.isDirected(), "D63 context: first generated release keeps its attack authority");
                    sawOff = true;
                }
                if (message.isNoteOn())
                {
                    require(message.composerAttack.isDirected() == (released == b),
                            "D63 context: remaining contribution controls subsequent attacks");
                    sawNext = true;
                }
            }
        require(sawNext && sawOff, "D63 context: release one contributor preserves the other and pending cleanup");
        block({ event(released == a ? b : a, false) });
        for (int i = 0; i < 14; ++i)
            for (const auto& message : block({})) require(!message.isNoteOn(), "D63 context: final contributor release ends generated attacks");
    }
    composer::midi::Contributions bounded;
    for (size_t i = 0; i < composer::midi::Contributions::capacity; ++i)
        require(bounded.press(60, static_cast<std::uint32_t>(i + 1), {}), "D63 context: contribution capacity");
    require(!bounded.press(60, 9999, {}), "D63 context: overflow refused before write");
    arp.reset();
    auto upper = event(a, true);
    upper.setNoteNumber(72);
    block({ event(b, true), upper });
    bool upperAttack = false;
    for (int i = 0; i < 14; ++i)
        for (const auto& message : block({}))
            if (message.isNoteOn() && message.getNoteNumber() == 72)
            {
                require(message.composerAttack.isDirected(), "D63 context: octave-equivalent input keeps its own authority");
                upperAttack = true;
            }
    require(upperAttack, "D63 context: native cycle reaches upper input");
    for (const auto recovery : { 0, 1, 2 })
    {
        arp.reset();
        te::MidiMessageArray saturated;
        for (size_t i = 0; i <= composer::midi::Contributions::capacity; ++i)
            saturated.addMidiMessage(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), 0.0, static_cast<te::MPESourceID>(i + 1000));
        juce::AudioBuffer<float> audio(2, 512);
        te::PluginRenderContext context(&audio, 0, 512, &saturated, 0.0, {}, false, false, false, false);
        arp.applyToBuffer(context);
        require(!saturated.isEmpty(), "D63 context: ordinary saturation retains legacy MIDI");
        if (recovery == 1)
        {
            saturated.clear();
            saturated.isAllNotesOff = true;
            arp.applyToBuffer(context);
        }
        else if (recovery == 0) arp.reset();
        else
        {
            auto cleanup = block({ event(a, true) });
            require(dynamic_cast<rackNode::ArpeggiatorNode&>(arp).contextOverflow.load(), "D63 context: missing directed accounting reports a latched fault");
            require(RackPerformanceChecks::noteOffs(cleanup) == 1, "D63 context: overflow cleans up the generated voice");
        }
        auto recovered = block({ event(a, true) });
        bool directed = false;
        for (int i = 0; i < 14; ++i)
        {
            for (const auto& message : recovered) if (message.isNoteOn()) directed = message.composerAttack.isDirected();
            recovered = block({});
        }
        require(directed, "D63 context: reset, panic and overflow cleanup recover complete contribution accounting");
    }

    // Real source nodes and graph processing, including sustained reconstruction after a locate.
    composer::midi::AttackContext reconstructed;
    std::optional<te::MidiMessageWithSource> reconstructedAttack;
    for (const bool looped : { false, true })
        for (const bool mpe : { false, true })
        {
            tracktion::graph::PlayHead playHead;
            tracktion::graph::PlayHeadState playHeadState(playHead);
            te::ProcessState state(playHeadState, arp.edit.tempoSequence);
            juce::MidiMessageSequence sequence;
            auto note = juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100);
            note.setTimeStamp(looped ? 1.5 : 0.5);
            sequence.addEvent(note);
            auto release = juce::MidiMessage::noteOff(1, 60);
            release.setTimeStamp(looped ? 3.5 : 4.0);
            sequence.addEvent(release);
            sequence.updateMatchedPairs();
            const auto clipID = te::EditItemID::fromRawID(1234);
            std::unique_ptr<tracktion::graph::Node> node;
            if (looped)
                node.reset(new te::LoopingMidiNode(std::vector<juce::MidiMessageSequence> { sequence },
                    juce::Range<int>(1, 2), mpe, te::BeatRange(te::BeatPosition::fromBeats(20), te::BeatPosition::fromBeats(40)),
                    te::BeatRange(te::BeatPosition::fromBeats(1), te::BeatPosition::fromBeats(5)), te::BeatDuration::fromBeats(0.25),
                    te::LiveClipLevel(), state, clipID, te::QuantisationType(), nullptr, 0.0f));
            else
                node = std::make_unique<te::MidiNode>(std::vector<juce::MidiMessageSequence> { sequence }, te::MidiList::TimeBase::seconds,
                    juce::Range<int>(1, 2), mpe, juce::Range<double>(10.0, 20.0), te::LiveClipLevel(), state, clipID);
            tracktion::graph::SimpleNodePlayer player(std::move(node), 48000.0, 512);
            // At 120 BPM: locate inside the second repetition, after its attack at beat 24.25.
            const auto seek = static_cast<std::int64_t>((looped ? 12.5 : 11.0) * 48000.0);
            playHead.play({ seek, seek + 48000 }, false);
            state.update(48000.0, { 0, 512 }, te::ProcessState::UpdateContinuityFlags::yes);
            te::MidiMessageArray output;
            player.process({ 512, { 0, 512 }, { {}, output } });
            int attacks = 0;
            for (const auto& message : output)
                if (message.isNoteOn())
                {
                    const auto& context = message.composerAttack;
                    require(context.part == 1234 && !context.isDirected(), "D63 source: real clip identity without opting old clips in");
                    require(context.position == (looped ? composer::midi::AttackContext::Position::editBeats : composer::midi::AttackContext::Position::editSeconds),
                            "D63 source: explicit original-attack position units");
                    require(std::abs(context.sourceTime - (looped ? 24.25 : 10.5)) < 1.0e-8,
                            "D63 source: original attack survives locate, clip offset and loop reconstruction");
                    require(message.getTimeStamp() < 0.001, "D63 source: reconstructed MIDI remains at the located block start");
                    reconstructed = context;
                    reconstructedAttack = message;
                    ++attacks;
                }
            require(attacks == 1, "D63 source: one real reconstructed sustained attack");
        }
    arp.reset();
    block({ *reconstructedAttack });
    bool generatedFromSource = false;
    for (int i = 0; i < 14; ++i)
        for (const auto& message : block({}))
            if (message.isNoteOn())
            {
                require(message.composerAttack.part == reconstructed.part
                        && message.composerAttack.sourceTime == reconstructed.sourceTime
                        && message.composerAttack.position == reconstructed.position
                        && message.composerAttack.generated,
                        "D63 source path: native Arpeggiator retains the actual reconstructed source attack");
                generatedFromSource = true;
            }
    require(generatedFromSource, "D63 source path: actual upstream reconstruction generates MIDI");
    std::cout << "D63 B1 provenance: source A=" << a << ", source B=" << b
              << ", output A=" << fromA.front().mpeSourceID << ", output B=" << fromB.front().mpeSourceID
              << ", simultaneous unison attacks=" << together.size() << '\n';
    // A denotes an opted-in part requesting Legato; B denotes an ordinary part or live input.
    // There is only one explicit direction, so this case has no conflicting D63 spans.
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D63 probe: downstream Split");
    const auto art = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    auto& split = *RackMidiChecks::plugin(rack, art.id);
    split.initialise({ {}, 48000.0, 512 });
    std::vector<te::Plugin*> outlets;
    for (const auto& output : art.outputs)
    {
        auto* outlet = RackMidiChecks::plugin(rack, output.via);
        require(outlet != nullptr, "D63 probe: real Split outlet");
        outlet->initialise({ {}, 48000.0, 512 });
        outlets.push_back(outlet);
    }
    const auto routeGenerated = [&](int activeRow)
    {
        require(session.setRackNodeValue(rack, art.id, "articulation", activeRow).wasOk(), "D63 probe: Active row");
        split.reset();
        te::MidiMessageArray midi;
        for (const auto& message : together) midi.add(message);
        juce::AudioBuffer<float> audio(2, 512);
        te::PluginRenderContext context(&audio, 0, 512, &midi, 0.0, {}, false, false, false, false);
        split.applyToBuffer(context);
        std::array<int, 2> attacks {};
        for (size_t row = 0; row < outlets.size(); ++row)
        {
            te::MidiMessageArray copy;
            copy.copyFrom(midi);
            te::PluginRenderContext each(&audio, 0, 512, &copy, 0.0, {}, false, false, false, false);
            outlets[row]->applyToBuffer(each);
            for (const auto& message : copy)
                if (message.isNoteOn() && message.getNoteNumber() == 60) ++attacks[row];
        }
        return attacks;
    };
    const auto ordinary = routeGenerated(1);
    const auto globalDirection = routeGenerated(0);
    require(ordinary == std::array<int, 2> { 0, 1 } && globalDirection == std::array<int, 2> { 1, 0 },
            "D63 probe: one merged attack takes exactly one real Split outlet");
    auto& advanceSplit = dynamic_cast<rackNode::ArticulationSplitNode&>(split);
    split.reset();
    require(session.setRackNodeValue(rack, art.id, "advance1", 100).wasOk(), "D63 advance: configured early row");
    advanceSplit.feed->blockStart = 0;
    advanceSplit.feed->sampleRate = 48000;
    advanceSplit.feed->reset = true;
    ++advanceSplit.feed->serial;
    advanceSplit.feed->events = {
        { 100, juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), reconstructed },
        { 200, juce::MidiMessage::noteOff(1, 60), {} }
    };
    te::MidiMessageArray advanced;
    juce::AudioBuffer<float> advanceAudio(2, 512);
    te::PluginRenderContext advanceContext(&advanceAudio, 0, 512, &advanced, 0.0, {}, false, false, false, false);
    split.applyToBuffer(advanceContext);
    int advancedEvents = 0;
    for (const auto& message : advanced)
        if (message.getNoteNumber() == 60 && (message.isNoteOn() || message.isNoteOff()))
        {
            require(message.composerAttack.part == reconstructed.part
                    && message.composerAttack.sourceTime == reconstructed.sourceTime
                    && message.composerAttack.position == reconstructed.position,
                    "D63 advance: queued note and owned release retain reconstructed original attack");
            ++advancedEvents;
        }
    require(advancedEvents == 2, "D63 advance: real scheduling emits one on and one off");
    std::cout << "D63 mixed authority (A=directed Legato, B=ordinary/live Staccato): "
              << "ordinary Active yields [Legato=" << ordinary[0] << ", Staccato=" << ordinary[1]
              << "]; forcing global Legato yields [Legato=" << globalDirection[0] << ", Staccato=" << globalDirection[1] << "]\n";
    require(indistinguishable && merged, "D63 context: legacy generator merge behavior preserved");
    std::cout << "D63 typed source/generator/advance checks passed: source identity and original attack survive "
                 "MPE/non-MPE reconstruction, loop/offset, native generation and early scheduling. "
                 "Direction snapshots, track/rack graph integration and full playback acceptance remain unverified.\n";
    return false;
}
}
