// E06 on screen: a fixture as piano roll over a score lane on the same time axis, with the display-quantisation
// controls. `ScoreProbe --gui` (or no arguments) opens the window; `ScoreProbe --snapshot <fixture> <out.png>
// [faithful 0...1] [pixels per quarter]` writes one frame, where <fixture> is a MIDI file, a fixture name, or
// "played" / "quantised" for the generated sketch.

#include "ScoreFixtures.h"
#include "ScoreLayout.h"

#include <ComposerStyle.h>

#include <juce_gui_basics/juce_gui_basics.h>

#include <chrono>
#include <set>

namespace
{
namespace cs = composer::style;

// The approved D86 mockup's score colours: staff lines, bar and ledger lines, the selected note.
const juce::Colour staffColour { 0xff6e8380 }, barColour { 0xff8fa39e }, selectedColour { 0xffd9a066 };
constexpr int keybedWidth = cs::roll::keybedWidth, toolbarHeight = 40, statusHeight = 24, scrollHeight = 10;

struct Model
{
    juce::String name;
    score::Input input;
    score::Settings settings;
    score::Score score;
    double transcribeMs = 0;
    std::set<int> selected;
    double pixelsPerQuarter = 80, scroll = 0; // scroll: quarters hidden at the left.
    float headerWidth = 120;
    std::optional<score::Metrics> metrics;
    juce::Typeface::Ptr bravura;
    std::function<void()> changed;

    double originX() const { return keybedWidth + headerWidth - scroll * pixelsPerQuarter; }
    double lengthInQuarters() const
    {
        if (score.bars.empty())
            return 4;
        const auto& b = score.bars.back();
        return double(b.start + b.length) / score::ticksPerQuarter;
    }

    void transcribe()
    {
        const auto t0 = std::chrono::steady_clock::now();
        score = score::transcribe(input, settings);
        transcribeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (metrics)
        {
            std::vector<score::Item> scratch;
            score::View view;
            headerWidth = score::layoutHeader(score, *metrics, view, 0.0, scratch) + 8.0f;
        }
        if (changed)
            changed();
    }
};

juce::Colour roleColour(score::Role role)
{
    switch (role)
    {
        case score::Role::staffLine: return staffColour;
        case score::Role::barLine:
        case score::Role::ledger: return barColour;
        default: return cs::colours::text;
    }
}

void drawItems(juce::Graphics& g, const Model& model, const std::vector<score::Item>& items,
               const std::vector<std::vector<int>>& sources, float staffSpace, float dx)
{
    const juce::Font font(juce::FontOptions(model.bravura).withPointHeight(4.0f * staffSpace));
    for (const auto& item : items)
    {
        juce::Colour colour = roleColour(item.role);
        if (item.sources >= 0 && size_t(item.sources) < sources.size())
            for (int id : sources[size_t(item.sources)])
                if (model.selected.count(id))
                    colour = selectedColour;
        g.setColour(colour);
        switch (item.kind)
        {
            case score::Item::Kind::glyph:
            {
                juce::GlyphArrangement glyphs;
                glyphs.addLineOfText(font, juce::String::charToString(juce::juce_wchar(item.glyph)), item.x + dx, item.y);
                glyphs.draw(g);
                break;
            }
            case score::Item::Kind::line:
                g.drawLine(item.x + dx, item.y, item.x2 + dx, item.y2, std::max(1.0f, item.thickness));
                break;
            case score::Item::Kind::beam:
            {
                juce::Path p;
                p.startNewSubPath(item.x + dx, item.y);
                p.lineTo(item.x2 + dx, item.y2);
                p.lineTo(item.x2 + dx, item.y2 + item.thickness);
                p.lineTo(item.x + dx, item.y + item.thickness);
                p.closeSubPath();
                g.fillPath(p);
                break;
            }
            case score::Item::Kind::tie:
            {
                const float mx = (item.x + item.x2) / 2 + dx, my = (item.y + item.y2) / 2;
                const float thick = (item.thickness > 0 ? 1.0f : -1.0f) * 0.22f * staffSpace;
                juce::Path p;
                p.startNewSubPath(item.x + dx, item.y);
                p.quadraticTo(mx, my + item.thickness * 2, item.x2 + dx, item.y2);
                p.quadraticTo(mx, my + item.thickness * 2 - thick, item.x + dx, item.y);
                p.closeSubPath();
                g.fillPath(p);
                break;
            }
        }
    }
}

// ----- Piano roll --------------------------------------------------------------------------------------------------

class RollView final : public juce::Component
{
public:
    explicit RollView(Model& m) : model(m) {}

