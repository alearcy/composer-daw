#pragma once
// D120: the Score Layout window: the instruments, the page preview and the document's settings. Message thread only;
// the engraving runs on one worker of its own.
#include "ProjectSession.h"
#include "ScoreEngraver.h"
#include <ComposerStyle.h>

namespace composer
{
class ScoreLayoutView final : public juce::Component, private juce::Timer
{
public:
    explicit ScoreLayoutView(ProjectSession&);
    ~ScoreLayoutView() override;

    // Reads the project again (tracks, notes, settings) and lays the document out anew.
    void reload();
    void exportPdf(); // Asks for a folder, then writes the score and every part.
    void print();     // The shown document, through the macOS print panel.
    juce::Result writeAllPdfs(const juce::File& folder);
    static juce::StringArray pdfNames(const print::Settings&);

    const print::Settings& settings() const { return current; }
    void apply(const std::function<void(print::Settings&)>&); // Saved with the project.
    void selectDocument(int instrument);                      // -1: the full score.
    int document() const { return shownDocument; }
    int pageCount() const { return pages.count(); }
    void showPage(int);
    int shownPage() const { return page; }
    bool isLayingOut() const { return isTimerRunning() || pending > 0; }
    int layoutCount() const { return generation; }
    juce::PopupMenu breakMenu(int bar);
    void selectTab(int);
    void mergeSelected();
    void splitSelected();
    void moveSelected(int delta);
    void selectInstruments(std::set<int>);

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    class PageView;
    class InstrumentList;
    class SettingsPane;

    void timerCallback() override;
    void requestLayout();
    void arrived(const print::Engraved&, int generation);
    void showResult();
    void updateControls();
    void updatePageSize();
    void zoomBy(float);
    print::Engraved engraveNow(int instrument) const;

    ProjectSession& session;
    print::Settings current;
    print::ScorePages pages;
    juce::String problem, notice; // Why there are no pages; what was done to make them fit.
    int cutDocuments = 0;         // Exported with a system running off the page.
    // The layout last asked for, and the texts that go on it.
    std::shared_ptr<const print::Request> requested;
    print::Settings texts;
    int textsInstrument = -1;
    std::atomic<int> generation { 0 }; // The layout wanted; an older job still queued is skipped.
    int shownGeneration = 0;
    int shownDocument = -1, page = 0, pending = 0;
    float zoom = 0; // 0: fit the page.
    bool printWhenReady = false;

    juce::ComboBox documentBox;
    juce::TextButton previous, next, zoomOut, zoomIn, fit { "Fit page" }, printButton, exportButton;
    juce::Label pageLabel, zoomLabel, busy;
    std::unique_ptr<InstrumentList> instruments;
    std::unique_ptr<PageView> pageView;
    std::unique_ptr<SettingsPane> pane;
    juce::Viewport viewport;
    std::unique_ptr<juce::FileChooser> chooser;
    style::ScopedDialog dialog;
    juce::ThreadPool pool { 1 };
};

class ScoreLayoutWindow final : public juce::DocumentWindow
{
public:
    ScoreLayoutWindow(ProjectSession&, const juce::String& project, std::function<void()> onClose,
                      std::function<bool(const juce::KeyPress&)> forwardKey);
    ScoreLayoutView& view() { return *content; }
    void closeButtonPressed() override { close(); }
    bool keyPressed(const juce::KeyPress&) override;
    void activeWindowStatusChanged() override;

private:
    std::function<void()> close;
    std::function<bool(const juce::KeyPress&)> forward;
    ScoreLayoutView* content = nullptr;
    bool wasActive = true;
};
}
