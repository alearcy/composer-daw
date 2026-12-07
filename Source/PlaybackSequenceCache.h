#pragma once
// F07: every playback graph rebuild asks for every MIDI part's playback sequence (Tracktion's own plus the D28
// controller ramps), and generating them was most of a rebuild. A part's sequence is kept until something it
// is made of changes: its own tree (position, loop, quantise, notes, controllers) or the tempo sequence. Any
// other change (a selection, another part, a mixer or plugin edit) keeps it. Never used on the audio thread.
#include <tracktion_engine/tracktion_engine.h>
#include <functional>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace composer
{
class PlaybackSequenceCache
{
public:
    using Make = std::function<juce::MidiMessageSequence()>;

    // Off the message thread (where Tracktion builds a graph) the sequence is generated as before, not kept.
    juce::MidiMessageSequence get(const tracktion::MidiList& list, tracktion::MidiClip& clip,
                                  tracktion::MidiList::TimeBase timeBase, bool mpe, const Make& make)
    {
        if (!juce::MessageManager::existsAndIsCurrentThread()) return make();
        const auto id = clip.itemID.getRawID();
        juce::uint64 stamp = 0;
        {
            const std::scoped_lock hold(lock);
            auto& edit = forEdit(clip.edit);
            if (const auto found = edit.parts.find(id); found != edit.parts.end())
                for (const auto& variant : found->second)
                    if (variant.list == &list && variant.timeBase == timeBase && variant.mpe == mpe) return variant.sequence;
            stamp = edit.changes;
        }
        auto sequence = make(); // unlocked: it can change the tree, and the listener takes the lock
        const std::scoped_lock hold(lock);
        auto& edit = forEdit(clip.edit);
        if (edit.changes == stamp) edit.parts[id].push_back({ &list, timeBase, mpe, sequence }); // nothing changed meanwhile
        return sequence;
    }

private:
    // One edit's sequences, dropped as its tree changes. Holding the tree keeps the listener registered.
    struct EditSequences final : juce::ValueTree::Listener
    {
        struct Variant
        {
            const tracktion::MidiList* list;
            tracktion::MidiList::TimeBase timeBase;
            bool mpe;
            juce::MidiMessageSequence sequence;
        };
        EditSequences(PlaybackSequenceCache& owner_, tracktion::Edit& edit_) : owner(owner_), edit(&edit_), state(edit_.state)
        { state.addListener(this); }
        ~EditSequences() override { state.removeListener(this); }

        // The part (or the tempo sequence) a change is inside of, if any.
        void changed(const juce::ValueTree& tree)
        {
            for (auto t = tree; t.isValid(); t = t.getParent())
            {
                if (t.hasType(tracktion::IDs::TEMPOSEQUENCE)) { ++changes; parts.clear(); return; }
                if (tracktion::Clip::isClipState(t)) { ++changes; parts.erase(tracktion::EditItemID::fromID(t).getRawID()); return; }
            }
        }
        // A part added or removed (alone or with its track or folder) starts again from its tree.
        void addedOrRemoved(const juce::ValueTree& parent, const juce::ValueTree& child)
        {
            changed(parent);
            if (tracktion::Clip::isClipState(child)) { ++changes; parts.erase(tracktion::EditItemID::fromID(child).getRawID()); }
            for (const auto& descendant : child)
                if (descendant.isValid()) addedOrRemoved(child, descendant);
        }
        void valueTreePropertyChanged(juce::ValueTree& tree, const juce::Identifier&) override { const std::scoped_lock hold(owner.lock); changed(tree); }
        void valueTreeChildAdded(juce::ValueTree& parent, juce::ValueTree& child) override { const std::scoped_lock hold(owner.lock); addedOrRemoved(parent, child); }
        void valueTreeChildRemoved(juce::ValueTree& parent, juce::ValueTree& child, int) override { const std::scoped_lock hold(owner.lock); addedOrRemoved(parent, child); }
        void valueTreeChildOrderChanged(juce::ValueTree& parent, int, int) override { const std::scoped_lock hold(owner.lock); changed(parent); }

        PlaybackSequenceCache& owner;
        tracktion::SafeSelectable<tracktion::Edit> edit;
        juce::ValueTree state;
        std::unordered_map<juce::uint64, std::vector<Variant>> parts;
        juce::uint64 changes = 0; // counts every change that drops a sequence
    };

    // The sequences of an edit that still exists; those of a deleted edit go (its address can come back).
    EditSequences& forEdit(tracktion::Edit& edit)
    {
        std::erase_if(edits, [](const auto& entry) { return entry->edit == nullptr; });
        for (auto& entry : edits)
            if (entry->edit.get() == &edit) return *entry;
        return *edits.emplace_back(std::make_unique<EditSequences>(*this, edit));
    }

    std::mutex lock; // held briefly, never while generating; the tree is not changed on the audio thread
    std::vector<std::unique_ptr<EditSequences>> edits;
};
}