    void paint(juce::Graphics& g) override
    {
        const auto area = getLocalBounds();
        g.fillAll(cs::colours::canvas);
        const auto [low, high] = range();
        const float row = float(area.getHeight() - cs::roll::rulerHeight) / float(high - low + 1);
        auto rowY = [&](int pitch) { return float(cs::roll::rulerHeight) + float(high - pitch) * row; };

        // Rows, grid, ruler.
        for (int p = low; p <= high; ++p)
            if (juce::MidiMessage::isMidiNoteBlack(p))
            {
                g.setColour(juce::Colour(0xff0e181a));
                g.fillRect(float(keybedWidth), rowY(p), float(area.getWidth() - keybedWidth), row);
            }
        g.setColour(cs::colours::panel);
        g.fillRect(0, 0, area.getWidth(), cs::roll::rulerHeight);
        for (size_t b = 0; b < model.score.bars.size(); ++b)
        {
            const auto& bar = model.score.bars[b];
            for (int t = 0; t < bar.length; t += bar.beatLength)
            {
                const float x = float(model.originX() + double(bar.start + t) / score::ticksPerQuarter * model.pixelsPerQuarter);
                if (x < keybedWidth || x > area.getWidth())
                    continue;
                g.setColour(t == 0 ? cs::colours::barLine : cs::colours::grid);
                g.drawVerticalLine(int(x), t == 0 ? 0.0f : float(cs::roll::rulerHeight), float(area.getHeight()));
                if (t == 0)
                {
                    g.setColour(cs::colours::secondary);
                    g.setFont(cs::font(cs::metrics::small));
                    g.drawText(juce::String(int(b) + 1), int(x) + 4, 4, 40, 14, juce::Justification::left);
                }
            }
        }
        // Notes.
        for (const auto& n : model.input.notes)
        {
            const float x = float(model.originX() + n.start * model.pixelsPerQuarter);
            const float w = std::max(2.0f, float(n.length * model.pixelsPerQuarter) - 1.0f);
            if (x + w < keybedWidth || x > area.getWidth())
                continue;
            juce::Rectangle<float> r(x, rowY(n.pitch) + 0.5f, w, std::max(2.0f, row - 1.0f));
            const bool removed = std::find(model.score.removed.begin(), model.score.removed.end(), n.id) != model.score.removed.end();
            g.setColour(removed ? cs::colours::disabled : cs::colours::midi);
            g.fillRoundedRectangle(r, float(cs::roll::noteRadius));
            if (model.selected.count(n.id))
            {
                g.setColour(cs::colours::capLight);
                g.drawRoundedRectangle(r.expanded(1.0f), float(cs::roll::noteRadius), 1.5f);
            }
        }
        // Keybed.
        g.setColour(cs::colours::cap);
        g.fillRect(0, cs::roll::rulerHeight, keybedWidth, area.getHeight());
        for (int p = low; p <= high; ++p)
        {
            if (juce::MidiMessage::isMidiNoteBlack(p))
            {
                g.setColour(juce::Colour(0xff1a2426));
                g.fillRect(0.0f, rowY(p), 34.0f, row);
            }
            if (p % 12 == 0)
            {
                g.setColour(cs::colours::background);
                g.setFont(cs::font(9.0f));
                g.drawText("C" + juce::String(p / 12 - 1), 34, int(rowY(p) + row / 2 - 6), 22, 12, juce::Justification::centred);
            }
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const auto [low, high] = range();
        const float row = float(getHeight() - cs::roll::rulerHeight) / float(high - low + 1);
        if (! e.mods.isShiftDown())
            model.selected.clear();
        for (const auto& n : model.input.notes)
        {
            const float x = float(model.originX() + n.start * model.pixelsPerQuarter);
            const float y = float(cs::roll::rulerHeight) + float(high - n.pitch) * row;
            if (juce::Rectangle<float>(x, y, float(n.length * model.pixelsPerQuarter), row).contains(e.position))
                model.selected.insert(n.id);
        }
        model.changed();
    }

private:
    std::pair<int, int> range() const
    {
        int low = 127, high = 0;
        for (const auto& n : model.input.notes)
        {
            low = std::min(low, n.pitch);
            high = std::max(high, n.pitch);
        }
        if (low > high)
            return { 48, 84 };
        return { std::max(0, low - 2), std::min(127, high + 2) };
    }

    Model& model;
};

// ----- Score lane --------------------------------------------------------------------------------------------------

class ScoreView final : public juce::Component
{
public:
    explicit ScoreView(Model& m) : model(m) {}

