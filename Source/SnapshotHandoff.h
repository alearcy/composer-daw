#pragma once
// Lock-free handoff of an immutable snapshot from the message thread to the playback graph, one
// slot per track. First written for D31 (MIDI state chase), shared with D06.2 (chord playback).
#include <juce_core/juce_core.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <vector>

namespace composer::handoff
{
//==============================================================================
// Handoff: one slot per track. The message thread publishes an immutable snapshot and retires the
// previous one; the audio thread announces the snapshot it is reading through a hazard pointer, so
// nothing it may still be walking can be freed underneath it, and no reference count is touched on
// the audio thread.
template <typename Snapshot>
struct Slot
{
    std::atomic<const Snapshot*> current { nullptr };
    std::atomic<const Snapshot*> hazard { nullptr };
};

// raced, when given, tells a publish that landed between the loads apart from an empty slot.
template <typename Snapshot>
inline const Snapshot* acquire (Slot<Snapshot>& slot, bool* raced = nullptr) noexcept
{
    const auto* snapshot = slot.current.load (std::memory_order_seq_cst);
    slot.hazard.store (snapshot, std::memory_order_seq_cst);
    // A publish may have landed between the two loads; skip this block rather than guess.
    const bool changed = slot.current.load (std::memory_order_seq_cst) != snapshot;
    if (raced != nullptr) *raced = changed;
    return changed ? nullptr : snapshot;
}

template <typename Snapshot>
inline void release (Slot<Snapshot>& slot) noexcept
{
    slot.hazard.store (nullptr, std::memory_order_release);
}

// Process-wide because one document is open at a time; entries survive document replacement so a
// node that still holds a slot never observes a dangling pointer.
template <typename Snapshot>
class Registry
{
public:
    static Registry& instance()
    {
        static Registry registry;
        return registry;
    }

    // Message thread. Graph building asks for the slot of a track; publishing fills it.
    std::shared_ptr<Slot<Snapshot>> slotFor (juce::int64 trackID)
    {
        const juce::ScopedLock lock (mutex);
        return slotForLocked (trackID);
    }

    void publish (juce::int64 trackID, std::shared_ptr<const Snapshot> snapshot)
    {
        const juce::ScopedLock lock (mutex);
        auto* entry = findEntryLocked (trackID);
        if (entry == nullptr)
        {
            entries.push_back ({ trackID, std::make_shared<Slot<Snapshot>>(), {} });
            entry = &entries.back();
        }
        if (entry->owner != nullptr) retired.push_back (entry->owner);
        entry->owner = std::move (snapshot);
        entry->slot->current.store (entry->owner.get(), std::memory_order_seq_cst);
    }

    // Message thread: the document or the setting changed, so nothing should chase.
    void clear()
    {
        const juce::ScopedLock lock (mutex);
        for (auto& entry : entries)
        {
            if (entry.owner != nullptr) retired.push_back (entry.owner);
            entry.owner.reset();
            entry.slot->current.store (nullptr, std::memory_order_seq_cst);
        }
        sweepLocked();
    }

    // Message thread: frees retired snapshots that no audio-thread hazard refers to.
    void sweep()
    {
        const juce::ScopedLock lock (mutex);
        sweepLocked();
    }

    size_t retiredCount() const
    {
        const juce::ScopedLock lock (mutex);
        return retired.size();
    }

private:
    struct Entry
    {
        juce::int64 trackID = 0;
        std::shared_ptr<Slot<Snapshot>> slot;
        std::shared_ptr<const Snapshot> owner;
    };

    std::shared_ptr<Slot<Snapshot>> slotForLocked (juce::int64 trackID)
    {
        if (auto* entry = findEntryLocked (trackID)) return entry->slot;
        entries.push_back ({ trackID, std::make_shared<Slot<Snapshot>>(), {} });
        return entries.back().slot;
    }

    Entry* findEntryLocked (juce::int64 trackID)
    {
        for (auto& entry : entries)
            if (entry.trackID == trackID) return &entry;
        return nullptr;
    }

    void sweepLocked()
    {
        retired.erase (std::remove_if (retired.begin(), retired.end(), [this] (const std::shared_ptr<const Snapshot>& snapshot)
        {
            for (auto& entry : entries)
                if (entry.slot->hazard.load (std::memory_order_acquire) == snapshot.get()) return false;
            return true;
        }), retired.end());
    }

    mutable juce::CriticalSection mutex;
    std::vector<Entry> entries;
    std::vector<std::shared_ptr<const Snapshot>> retired;
};
}
