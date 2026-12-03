#include "McpServer.h"
#include "McpWire.h"
#if ! JUCE_WINDOWS
 #include <fcntl.h>
 #include <sys/stat.h>
 #include <unistd.h>
#endif

namespace composer
{
namespace
{
juce::var object(std::initializer_list<std::pair<const char*, juce::var>> fields)
{
    auto* result = new juce::DynamicObject();
    for (const auto& [name, value] : fields) result->setProperty(name, value);
    return juce::var(result);
}
// 32 random bytes from the system's cryptographic source.
juce::String newSecret()
{
    juce::Uuid first, second;
    return first.toString() + second.toString();
}
juce::Result writePrivate(const juce::File& file, const juce::String& contents)
{
    if (file.getParentDirectory().createDirectory().failed()) return juce::Result::fail("Cannot create the settings folder.");
    file.deleteFile();
   #if ! JUCE_WINDOWS
    // Created 0600 so the token is never readable by another user, not even between write and chmod.
    const int handle = ::open(file.getFullPathName().toRawUTF8(), O_WRONLY | O_CREAT | O_EXCL, S_IRUSR | S_IWUSR);
    if (handle < 0) return juce::Result::fail("Cannot write the MCP endpoint file.");
    const auto bytes = contents.getNumBytesAsUTF8();
    const bool written = ::write(handle, contents.toRawUTF8(), bytes) == static_cast<ssize_t>(bytes);
    ::close(handle);
    return written ? juce::Result::ok() : juce::Result::fail("Cannot write the MCP endpoint file.");
   #else
    // The user's AppData folder is already private to the user.
    return file.replaceWithText(contents) ? juce::Result::ok() : juce::Result::fail("Cannot write the MCP endpoint file.");
   #endif
}
}

struct McpServer::Connection final : juce::Thread
{
    Connection(McpServer& s, std::unique_ptr<juce::StreamingSocket> c)
        : juce::Thread("Clef MCP client"), server(s), socket(std::move(c)), alive(s.lifetime), expected(s.token) {}
    ~Connection() override
    {
        signalThreadShouldExit();
        socket->close();
        stopThread(5000);
    }
    juce::String clientName() const
    {
        const juce::ScopedLock lock(nameLock);
        return name;
    }
    void run() override
    {
        mcp::LineReader reader(*socket);
        const auto exiting = [this] { return threadShouldExit(); };
        const auto hello = reader.read(exiting, 5000);
        if (!hello || juce::JSON::parse(*hello)["token"].toString() != expected)
        {
            mcp::writeLine(*socket, R"({"clef":"refused"})");
            socket->close();
            return;
        }
        mcp::writeLine(*socket, R"({"clef":"ok"})");
        while (!threadShouldExit())
        {
            const auto line = reader.read(exiting, -1);
            if (!line) break;
            const auto reply = answer(juce::JSON::parse(*line));
            if (!reply.isVoid() && !mcp::writeLine(*socket, juce::JSON::toString(reply, true))) break;
        }
        socket->close();
        {
            const juce::ScopedLock lock(nameLock);
            name.clear();
        }
        changed();
    }
    // The JSON-RPC response to one message; void for a notification.
    juce::var answer(const juce::var& message)
    {
        const auto method = message["method"].toString();
        const auto id = message["id"];
        const auto failure = [&id](int code, const juce::String& text)
        { return object({ { "jsonrpc", "2.0" }, { "id", id }, { "error", object({ { "code", code }, { "message", text } }) } }); };
        const auto success = [&id](const juce::var& result) { return object({ { "jsonrpc", "2.0" }, { "id", id }, { "result", result } }); };
        if (!message.isObject()) return failure(-32700, "Parse error");
        if (!message.hasProperty("id")) return {};
        if (method == "initialize")
        {
            {
                const juce::ScopedLock lock(nameLock);
                name = message["params"]["clientInfo"]["name"].toString().substring(0, 60);
                if (name.isEmpty()) name = "MCP client";
            }
            changed();
            auto version = message["params"]["protocolVersion"].toString();
            if (version.isEmpty()) version = "2025-06-18";
            return success(object({ { "protocolVersion", version }, { "capabilities", object({ { "tools", object({}) } }) },
                                    { "serverInfo", object({ { "name", "clef" }, { "version", "0.1" } }) } }));
        }
        if (method == "ping") return success(object({}));
        if (method == "tools/list")
        {
            juce::Array<juce::var> list;
            for (const auto& tool : ToolLayer::definitions())
                list.add(object({ { "name", tool.name }, { "title", tool.title }, { "description", tool.description }, { "inputSchema", tool.schema } }));
            return success(object({ { "tools", list } }));
        }
        if (method == "tools/call")
        {
            const auto tool = message["params"]["name"].toString();
            if (ToolLayer::definition(tool) == nullptr) return failure(-32602, "Unknown tool: " + tool);
            const auto outcome = call(tool, message["params"]["arguments"]);
            if (!outcome) return failure(-32000, "Clef stopped serving MCP.");
            juce::Array<juce::var> content { object({ { "type", "text" }, { "text", outcome->text() } }) };
            return success(object({ { "content", content }, { "isError", !outcome->ok } }));
        }
        return failure(-32601, "Method not found");
    }
    // Runs the tool on the message thread and waits; a confirmation may keep it for as long as the composer takes.
    std::optional<ToolLayer::Outcome> call(const juce::String& tool, const juce::var& arguments)
    {
        struct Pending { juce::WaitableEvent done; juce::CriticalSection lock; std::optional<ToolLayer::Outcome> outcome; };
        auto pending = std::make_shared<Pending>();
        juce::MessageManager::callAsync([pending, tool, arguments, guard = std::weak_ptr<int>(alive), owner = &server, client = clientName()]
        {
            if (guard.expired()) return;
            owner->tools->call(tool, arguments, juce::String::fromUTF8("MCP \xc2\xb7 ") + client, [pending, tool, guard, owner, client](ToolLayer::Outcome outcome)
            {
                if (!guard.expired() && owner->onCall) owner->onCall(client, tool, outcome);
                {
                    const juce::ScopedLock lock(pending->lock);
                    pending->outcome = std::move(outcome);
                }
                pending->done.signal();
            });
        });
        while (!pending->done.wait(50))
            if (threadShouldExit()) return std::nullopt;
        const juce::ScopedLock lock(pending->lock);
        return pending->outcome;
    }
    void changed()
    {
        juce::MessageManager::callAsync([guard = std::weak_ptr<int>(alive), owner = &server]
        { if (!guard.expired() && owner->onClientsChanged) owner->onClientsChanged(); });
    }
    McpServer& server;
    std::unique_ptr<juce::StreamingSocket> socket;
    std::weak_ptr<int> alive;
    const juce::String expected;
    juce::CriticalSection nameLock;
    juce::String name;
};

struct McpServer::Listener final : juce::Thread
{
    explicit Listener(McpServer& s) : juce::Thread("Clef MCP server"), server(s) {}
    ~Listener() override
    {
        signalThreadShouldExit();
        socket.close();
        stopThread(5000);
        const juce::ScopedLock lock(connectionLock);
        connections.clear();
    }
    void run() override
    {
        while (!threadShouldExit())
        {
            std::unique_ptr<juce::StreamingSocket> accepted(socket.waitForNextConnection());
            if (accepted == nullptr) break;
            if (threadShouldExit()) break;
            const juce::ScopedLock lock(connectionLock);
            connections.erase(std::remove_if(connections.begin(), connections.end(), [](const auto& c) { return !c->isThreadRunning(); }), connections.end());
            if (connections.size() >= 8) continue; // a local client that keeps reconnecting cannot pile up threads
            connections.push_back(std::make_unique<Connection>(server, std::move(accepted)));
            connections.back()->startThread();
        }
    }
    McpServer& server;
    juce::StreamingSocket socket;
    juce::CriticalSection connectionLock;
    std::vector<std::unique_ptr<Connection>> connections;
};

McpServer::McpServer(ToolLayer& layer, juce::File supportDirectory) : tools(&layer), directory(std::move(supportDirectory)) {}
McpServer::~McpServer() { stop(); }
juce::Result McpServer::start()
{
    stop();
    auto next = std::make_unique<Listener>(*this);
    if (!next->socket.createListener(0, "127.0.0.1")) return juce::Result::fail("Cannot start the MCP server on this computer.");
    token = newSecret();
    lifetime = std::make_shared<int>(0);
    const auto endpoint = juce::JSON::toString(object({ { "port", next->socket.getBoundPort() }, { "token", token } }), true);
    if (const auto result = writePrivate(endpointFile(directory), endpoint); result.failed()) return result;
    listener = std::move(next);
    listener->startThread();
    return juce::Result::ok();
}
void McpServer::stop()
{
    if (!listener) return;
    lifetime.reset(); // calls still queued are dropped
    listener.reset();
    endpointFile(directory).deleteFile();
    if (onClientsChanged) onClientsChanged();
}
juce::StringArray McpServer::clients() const
{
    juce::StringArray names;
    if (!listener) return names;
    const juce::ScopedLock lock(listener->connectionLock);
    for (const auto& connection : listener->connections)
        if (const auto name = connection->clientName(); name.isNotEmpty()) names.add(name);
    return names;
}
}
