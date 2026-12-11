#include "ScoreLayoutWindow.h"

namespace composer
{
namespace
{
constexpr int barHeight = 40, listWidth = 264, paneWidth = 300, padding = 12, pagePadding = 20;
constexpr float pixelsPerUnit = 72.0f / 254.0f; // 100 %: one point per pixel.

juce::String utf8(const char* text) { return juce::String::fromUTF8(text); }

// What the list says about a track's staff: the instrument's key, or its clef.
juce::String staffLabel(const ProjectSession::ScoreExportTrack& track, int transposition)
{
    if (track.staff.startsWith("Grand")) return "grand staff";
    if (transposition % 12 != 0)
    {
        static const char* const keys[] { "C", "D\xe2\x99\xad", "D", "E\xe2\x99\xad", "E", "F", "F\xe2\x99\xaf", "G", "A\xe2\x99\xad", "A", "B\xe2\x99\xad", "B" };
        return utf8(keys[((-transposition % 12) + 12) % 12]);
    }
    const auto clef = track.staff.upToFirstOccurrenceOf(" ", false, false);
    return clef == "Treble" ? juce::String("C") : clef.toLowerCase();
}

void caption(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area)
{
    g.setColour(style::colours::secondary);
    g.setFont(style::font(style::metrics::small));
    g.drawText(text, area, juce::Justification::centredLeft);
}
}

// The white page. A right click on a bar offers its breaks.
class ScoreLayoutView::PageView final : public juce::Component
{
public:
    explicit PageView(ScoreLayoutView& o) : owner(o)
    {
        setTitle("Page preview");
        setBufferedToImage(true);
    }
    juce::Rectangle<float> paper() const
    {
        const auto w = static_cast<float>(owner.pages.pageWidth()), h = static_cast<float>(owner.pages.pageHeight());
        const auto scale = scaleNow();
        return juce::Rectangle<float>(w * scale, h * scale).withCentre(getLocalBounds().toFloat().getCentre());
    }
    float scaleNow() const
    {
        if (owner.zoom > 0) return owner.zoom * pixelsPerUnit;
        const auto area = owner.viewport.getBounds().reduced(pagePadding).toFloat();
        return juce::jmax(0.05f, juce::jmin(area.getWidth() / static_cast<float>(owner.pages.pageWidth()),
                                            area.getHeight() / static_cast<float>(owner.pages.pageHeight())));
    }
    void paint(juce::Graphics& g) override
    {
        if (owner.pages.count() == 0)
        {
            g.setColour(style::colours::secondary);
            g.setFont(style::font());
            g.drawFittedText(owner.problem, getLocalBounds().reduced(40), juce::Justification::centred, 3);
            return;
        }
        const auto area = paper();
        g.setColour(juce::Colours::white);
        g.fillRect(area);
        owner.pages.draw(g, owner.page, area);
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!e.mods.isPopupMenu() || owner.pages.count() == 0) return;
        const auto area = paper();
        const auto point = (e.position - area.getPosition()) / scaleNow();
        const print::EngravedBar* found = nullptr;
        float nearest = 150.0f; // Page units: a click between two staves still means that bar.
        for (const auto& bar : owner.pages.bars(owner.page))
        {
            const auto distance = bar.area.getConstrainedPoint(point).getDistanceFrom(point);
            if (distance < nearest) { nearest = distance; found = &bar; }
        }
        if (found != nullptr)
            owner.breakMenu(found->bar).showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition());
    }

private:
    ScoreLayoutView& owner;
};

// The instruments in score order, under their family headings, with the merged tracks of each.
class ScoreLayoutView::InstrumentList final : public juce::Component
{
public:
    explicit InstrumentList(ScoreLayoutView& o) : owner(o)
    {
        viewport.setViewedComponent(&rows, false);
        viewport.setScrollBarsShown(true, false);
        addAndMakeVisible(viewport);
        merge.setButtonText("Merge");
        split.setButtonText("Split");
        up.setButtonText(utf8("\xe2\x96\xb2"));
        down.setButtonText(utf8("\xe2\x96\xbc"));
        up.setTitle("Move instrument up");
        down.setTitle("Move instrument down");
        merge.onClick = [this] { owner.mergeSelected(); };
        split.onClick = [this] { owner.splitSelected(); };
        up.onClick = [this] { owner.moveSelected(-1); };
        down.onClick = [this] { owner.moveSelected(1); };
        for (auto* button : { &merge, &split, &up, &down }) addAndMakeVisible(button);
    }

    std::set<int> selected;

