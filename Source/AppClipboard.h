#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include "ArticulationDirections.h"
#include "ChordMap.h"
#include "ControllerCurve.h"
#include "Transposition.h"
#include <optional>
#include <vector>

namespace composer
{
// D111: one clipboard for every open project, held by the engine host. Message thread only.
// Automation points keep their own application-wide list in AutomationLane.cpp.
struct AppClipboard
{
    std::optional<tracktion::ClipCopy> part;
    std::optional<directions::Part> partArticulations;
    double partLength = 0;
    juce::File partAudioFile; // D05: the file the copied audio part plays, so a paste never picks another
    std::vector<directions::Direction> articulations;
    std::vector<chord::Event> chords;
    double chordLength = 0;
    std::vector<transpose::Event> transpositions;
    struct ControllerPoints { int type = 1; std::vector<controller::Point> points; };
    std::optional<ControllerPoints> controllerPoints;
};
}
