#pragma once
#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace composer::latency
{
struct Reading { std::atomic<int> wait {-1}; };
// Graphs own the readings. Only the latest prepared graph contributes: Tracktion can retain
// retired graphs across audio callbacks. No registry access on the audio callback.
class Readings
{
public:
    static Readings& instance() { static Readings value; return value; }
    void publish(const void* track, const void* graph, const void* replacedGraph, const std::shared_ptr<Reading>& reading)
    {
        std::lock_guard lock(mutex);
        prune();
        if (replacedGraph != nullptr)
            std::erase_if(entries, [replacedGraph](const auto& item) { return item.second.graph == replacedGraph; });
        auto& entry = entries[track];
        if (entry.graph != graph)
        {
            entry.graph = graph;
            entry.readings.clear();
        }
        entry.readings.push_back(reading);
    }
    int maximumWait(const void* track)
    {
        std::lock_guard lock(mutex);
        int value = -1;
        if (auto it = entries.find(track); it != entries.end())
            for (auto& weak : it->second.readings)
                if (auto reading = weak.lock()) value = std::max(value, reading->wait.load());
        return value;
    }
private:
    void prune()
    {
        for (auto it = entries.begin(); it != entries.end();)
        {
            auto& list = it->second.readings;
            std::erase_if(list, [](auto& weak) { return weak.expired(); });
            if (list.empty()) it = entries.erase(it); else ++it;
        }
    }
    struct Entry
    {
        const void* graph = nullptr;
        std::vector<std::weak_ptr<Reading>> readings;
    };
    std::mutex mutex;
    std::unordered_map<const void*, Entry> entries;
};
}
