// D65: included by the generated Tracktion playback TU right after tracktion_MidiInputDevice.cpp,
// where RetrospectiveMidiBuffer is defined. Never edits the dependency checkout.
namespace tracktion { inline namespace engine {
ComposerRetrospectiveSummary composerRetrospectiveSummary(MidiInputDevice& device)
{
    ComposerRetrospectiveSummary summary;
    if (auto* buffer = device.getRetrospectiveMidiBuffer())
    {
        buffer->lock.lock();
        summary.size = buffer->sequence.size();
        if (summary.size > 0) summary.last = buffer->sequence.getReference(summary.size - 1).getTimeStamp();
        buffer->lock.unlock();
    }
    return summary;
}
juce::Array<juce::MidiMessage> composerRetrospectiveMessages(MidiInputDevice& device)
{
    juce::Array<juce::MidiMessage> copy;
    if (auto* buffer = device.getRetrospectiveMidiBuffer())
    {
        // Size read under the lock (summary), then reserved outside it, so the copy rarely allocates while locked.
        copy.ensureStorageAllocated(composerRetrospectiveSummary(device).size + 64);
        buffer->lock.lock();
        copy.addArray(buffer->sequence);
        buffer->lock.unlock();
    }
    return copy;
}
} }
