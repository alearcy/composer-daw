#pragma once
#include "AssistantProviders.h"

namespace composer::assistant
{
// D89: the in-app chat. The agent loop and the network run on this object's thread; tool calls and the
// transcript belong to the message thread. The conversation lasts as long as the open document.
struct Entry
{
    enum class Kind { user, text, call, note, error };
    enum class Status { running, done, failed };
    Kind kind = Kind::text;
    juce::String text;    // words, or a call's title
    juce::String summary; // a call's short result
    juce::String detail, undoName;
    juce::String client;  // the MCP client that made the call; empty for the assistant
    Status status = Status::done;
    bool open = false;    // a call row expanded
};

class Assistant final : private juce::Thread
{
public:
    // Sends a request and returns the status (0: no connection) and the body. Tests replace it.
    using Transport = std::function<int(const HttpRequest&, juce::String& body)>;
    explicit Assistant(ToolLayer&);
    ~Assistant() override;
    void configure(const ProviderSettings&, std::function<juce::String()> key); // a change starts a new conversation
    const ProviderSettings& settings() const { return current; }
    void send(const juce::String&);
    void retry();
    void stop(); // cancels between tool calls
    void newConversation();
    bool busy() const { return running; }
    bool canRetry() const { return !running && retryable; }
    const std::vector<Entry>& transcript() const { return entries; }
    void toggle(size_t index);
    void addExternalCall(const juce::String& client, const juce::String& tool, const juce::var& outcomeData,
                         bool ok, const juce::String& summary, const juce::String& undoName);
    juce::String statusLine() const; // what the turn is doing now, for the status row
    std::function<void()> onChanged;
    std::function<void()> onStop;    // a pending confirmation is withdrawn
    Transport transport;

private:
    void run() override;
    void startTurn();
    // Runs `work` on the message thread and waits for it; false when the assistant is going away.
    bool onMessageThread(std::function<void()> work);
    int post(const HttpRequest&, juce::String& body);
    void changed();
    ToolLayer& tools;
    ProviderSettings current;
    std::function<juce::String()> readKey;
    std::unique_ptr<Adapter> adapter;
    std::vector<Entry> entries;
    juce::String apiKey;
    std::atomic<bool> stopRequested { false };
    bool running = false, retryable = false;
    juce::CriticalSection streamLock;
    juce::WebInputStream* stream = nullptr;
    std::shared_ptr<int> lifetime = std::make_shared<int>(0);
};
}
