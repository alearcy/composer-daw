#include "PluginQuarantine.h"
#include <limits>

namespace composer
{
namespace te = tracktion;
namespace
{
const char* const settingsKey = "quarantinedPlugins";

// AUv3 and the like are created asynchronously in a process of their own: nothing to guard.
bool createdAsynchronously(te::Engine& engine, const juce::PluginDescription& description)
{
    for (auto* format : engine.getPluginManager().pluginFormatManager.getFormats())
        if (format->getName() == description.pluginFormatName
            && format->fileMightContainThisPluginType(description.fileOrIdentifier)
            && format->requiresUnblockedMessageThreadDuringCreation(description))
            return true;
    return false;
}
}

PluginQuarantine::PluginQuarantine(juce::PropertiesFile& settings, juce::File markerFile)
    : properties(settings), marker(std::move(markerFile))
{
    if (const auto xml = properties.getXmlValue(settingsKey))
        for (auto* child : xml->getChildWithTagNameIterator("PLUGIN"))
            if (const auto id = child->getStringAttribute("id"); id.isNotEmpty())
                list.push_back({ id, child->getStringAttribute("name"), child->getStringAttribute("format"),
                                 child->getStringAttribute("reason"),
                                 juce::Time(child->getStringAttribute("since").getLargeIntValue()) });
    if (marker.existsAsFile())
    {
        const auto lines = juce::StringArray::fromLines(marker.loadFileAsString());
        marker.deleteFile();
        if (lines.size() >= 3 && lines[0].isNotEmpty())
        {
            adopted = Entry { lines[0], lines[1], lines[2], closedWhileLoading, juce::Time::getCurrentTime() };
            add(*adopted);
        }
    }
}

bool PluginQuarantine::contains(const juce::String& id) const
{
    const juce::ScopedLock hold(lock);
    for (const auto& entry : list)
        if (entry.id == id) return true;
    return false;
}
juce::String PluginQuarantine::reason(const juce::String& id) const
{
    const juce::ScopedLock hold(lock);
    for (const auto& entry : list)
        if (entry.id == id) return entry.reason;
    return {};
}
std::vector<PluginQuarantine::Entry> PluginQuarantine::entries() const
{
    const juce::ScopedLock hold(lock);
    return list;
}
void PluginQuarantine::add(Entry entry)
{
    if (entry.id.isEmpty()) return;
    {
        const juce::ScopedLock hold(lock);
        std::erase_if(list, [&](const Entry& e) { return e.id == entry.id; });
        list.push_back(std::move(entry));
    }
    save();
}
bool PluginQuarantine::remove(const juce::String& id)
{
    {
        const juce::ScopedLock hold(lock);
        if (std::erase_if(list, [&](const Entry& e) { return e.id == id; }) == 0) return false;
    }
    save();
    return true;
}
void PluginQuarantine::save() const
{
    juce::XmlElement xml("QUARANTINE");
    for (const auto& entry : entries())
    {
        auto* child = xml.createNewChildElement("PLUGIN");
        child->setAttribute("id", entry.id);
        child->setAttribute("name", entry.name);
        child->setAttribute("format", entry.format);
        child->setAttribute("reason", entry.reason);
        child->setAttribute("since", juce::String(entry.since.toMilliseconds()));
    }
    properties.setValue(settingsKey, &xml);
    properties.saveIfNeeded(); // a quarantine must survive the crash it guards against
}

void PluginQuarantine::willLoad(te::ExternalPlugin& plugin)
{
    if (createdAsynchronously(plugin.engine, plugin.desc)) return;
    Load load;
    load.plugin = &plugin;
    load.entry = { plugin.getIdentifierString(), plugin.desc.name, plugin.desc.pluginFormatName, failedToLoad, {} };
    load.file = plugin.desc.fileOrIdentifier;
    {
        const juce::ScopedLock hold(lock);
        load.generation = ++generations;
        loads.push_back(load);
        // Must reach disk before a load that may take the app down.
        marker.replaceWithText(load.entry.id + "\n" + load.entry.name + "\n" + load.entry.format + "\n");
    }
    // The load runs in the caller's own message-thread callback, or in one it posts next. Two hops
    // land behind both, so the marker outlives the instance's creation and its state restore.
    if (juce::MessageManager::getInstanceWithoutCreating() == nullptr) return;
    juce::MessageManager::callAsync([weak = weak_from_this(), generation = load.generation]
    {
        juce::MessageManager::callAsync([weak, generation]
        {
            if (const auto self = weak.lock()) self->settleUpTo(generation);
        });
    });
}
void PluginQuarantine::didCreate(te::ExternalPlugin& plugin)
{
    const juce::ScopedLock hold(lock);
    for (auto load = loads.rbegin(); load != loads.rend(); ++load)
        if (load->plugin == &plugin && !load->created) { load->created = true; return; }
}
void PluginQuarantine::settle() { settleUpTo(std::numeric_limits<juce::uint64>::max()); }
void PluginQuarantine::settleUpTo(juce::uint64 generation)
{
    std::vector<Load> done;
    {
        const juce::ScopedLock hold(lock);
        for (const auto& load : loads)
            if (load.generation <= generation) done.push_back(load);
        std::erase_if(loads, [&](const Load& load) { return load.generation <= generation; });
        if (loads.empty()) marker.deleteFile();
    }
    for (auto& load : done)
    {
        if (load.created || contains(load.entry.id)) continue;
        // A plugin whose file has gone is missing, not broken.
        if (juce::File::isAbsolutePath(load.file) && !juce::File(load.file).exists()) continue;
        load.entry.since = juce::Time::getCurrentTime();
        add(load.entry);
        if (onFailure) onFailure(load.entry);
    }
}
}
