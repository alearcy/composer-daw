#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include <functional>
#include <memory>

namespace composer
{
// D61: an automatable parameter moved by the host (fader, pan, width, a lane reset), as one undoable change.
// Tracktion writes a native parameter's value into its plugin's state through the edit's undo manager, and
// refuses such a write from inside an undo or redo. The two actions below bracket that write: the first puts
// the live parameter back on undo, after the state has been restored; the last reapplies it on redo.
class ParameterAction : public juce::UndoableAction
{
public:
    static void perform(juce::UndoManager& history, tracktion::AutomatableParameter::Ptr parameter, const std::function<void()>& change)
    {
        if (parameter == nullptr) return;
        auto* plugin = parameter->getPlugin();
        auto state = plugin != nullptr ? plugin->state : juce::ValueTree();
        auto added = std::make_shared<juce::Array<juce::Identifier>>();
        juce::NamedValueSet before;
        for (int i = 0; i < state.getNumProperties(); ++i) before.set(state.getPropertyName(i), true);
        history.perform(new ParameterAction(history, parameter, state, added, parameter->getCurrentBaseValue(), true));
        change();
        for (int i = 0; i < state.getNumProperties(); ++i)
            if (!before.contains(state.getPropertyName(i))) added->add(state.getPropertyName(i));
        history.perform(new ParameterAction(history, parameter, state, added, parameter->getCurrentBaseValue(), false));
    }
    bool perform() override
    {
        if (!history.isPerformingUndoRedo()) return true;
        // The property brought back by undo() goes again before the redone change creates it.
        if (first) { for (const auto& property : *added) state.removeProperty(property, nullptr); }
        else apply();
        return true;
    }
    bool undo() override
    {
        if (!first) return true;
        // A property the change created is gone again; it comes back, outside the history, holding the old
        // value, so that following it writes nothing.
        for (const auto& property : *added)
            if (!state.hasProperty(property)) state.setProperty(property, value, nullptr);
        apply();
        return true;
    }
    int getSizeInUnits() override { return 16; }

private:
    ParameterAction(juce::UndoManager& h, tracktion::AutomatableParameter::Ptr p, juce::ValueTree s,
                    std::shared_ptr<juce::Array<juce::Identifier>> a, float v, bool isFirst)
        : history(h), parameter(std::move(p)), state(std::move(s)), added(std::move(a)), value(v), first(isFirst) {}
    void apply() { parameter->setParameter(value, juce::sendNotification); }
    juce::UndoManager& history;
    tracktion::AutomatableParameter::Ptr parameter;
    juce::ValueTree state;
    std::shared_ptr<juce::Array<juce::Identifier>> added;
    float value = 0;
    bool first = false;
};
}