    void update()
    {
        std::map<juce::String, std::pair<juce::String, juce::String>> tracks; // id -> name, staff
        for (const auto& track : owner.session.scoreExportTracks())
            tracks[track.track["id"].toString()] = { track.name, staffLabel(track, owner.session.scoreSettings(track.track).transposition) };
        std::erase_if(selected, [this](int i) { return i >= static_cast<int>(owner.current.instruments.size()); });
        list.clear();
        std::optional<print::Family> family;
        for (int i = 0; i < static_cast<int>(owner.current.instruments.size()); ++i)
        {
            const auto& instrument = owner.current.instruments[static_cast<size_t>(i)];
            if (const auto next = print::familyOf(instrument.name); !family || *family != next)
            {
                family = next;
                list.push_back(std::make_unique<Row>(*this, -1, print::familyName(next), juce::String()));
                rows.addAndMakeVisible(*list.back());
            }
            const auto first = tracks.find(instrument.tracks[0]);
            const auto merged = instrument.tracks.size() > 1;
            list.push_back(std::make_unique<Row>(*this, i, instrument.name,
                merged ? juce::String(instrument.tracks.size()) + " tracks" : first != tracks.end() ? first->second.second : juce::String()));
            rows.addAndMakeVisible(*list.back());
            if (!merged) continue;
            for (const auto& id : instrument.tracks)
                if (const auto found = tracks.find(id); found != tracks.end())
                {
                    list.push_back(std::make_unique<Row>(*this, -2, found->second.first, juce::String()));
                    rows.addAndMakeVisible(*list.back());
                }
        }
        updateButtons();
        resized();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(style::colours::panel);
        style::paintSectionHeading(g, { padding, 4, getWidth() - 2 * padding, 24 }, "Instruments");
        g.setColour(style::colours::secondary);
        g.setFont(style::font(style::metrics::small));
        g.drawFittedText("Drag a row to reorder. Select several to merge.", padding, getHeight() - 36, getWidth() - 2 * padding, 28,
                         juce::Justification::topLeft, 2);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(padding, 0);
        area.removeFromTop(32);
        area.removeFromBottom(44);
        auto buttons = area.removeFromBottom(26);
        area.removeFromBottom(8);
        merge.setBounds(buttons.removeFromLeft(80));
        buttons.removeFromLeft(4);
        split.setBounds(buttons.removeFromLeft(80));
        down.setBounds(buttons.removeFromRight(32));
        buttons.removeFromRight(4);
        up.setBounds(buttons.removeFromRight(32));
        viewport.setBounds(area);
        int height = 0;
        for (const auto& row : list) height += row->index == -1 ? 22 : 24;
        rows.setSize(viewport.getWidth() - (height > viewport.getHeight() ? viewport.getScrollBarThickness() : 0), height);
        int y = 0;
        for (const auto& row : list)
        {
            const int h = row->index == -1 ? 22 : 24;
            row->setBounds(0, y, rows.getWidth(), h);
            y += h;
        }
    }

private:
    // `index` is the instrument, -1 a family heading, -2 a merged track.
    struct Row final : juce::Component
    {
        Row(InstrumentList& l, int i, const juce::String& n, const juce::String& d) : owner(l), index(i), name(n), detail(d)
        {
            setTitle(name);
            if (index < 0) return;
            include.setTitle("Print " + name);
            include.setWantsKeyboardFocus(false);
            include.setToggleState(owner.owner.current.instruments[static_cast<size_t>(index)].included, juce::dontSendNotification);
            include.onClick = [this]
            {
                const bool on = include.getToggleState();
                auto& view = owner.owner;
                const int at = index;
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<ScoreLayoutView>(&view), at, on]
                { if (safe) safe->apply([at, on](auto& s) { s.instruments[static_cast<size_t>(at)].included = on; }); });
            };
            addAndMakeVisible(include);
        }
        void resized() override { include.setBounds(2, 2, 24, getHeight() - 4); }
        void paint(juce::Graphics& g) override
        {
            auto area = getLocalBounds();
            if (index == -1)
            {
                caption(g, name.toUpperCase(), area.withTrimmedLeft(4));
                return;
            }
            if (index >= 0 && owner.selected.count(index) != 0)
            {
                g.setColour(style::colours::field);
                g.fillRect(area);
            }
            area = area.withTrimmedLeft(index == -2 ? 46 : 30).withTrimmedRight(6);
            g.setColour(style::colours::secondary);
            g.setFont(style::font(style::metrics::small));
            g.drawText(detail, area.removeFromRight(74), juce::Justification::centredRight);
            if (index >= 0) g.setColour(include.getToggleState() ? style::colours::text : style::colours::secondary);
            g.setFont(style::font(index == -2 ? style::metrics::small : style::metrics::body));
            g.drawText(name, area, juce::Justification::centredLeft);
        }
        void mouseDown(const juce::MouseEvent& e) override
        {
            if (index < 0) return;
            if (e.mods.isCommandDown() || e.mods.isShiftDown())
            {
                if (owner.selected.erase(index) == 0) owner.selected.insert(index);
            }
            else owner.selected = { index };
            owner.updateButtons();
            owner.rows.repaint();
        }
        void mouseUp(const juce::MouseEvent& e) override
        {
            if (index < 0 || !e.mouseWasDraggedSinceMouseDown()) return;
            const auto drop = e.getEventRelativeTo(&owner.rows).y;
            int target = 0;
            for (const auto& row : owner.list)
                if (row->index >= 0 && row->getBounds().getCentreY() < drop) target = row->index + 1;
            if (target > index) --target;
            if (target == index) return;
            juce::MessageManager::callAsync([safe = juce::Component::SafePointer<ScoreLayoutView>(&owner.owner), from = index, target]
            { if (safe) { safe->selectInstruments({ from }); safe->moveSelected(target - from); } });
        }
        InstrumentList& owner;
        const int index;
        const juce::String name, detail;
        juce::ToggleButton include;
    };

    void updateButtons()
    {
        const auto& all = owner.current.instruments;
        const int one = selected.size() == 1 ? *selected.begin() : -1;
        merge.setEnabled(selected.size() > 1);
        split.setEnabled(one >= 0 && all[static_cast<size_t>(one)].tracks.size() > 1);
        up.setEnabled(one > 0);
        down.setEnabled(one >= 0 && one + 1 < static_cast<int>(all.size()));
    }

    ScoreLayoutView& owner;
    juce::Viewport viewport;
    juce::Component rows;
    std::vector<std::unique_ptr<Row>> list;
    juce::TextButton merge, split, up, down;
};

