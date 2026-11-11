#pragma once
#include "Modulation.h"

// D59.4: included by the build-local Tracktion playback TU. Tracktion's rack graph processes a
// modifier that feeds nothing; a Composer modulator node that feeds nothing (no cable out) is kept
// processing the same way, but through this sink, so its audio and MIDI never reach the rack's output
// and its lookahead never delays the rack.
namespace tracktion::inline engine
{
class ComposerModulatorSinkNode final : public tracktion::graph::Node
{
public:
    ComposerModulatorSinkNode (std::shared_ptr<tracktion::graph::Node> in, size_t id)
        : input (std::move (in)), nodeID (id) {}

    tracktion::graph::NodeProperties getNodeProperties() override
    {
        tracktion::graph::NodeProperties props;
        props.nodeID = input->getNodeProperties().nodeID;
        hash_combine (props.nodeID, nodeID);
        hash_combine (props.nodeID, static_cast<size_t> (0x59a4c0de5111e));
        return props;
    }

    std::vector<tracktion::graph::Node*> getDirectInputNodes() override { return { input.get() }; }
    bool isReadyToProcess() override { return input->hasProcessed(); }
    void process (ProcessContext&) override {}

private:
    std::shared_ptr<tracktion::graph::Node> input;
    size_t nodeID;
};
}
