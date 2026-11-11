#pragma once
#include <juce_data_structures/juce_data_structures.h>

namespace composer
{
// Track roles are Tracktion track-state properties, so role changes persist with the
// document, participate in undo and never live in a parallel model.
namespace trackRole
{
inline constexpr const char* property = "composerTrackRole";
inline constexpr const char* hybridValue = "hybrid";
inline constexpr const char* fxValue = "fx";
inline constexpr const char* busValue = "bus";
// D29: the master is one channel role like the others, so its identity, plugin chain and
// undo history stay in the same Tracktion state as every other channel.
inline constexpr const char* masterValue = "master";

enum class Role { hybrid, fx, bus, master };

inline Role read(const juce::ValueTree& trackState)
{
    const auto value = trackState[property].toString();
    if (value == fxValue) return Role::fx;
    if (value == busValue) return Role::bus;
    if (value == masterValue) return Role::master;
    // Absent or unknown values keep every older project on the established hybrid track.
    return Role::hybrid;
}

inline juce::String toString(Role role)
{
    if (role == Role::fx) return fxValue;
    if (role == Role::bus) return busValue;
    if (role == Role::master) return masterValue;
    return hybridValue;
}

// Short header label; distinct per role, so hybrid tracks never look like aux channels.
inline juce::String label(Role role)
{
    if (role == Role::fx) return "FX";
    if (role == Role::bus) return "BUS";
    if (role == Role::master) return "MASTER";
    return {};
}

// Clip lanes, MIDI and instruments belong to hybrid tracks only.
inline bool acceptsClips(Role role) { return role == Role::hybrid; }
inline bool acceptsInstrument(Role role) { return role == Role::hybrid; }
inline bool acceptsMidiRoute(Role role) { return role == Role::hybrid; }
// FX returns feed from sends only: a send from a return would close an audio loop.
// The master ends the signal path, so it never sends either.
inline bool acceptsSends(Role role) { return role != Role::fx && role != Role::master; }

// Pinned channels stay in an always-visible strip at the bottom of the arrangement instead of
// scrolling with the musical channels. Their order is fixed by role: bus, then FX, then master.
inline bool isPinned(Role role) { return role == Role::fx || role == Role::bus || role == Role::master; }

inline int pinnedRank(Role role)
{
    if (role == Role::bus) return 0;
    if (role == Role::fx) return 1;
    if (role == Role::master) return 2;
    return -1;
}
}

// An aux send is pre-fader when it sits before the track's VolumeAndPan plugin in the
// serial chain and post-fader when it sits after it. Placement is the model, so the
// setting survives save/reopen with no extra state.
namespace outputTrack
{
// Tracktion saves a track-to-track output as "track N", where N is the channel's ordinal
// position. That ordinal shifts whenever a channel is inserted, moved or deleted, so the app
// records the destination channel's identity as well and re-resolves the route after structural
// changes. The property lives in the track state: it persists, undoes and needs no second model.
inline constexpr const char* property = "composerOutputTrack";
}
namespace sendPosition
{
enum class Type { preFader, postFader };
inline juce::String label(Type type) { return type == Type::preFader ? "Pre-fader" : "Post-fader"; }
}
// D58: Tracktion takes one sidechain source per plugin, so a plugin fed by several sources owns a
// hidden summing bus. The bus track and the sources' aux sends into it carry the plugin's item ID
// in this property; the tag is the whole link model, so it saves, undoes and reopens with the edit.
namespace sidechain
{
inline constexpr const char* property = "composerSidechainFor";
inline bool tagged(const juce::ValueTree& state) { return state.hasProperty(property); }
}
}