    void paint(juce::Graphics& g) override
    {
        g.fillAll(cs::colours::canvas);
        if (! model.metrics || model.bravura == nullptr)
        {
            g.setColour(cs::colours::danger);
            g.drawText("Bravura not found", getLocalBounds(), juce::Justification::centred);
            return;
        }
        const auto view = makeView();
        layout = score::layoutScore(model.score, *model.metrics, view);
        {
            juce::Graphics::ScopedSaveState s(g);
            g.reduceClipRegion(keybedWidth, 0, getWidth() - keybedWidth, getHeight());
            drawItems(g, model, layout.items, layout.sources, view.staffSpace, 0.0f);
        }

        // Sticky header: clef, key and meter over a fade, as in the mockup.
        std::vector<score::Item> header;
        score::View headerView = view;
        const double leftQuarter = std::max(0.0, model.scroll);
        const float width = score::layoutHeader(model.score, *model.metrics, headerView, leftQuarter, header);
        g.setGradientFill(juce::ColourGradient(cs::colours::canvas, float(keybedWidth) + width, 0,
                                               cs::colours::canvas.withAlpha(0.0f), float(keybedWidth) + width + 16, 0, false));
        g.fillRect(float(keybedWidth) + width, 0.0f, 16.0f, float(getHeight()));
        g.setColour(cs::colours::canvas);
        g.fillRect(float(keybedWidth), 0.0f, width, float(getHeight()));
        drawItems(g, model, header, {}, view.staffSpace, float(keybedWidth));

        // Track header.
        g.setColour(cs::colours::automationHeader);
        g.fillRect(0, 0, keybedWidth, getHeight());
        g.setColour(cs::colours::text);
        g.setFont(cs::font(cs::metrics::small));
        const float middle = layout.staves.empty() ? 20.0f : (layout.staves.front().top + layout.staves.back().bottom) / 2;
        g.drawText("Score", 6, int(middle) - 14, keybedWidth - 8, 14, juce::Justification::left);
        g.setColour(cs::colours::secondary);
        g.setFont(cs::font(9.0f));
        static const char* names[] = { "treble", "bass", "alto", "tenor", "rhythmic" };
        const juce::String clef = model.score.staves.size() > 1 ? "grand" : names[int(model.score.staves.front().clef)];
        g.drawText((model.settings.clef == score::ClefChoice::automatic ? "auto - " : "") + clef, 6, int(middle) + 1,
                   keybedWidth - 8, 12, juce::Justification::left);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (! e.mods.isShiftDown())
            model.selected.clear();
        for (const auto& h : layout.heads)
            if (juce::Rectangle<float>(h.x - 1, h.y - 1, h.width + 2, h.height + 2).contains(e.position))
                model.selected.insert(h.sourceId);
        model.changed();
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        verticalScroll = std::clamp(verticalScroll - wheel.deltaY * 120.0f, 0.0f,
                                    std::max(0.0f, layout.height - float(getHeight())));
        model.scroll = std::max(0.0, model.scroll - wheel.deltaX * 600.0 / model.pixelsPerQuarter);
        model.changed();
    }

private:
    score::View makeView() const
    {
        score::View view;
        view.pixelsPerQuarter = model.pixelsPerQuarter;
        view.originX = model.originX();
        view.top = -verticalScroll;
        view.visibleLeft = keybedWidth;
        view.visibleRight = getWidth();
        return view;
    }

