#include "StyleGallery.h"

class PreviewApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Composer Style Preview"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    void initialise(const juce::String&) override { window = std::make_unique<Window>(); }
    void shutdown() override { window.reset(); }
private:
    struct Window final : juce::DocumentWindow
    {
        Window() : DocumentWindow("Composer Style Preview", composer::style::colours::background, allButtons)
        {
            setUsingNativeTitleBar(true); setContentOwned(new composer::style::example::Gallery, true);
            setResizable(false, false); centreWithSize(getWidth(), getHeight()); setVisible(true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    std::unique_ptr<Window> window;
};
START_JUCE_APPLICATION(PreviewApp)
