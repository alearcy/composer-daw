#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include <set>

namespace composer::articulation
{
inline constexpr const char* splitType = "composerRackArticulation";
inline constexpr const char* occupiedMessage = "This track already has an Articulation Split.";

inline juce::ValueTree findRack(const juce::ValueTree& root, const juce::String& id)
{
    if (root.hasType(tracktion::IDs::RACK) && root[tracktion::IDs::id].toString() == id) return root;
    for (const auto& child : root)
        if (auto found = findRack(child, id); found.isValid()) return found;
    return {};
}

// Count instances, including bypassed/disconnected nodes; stop once the invariant is broken.
inline int count(const juce::ValueTree& tree, const juce::ValueTree& definitions,
                 const juce::ValueTree& excluded, std::set<juce::String>& path)
{
    if (tree == excluded) return 0;
    int total = 0;
    if (tree.hasType(tracktion::IDs::PLUGIN))
    {
        const auto type = tree[tracktion::IDs::type].toString();
        if (type == splitType) return 1;
        if (type == tracktion::RackInstance::xmlTypeName)
        {
            const auto id = tree[tracktion::IDs::rackType].toString();
            if (!path.insert(id).second) return 2; // cyclic imported racks cannot establish uniqueness
            total = count(findRack(definitions, id), definitions, excluded, path);
            path.erase(id);
        }
    }
    for (const auto& child : tree)
    {
        if (child.hasType(tracktion::IDs::TRACK)) continue;
        total += count(child, definitions, excluded, path);
        if (total > 1) return 2;
    }
    return total;
}

inline int count(const juce::ValueTree& tree, const juce::ValueTree& definitions,
                 const juce::ValueTree& excluded = {})
{
    std::set<juce::String> path;
    return count(tree, definitions, excluded, path);
}

inline juce::Result validate(const juce::ValueTree& tree, const juce::ValueTree& definitions)
{
    if (tree.hasType(tracktion::IDs::TRACK) && count(tree, definitions) > 1)
        return juce::Result::fail(occupiedMessage);
    for (const auto& child : tree)
        if (auto result = validate(child, definitions); result.failed()) return result;
    return juce::Result::ok();
}
}
