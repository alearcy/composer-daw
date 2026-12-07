#pragma once
// F07: included by the build-local Tracktion playback TU, before CombiningNode.cpp. Each track's CombiningNode
// looks for its counterpart in the graph being replaced (to end the notes of parts that went). Tracktion scans
// the whole old graph for every track, which made each rebuild quadratic in the track count. This lookup
// indexes the old graph once by item ID; a found node is used only after confirming that it is still in the
// old graph under its sorted ID, so an index left over from an earlier graph is never trusted, and the index is
// rebuilt (one scan, Tracktion's cost for one track) whenever an entry is missing or stale.
#include <unordered_map>

namespace tracktion::inline engine
{
template <typename CombiningType, typename ItemIDOf>
CombiningType* composerFindCombiningNode (graph::NodeGraph& old, EditItemID itemID, ItemIDOf&& itemIDOf)
{
    struct Entry { graph::Node* node; size_t nodeID; };
    thread_local std::unordered_map<juce::uint64, Entry> index;

    const auto confirmed = [&] () -> CombiningType*
    {
        const auto found = index.find (itemID.getRawID());
        if (found == index.end())
            return nullptr;
        const auto [first, last] = std::equal_range (old.sortedNodes.begin(), old.sortedNodes.end(),
                                                     graph::NodeAndID { nullptr, found->second.nodeID });
        for (auto it = first; it != last; ++it)
            if (it->node == found->second.node)
                if (auto* node = dynamic_cast<CombiningType*> (it->node); node != nullptr && itemIDOf (*node) == itemID)
                    return node;
        return nullptr;
    };

    if (auto* node = confirmed())
        return node;

    index.clear();
    for (const auto& entry : old.sortedNodes) // in Tracktion's order: the first match wins, as in findNode
        if (auto* node = dynamic_cast<CombiningType*> (entry.node))
            index.try_emplace (itemIDOf (*node).getRawID(), Entry { entry.node, entry.id });

    return confirmed();
}
}
