#pragma once
#include "ToolLayer.h"

namespace composer
{
// D89: the MCP server of the running app. clef-mcp connects over loopback TCP, presents the token of the
// endpoint file (readable by the user only) and forwards newline-delimited JSON-RPC 2.0. Owned and stopped
// on the message thread; sockets are served on their own threads and tool calls run on the message thread.
class McpServer
{
public:
    McpServer(ToolLayer&, juce::File supportDirectory);
    ~McpServer();
    static juce::File endpointFile(const juce::File& supportDirectory) { return supportDirectory.getChildFile("mcp.json"); }
    // D111: one server for the application; it serves the front project's tools.
    void use(ToolLayer& layer) { tools = &layer; }
    bool serves(const ToolLayer& layer) const { return tools == &layer; }
    juce::Result start(); // a new port and token each time
    void stop();
    bool running() const { return listener != nullptr; }
    juce::StringArray clients() const; // names of the connected MCP clients
    std::function<void()> onClientsChanged;
    // A tools/call finished: client name, tool, outcome.
    std::function<void(const juce::String&, const juce::String&, const ToolLayer::Outcome&)> onCall;

private:
    struct Connection;
    struct Listener;
    ToolLayer* tools;
    juce::File directory;
    juce::String token;
    std::unique_ptr<Listener> listener;
    std::shared_ptr<int> lifetime = std::make_shared<int>(0);
};
}
