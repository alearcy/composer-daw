#pragma once
#include <tracktion_engine/tracktion_engine.h>

namespace composer
{
// D61: an automatable parameter moved by the host (width, a lane reset), undoable like the fader.
// Tracktion's own setParameter writes the attached value without undo.
class ParameterAction : public juce::UndoableAction
{
public:
    ParameterAction(tracktion::AutomatableParameter::Ptr p, float before, float after) : parameter(std::move(p)), previous(before), next(after) {}
    bool perform() override { return apply(next); }
    bool undo() override { return apply(previous); }
    int getSizeInUnits() override { return 32; }
private:
    bool apply(float value)
    {
        if (parameter == nullptr) return false;
        parameter->setParameter(value, juce::sendNotification);
        return true;
    }
    tracktion::AutomatableParameter::Ptr parameter;
    float previous = 0, next = 0;
};
}