    Model& model;
    score::Layout layout;
    float verticalScroll = 0;
};

// ----- Window ------------------------------------------------------------------------------------------------------

class MainComponent final : public juce::Component, private juce::ScrollBar::Listener
{
public:
    MainComponent()
    {
        setLookAndFeel(&look);
        model.metrics = score::Metrics::load(juce::File(BRAVURA_JSON));
        juce::MemoryBlock font;
        if (juce::File(BRAVURA_OTF).loadFileAsData(font))
            model.bravura = juce::Typeface::createSystemTypefaceFor(font.getData(), font.getSize());
        model.changed = [this] { refresh(); };

        for (const auto& f : score::fixtureFiles(juce::File(FIXTURES_DIR)))
            for (auto& part : score::loadFixtures(f))
                parts.push_back(std::move(part));
        rebuildFixtureList();
        fixture.onChange = [this] { loadSelected(); };

        open.onClick = [this] {
            chooser = std::make_unique<juce::FileChooser>("Open a MIDI sketch", juce::File(FIXTURES_DIR), "*.mid;*.midi");
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                 [this](const juce::FileChooser& c) {
                                     if (c.getResult().existsAsFile())
                                         loadFile(c.getResult());
                                 });
        };

        faithful.setRange(0, 100, 1);
        faithful.setValue(50, juce::dontSendNotification);
        faithful.setSliderStyle(juce::Slider::LinearHorizontal);
        faithful.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        faithful.onValueChange = [this] { model.settings.faithful = faithful.getValue() / 100.0; model.transcribe(); };

        smallest.addItem("1/4", 4);
        smallest.addItem("1/8", 8);
        smallest.addItem("1/16", 16);
        smallest.addItem("1/32", 32);
        smallest.addItem("1/64", 64);
        smallest.setSelectedId(16, juce::dontSendNotification);
        smallest.onChange = [this] { model.settings.smallestValue = smallest.getSelectedId(); model.transcribe(); };

        clef.addItem("Auto clef", 1);
        clef.addItem("Treble", 2);
        clef.addItem("Bass", 3);
        clef.addItem("Grand staff", 4);
        clef.addItem("Alto", 5);
        clef.addItem("Tenor", 6);
        clef.addItem("Rhythmic", 7);
        clef.setSelectedId(1, juce::dontSendNotification);
        clef.onChange = [this] { model.settings.clef = score::ClefChoice(clef.getSelectedId() - 1); model.transcribe(); };

        for (auto* t : { &tuplets, &shortNotes, &overlaps })
        {
            t->setToggleState(true, juce::dontSendNotification);
            t->onClick = [this] {
                model.settings.tuplets = tuplets.getToggleState();
                model.settings.removeShortNotes = shortNotes.getToggleState();
                model.settings.removeOverlaps = overlaps.getToggleState();
                model.transcribe();
            };
        }

        zoom.setRange(10, 400, 1);
        zoom.setSkewFactorFromMidPoint(80);
        zoom.setValue(80, juce::dontSendNotification);
        zoom.setSliderStyle(juce::Slider::LinearHorizontal);
        zoom.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        zoom.onValueChange = [this] { model.pixelsPerQuarter = zoom.getValue(); refresh(); };

