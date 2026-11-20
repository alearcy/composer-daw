#pragma once
#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>
#include <tracktion_engine/tracktion_engine.h>
#include <functional>
#include <vector>

// Shared by the renders that run in the live Edit (D79 glue, D80 render, D81 freeze, D82 bounce, D87 ARA): message
// thread only.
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

// Freeing and rebuilding the graph for a render makes Tracktion write plugin state through the Edit's undo manager.
// Those writes go into one transaction of their own, taken back by drop() (call it before writing the operation's own
// named step). Tracktion's timer would otherwise start a new transaction while the render pumps the message loop,
// and drop() would take back only the last one: the earlier writes would stay as unnamed undo steps above the
// user's last real one.
class RenderWrites
{
public:
    explicit RenderWrites(tracktion::Edit& edit) : oneStep(edit), history(edit.getUndoManager()) { history.beginNewTransaction(); }
    RenderWrites(const RenderWrites&) = delete;
    RenderWrites& operator=(const RenderWrites&) = delete;
    void drop() { if (history.getNumActionsInCurrentTransaction() > 0) history.undoCurrentTransactionOnly(); }
private:
    const tracktion::Edit::UndoTransactionInhibitor oneStep;
    juce::UndoManager& history;
};
}
