#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace composer
{
// D87: a plugin editor embedded in the project window is a native view that takes the keyboard, so the keys the
// DAW keeps for the transport never reach JUCE. While it lives, this watches key presses whose first responder is
// a native view inside `host` (never JUCE's own view, never a text field being edited) and offers them to
// `handler`; a key the handler takes does not reach the plugin. macOS only; elsewhere it does nothing.
class AraKeyMonitor final
{
public:
    AraKeyMonitor(juce::Component& host, std::function<bool(const juce::KeyPress&)> handler);
    ~AraKeyMonitor();

private:
    void* token = nullptr;
    JUCE_DECLARE_NON_COPYABLE(AraKeyMonitor)
};

#if !JUCE_MAC
inline AraKeyMonitor::AraKeyMonitor(juce::Component&, std::function<bool(const juce::KeyPress&)>) {}
inline AraKeyMonitor::~AraKeyMonitor() = default;
#endif
}
