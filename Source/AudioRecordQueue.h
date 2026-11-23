#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <atomic>
#include <cstdint>
#include <vector>

// D106: audio recording separates capture from disk writing. Tracktion's recording contexts hand each
// recorded block to this queue from the audio callback (see the D106 replacements in
// cmake/TracktionMidiSafety.cmake); a writer thread appends the blocks to the files.
//
// The audio thread only copies samples into blocks of a pool allocated on the message thread before the
// take, through two lock-free single-producer/single-consumer index FIFOs: it never allocates, never
// locks and never waits. When the pool runs out (the disk cannot keep up), when a write fails or when the
// disk fills, the queue raises its stop reason once and queues nothing more for the take, so every file
// ends at its last queued block with no gap inside it. The message thread polls the reason and stops.
namespace composer::recording
{
enum class Stop : int { none = 0, overflow, diskFull, writeFailed };

// Writer thread: appends one block to `writer` (and its live waveform); false when the write failed.
using WriteFunction = bool (*)(void* writer, void* thumbnail, juce::AudioBuffer<float>& block);

class Queue final : private juce::Thread
{
public:
    // Tracktion prepares each writer on the message thread before the first audio block.
    std::function<void(const juce::String&, const juce::File&, double, double, int)> recoveryInput;

    static constexpr int maxChannels = 2;
    static constexpr double defaultSeconds = 6.0;

    static Queue& instance()
    {
        static Queue queue;
        return queue;
    }

    // Message thread, between takes (no recording context exists): room for `seconds` of `streams`
    // recorded inputs at `sampleRate`, in blocks of the device's buffer size (one callback fills one block).
    // The writer is stopped (after writing what is queued) while the pool is rebuilt; beginTake starts it again.
    void reserve(int streams, double sampleRate, int bufferSize, double seconds = defaultSeconds)
    {
        const auto frames = juce::jlimit(16, 8192, bufferSize);
        const auto perStream = static_cast<int>(std::ceil(std::max(1.0, seconds) * std::max(8000.0, sampleRate) / frames)) + 4;
        const auto wanted = std::max(1, streams) * perStream;
        if (wanted == capacity && frames == blockFrames) return;
        waitWhilePushing();
        stallWriter.store(false);
        stopThread(10000);
        while (writeOne()) {}
        pool.clear();
        pool.reserve(static_cast<size_t>(wanted));
        blockFrames = frames;
        for (int i = 0; i < wanted; ++i) pool.emplace_back(maxChannels, blockFrames);
        slots.assign(static_cast<size_t>(wanted), {});
        pendingIndices.assign(static_cast<size_t>(wanted + 1), 0);
        freeIndices.assign(static_cast<size_t>(wanted + 1), 0);
        pending = std::make_unique<juce::AbstractFifo>(wanted + 1);
        freeFifo = std::make_unique<juce::AbstractFifo>(wanted + 1);
        const auto scope = freeFifo->write(wanted);
        for (int i = 0; i < scope.blockSize1; ++i) freeIndices[static_cast<size_t>(scope.startIndex1 + i)] = i;
        for (int i = 0; i < scope.blockSize2; ++i) freeIndices[static_cast<size_t>(scope.startIndex2 + i)] = scope.blockSize1 + i;
        capacity = wanted;
    }
    int capacityBlocks() const noexcept { return capacity; }

    // Message thread: a take starts. Clears the stop reason and runs the writer.
    void beginTake()
    {
        if (capacity == 0) reserve(2, 48000.0, 512);
        reason.store(static_cast<int>(Stop::none), std::memory_order_release);
        active.store(true, std::memory_order_release);
        if (!isThreadRunning()) startThread(juce::Thread::Priority::high);
    }
    // Message thread: the take has stopped and its files are closed; the writer idles.
    void endTake() noexcept { active.store(false, std::memory_order_release); }
    void setWriteFunction(WriteFunction function) noexcept { write.store(function, std::memory_order_release); }

