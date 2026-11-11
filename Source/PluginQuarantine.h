#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace composer
{
// D88: the plugins this computer refuses to load, and the guard that finds them. A quarantined
// plugin is reported to Tracktion as disabled (EngineBehaviour::isPluginDisabled), so its slot keeps
// its state and gets no instance. The list is machine state in the application settings, never in a
// document. The guard writes a marker naming a plugin before its instance is created and removes it
// once the message thread is back from that load; a marker found at launch means the app died in
// between, and a load that created no instance is a failure. Neither path runs on the audio thread.
class PluginQuarantine final : public std::enable_shared_from_this<PluginQuarantine>
{
public:
    struct Entry
    {
        juce::String id, name, format, reason;
        juce::Time since;
    };
    static constexpr const char* closedWhileLoading = "App closed while loading it";
    static constexpr const char* failedToLoad = "Failed to load";
    static constexpr const char* byHand = "Quarantined by hand";

    PluginQuarantine(juce::PropertiesFile&, juce::File markerFile);

    // Any thread.
    bool contains(const juce::String& id) const;
    juce::String reason(const juce::String& id) const;
    std::vector<Entry> entries() const;
    // Message thread. An entry of the same plugin is replaced.
    void add(Entry);
    bool remove(const juce::String& id);

    // The plugin the app died loading last time, quarantined by the constructor.
    const std::optional<Entry>& adoptedAtLaunch() const { return adopted; }

    // The guard. willLoad: any thread, right before the instance is created. didCreate: the instance
    // exists (its state is restored next). settle: message thread, when no load is under way; every
    // load that created nothing is quarantined and reported, and the marker goes.
    void willLoad(tracktion::ExternalPlugin&);
    void didCreate(tracktion::ExternalPlugin&);
    void settle();
    std::function<void(const Entry&)> onFailure;

private:
    struct Load
    {
        juce::uint64 generation = 0;
        const void* plugin = nullptr;
        Entry entry;
        juce::String file;
        bool created = false;
    };
    void settleUpTo(juce::uint64 generation);
    void save() const;

    juce::PropertiesFile& properties;
    const juce::File marker;
    mutable juce::CriticalSection lock;
    std::vector<Entry> list;
    std::vector<Load> loads;
    juce::uint64 generations = 0;
    std::optional<Entry> adopted;
};
}
