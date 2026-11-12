#pragma once
#include "ProjectSession.h"
#include "ComposerStyle.h"

namespace composer
{
// D67: one reading of a track's MIDI monitor for every surface (header, channel strip, mixer).
// Sets the lamp and mark, and returns the state in words for titles and tooltips.
inline juce::String showMonitorState(style::TrackStateButton& button, const ProjectSession& session, const juce::ValueTree& target)
{
    const bool recording = session.recordingOn(target);
    const auto mode = session.monitorMode(target);
    const bool live = session.monitoring(target);
    button.setToggleState(live || recording, juce::dontSendNotification);
    button.setMonitorMark(!recording && mode == ProjectSession::MonitorMode::automatic
        ? style::TrackStateButton::MonitorMark::automatic : style::TrackStateButton::MonitorMark::manual);
    if (recording) return mode == ProjectSession::MonitorMode::off ? "MIDI Monitoring (recording override, stored Off)"
                                                                   : "MIDI Monitoring (recording override)";
    if (mode == ProjectSession::MonitorMode::on) return "MIDI Monitoring: On";
    if (mode == ProjectSession::MonitorMode::off) return "MIDI Monitoring: Off";
    const auto automatic = session.autoMonitoring();
    if (automatic == ProjectSession::AutoMonitoring::manual) return "MIDI Monitoring: Auto (off - automatic monitoring is Manual)";
    return live ? "MIDI Monitoring: Auto (on - " + juce::String(session.armedTrackIdentity() == target
                      && automatic != ProjectSession::AutoMonitoring::onSelection ? "armed track)" : "selected track)")
                : "MIDI Monitoring: Auto (off - " + ProjectSession::autoMonitoringName(automatic).toLowerCase() + ")";
}
}