        for (auto* l : { &cleanLabel, &faithfulLabel, &zoomLabel })
        {
            l->setFont(cs::font(cs::metrics::small));
            l->setColour(juce::Label::textColourId, cs::colours::secondary);
        }
        scrollBar.addListener(this);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &fixture, &open, &cleanLabel, &faithful,
                 &faithfulLabel, &smallest, &tuplets, &shortNotes, &overlaps, &clef, &zoomLabel, &zoom, &roll, &lane, &scrollBar })
            addAndMakeVisible(c);
        setSize(1440, 820);
        fixture.setSelectedItemIndex(0, juce::sendNotificationSync);
    }

    ~MainComponent() override { setLookAndFeel(nullptr); }

    bool select(const juce::String& what)
    {
        if (what == "played" || what == "quantised")
        {
            fixture.setSelectedId(what == "played" ? 1000 : 1001, juce::sendNotificationSync);
            return true;
        }
        const juce::File asFile = juce::File::getCurrentWorkingDirectory().getChildFile(what);
        if (asFile.existsAsFile())
            return loadFile(asFile);
        // A part by its full name ("Moses / Harp"), or the first part of a file by the file's name.
        for (size_t i = 0; i < parts.size(); ++i)
            if (parts[i].name == what || parts[i].name.startsWith(what + " / "))
            {
                fixture.setSelectedId(int(i) + 1, juce::sendNotificationSync);
                return true;
            }
        return false;
    }

    void setFaithful(double f) { faithful.setValue(f * 100.0, juce::sendNotificationSync); }
    void setZoom(double ppq) { zoom.setValue(ppq, juce::sendNotificationSync); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(cs::colours::background);
        g.setColour(cs::colours::panel);
        g.fillRect(0, 0, getWidth(), toolbarHeight);
        g.fillRect(0, getHeight() - statusHeight, getWidth(), statusHeight);
        g.setColour(cs::colours::secondary);
        g.setFont(cs::font(cs::metrics::small));
        juce::String status;
        status << model.name << "  -  " << model.input.notes.size() << " notes";
        if (! model.score.removed.empty())
            status << " (" << int(model.score.removed.size()) << " removed as too short)";
        status << "  -  key " << model.score.key.fifths << (model.score.key.minor ? " minor" : " major")
               << (model.input.key ? "" : " (inferred)") << "  -  " << int(model.score.bars.size()) << " bars"
               << "  -  transcribed in " << juce::String(model.transcribeMs, 2) << " ms"
               << "  -  " << int(model.selected.size()) << " selected";
        g.drawText(status, 12, getHeight() - statusHeight, getWidth() - 24, statusHeight, juce::Justification::centredLeft);
    }

    void setClef(int comboId) { clef.setSelectedId(comboId, juce::sendNotificationSync); }

    void resized() override
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop(toolbarHeight).reduced(8, 8);
        fixture.setBounds(bar.removeFromLeft(300));
        bar.removeFromLeft(6);
        open.setBounds(bar.removeFromLeft(90));
        bar.removeFromLeft(16);
        cleanLabel.setBounds(bar.removeFromLeft(40));
        faithful.setBounds(bar.removeFromLeft(140));
        faithfulLabel.setBounds(bar.removeFromLeft(56));
        bar.removeFromLeft(12);
        smallest.setBounds(bar.removeFromLeft(64));
        bar.removeFromLeft(8);
        tuplets.setBounds(bar.removeFromLeft(80));
        shortNotes.setBounds(bar.removeFromLeft(150));
        overlaps.setBounds(bar.removeFromLeft(130));
        clef.setBounds(bar.removeFromLeft(110));
        bar.removeFromLeft(12);
        zoomLabel.setBounds(bar.removeFromLeft(40));
        zoom.setBounds(bar.removeFromLeft(140));
        r.removeFromBottom(statusHeight);
        scrollBar.setBounds(r.removeFromBottom(scrollHeight).withTrimmedLeft(keybedWidth));
        roll.setBounds(r.removeFromTop(r.getHeight() * 2 / 5));
        r.removeFromTop(cs::roll::laneGutterHeight);
        lane.setBounds(r);
        refresh();
    }

