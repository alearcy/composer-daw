#pragma once
// Private to the files split from ProjectSession.cpp: helpers more than one of them uses.
#include "ProjectSession.h"
#include "TrackDisable.h"
#include "AudioRecordQueue.h"
#include "SessionRecovery.h"
#include "TrackFilter.h"
#include "ChordPlayback.h"
#include "ChordInput.h"
#include "RandomColours.h"
#include "ArticulationValidation.h"
#include "AudioInputRouting.h"
#include "InputTrimPlugin.h"
#include "MidiChaseState.h"
#include "CountIn.h"
#include "StereoWidthPlugin.h"
#include "PartGainPlugin.h"
#include "ChannelMutePlugin.h"
#include "ParameterAction.h"
#include "RackModulatorNodes.h"
#include <ComposerStyle.h>
#include "AudioInputPermission.h"
#include "PluginWindow.h"
#include "PluginQuarantine.h"
#include "DocumentXml.h"
#include "ProjectPackage.h"
#include "AudioFades.h"
#include <array>
#include <map>
#include <cmath>
#include <tuple>
#include <utility>
#include <stdexcept>
#include <unordered_set>

namespace te = tracktion;

namespace composer
{
inline const juce::Identifier markerLaneList ("COMPOSERMARKERLANES"), markerLaneItem ("LANE"),
    markerLaneId ("id"), markerLaneName ("name"), markerLaneHeightId ("height"), markerLaneCollapsedId ("collapsed"),
    markerLane ("composerLane"), markerPoint ("composerPoint"), markerColour ("composerColour");
}