// The Page, Texts and Show tabs.
class ScoreLayoutView::SettingsPane final : public juce::Component
{
public:
    explicit SettingsPane(ScoreLayoutView& o) : owner(o)
    {
        addAndMakeVisible(tabs);
        tabs.onSelect = [this](int tab) { select(tab); };
        for (int i = 0; i < static_cast<int>(std::size(print::papers)); ++i) paper.addItem(print::papers[i].name, i + 1);
        paper.setTitle("Paper");
        paper.onChange = [this] { page([this](auto& p) { p.paper = paper.getSelectedId() - 1; }); };
        orientation.onSelect = [this](int i) { page([i](auto& p) { p.landscape = i == 1; }); };
        stepper(margin, "Margins", 5, 40, 1, " mm");
        margin.onValueChange = [this] { page([this](auto& p) { p.margin = juce::roundToInt(margin.getValue()); }); };
        stepper(staff, "Staff size", 4.0, 9.0, 0.5, " mm");
        staff.onValueChange = [this] { page([this](auto& p) { p.staff = staff.getValue(); }); };
        systemMode.onSelect = [this](int i) { page([i](auto& p) { p.barsPerSystem = i == 0 ? 0 : 4; }); };
        stepper(barsPerSystem, "Bars per system", 1, 32, 1, " bars");
        barsPerSystem.onValueChange = [this] { page([this](auto& p) { p.barsPerSystem = juce::roundToInt(barsPerSystem.getValue()); }); };
        pageControls = { &paper, &orientation, &margin, &staff, &systemMode, &barsPerSystem };

        const char* const names[] { "Title", "Subtitle", "Composer", "Arranger", "Date", "Cue", "Copyright", "Footer" };
        for (int i = 0; i < 8; ++i)
        {
            auto& field = texts[static_cast<size_t>(i)];
            field.setTitle(names[i]);
            field.onTextChange = [this, i]
            {
                const auto value = texts[static_cast<size_t>(i)].getText();
                owner.apply([i, value](auto& s) { *textsOf(s)[static_cast<size_t>(i)] = value; });
            };
            textControls.push_back(&field);
        }
        toggle(pageNumbers, "Page numbers", &print::Settings::pageNumbers, textControls);
        toggle(firstPageDate, "Date on the first page", &print::Settings::dateOnFirstPage, textControls);

        toggle(rehearsal, "Markers as rehearsal marks", &print::Settings::rehearsalMarks, showControls);
        toggle(chords, "Chord symbols", &print::Settings::chords, showControls);
        toggle(timecode, "Timecode and bar numbers", &print::Settings::timecode, showControls);
        toggle(hideEmpty, "Hide empty staves", &print::Settings::hideEmptyStaves, showControls);
        pitch.onSelect = [this](int i) { owner.apply([i](auto& s) { s.transposedScore = i == 1; }); };
        range.setTitle("Range");
        range.onChange = [this]
        {
            const bool loop = range.getSelectedId() == 2;
            owner.apply([loop](auto& s) { s.loopRange = loop; });
        };
        showControls.push_back(&pitch);
        showControls.push_back(&range);

        for (auto* group : { &pageControls, &textControls, &showControls })
            for (auto* control : *group) addChildComponent(control);
        tabs.setSelected(0);
    }

    void select(int tab)
    {
        tabs.setSelected(tab);
        update();
    }