private:
    bool loadFile(const juce::File& f)
    {
        auto loaded = score::loadFixtures(f);
        if (loaded.empty())
            return false;
        const int first = int(parts.size()) + 1;
        for (auto& part : loaded)
            parts.push_back(std::move(part));
        rebuildFixtureList();
        fixture.setSelectedId(first, juce::sendNotificationSync);
        return true;
    }

    void rebuildFixtureList()
    {
        fixture.clear(juce::dontSendNotification);
        for (size_t i = 0; i < parts.size(); ++i)
            fixture.addItem(parts[i].name + "  (" + juce::String(parts[i].input.notes.size()) + " notes)", int(i) + 1);
        fixture.addItem("Generated sketch - played", 1000);
        fixture.addItem("Generated sketch - quantised", 1001);
    }

    void loadSelected()
    {
        const int id = fixture.getSelectedId();
        if (id >= 1000)
        {
            const bool played = id == 1000;
            model.name = played ? "Generated sketch - played" : "Generated sketch - quantised";
            model.input = score::generatedSketch(3, 16, played ? 0.06 : 0.0);
        }
        else if (id >= 1 && id <= int(parts.size()))
        {
            model.name = parts[size_t(id - 1)].name;
            model.input = parts[size_t(id - 1)].input;
        }
        else
            return;
        model.selected.clear();
        model.scroll = 0;
        model.transcribe();
        // Open at the bar of the first note: an orchestral part often starts minutes in.
        double first = 1e300;
        for (const auto& n : model.input.notes)
            first = std::min(first, n.start);
        for (const auto& bar : model.score.bars)
            if (double(bar.start) / score::ticksPerQuarter <= first)
                model.scroll = double(bar.start) / score::ticksPerQuarter;
        refresh();
    }

    void refresh()
    {
        const double visible = (getWidth() - keybedWidth - model.headerWidth) / model.pixelsPerQuarter;
        scrollBar.setRangeLimits(0.0, std::max(model.lengthInQuarters(), visible) + 1.0, juce::dontSendNotification);
        scrollBar.setCurrentRange(model.scroll, visible, juce::dontSendNotification);
        repaint();
    }

    void scrollBarMoved(juce::ScrollBar*, double start) override
    {
        model.scroll = start;
        repaint();
    }

    cs::LookAndFeel look;
    Model model;
    std::vector<score::Fixture> parts;
    juce::ComboBox fixture, smallest, clef;
    juce::TextButton open { "Open MIDI..." };
    juce::Label cleanLabel { {}, "Clean" }, faithfulLabel { {}, "Faithful" }, zoomLabel { {}, "Zoom" };
    juce::Slider faithful, zoom;
    juce::ToggleButton tuplets { "Tuplets" }, shortNotes { "Remove short notes" }, overlaps { "Remove overlaps" };
    RollView roll { model };
    ScoreView lane { model };
    juce::ScrollBar scrollBar { false };
    std::unique_ptr<juce::FileChooser> chooser;
};

class Window final : public juce::DocumentWindow
{
public:
    Window() : juce::DocumentWindow("Clef Score Probe (E06)", cs::colours::background, allButtons)
    {
        setUsingNativeTitleBar(true);
        setContentOwned(new MainComponent(), true);
        setResizable(true, true);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }
    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class App final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Clef Score Probe"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }

    void initialise(const juce::String&) override
    {
        const auto args = getCommandLineParameterArray();
        const int at = args.indexOf("--snapshot");
        if (at >= 0)
        {
            setApplicationReturnValue(snapshot(args, at) ? 0 : 1);
            quit();
            return;
        }
        window = std::make_unique<Window>();
    }

    void shutdown() override { window.reset(); }

private:
    static bool snapshot(const juce::StringArray& args, int at)
    {
        if (args.size() < at + 3)
        {
            std::fprintf(stderr, "usage: ScoreProbe --snapshot <fixture> <out.png> [faithful 0..1] [pixels per quarter] [clef 1..7]\n");
            return false;
        }
        MainComponent main;
        if (! main.select(args[at + 1]))
        {
            std::fprintf(stderr, "no fixture %s\n", args[at + 1].toRawUTF8());
            return false;
        }
        if (args.size() > at + 3)
            main.setFaithful(args[at + 3].getDoubleValue());
        if (args.size() > at + 4)
            main.setZoom(args[at + 4].getDoubleValue());
        if (args.size() > at + 5)
            main.setClef(args[at + 5].getIntValue());
        const auto image = main.createComponentSnapshot(main.getLocalBounds(), true, 2.0f);
        juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(args[at + 2]);
        out.deleteFile();
        juce::FileOutputStream stream(out);
        juce::PNGImageFormat png;
        return stream.openedOk() && png.writeImageToStream(image, stream);
    }

    std::unique_ptr<Window> window;
};
} // namespace

START_JUCE_APPLICATION(App)
