// D89: the executable an MCP client launches. It forwards stdio JSON-RPC to the running Clef over loopback TCP,
// authenticated by the token Clef wrote. With no Clef listening, every request gets a clear error.
#include "McpWire.h"
#include <iostream>
#include <string>

namespace
{
juce::File endpointFile()
{
    const auto chosen = juce::SystemStats::getEnvironmentVariable("CLEF_MCP_ENDPOINT", {});
    if (juce::File::isAbsolutePath(chosen)) return juce::File(chosen);
    auto folder = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    folder = folder.getChildFile("Application Support");
   #endif
    return folder.getChildFile("ComposerDAW").getChildFile("mcp.json");
}

struct Link
{
    std::unique_ptr<juce::StreamingSocket> socket;
    std::unique_ptr<composer::mcp::LineReader> reader;
    juce::String error;
    bool connect()
    {
        close();
        error = "Clef is not accepting connections: open Clef and turn on its MCP server (Settings > Assistant).";
        const auto endpoint = juce::JSON::parse(endpointFile().loadFileAsString());
        if (!endpoint.isObject()) return false;
        auto next = std::make_unique<juce::StreamingSocket>();
        if (!next->connect("127.0.0.1", static_cast<int>(endpoint["port"]), 2000)) return false;
        auto lines = std::make_unique<composer::mcp::LineReader>(*next);
        auto* hello = new juce::DynamicObject();
        hello->setProperty("token", endpoint["token"]);
        if (!composer::mcp::writeLine(*next, juce::JSON::toString(juce::var(hello), true))) return false;
        const auto reply = lines->read([] { return false; }, 5000);
        if (!reply || juce::JSON::parse(*reply)["clef"].toString() != "ok")
        {
            error = "Clef refused the connection token.";
            return false;
        }
        socket = std::move(next);
        reader = std::move(lines);
        return true;
    }
    void close()
    {
        reader.reset();
        socket.reset();
    }
};

void refuse(const juce::var& message, const juce::String& text)
{
    auto* error = new juce::DynamicObject();
    error->setProperty("code", -32000);
    error->setProperty("message", text);
    auto* reply = new juce::DynamicObject();
    reply->setProperty("jsonrpc", "2.0");
    reply->setProperty("id", message["id"]);
    reply->setProperty("error", juce::var(error));
    std::cout << juce::JSON::toString(juce::var(reply), true).toStdString() << std::endl;
}
}

int main()
{
    Link link;
    juce::String initialise; // replayed when Clef restarts, so its server knows the client again
    std::string input;
    while (std::getline(std::cin, input))
    {
        const auto line = juce::String::fromUTF8(input.c_str()).trim();
        if (line.isEmpty()) continue;
        const auto message = juce::JSON::parse(line);
        const bool request = message.isObject() && message.hasProperty("id") && message.hasProperty("method");
        const bool first = message["method"].toString() == "initialize";
        if (first) initialise = line;
        // A socket Clef closed (off, quit, new token) reads as ready with nothing to read.
        if (link.socket != nullptr && link.socket->waitUntilReady(true, 0) != 0) link.close();
        if (link.socket == nullptr)
        {
            if (!link.connect())
            {
                if (request) refuse(message, link.error);
                continue;
            }
            if (!first && initialise.isNotEmpty())
            {
                composer::mcp::writeLine(*link.socket, initialise);
                link.reader->read([] { return false; }, 5000);
            }
        }
        if (!composer::mcp::writeLine(*link.socket, line))
        {
            link.close();
            if (request) refuse(message, "The connection to Clef was lost.");
            continue;
        }
        if (!request) continue;
        if (const auto reply = link.reader->read([] { return false; }, -1)) std::cout << reply->toStdString() << std::endl;
        else
        {
            link.close();
            refuse(message, "The connection to Clef was lost.");
        }
    }
    return 0;
}
