#pragma once
#include "ProjectSession.h"
#include "Commands.h"

namespace composer
{
// D89: the one tool layer the in-app chat and the MCP server call. A tool call (name + JSON arguments) becomes
// calls on ProjectSession and the command registry and returns JSON. Message thread only.
// Positions are "bar.beat.tick" strings (or seconds as a number), lengths quarter-note beats.
class ToolLayer
{
public:
    struct Definition { juce::String name, title, description; juce::var schema; };
    struct Outcome
    {
        bool ok = false;
        juce::var data;          // what the model reads; an error message when !ok
        juce::String summary;    // the drawer row's short result
        juce::String undoName;   // empty when the call left no undo step
        juce::String text() const { return juce::JSON::toString(data, true); }
    };
    // D89 safety: a destructive or file call asks the composer first.
    struct Question
    {
        juce::String source, heading, body;
        juce::File path;           // the file or folder a file call writes; invalid when the app asks for it
        bool destructive = false;
        bool canChangeFolder = false;
    };
    using Answer = std::function<void(bool allowed, juce::File folder)>;

    ToolLayer(ProjectSession&, Commands*);

    static const std::vector<Definition>& definitions();
    static const Definition* definition(const juce::String& name);
    // `done` runs once, on the message thread: at once, or after the composer answers.
    void call(const juce::String& name, const juce::var& arguments, const juce::String& source, std::function<void(Outcome)> done);

    // Without this hook every call that must ask is refused.
    std::function<void(const Question&, Answer)> confirm;
    std::function<void()> onChanged;
    // Why no call can run now (loading, rendering, a modal window), or empty.
    std::function<juce::String()> unavailable;
    // Runs command lookups and invocations with the app's command context, not the drawer's text field.
    std::function<void(const std::function<void()>&)> inCommandContext;
    // The app shows its render card around these; without them the session renders directly.
    std::function<juce::Result(const renderExport::Settings&, const std::vector<ProjectSession::RenderFile>&)> renderRunner;
    std::function<juce::Result(const ProjectSession::BounceSettings&, const ProjectSession::BounceSource&)> bounceRunner;
    // D110: the app starts the new document behind its loading screen (an invalid file is Empty); without it the session opens it.
    std::function<juce::Result(const juce::File& templatePackage)> newDocumentRunner;
    bool newDocumentKeepsProject = false; // D111: the app opens it in a new tab
    // Commands the AI may never run (recording, devices, plugin scan, its own switches and keys).
    static bool commandHidden(int id);
    static bool commandWritesFiles(int id);
    static bool commandDestroys(int id, const juce::String& name);

private:
    struct Call;
    Outcome run(Call&);
    juce::Result ask(Call&, std::optional<Question>&);
    void loadInstrument(const Call&, std::function<void(Outcome)> done);
    ProjectSession& session;
    Commands* commands;
};
}