    void update()
    {
        const auto& s = owner.current;
        const auto& p = owner.shownDocument < 0 ? s.score : s.parts;
        paper.setSelectedId(p.paper + 1, juce::dontSendNotification);
        orientation.setSelected(p.landscape ? 1 : 0);
        margin.setValue(p.margin, juce::dontSendNotification);
        staff.setValue(p.staff, juce::dontSendNotification);
        systemMode.setSelected(p.barsPerSystem > 0 ? 1 : 0);
        barsPerSystem.setValue(juce::jmax(1, p.barsPerSystem), juce::dontSendNotification);
        auto copy = s;
        const auto values = textsOf(copy);
        for (size_t i = 0; i < texts.size(); ++i)
            if (texts[i].getText() != *values[i]) texts[i].setText(*values[i], false);
        pageNumbers.setToggleState(s.pageNumbers, juce::dontSendNotification);
        firstPageDate.setToggleState(s.dateOnFirstPage, juce::dontSendNotification);
        rehearsal.setToggleState(s.rehearsalMarks, juce::dontSendNotification);
        chords.setToggleState(s.chords, juce::dontSendNotification);
        timecode.setToggleState(s.timecode, juce::dontSendNotification);
        hideEmpty.setToggleState(s.hideEmptyStaves, juce::dontSendNotification);
        pitch.setSelected(s.transposedScore ? 1 : 0);
        const auto whole = owner.session.scoreExportBars(false), loop = owner.session.scoreExportBars(true);
        const auto describe = [](const juce::String& name, std::pair<int, int> bars)
        { return name + utf8(", bars ") + juce::String(bars.first) + utf8("\xe2\x80\x93") + juce::String(bars.second); };
        range.clear(juce::dontSendNotification);
        range.addItem(describe("Whole project", whole), 1);
        if (loop.first > 0) range.addItem(describe("Loop range", loop), 2);
        range.setSelectedId(s.loopRange && loop.first > 0 ? 2 : 1, juce::dontSendNotification);

        breakRows.clear();
        const auto found = s.breaks.find(s.documentKey(owner.shownDocument));
        if (found != s.breaks.end())
        {
            for (const auto bar : found->second.system) addBreakRow(bar, false);
            for (const auto bar : found->second.page) addBreakRow(bar, true);
        }

        const int tab = tabs.getSelected();
        for (auto* control : pageControls) control->setVisible(tab == 0);
        barsPerSystem.setVisible(tab == 0 && p.barsPerSystem > 0);
        for (auto* control : textControls) control->setVisible(tab == 1);
        for (auto* control : showControls) control->setVisible(tab == 2);
        for (auto& row : breakRows) row->setVisible(tab == 0);
        resized();
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(style::colours::panel);
        for (const auto& [text, area] : captions) caption(g, text, area);
        for (const auto& [text, area] : headings) style::paintSectionHeading(g, area, text);
        g.setColour(style::colours::secondary);
        g.setFont(style::font(style::metrics::small));
        g.drawFittedText(note, noteArea, juce::Justification::topLeft, 3);
    }

    void resized() override
    {
        captions.clear();
        headings.clear();
        auto area = getLocalBounds().reduced(padding);
        tabs.setBounds(area.removeFromTop(24));
        area.removeFromTop(12);
        const auto row = [this, &area](const juce::String& text, juce::Component& control)
        {
            auto line = area.removeFromTop(24);
            captions.emplace_back(text, line.removeFromLeft(100));
            control.setBounds(line);
            area.removeFromTop(8);
        };
        const auto full = [&area](juce::Component& control)
        {
            control.setBounds(area.removeFromTop(24));
            area.removeFromTop(4);
        };
        note = {};
        switch (tabs.getSelected())
        {
            case 0:
                row("Paper", paper);
                row("Orientation", orientation);
                row("Margins", margin);
                row("Staff size", staff);
                row("Bars per system", systemMode);
                if (barsPerSystem.isVisible()) row({}, barsPerSystem);
                headings.emplace_back("Breaks", area.removeFromTop(28));
                for (auto& item : breakRows) full(*item);
                note = "Right-click a bar on the page to add a break. Breaks belong to this document.";
                break;
            case 1:
                for (auto& field : texts) row(field.getTitle(), field);
                full(pageNumbers);
                full(firstPageDate);
                note = "Texts are shared by the score and every part.";
                break;
            default:
                headings.emplace_back("Content", area.removeFromTop(28));
                full(rehearsal);
                full(chords);
                full(timecode);
                full(hideEmpty);
                headings.emplace_back("Score", area.removeFromTop(28));
                row("Pitch", pitch);
                row("Range", range);
                note = "Parts are always transposed.";
                break;
        }
        area.removeFromTop(8);
        noteArea = area.removeFromTop(48);
    }

private:
    static std::array<juce::String*, 8> textsOf(print::Settings& s)
    {
        return { &s.title, &s.subtitle, &s.composer, &s.arranger, &s.date, &s.cue, &s.copyright, &s.footer };
    }
    void page(const std::function<void(print::Page&)>& change)
    {
        const bool part = owner.shownDocument >= 0;
        owner.apply([part, &change](auto& s) { change(part ? s.parts : s.score); });
        // Fixed bars per system shows or hides its own field.
        update();
    }
    static void stepper(juce::Slider& slider, const char* title, double low, double high, double step, const char* suffix)
    {
        slider.setSliderStyle(juce::Slider::IncDecButtons);
        slider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 80, 22);
        slider.setRange(low, high, step);
        slider.setTextValueSuffix(suffix);
        slider.setTitle(title);
    }
    void toggle(juce::ToggleButton& button, const char* text, bool print::Settings::*member, std::vector<juce::Component*>& group)
    {
        button.setButtonText(text);
        button.onClick = [this, &button, member]
        {
            const bool on = button.getToggleState();
            owner.apply([member, on](auto& s) { s.*member = on; });
        };
        group.push_back(&button);
    }
    void addBreakRow(int bar, bool newPage)
    {
        auto row = std::make_unique<juce::TextButton>(juce::String(newPage ? "New page" : "New system") + " at bar " + juce::String(bar)
                                                      + utf8("   \xe2\x9c\x95"));
        row->setTooltip("Remove this break");
        row->onClick = [this, bar]
        {
            juce::MessageManager::callAsync([safe = juce::Component::SafePointer<ScoreLayoutView>(&owner), bar]
            {
                if (!safe) return;
                safe->apply([key = safe->current.documentKey(safe->shownDocument), bar](auto& s)
                {
                    s.breaks[key].system.erase(bar);
                    s.breaks[key].page.erase(bar);
                });
                safe->updateControls();
            });
        };
        addChildComponent(*row);
        breakRows.push_back(std::move(row));
    }

    ScoreLayoutView& owner;
    style::SegmentedControl tabs { { "Page", "Texts", "Show" } }, orientation { { "Portrait", "Landscape" } },
        systemMode { { "Auto", "Fixed" } }, pitch { { "Concert", "Transposed" } };
    juce::ComboBox paper, range;
    juce::Slider margin, staff, barsPerSystem;
    std::array<juce::TextEditor, 8> texts;
    juce::ToggleButton pageNumbers, firstPageDate, rehearsal, chords, timecode, hideEmpty;
    std::vector<juce::Component*> pageControls, textControls, showControls;
    std::vector<std::unique_ptr<juce::TextButton>> breakRows;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> captions, headings;
    juce::String note;
    juce::Rectangle<int> noteArea;
};

