#pragma once
#include <juce_core/juce_core.h>

namespace composer::trackFilter
{
// D101: the track search's matching, shared by the arrangement and the mixer. A query is trimmed and
// case-folded once; a name matches when it contains the query. View state only: never saved or undone.
inline juce::String normalised(const juce::String& query) { return query.trim().toLowerCase(); }
// Where a normalised query starts in `name`, or -1 (an empty query matches nothing).
inline int find(const juce::String& name, const juce::String& query)
{
    return query.isEmpty() ? -1 : name.toLowerCase().indexOf(query);
}
inline bool matches(const juce::String& name, const juce::String& query) { return find(name, query) >= 0; }
}
