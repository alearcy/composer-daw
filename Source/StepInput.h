#pragma once
#include "ProjectSession.h"
#include <array>

namespace composer
{
// D103: step input on the message thread. Keys pressed together form one step; when every key of the
// step is up its notes are written at the cursor (the playhead) as one undo step and the cursor
// advances by the step length. Rest, Back and Tie walk the steps of this step-input session.
class StepInput
{
public:
    struct Settings
    {
        int value = 8;                        // 1, 2, 4 … 64
        grid::Feel feel = grid::Feel::straight;
        bool fixedVelocity = false;
        int velocity = 100;
        bool operator==(const Settings&) const = default;
    };
    static juce::String toJson(const Settings& s)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty("value", s.value);
        o->setProperty("feel", s.feel == grid::Feel::triplet ? 1 : s.feel == grid::Feel::dotted ? 2 : 0);
        o->setProperty("fixed", s.fixedVelocity);
        o->setProperty("velocity", s.velocity);
        return juce::JSON::toString(juce::var(o), true);
    }
    static Settings fromJson(const juce::String& text)
    {
        Settings s;
        const auto v = juce::JSON::parse(text);
        if (!v.isObject()) return s;
        const int value = static_cast<int>(v["value"]);
        if (value == 1 || value == 2 || value == 4 || value == 8 || value == 16 || value == 32 || value == 64) s.value = value;
        const int feel = static_cast<int>(v["feel"]);
        s.feel = feel == 1 ? grid::Feel::triplet : feel == 2 ? grid::Feel::dotted : grid::Feel::straight;
        s.fixedVelocity = static_cast<bool>(v["fixed"]);
        if (v.hasProperty("velocity")) s.velocity = std::clamp(static_cast<int>(v["velocity"]), 1, 127);
        return s;
    }

    explicit StepInput(ProjectSession& s) : session(s) {}
    Settings settings;

    bool active() const { return on; }
    const juce::ValueTree& part() const { return activePart; }
    double cursor() const { return session.positionInBeats(); }
    double stepLength() const
    {
        // A step may cross a bar line, so it is never cut at the bar as a grid step is.
        const auto beats = 4.0 / settings.value;
        return settings.feel == grid::Feel::triplet ? beats * 2.0 / 3.0 : settings.feel == grid::Feel::dotted ? beats * 1.5 : beats;
    }

    // `start` is the playhead rounded down to the snap grid; it is moved into the active part.
    juce::Result start(double startBeat)
    {
        const auto part = session.selectedPart();
        if (!part.isValid()) return juce::Result::fail("Select a MIDI part before step input.");
        if (session.isPlaying() || session.isRecording()) return juce::Result::fail("Stop the transport before step input.");
        double partStart = 0;
        for (const auto& p : session.parts()) if (p.identity == part) partStart = p.start;
        reset();
        activePart = part;
        on = true;
        return session.moveTransport(std::max(startBeat, partStart));
    }
    void stop() { reset(); }

    juce::Result note(const step::Event& e)
    {
        if (!on || e.pitch < 0 || e.pitch > 127) return juce::Result::ok();
        const auto p = static_cast<size_t>(e.pitch);
        if (e.on)
        {
            if (held[p]) return juce::Result::ok();
            held[p] = true;
            ++heldCount;
            // A key pressed again within the same step is ignored.
            if (std::none_of(pending.begin(), pending.end(), [&](const auto& n) { return n.first == e.pitch; }))
                pending.emplace_back(e.pitch, settings.fixedVelocity ? settings.velocity : std::clamp(e.velocity, 1, 127));
            return juce::Result::ok();
        }
        if (!held[p]) return juce::Result::ok();
        held[p] = false;
        if (--heldCount > 0 || pending.empty()) return juce::Result::ok();
        const auto at = cursor(), length = stepLength();
        std::vector<NoteValue> values;
        for (const auto& [pitch, velocity] : pending)
            values.push_back({ at - session.editorOriginInBeats(), length, pitch, velocity });
        pending.clear();
        std::vector<juce::ValueTree> added;
        if (auto result = session.addNotes(values, added, "Step input"); result.failed()) return result;
        steps.push_back({ at, length, std::move(added) });
        return session.moveTransport(at + length);
    }

    juce::Result rest()
    {
        if (!on) return juce::Result::ok();
        const auto at = cursor(), length = stepLength();
        steps.push_back({ at, length, {} });
        return session.moveTransport(at + length);
    }

    juce::Result back()
    {
        if (!on) return juce::Result::ok();
        if (steps.empty()) return juce::Result::fail("No step to take back.");
        const auto last = steps.back();
        steps.pop_back();
        if (!last.notes.empty())
            if (auto result = session.deleteNotes(last.notes, "Step input"); result.failed()) return result;
        return session.moveTransport(last.start);
    }

    juce::Result tie()
    {
        if (!on) return juce::Result::ok();
        if (steps.empty() || steps.back().notes.empty()) return rest();
        auto& last = steps.back();
        const auto length = stepLength();
        std::vector<NoteEdit> changes;
        for (const auto& n : session.notes())
            if (std::find(last.notes.begin(), last.notes.end(), n.identity) != last.notes.end())
            {
                auto edit = n;
                edit.value.duration += length;
                changes.push_back(edit);
            }
        if (auto result = session.editNotes(changes, "Step input"); result.failed()) return result;
        last.length += length;
        return session.moveTransport(last.start + last.length);
    }

private:
    struct Step { double start = 0, length = 0; std::vector<juce::ValueTree> notes; };
    void reset()
    {
        on = false;
        activePart = {};
        steps.clear();
        pending.clear();
        held.fill(false);
        heldCount = 0;
    }
    ProjectSession& session;
    bool on = false;
    juce::ValueTree activePart;
    std::vector<Step> steps;
    std::vector<std::pair<int, int>> pending;
    std::array<bool, 128> held {};
    int heldCount = 0;
};
}
