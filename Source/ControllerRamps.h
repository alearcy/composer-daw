#pragma once
// D28 follow-up: controller segments ramp in playback. The part keeps only its authored points (and
// each segment's bend); the values between them are generated on the message thread whenever Tracktion
// builds a playback or export sequence, and for the D31 chase snapshot. Nothing here runs on the
// audio thread.
#include "ControllerCurve.h"
#include <tracktion_engine/tracktion_engine.h>
#include <map>

namespace composer::controller
{
// The bend of the segment starting at a controller event, on Tracktion's own CONTROL tree so it saves,
// copies, splits and undoes with the point. An absent property is a straight segment.
inline const juce::Identifier curveProperty ("composerCurve");

inline double curveOf (const tracktion::MidiControllerEvent& event)
{
    return isContinuous (event.getType())
        ? juce::jlimit (-curve::maximumBend, curve::maximumBend, static_cast<double> (event.state.getProperty (curveProperty, 0.0)))
        : 0.0;
}

// MidiControllerEvent::getEditBeats for a list beat that has no event of its own.
inline tracktion::BeatPosition editBeatOf (const tracktion::MidiClip& clip, double listBeat)
{
    return clip.getQuantisation().roundBeatToNearest (tracktion::BeatPosition::fromBeats (listBeat)
                                                      - tracktion::toDuration (clip.getLoopStartBeats())
                                                      + tracktion::toDuration (clip.getContentStartBeat()));
}

// Every continuous lane's played values strictly between its authored events, in list beats:
// emit (type, beat, value). With `repetition` > 0 the list repeats every that many beats (a looped
// clip's sequence), and a segment that crosses into the next repetition does not ramp.
template <typename Emit>
void forEachRamp (const tracktion::MidiList& list, double repetition, Emit&& emit)
{
    std::map<int, std::vector<Point>> lanes;
    for (auto* event : list.getControllerEvents())
        if (event != nullptr && isContinuous (event->getType()))
            lanes[event->getType()].push_back ({ event->getBeatPosition().inBeats(),
                                                 editableValue (event->getType(), event->getControllerValue()), curveOf (*event) });
    const auto repetitionOf = [repetition] (double beat) { return repetition > 0 ? std::floor (beat / repetition + 1.0e-9) : 0.0; };
    for (auto& [type, points] : lanes)
    {
        std::stable_sort (points.begin(), points.end(), [] (const Point& a, const Point& b) { return a.beat < b.beat; });
        for (size_t i = 0; i + 1 < points.size(); ++i)
        {
            if (repetitionOf (points[i].beat) != repetitionOf (points[i + 1].beat)) continue;
            forEachRampValue (type, points[i], points[i + 1], [&, laneType = type] (double beat, int value) { emit (laneType, beat, value); });
        }
    }
}

inline juce::MidiMessage rampMessage (int channel, int type, int value)
{
    if (isPitchBend (type)) return juce::MidiMessage::pitchWheel (channel, juce::jlimit (0, 16383, value));
    if (type == channelPressureType) return juce::MidiMessage::channelPressureChange (channel, juce::jlimit (0, 127, value));
    return juce::MidiMessage::controllerEvent (channel, type, juce::jlimit (0, 127, value));
}

// EngineBehaviour::createPlaybackMidiSequence: Tracktion's own sequence plus the ramp values, inside the
// same window and with the same time mapping MidiList::createDefaultPlaybackMidiSequence uses.
inline juce::MidiMessageSequence withRamps (const tracktion::MidiList& list, tracktion::MidiClip& clip,
                                            tracktion::MidiList::TimeBase timeBase, juce::MidiMessageSequence authored)
{
    namespace te = tracktion;
    auto& ts = clip.edit.tempoSequence;
    const auto contentStart = clip.getContentStartBeat();
    const auto allowance = te::BeatDuration::fromBeats (0.5);
    const bool raw = timeBase == te::MidiList::TimeBase::beatsRaw;
    const auto first = raw ? list.getFirstBeatNumber() - allowance
                           : te::toPosition (ts.toBeats (clip.getPosition().getStart()) - contentStart - allowance);
    const auto last = raw ? list.getLastBeatNumber() + allowance
                          : te::toPosition (ts.toBeats (clip.getPosition().getEnd()) - contentStart + allowance);
    const auto timeOf = [&] (double beat)
    {
        if (raw) return beat;
        const auto edit = editBeatOf (clip, beat);
        if (timeBase == te::MidiList::TimeBase::beats)
            return std::max (0.0, (edit - te::toDuration (clip.getStartBeat())).inBeats());
        return std::max (0.0, (ts.toTime (edit) - te::toDuration (clip.getPosition().getStart())).inSeconds());
    };
    // Only the looped copy repeats; the raw list is looped by the playback node itself.
    const auto repetition = clip.isLooping() && &list != &clip.getSequence() ? clip.getLoopLengthBeats().inBeats() : 0.0;
    const auto channel = list.getMidiChannel().getChannelNumber();
    std::vector<juce::MidiMessage> ramps;
    forEachRamp (list, repetition, [&] (int type, double beat, int value)
    {
        if (beat < first.inBeats() || beat >= last.inBeats()) return;
        auto message = rampMessage (channel, type, value);
        message.setTimeStamp (timeOf (beat));
        ramps.push_back (message);
    });
    if (ramps.empty()) return authored;
    std::stable_sort (ramps.begin(), ramps.end(), [] (const auto& a, const auto& b) { return a.getTimeStamp() < b.getTimeStamp(); });
    // Merged in time order so every insertion lands at the end; authored events go first on a tie.
    juce::MidiMessageSequence merged;
    size_t next = 0;
    for (int i = 0; i < authored.getNumEvents(); ++i)
    {
        const auto& message = authored.getEventPointer (i)->message;
        for (; next < ramps.size() && ramps[next].getTimeStamp() < message.getTimeStamp(); ++next) merged.addEvent (ramps[next]);
        merged.addEvent (message);
    }
    for (; next < ramps.size(); ++next) merged.addEvent (ramps[next]);
    return merged;
}
}
