#pragma once
#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>
#include <functional>
#include <vector>

// Shared by the renders that run in the live Edit (D79 glue, D80 render, D87 ARA): message thread only.
namespace composer::renderSupport
{
// Runs the message loop until `done`: the render thread reports through it.
inline bool pumpUntil(const std::function<bool()>& done, double timeoutSeconds)
{
    const auto start = juce::Time::getMillisecondCounterHiRes();
    while (!done())
    {
        if (juce::Time::getMillisecondCounterHiRes() - start > timeoutSeconds * 1000.0) return false;
        juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
    }
    return true;
}

// Property writes with no undo, put back in reverse order when the scope ends.
class StateRestore
{
public:
    StateRestore() = default;
    StateRestore(const StateRestore&) = delete;
    StateRestore& operator=(const StateRestore&) = delete;
    ~StateRestore()
    {
        for (auto it = saved.rbegin(); it != saved.rend(); ++it)
        {
            if (it->had) it->tree.setProperty(it->id, it->value, nullptr);
            else it->tree.removeProperty(it->id, nullptr);
        }
    }
    void set(juce::ValueTree tree, const juce::Identifier& id, const juce::var& value)
    {
        if (!tree.isValid()) return;
        saved.push_back({ tree, id, tree.getProperty(id), tree.hasProperty(id) });
        tree.setProperty(id, value, nullptr);
    }
private:
    struct Saved { juce::ValueTree tree; juce::Identifier id; juce::var value; bool had; };
    std::vector<Saved> saved;
};
}
