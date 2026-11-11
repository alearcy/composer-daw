#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace composer
{
// F03: a plugin editor window. It stays in front of the project window, so a click on the DAW makes
// the project primary without hiding the plugin; the level follows the application's activation,
// so the plugin never floats over another app. Keys the plugin leaves unhandled go to the project,
// so Space, Shift+Space, Home and the composer's shortcuts still reach the transport.
class PluginWindow : public juce::DocumentWindow, private juce::Timer
{
public:
    PluginWindow(const juce::String& title, juce::Colour background, std::function<bool(const juce::KeyPress&)> forwardKey)
        : DocumentWindow(title, background, closeButton), forward(std::move(forwardKey))
    {
        setUsingNativeTitleBar(true);
        setAlwaysOnTop(true);
        startTimerHz(4);
    }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (forward && forward(key)) return true;
        return juce::DocumentWindow::keyPressed(key);
    }

private:
    void timerCallback() override
    {
        const bool foreground = juce::Process::isForegroundProcess();
        if (foreground == appInFront) return;
        appInFront = foreground;
        setAlwaysOnTop(foreground);
    }
    std::function<bool(const juce::KeyPress&)> forward;
    bool appInFront = true;
};
}