ScoreLayoutView::ScoreLayoutView(ProjectSession& s) : session(s)
{
    instruments = std::make_unique<InstrumentList>(*this);
    pageView = std::make_unique<PageView>(*this);
    pane = std::make_unique<SettingsPane>(*this);
    previous.setButtonText(utf8("\xe2\x80\xb9"));
    next.setButtonText(utf8("\xe2\x80\xba"));
    zoomOut.setButtonText(utf8("\xe2\x88\x92"));
    zoomIn.setButtonText("+");
    printButton.setButtonText(utf8("Print\xe2\x80\xa6"));
    exportButton.setButtonText(utf8("Export PDF\xe2\x80\xa6"));
    previous.setTitle("Previous page");
    next.setTitle("Next page");
    zoomOut.setTitle("Zoom out");
    zoomIn.setTitle("Zoom in");
    documentBox.setTitle("Document");
    documentBox.onChange = [this] { selectDocument(documentBox.getSelectedId() - 2); };
    previous.onClick = [this] { showPage(page - 1); };
    next.onClick = [this] { showPage(page + 1); };
    zoomOut.onClick = [this] { zoomBy(0.8f); };
    zoomIn.onClick = [this] { zoomBy(1.25f); };
    fit.onClick = [this] { zoom = 0; updatePageSize(); };
    printButton.onClick = [this] { print(); };
    exportButton.onClick = [this] { exportPdf(); };
    for (auto* label : { &pageLabel, &zoomLabel, &busy })
    {
        label->setJustificationType(juce::Justification::centred);
        label->setFont(style::font());
    }
    busy.setColour(juce::Label::textColourId, style::colours::secondary);
    viewport.setViewedComponent(pageView.get(), false);
    for (juce::Component* child : std::initializer_list<juce::Component*> { &documentBox, &previous, &pageLabel, &next, &zoomOut, &zoomLabel,
                                    &zoomIn, &fit, &busy, &printButton, &exportButton, instruments.get(), &viewport, pane.get() })
        addAndMakeVisible(child);
    setWantsKeyboardFocus(true);
    setSize(1440, 860);
    reload();
}

ScoreLayoutView::~ScoreLayoutView()
{
    stopTimer();
    pool.removeAllJobs(true, 30000);
}

void ScoreLayoutView::reload()
{
    current = session.scorePrintSettings();
    if (shownDocument >= static_cast<int>(current.instruments.size())) shownDocument = -1;
    updateControls();
    requestLayout();
}

void ScoreLayoutView::apply(const std::function<void(print::Settings&)>& change)
{
    auto changed = current;
    change(changed);
    if (changed == current) return;
    const bool instrumentsChanged = changed.instruments != current.instruments, breaksChanged = changed.breaks != current.breaks;
    current = std::move(changed);
    session.setScorePrintSettings(current);
    if (shownDocument >= static_cast<int>(current.instruments.size())) shownDocument = -1;
    // Typing keeps its caret: only a change that adds or removes rows rebuilds them.
    if (instrumentsChanged || breaksChanged) updateControls();
    requestLayout();
}

void ScoreLayoutView::updateControls()
{
    documentBox.clear(juce::dontSendNotification);
    documentBox.addItem("Full score", 1);
    for (int i = 0; i < static_cast<int>(current.instruments.size()); ++i)
        documentBox.addItem("Part: " + current.instruments[static_cast<size_t>(i)].name, i + 2);
    documentBox.setSelectedId(shownDocument + 2, juce::dontSendNotification);
    instruments->update();
    pane->update();
}

void ScoreLayoutView::selectDocument(int instrument)
{
    shownDocument = juce::jlimit(-1, static_cast<int>(current.instruments.size()) - 1, instrument);
    page = 0;
    updateControls();
    requestLayout();
}

