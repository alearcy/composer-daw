#pragma once

// D81: included by the build-local Tracktion playback TU, like TrackKindNodes.h. A frozen track plays one audio
// file in place of its parts and of every plugin before its freeze point: the file enters the plugin chain where
// the first live plugin sits, in playback and in renders alike (the frozen plugins are unloaded, so a render
// could not play them). The properties are written by ProjectSessionFreeze.cpp. Message thread, graph
// construction only.
namespace tracktion::inline engine
{
struct ComposerFrozenList
{
    AudioTrack* track = nullptr; // set when the list is a frozen track's own chain and its file is on disk
    juce::File file;
    int plugins = 0;             // the leading plugins the file replaces
};

inline ComposerFrozenList composerFrozenList (PluginList& list)
{
    auto* track = dynamic_cast<AudioTrack*> (list.getOwnerTrack());
    if (track == nullptr || &track->pluginList != &list || ! static_cast<bool> (track->state["composerFrozen"]))
        return {};
    // The last plugin the file replaces (none: only the parts are replaced), so a plugin added later is live.
    const auto last = track->state["composerFrozenLast"].toString();
    int count = 0;
    if (last.isNotEmpty())
    {
        int index = 0, found = -1;
        for (auto* plugin : list)
        {
            if (plugin->itemID.toString() == last) { found = index; break; }
            ++index;
        }
        if (found < 0) return {};
        count = found + 1;
    }
    const auto stored = track->state["composerFrozenFile"].toString();
    const auto file = track->edit.filePathResolver ? track->edit.filePathResolver (stored) : juce::File();
    if (! file.existsAsFile()) return {};
    return { track, file, count };
}
}
