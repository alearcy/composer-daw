#pragma once
#include "ProjectSession.h"
#include "ComposerTheme.h"
#include <ComposerStyle.h>

// D80 board 1: the Render dialog. Sources on the left (the master mix, then every channel and visual folder in
// arrangement order), the settings on the right, presets in the header, the files' count on the Render button.
// Choices are raised text buttons side by side (the chosen one peacock), numbers are kit value sliders, the name
// pattern is a native text field. The dialog edits a renderExport::Settings; Render hands it to the owner, which
// runs it. Message thread only.
namespace composer
{
class RenderDialog final : public juce::Component
{
public:
    RenderDialog(ProjectSession&, renderExport::Settings initial);
    ~RenderDialog() override;
    std::function<void(const renderExport::Settings&)> onRender;
    std::function<void()> onCancel;
    const renderExport::Settings& settings() const { return current; }
    void setSettings(const renderExport::Settings&);
    // Tests and snapshots.
    juce::TextButton& renderButton() { return render; }
    int fileCount() const { return files; }
    static constexpr int width = 900, height = 668;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    style::ScopedDialog presetName;
    struct SourceList;
    ProjectSession& session;
    renderExport::Settings current;
    std::vector<ProjectSession::RenderSource> sources;
    juce::File lame;
    int files = 0;

    juce::TextButton presetButton, savePreset, selectedTracks, noSources;
    std::unique_ptr<SourceList> list;
    juce::Viewport listView;
    std::array<juce::TextButton, 4> rangeButtons, formatButtons;
    std::array<juce::TextButton, 2> modeButtons;
    std::array<juce::TextButton, 3> bitsButtons, normaliseButtons;
    std::array<juce::TextButton, 4> kbpsButtons; // MP3 in place of the bit depths
    juce::TextButton rateButton, chooseFolder, cancel, render;
    juce::Slider tail, target, ceiling;
    juce::ToggleButton truePeak { "True peak" }, common { "One gain for all stems" }, dither { "Dither" },
                       importTracks { "Import as new tracks" }, reveal { "Reveal in Finder" };
    juce::TextEditor folder, pattern;
    std::array<juce::TextButton, 6> tokens;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String rangeCaption, modeCaption, previewText, masterNote;

    void refresh();          // every control from `current`, then the counts and captions
    void changed();          // after an edit: re-plan and repaint
    void showPresets();
    void askPresetName();
    void layoutRow(juce::Rectangle<int>& area, int height, std::function<void(juce::Rectangle<int>)> place);
    juce::Rectangle<int> left, right, footer;
    std::vector<std::pair<juce::String, int>> labels; // label text, y
};
}