void ScoreLayoutView::selectTab(int tab) { pane->select(tab); }

void ScoreLayoutView::selectInstruments(std::set<int> chosen)
{
    instruments->selected = std::move(chosen);
    instruments->update();
}

void ScoreLayoutView::mergeSelected()
{
    const auto chosen = instruments->selected;
    if (chosen.size() < 2) return;
    instruments->selected = { *chosen.begin() };
    apply([chosen](auto& s)
    {
        auto& target = s.instruments[static_cast<size_t>(*chosen.begin())];
        // Named by the words the merged names share ("Violins I legato" and "Violins I pizzicato"), else by the first.
        auto shared = juce::StringArray::fromTokens(target.name, " ", {});
        for (const auto i : chosen)
        {
            const auto words = juce::StringArray::fromTokens(s.instruments[static_cast<size_t>(i)].name, " ", {});
            int same = 0;
            while (same < shared.size() && same < words.size() && shared[same].equalsIgnoreCase(words[same])) ++same;
            shared.removeRange(same, shared.size() - same);
        }
        if (!shared.isEmpty()) target.name = shared.joinIntoString(" ");
        for (auto it = std::next(chosen.begin()); it != chosen.end(); ++it)
            target.tracks.addArray(s.instruments[static_cast<size_t>(*it)].tracks);
        for (auto it = chosen.rbegin(); *it != *chosen.begin(); ++it) s.instruments.erase(s.instruments.begin() + *it);
    });
}

void ScoreLayoutView::splitSelected()
{
    if (instruments->selected.size() != 1) return;
    const int at = *instruments->selected.begin();
    std::map<juce::String, juce::String> names;
    for (const auto& track : session.scoreExportTracks()) names[track.track["id"].toString()] = track.name;
    apply([at, &names](auto& s)
    {
        const auto merged = s.instruments[static_cast<size_t>(at)];
        for (int i = merged.tracks.size(); --i > 0;)
            s.instruments.insert(s.instruments.begin() + at + 1, { names[merged.tracks[i]], { merged.tracks[i] }, merged.included });
        s.instruments[static_cast<size_t>(at)].tracks = { merged.tracks[0] };
    });
}

void ScoreLayoutView::moveSelected(int delta)
{
    if (instruments->selected.size() != 1) return;
    const int from = *instruments->selected.begin();
    const int to = juce::jlimit(0, static_cast<int>(current.instruments.size()) - 1, from + delta);
    if (to == from) return;
    // The shown part follows its instrument.
    const auto shown = shownDocument >= 0 ? current.documentKey(shownDocument) : juce::String();
    instruments->selected = { to };
    apply([from, to](auto& s)
    {
        const auto moved = s.instruments[static_cast<size_t>(from)];
        s.instruments.erase(s.instruments.begin() + from);
        s.instruments.insert(s.instruments.begin() + to, moved);
    });
    for (int i = 0; i < static_cast<int>(current.instruments.size()); ++i)
        if (current.instruments[static_cast<size_t>(i)].tracks[0] == shown) shownDocument = i;
    updateControls();
}

juce::PopupMenu ScoreLayoutView::breakMenu(int bar)
{
    const auto key = current.documentKey(shownDocument);
    const auto found = current.breaks.find(key);
    const bool system = found != current.breaks.end() && found->second.system.count(bar) != 0;
    const bool newPage = found != current.breaks.end() && found->second.page.count(bar) != 0;
    juce::Component::SafePointer<ScoreLayoutView> safe(this);
    const auto set = [safe, key, bar](bool wantSystem, bool wantPage)
    {
        if (!safe) return;
        safe->apply([&](auto& s)
        {
            auto& breaks = s.breaks[key];
            breaks.system.erase(bar);
            breaks.page.erase(bar);
            if (wantSystem) breaks.system.insert(bar);
            if (wantPage) breaks.page.insert(bar);
        });
    };
    juce::PopupMenu menu;
    menu.addSectionHeader("Bar " + juce::String(bar));
    menu.addItem("Start a new system here", !system, system, [set] { set(true, false); });
    menu.addItem("Start a new page here", !newPage, newPage, [set] { set(false, true); });
    menu.addItem("Remove break", system || newPage, false, [set] { set(false, false); });
    return menu;
}

void ScoreLayoutView::requestLayout()
{
    busy.setText(utf8("Laying out\xe2\x80\xa6"), juce::dontSendNotification);
    startTimer(150);
}

void ScoreLayoutView::timerCallback()
{
    stopTimer();
    texts = current;
    textsInstrument = shownDocument;
    const auto key = texts.documentKey(textsInstrument);
    auto request = std::make_shared<const print::Request>(print::Request {
        session.scorePrintSource(texts, textsInstrument), textsInstrument < 0 ? texts.score : texts.parts,
        texts.breaks.count(key) != 0 ? texts.breaks.at(key) : print::Breaks(), print::titleBlockHeight(texts, textsInstrument) });
    if (requested != nullptr && *requested == *request)
    {
        // Only texts changed. A layout still running takes them when it arrives.
        if (shownGeneration != generation) return;
        pages.setTexts(texts, textsInstrument);
        showResult();
        return;
    }
    requested = std::move(request);
    const int wanted = ++generation;
    ++pending;
    pool.addJob([this, safe = juce::Component::SafePointer<ScoreLayoutView>(this), input = requested, wanted]
    {
        // The destructor waits for the pool, so `this` outlives the job.
        auto engraved = wanted == generation ? print::engrave(input->source, input->page, input->breaks, input->titleHeight)
                                             : print::Engraved();
        juce::MessageManager::callAsync([safe, engraved = std::move(engraved), wanted]
        { if (safe) safe->arrived(engraved, wanted); });
    });
}