    // Audio thread. `channels` null queues silence. False when the block was not queued.
    bool push(void* writer, void* thumbnail, const float* const* channels, int numChannels, int start, int numSamples) noexcept
    {
        if (numSamples <= 0) return true;
        if (stopReason() != Stop::none) return false;
        Pushing pushing(pushers);
        if (capacity == 0 || numChannels < 1 || numChannels > maxChannels) { raise(Stop::overflow); return false; }
        while (numSamples > 0)
        {
            int index = 0;
            {
                const auto scope = freeFifo->read(1);
                if (scope.blockSize1 + scope.blockSize2 != 1) { raise(Stop::overflow); return false; }
                index = freeIndices[static_cast<size_t>(scope.blockSize1 == 1 ? scope.startIndex1 : scope.startIndex2)];
            }
            const auto frames = std::min(numSamples, blockFrames);
            auto& block = pool[static_cast<size_t>(index)];
            for (int c = 0; c < numChannels; ++c)
            {
                if (channels != nullptr) juce::FloatVectorOperations::copy(block.getWritePointer(c), channels[c] + start, frames);
                else juce::FloatVectorOperations::clear(block.getWritePointer(c), frames);
            }
            slots[static_cast<size_t>(index)] = { writer, thumbnail, numChannels, frames };
            {
                const auto scope = pending->write(1);
                pendingIndices[static_cast<size_t>(scope.blockSize1 == 1 ? scope.startIndex1 : scope.startIndex2)] = index;
            }
            pushed.fetch_add(1, std::memory_order_release);
            start += frames;
            numSamples -= frames;
        }
        return true;
    }

    // Any thread. The first reason of a take wins; nothing is queued after it.
    void raise(Stop why) noexcept
    {
        auto expected = static_cast<int>(Stop::none);
        reason.compare_exchange_strong(expected, static_cast<int>(why), std::memory_order_acq_rel);
    }
    Stop stopReason() const noexcept { return static_cast<Stop>(reason.load(std::memory_order_acquire)); }

    // Message thread: returns once every block queued so far has been written.
    void drain()
    {
        const auto target = pushed.load(std::memory_order_acquire);
        while (written.load(std::memory_order_acquire) < target && isThreadRunning()) juce::Thread::sleep(1);
    }

    // Tests: holds the writer so the pool fills as on a disk that cannot keep up.
    std::atomic<bool> stallWriter { false };

    ~Queue() override { stopThread(2000); }

private:
    Queue() : juce::Thread("Composer audio recording") {}

    struct Slot { void* writer = nullptr; void* thumbnail = nullptr; int channels = 0, frames = 0; };
    struct Pushing
    {
        explicit Pushing(std::atomic<int>& c) : count(c) { count.fetch_add(1, std::memory_order_acq_rel); }
        ~Pushing() { count.fetch_sub(1, std::memory_order_acq_rel); }
        std::atomic<int>& count;
    };

    void run() override
    {
        juce::FloatVectorOperations::disableDenormalisedNumberSupport();
        while (!threadShouldExit())
        {
            if (stallWriter.load(std::memory_order_acquire) || !writeOne()) wait(active.load(std::memory_order_acquire) ? 2 : 100);
        }
        while (writeOne()) {}
    }
    bool writeOne()
    {
        if (pending == nullptr) return false;
        int index = 0;
        {
            const auto scope = pending->read(1);
            if (scope.blockSize1 + scope.blockSize2 != 1) return false;
            index = pendingIndices[static_cast<size_t>(scope.blockSize1 == 1 ? scope.startIndex1 : scope.startIndex2)];
        }
        const auto slot = slots[static_cast<size_t>(index)];
        auto& block = pool[static_cast<size_t>(index)];
        juce::AudioBuffer<float> view(block.getArrayOfWritePointers(), slot.channels, slot.frames);
        if (auto* function = write.load(std::memory_order_acquire); function != nullptr && slot.writer != nullptr)
            if (!function(slot.writer, slot.thumbnail, view)) raise(Stop::writeFailed);
        {
            const auto scope = freeFifo->write(1);
            freeIndices[static_cast<size_t>(scope.blockSize1 == 1 ? scope.startIndex1 : scope.startIndex2)] = index;
        }
        written.fetch_add(1, std::memory_order_release);
        return true;
    }
    void waitWhilePushing() const
    {
        while (pushers.load(std::memory_order_acquire) > 0) juce::Thread::yield();
    }
    std::vector<juce::AudioBuffer<float>> pool;
    std::vector<Slot> slots;
    std::vector<int> pendingIndices, freeIndices;
    std::unique_ptr<juce::AbstractFifo> pending, freeFifo;
    int capacity = 0, blockFrames = 512;
    std::atomic<WriteFunction> write { nullptr };
    std::atomic<bool> active { false };
    std::atomic<int> reason { static_cast<int>(Stop::none) }, pushers { 0 };
    std::atomic<std::uint64_t> pushed { 0 }, written { 0 };
};
}