void ScoreLayoutView::arrived(const print::Engraved& engraved, int wanted)
{
    --pending;
    if (wanted != generation) return;
    shownGeneration = wanted;
    pages = print::ScorePages(engraved, texts, textsInstrument);
    problem = engraved.error;
    const auto asked = (textsInstrument < 0 ? texts.score : texts.parts).staff;
    notice = engraved.overflow ? juce::String("Does not fit: use larger paper or fewer instruments")
             : engraved.staff > 0 && engraved.staff < asked ? "Staff reduced to " + juce::String(engraved.staff, 1) + " mm to fit"
                                                            : juce::String();
    showResult();
}

void ScoreLayoutView::showResult()
{
    busy.setText(notice, juce::dontSendNotification);
    busy.setTooltip(notice);
    printButton.setEnabled(pages.count() > 0);
    exportButton.setEnabled(pages.count() > 0);
    showPage(page);
    if (!isLayingOut() && std::exchange(printWhenReady, false)) print();
}

void ScoreLayoutView::showPage(int wanted)
{
    page = juce::jlimit(0, juce::jmax(0, pages.count() - 1), wanted);
    previous.setEnabled(page > 0);
    next.setEnabled(page + 1 < pages.count());
    pageLabel.setText(pages.count() > 0 ? "Page " + juce::String(page + 1) + " of " + juce::String(pages.count()) : juce::String(),
                      juce::dontSendNotification);
    updatePageSize();
}

void ScoreLayoutView::zoomBy(float factor)
{
    const auto now = pageView->scaleNow() / pixelsPerUnit;
    zoom = juce::jlimit(0.25f, 4.0f, now * factor);
    updatePageSize();
}

void ScoreLayoutView::updatePageSize()
{
    const auto scale = pageView->scaleNow();
    const int width = juce::roundToInt(static_cast<float>(pages.pageWidth()) * scale) + 2 * pagePadding;
    const int height = juce::roundToInt(static_cast<float>(pages.pageHeight()) * scale) + 2 * pagePadding;
    const bool fitted = zoom <= 0;
    pageView->setSize(fitted ? viewport.getWidth() : juce::jmax(width, viewport.getWidth() - viewport.getScrollBarThickness()),
                      fitted ? viewport.getHeight() : juce::jmax(height, viewport.getHeight() - viewport.getScrollBarThickness()));
    zoomLabel.setText(juce::String(juce::roundToInt(100.0f * scale / pixelsPerUnit)) + "%", juce::dontSendNotification);
    pageView->repaint();
}

print::Engraved ScoreLayoutView::engraveNow(int instrument) const
{
    const auto key = current.documentKey(instrument);
    return print::engrave(session.scorePrintSource(current, instrument), instrument < 0 ? current.score : current.parts,
                          current.breaks.count(key) != 0 ? current.breaks.at(key) : print::Breaks(),
                          print::titleBlockHeight(current, instrument));
}

juce::StringArray ScoreLayoutView::pdfNames(const print::Settings& s)
{
    const auto title = s.title.trim().isNotEmpty() ? s.title.trim() : juce::String("Score");
    juce::StringArray names { juce::File::createLegalFileName(title + " - Full score") };
    for (const auto& instrument : s.instruments)
    {
        if (!instrument.included) continue;
        const auto base = juce::File::createLegalFileName(title + " - " + instrument.name);
        auto name = base;
        for (int n = 2; names.contains(name, true); ++n) name = base + " " + juce::String(n);
        names.add(name);
    }
    for (auto& name : names) name << ".pdf";
    return names;
}

juce::Result ScoreLayoutView::writeAllPdfs(const juce::File& folder)
{
    std::vector<int> documents { -1 };
    for (int i = 0; i < static_cast<int>(current.instruments.size()); ++i)
        if (current.instruments[static_cast<size_t>(i)].included) documents.push_back(i);
    const auto names = pdfNames(current);
    cutDocuments = 0;
    for (int i = 0; i < static_cast<int>(documents.size()); ++i)
    {
        const auto engraved = engraveNow(documents[static_cast<size_t>(i)]);
        if (engraved.error.isNotEmpty()) return juce::Result::fail(engraved.error);
        if (engraved.overflow) ++cutDocuments;
        const auto result = print::writePdf(print::ScorePages(engraved, current, documents[static_cast<size_t>(i)]), folder.getChildFile(names[i]));
        if (result.failed()) return result;
    }
    return juce::Result::ok();
}

void ScoreLayoutView::exportPdf()
{
    chooser = std::make_unique<juce::FileChooser>("Export PDF: choose a folder for the score and the parts",
        session.file() != juce::File() ? session.file().getParentDirectory()
                                       : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
        juce::String(), true, false, this);
    juce::Component::SafePointer<ScoreLayoutView> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::openMode,
        [safe](const juce::FileChooser& chosen)
        {
            const auto folder = chosen.getResult();
            if (!safe || folder == juce::File()) return;
            const auto write = [safe, folder]
            {
                if (!safe) return;
                juce::MouseCursor::showWaitCursor();
                const auto result = safe->writeAllPdfs(folder);
                juce::MouseCursor::hideWaitCursor();
                const auto done = safe->cutDocuments == 0 ? juce::String("PDF files exported")
                                     : "Exported; " + juce::String(safe->cutDocuments) + " with staves off the page";
                safe->busy.setText(result.wasOk() ? done : result.getErrorMessage(), juce::dontSendNotification);
            };
            int existing = 0;
            for (const auto& name : pdfNames(safe->current))
                if (folder.getChildFile(name).existsAsFile()) ++existing;
            if (existing == 0) { write(); return; }
            safe->dialog = style::Dialog::showScopedAsync(style::Dialog::Options().withTitle("Replace the PDF files?")
                .withMessage(juce::String(existing) + (existing == 1 ? " file" : " files") + " of this score already in \""
                             + folder.getFileName() + "\" will be overwritten.")
                .withAssociatedComponent(safe.getComponent()).withButton("Replace", 1).withButton("Cancel", 0),
                [write](int answer) { if (answer == 1) write(); });
        });
}

void ScoreLayoutView::print()
{
    if (isLayingOut()) { printWhenReady = true; return; }
    if (pages.count() == 0) return;
    const juce::TemporaryFile temporary(".pdf");
    auto result = print::writePdf(pages, temporary.getFile());
    if (result.wasOk()) result = print::printPdf(temporary.getFile(), pages.pageWidth(), pages.pageHeight());
    if (result.failed()) busy.setText(result.getErrorMessage(), juce::dontSendNotification);
}

bool ScoreLayoutView::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::pageUpKey || key == juce::KeyPress::leftKey) { showPage(page - 1); return true; }
    if (key == juce::KeyPress::pageDownKey || key == juce::KeyPress::rightKey) { showPage(page + 1); return true; }
    return false;
}

void ScoreLayoutView::paint(juce::Graphics& g)
{
    g.fillAll(style::colours::canvas);
    g.setColour(style::colours::panel);
    g.fillRect(0, 0, getWidth(), barHeight);
    caption(g, "DOCUMENT", { padding, 0, 70, barHeight });
}

void ScoreLayoutView::resized()
{
    auto area = getLocalBounds();
    auto bar = area.removeFromTop(barHeight).reduced(padding, 8);
    bar.removeFromLeft(70);
    documentBox.setBounds(bar.removeFromLeft(210));
    exportButton.setBounds(bar.removeFromRight(110));
    bar.removeFromRight(8);
    printButton.setBounds(bar.removeFromRight(80));
    auto middle = juce::Rectangle<int>(386, 24).withCentre({ getWidth() / 2, barHeight / 2 });
    previous.setBounds(middle.removeFromLeft(28));
    pageLabel.setBounds(middle.removeFromLeft(96));
    next.setBounds(middle.removeFromLeft(28));
    middle.removeFromLeft(16);
    zoomOut.setBounds(middle.removeFromLeft(28));
    zoomLabel.setBounds(middle.removeFromLeft(52));
    zoomIn.setBounds(middle.removeFromLeft(28));
    middle.removeFromLeft(4);
    fit.setBounds(middle.removeFromLeft(76));
    busy.setBounds(fit.getRight() + 12, 8, juce::jmax(0, printButton.getX() - fit.getRight() - 20), 24);
    instruments->setBounds(area.removeFromLeft(listWidth));
    pane->setBounds(area.removeFromRight(paneWidth));
    viewport.setBounds(area);
    updatePageSize();
}

ScoreLayoutWindow::ScoreLayoutWindow(ProjectSession& session, const juce::String& project, std::function<void()> onClose,
                                     std::function<bool(const juce::KeyPress&)> forwardKey)
    : DocumentWindow(utf8("Score Layout \xe2\x80\x94 ") + project, style::colours::background,
                     DocumentWindow::closeButton | DocumentWindow::minimiseButton | DocumentWindow::maximiseButton),
      close(std::move(onClose)), forward(std::move(forwardKey))
{
    setUsingNativeTitleBar(true);
    content = new ScoreLayoutView(session);
    setContentOwned(content, true);
    setResizable(true, false);
    setResizeLimits(1000, 600, 4096, 2400);
}

bool ScoreLayoutWindow::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress('w', juce::ModifierKeys::commandModifier, 0) || key == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }
    return (forward && forward(key)) || DocumentWindow::keyPressed(key);
}

void ScoreLayoutWindow::activeWindowStatusChanged()
{
    DocumentWindow::activeWindowStatusChanged();
    // Back from the project: tracks or notes may have changed.
    const bool active = isActiveWindow();
    if (active && !wasActive) content->reload();
    wasActive = active;
}
}
