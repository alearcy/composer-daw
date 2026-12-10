#pragma once
// D86: the score lane of the MIDI editor, included by PianoRoll.cpp. It writes the open parts as notation on the
// roll's own time axis and never edits a note: a click selects the source note or moves the playhead.
#include "ScoreLayout.h"
#include <BinaryData.h>

namespace composer
{
struct PianoRoll::ScoreLane : juce::Component
{
    static constexpr int dynamicsStrip = 40, toolbar = 28, collapsedHeight = toolbar;
    static constexpr float markWidth = 34.0f;
    static constexpr float staffSpace = 8.0f;

    struct Written
    {
        ProjectSession::ScoreTrack source;
        score::Score score;
    };
    struct Hit { juce::Rectangle<float> area; juce::ValueTree note; };

    explicit ScoreLane(PianoRoll& p) : owner(p)
    {
        setTitle("Score of the open parts. Click a note to select it, elsewhere to move the playhead.");
        metrics = score::Metrics::parse(juce::String::fromUTF8(ClefScoreData::Bravura_json, ClefScoreData::Bravura_jsonSize));
        bravura = juce::Typeface::createSystemTypefaceFor(ClefScoreData::Bravura_otf, ClefScoreData::Bravura_otfSize);

        setup(fold, "Collapse or expand the score lane", [this]
        {
            auto view = owner.session.scoreRollView();
            view.collapsed = !view.collapsed;
            apply(view);
        });
        setup(concert, "Show the score at concert pitch", [this] { if (owner.session.scoreRollView().transposed) owner.toggleScoreTransposed(); });
        setup(transposed, "Show each track's transposed part", [this] { if (!owner.session.scoreRollView().transposed) owner.toggleScoreTransposed(); });
        concert.setConnectedEdges(juce::Button::ConnectedOnRight);
        transposed.setConnectedEdges(juce::Button::ConnectedOnLeft);
        setup(advanced, "Score settings of the active track", [this] { owner.editScoreSettings(); });
        setup(applyTiming, "Write the displayed start and length of the selected notes to the MIDI", [this] { owner.applyScoreTiming(); });
        setup(close, "Hide the score lane", [this] { owner.toggleScore(); });
        detail.setSliderStyle(juce::Slider::LinearHorizontal);
        detail.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        detail.setRange(0.0, 1.0, 0.01);
        detail.setTitle("Notation detail, clean to faithful");
        detail.setWantsKeyboardFocus(false);
        detail.onValueChange = [this] { setDetail(detail.getValue()); };
        addAndMakeVisible(detail);
    }

    void setup(juce::TextButton& button, const juce::String& tip, std::function<void()> action)
    {
        button.setTooltip(tip);
        button.setWantsKeyboardFocus(false);
        button.onClick = std::move(action);
        addAndMakeVisible(button);
    }

    bool collapsed() const { return owner.session.scoreRollView().collapsed; }

    void apply(const ProjectSession::ScoreRollView& view)
    {
        owner.session.setScoreRollView(view);
        read();
        owner.resized();
        owner.repaintAll();
        if (owner.onPartsChanged) owner.onPartsChanged();
    }

    // The active part's track: the toolbar's slider and settings act on it.
    juce::ValueTree activeTrack() const { return owner.session.selectedPart().getParent(); }

    void setDetail(double value)
    {
        const auto track = activeTrack();
        if (!track.isValid()) return;
        auto settings = owner.session.scoreSettings(track);
        if (std::abs(settings.display.faithful - value) < 1.0e-9) return;
        settings.display.faithful = value;
        owner.report(owner.session.setScoreSettings(track, settings));
        read();
        repaint();
        if (owner.onPartsChanged) owner.onPartsChanged();
    }

    void read()
    {
        written.clear();
        if (owner.scoreShown() && !collapsed())
            for (auto& source : owner.session.scoreTracks())
            {
                auto result = score::transcribe(source.input, source.settings.display);
                written.push_back({ std::move(source), std::move(result) });
            }
        const auto view = owner.session.scoreRollView();
        fold.setButtonText(juce::String::fromUTF8(view.collapsed ? "›" : "⌄"));
        concert.setToggleState(!view.transposed, juce::dontSendNotification);
        transposed.setToggleState(view.transposed, juce::dontSendNotification);
        const auto track = activeTrack();
        detail.setEnabled(track.isValid());
        advanced.setEnabled(track.isValid());
        applyTiming.setEnabled(track.isValid());
        if (track.isValid())
            detail.setValue(owner.session.scoreSettings(track).display.faithful, juce::dontSendNotification);
        sounding.clear();
        repaint();
    }

    void setSounding(double editorBeat)
    {
        std::vector<juce::ValueTree> next;
        const auto beat = editorBeat + owner.session.editorOriginInBeats();
        if (owner.session.isPlaying())
            for (const auto& track : written)
                for (const auto& note : track.source.input.notes)
                    if (beat >= note.start && beat < note.start + note.length)
                        next.push_back(track.source.notes[(size_t) note.id]);
        if (next == sounding) return;
        sounding = std::move(next);
        repaint();
    }

    void resized() override
    {
        auto bar = getLocalBounds().withTrimmedTop(stripHeight()).removeFromTop(toolbar).reduced(4, 3);
        fold.setBounds(bar.removeFromLeft(22));
        // "Score" stays in the header column; the controls start on the roll's time area.
        bar = bar.withLeft(owner.keyWidth + 8);
        concert.setBounds(bar.removeFromLeft(66));
        transposed.setBounds(bar.removeFromLeft(84));
        bar.removeFromLeft(52); // "Clean"
        detail.setBounds(bar.removeFromLeft(140));
        bar.removeFromLeft(60); // "Faithful"
        advanced.setBounds(bar.removeFromLeft(88));
        close.setBounds(bar.removeFromRight(22));
        bar.removeFromRight(8);
        applyTiming.setBounds(bar.removeFromRight(std::min(190, bar.getWidth())));
    }

    // The x of a project beat in this component.
    double originX() const
    {
        return owner.keyWidth - owner.viewport->getViewPositionX()
             - (owner.session.editorOriginInBeats() - owner.displayShiftInBeats()) * owner.pixelsPerQuarter;
    }

    int stripHeight() const { return collapsed() ? 0 : dynamicsStrip; }
    juce::Rectangle<int> toolbarBounds() const { return { 0, stripHeight(), getWidth(), toolbar }; }
    juce::Rectangle<int> body() const { return getLocalBounds().withTrimmedTop(stripHeight() + toolbar); }

    // ---- The dynamics strip edits the active part, with the editor's tools. -----------------------------------
    double partStart() const { return owner.session.editorOriginInBeats() + owner.activeOffsetInBeats(); }
    float markX(double beat) const { return (float) (originX() + (partStart() + beat) * owner.pixelsPerQuarter); }
    juce::Rectangle<float> markBounds(const dynamics::Mark& mark) const
    {
        const auto width = mark.hairpin() ? std::max(8.0f, (float) (mark.length * owner.pixelsPerQuarter)) : markWidth;
        return { markX(mark.beat), 9.0f, width, 22.0f };
    }
    int markAt(juce::Point<float> point) const
    {
        const auto marks = owner.session.scoreDynamics(owner.session.selectedPart());
        for (int i = (int) marks.size() - 1; i >= 0; --i)
            if (markBounds(marks[(size_t) i]).contains(point)) return i;
        return -1;
    }
    // The part-local beat under an x, on the grid unless bypassed.
    double beatAt(float x, bool alt) const
    {
        const auto local = (x - originX()) / owner.pixelsPerQuarter - partStart();
        return std::max(0.0, owner.quantise(local, alt));
    }
    void writeMarks(std::vector<dynamics::Mark> marks, const juce::String& name, std::optional<dynamics::Mark> focus)
    {
        const auto part = owner.session.selectedPart();
        const auto result = owner.session.setScoreDynamics(part, std::move(marks), name);
        owner.report(result);
        focused = focus;
        if (result.wasOk() && owner.onEdited) owner.onEdited();
        read();
    }
    int focusedMark() const
    {
        if (!focused) return -1;
        const auto marks = owner.session.scoreDynamics(owner.session.selectedPart());
        const auto found = std::find(marks.begin(), marks.end(), *focused);
        return found == marks.end() ? -1 : (int) (found - marks.begin());
    }
    // The level menu: adds a mark at `beat`, or changes the mark at `index`.
    void chooseLevel(double beat, int index)
    {
        juce::PopupMenu menu;
        menu.setLookAndFeel(&getLookAndFeel());
        const auto marks = owner.session.scoreDynamics(owner.session.selectedPart());
        for (int level = 0; level < dynamics::levels; ++level)
            menu.addItem(level + 1, dynamics::names[level], true, index >= 0 && marks[(size_t) index].value == level);
        if (index >= 0)
        {
            menu.addSeparator();
            menu.addItem(100, "Delete dynamic");
        }
        menu.showMenuAsync(juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<ScoreLane>(this), beat, index](int chosen)
        {
            if (safe == nullptr || chosen == 0) return;
            auto marks = safe->owner.session.scoreDynamics(safe->owner.session.selectedPart());
            if (chosen == 100) { safe->focused = marks[(size_t) index]; safe->deleteDynamic(); return; }
            dynamics::Mark mark { beat, 0.0, chosen - 1 };
            if (index >= 0 && index < (int) marks.size()) { mark = marks[(size_t) index]; mark.value = chosen - 1; marks[(size_t) index] = mark; }
            else marks.push_back(mark);
            safe->writeMarks(std::move(marks), index >= 0 ? "Change dynamic" : "Add dynamic", mark);
        });
    }
    void hairpinMenu(int index)
    {
        juce::PopupMenu menu;
        menu.setLookAndFeel(&getLookAndFeel());
        menu.addItem(1, "Reverse hairpin");
        menu.addItem(2, "Delete dynamic");
        focused = owner.session.scoreDynamics(owner.session.selectedPart())[(size_t) index];
        menu.showMenuAsync(juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<ScoreLane>(this)](int chosen)
        {
            if (safe == nullptr) return;
            if (chosen == 1) safe->reverseHairpin();
            if (chosen == 2) safe->deleteDynamic();
        });
    }
    void reverseHairpin()
    {
        const auto index = focusedMark();
        auto marks = owner.session.scoreDynamics(owner.session.selectedPart());
        if (index < 0 || !marks[(size_t) index].hairpin()) return;
        marks[(size_t) index].value = 1 - marks[(size_t) index].value;
        const auto changed = marks[(size_t) index];
        writeMarks(std::move(marks), "Reverse hairpin", changed);
    }
    void deleteDynamic()
    {
        const auto index = focusedMark();
        auto marks = owner.session.scoreDynamics(owner.session.selectedPart());
        if (index < 0) return;
        marks.erase(marks.begin() + index);
        writeMarks(std::move(marks), "Delete dynamic", {});
    }

    void paintDynamicsStrip(juce::Graphics& g) const
    {
        g.setColour(style::colours::automationLane);
        g.fillRect(owner.keyWidth, 0, getWidth() - owner.keyWidth, dynamicsStrip);
        g.setColour(style::colours::secondary);
        g.setFont(style::font(style::metrics::small));
        g.drawText("Dynamics", 6, 6, owner.keyWidth - 10, 14, juce::Justification::centredLeft);
        g.setFont(style::font(9.0f));
        g.drawText("notation", 6, 20, owner.keyWidth - 10, 12, juce::Justification::centredLeft);
        const auto part = owner.session.selectedPart();
        if (!part.isValid()) return;
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(owner.keyWidth, 0, getWidth() - owner.keyWidth, dynamicsStrip);
        auto marks = owner.session.scoreDynamics(part);
        if (preview)
        {
            if (dragging >= 0 && dragging < (int) marks.size()) marks[(size_t) dragging] = *preview;
            else marks.push_back(*preview);
        }
        for (const auto& mark : marks)
        {
            const auto box = markBounds(mark);
            const auto lit = focused && mark == *focused;
            g.setColour(juce::Colour(style::colours::panel).brighter(0.08f));
            g.fillRoundedRectangle(box, 2.0f);
            g.setColour(lit ? style::colours::accent : style::colours::barLine);
            g.drawRoundedRectangle(box.reduced(0.5f), 2.0f, 1.0f);
            g.setColour(style::colours::text);
            if (mark.hairpin()) paintHairpin(g, box.getX() + 4.0f, box.getRight() - 4.0f, box.getCentreY(), mark.value == 1);
            else
            {
                g.setFont(style::font(style::metrics::body).italicised().boldened());
                g.drawText(dynamics::names[mark.value], box.withTrimmedLeft(6.0f), juce::Justification::centredLeft);
            }
        }
    }
    static void paintHairpin(juce::Graphics& g, float from, float to, float y, bool diminuendo)
    {
        const auto tip = diminuendo ? to : from, open = diminuendo ? from : to;
        g.drawLine(tip, y, open, y - 5.0f, 1.3f);
        g.drawLine(tip, y, open, y + 5.0f, 1.3f);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(style::colours::automationHeader);
        paintCaptions(g);
        if (collapsed()) return;
        paintDynamicsStrip(g);
        const auto area = body();
        g.setColour(style::colours::canvas);
        g.fillRect(area.withTrimmedLeft(owner.keyWidth));
        hits.clear();
        if (!metrics || bravura == nullptr) return;
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(area);
        float top = (float) area.getY() - (float) scroll;
        for (const auto& track : written)
        {
            score::View view;
            view.pixelsPerQuarter = owner.pixelsPerQuarter;
            view.originX = originX();
            view.staffSpace = staffSpace;
            view.top = top;
            view.visibleLeft = owner.keyWidth;
            view.visibleRight = getWidth();
            const auto layout = score::layoutScore(track.score, *metrics, view);
            if (top + layout.height > (float) area.getY() && top < (float) area.getBottom())
                paintTrack(g, track, view, layout);
            top += layout.height;
        }
        contentHeight = (int) std::ceil(top - (float) area.getY() + (float) scroll);
    }

    void paintTrack(juce::Graphics& g, const Written& track, const score::View& view, const score::Layout& layout)
    {
        std::vector<juce::Colour> colours(layout.sources.size());
        for (size_t i = 0; i < layout.sources.size(); ++i)
        {
            colours[i] = style::colours::text;
            for (const auto id : layout.sources[i])
            {
                const auto& note = track.source.notes[(size_t) id];
                if (std::find(sounding.begin(), sounding.end(), note) != sounding.end()) { colours[i] = style::colours::accent; break; }
                if (owner.isSelected(note)) colours[i] = style::colours::scoreSelected;
            }
        }
        {
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(getLocalBounds().withTrimmedLeft(owner.keyWidth));
            drawItems(g, layout.items, &colours, 0.0f);
            for (const auto& head : layout.heads)
                hits.push_back({ { head.x, head.y, head.width, head.height }, track.source.notes[(size_t) head.sourceId] });
            if (!layout.staves.empty())
            {
                g.setColour(style::colours::text);
                g.setFont(style::font(style::metrics::small).italicised());
                for (const auto& [beat, name] : track.source.directions)
                    g.drawText(name, juce::Rectangle<float>((float) view.timeX(beat), layout.staves.front().top - 3.5f * staffSpace, 120.0f, 14.0f),
                               juce::Justification::centredLeft);
            }
        }
        if (!layout.staves.empty()) paintScoreDynamics(g, track, view, layout);
        if (layout.staves.empty()) return;
        // The clef, key and meter in force at the left edge sit in the header column, so they never cover a note.
        std::vector<score::Item> header;
        const auto left = std::max(0.0, (owner.keyWidth - view.originX) / view.pixelsPerQuarter);
        const auto width = score::layoutHeader(track.score, *metrics, view, left, header);
        const auto x = (float) owner.keyWidth - width - 2.0f;
        g.setColour(style::colours::scoreStaff);
        for (const auto& staff : layout.staves)
            for (int line = 0; line < 5; ++line)
                if (staff.clef != score::Clef::rhythm || line == 2)
                    g.fillRect(x, staff.top + (float) line * staffSpace - 0.5f, (float) owner.keyWidth - x, 1.0f);
        drawItems(g, header, nullptr, x);
        const auto above = (int) (layout.staves.front().top - 3.5f * staffSpace) - 14;
        static const char* names[] { "treble", "bass", "alto", "tenor", "rhythmic" };
        const auto clef = track.score.staves.size() > 1 ? juce::String("grand")
                        : juce::String(names[(int) track.score.staves.front().clef]);
        const auto kind = (track.source.settings.display.clef == score::ClefChoice::automatic ? juce::String::fromUTF8("auto · ") : juce::String()) + clef;
        g.setColour(style::colours::text);
        g.setFont(style::font(style::metrics::small));
        g.drawText(track.source.name, 6, above, owner.keyWidth - 62, 14, juce::Justification::centredLeft);
        g.setColour(style::colours::secondary);
        g.setFont(style::font(9.0f));
        g.drawText(kind, owner.keyWidth - 58, above, 54, 14, juce::Justification::centredRight);
    }

    // Under the staff, or between the two staves of a grand staff.
    void paintScoreDynamics(juce::Graphics& g, const Written& track, const score::View& view, const score::Layout& layout) const
    {
        static const char32_t glyphs[] { 0xE52A, 0xE52B, 0xE520, 0xE52C, 0xE52D, 0xE522, 0xE52F, 0xE530 };
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(getLocalBounds().withTrimmedLeft(owner.keyWidth));
        const auto y = layout.staves.size() > 1 ? (layout.staves.front().bottom + layout.staves.back().top) / 2.0f + staffSpace
                                                : layout.staves.back().bottom + 4.0f * staffSpace;
        g.setColour(style::colours::text);
        const juce::Font font(juce::FontOptions(bravura).withPointHeight(4.0f * staffSpace));
        for (const auto& mark : track.source.dynamics)
        {
            const auto x = (float) view.timeX(mark.beat);
            if (mark.hairpin())
                paintHairpin(g, x, (float) view.timeX(mark.beat + mark.length) - 4.0f, y - 0.5f * staffSpace, mark.value == 1);
            else
            {
                juce::GlyphArrangement text;
                text.addLineOfText(font, juce::String::charToString((juce::juce_wchar) glyphs[mark.value]), x, y);
                text.draw(g);
            }
        }
    }

    void drawItems(juce::Graphics& g, const std::vector<score::Item>& items, const std::vector<juce::Colour>* colours, float dx) const
    {
        const juce::Font font(juce::FontOptions(bravura).withPointHeight(4.0f * staffSpace));
        for (const auto& item : items)
        {
            auto colour = item.role == score::Role::staffLine ? style::colours::scoreStaff
                        : item.role == score::Role::ink ? style::colours::text : style::colours::scoreBar;
            if (colours != nullptr && item.sources >= 0) colour = (*colours)[(size_t) item.sources];
            g.setColour(colour);
            if (item.kind == score::Item::Kind::glyph)
            {
                juce::GlyphArrangement glyphs;
                glyphs.addLineOfText(font, juce::String::charToString((juce::juce_wchar) item.glyph), item.x + dx, item.y);
                glyphs.draw(g);
            }
            else if (item.kind == score::Item::Kind::line)
                g.drawLine(item.x + dx, item.y, item.x2 + dx, item.y2, std::max(1.0f, item.thickness));
            else if (item.kind == score::Item::Kind::beam)
            {
                juce::Path path;
                path.addQuadrilateral(item.x + dx, item.y, item.x2 + dx, item.y2, item.x2 + dx, item.y2 + item.thickness,
                                      item.x + dx, item.y + item.thickness);
                g.fillPath(path);
            }
            else
            {
                const float mx = (item.x + item.x2) / 2 + dx, my = (item.y + item.y2) / 2;
                const float thick = (item.thickness > 0 ? 1.0f : -1.0f) * 0.22f * staffSpace;
                juce::Path path;
                path.startNewSubPath(item.x + dx, item.y);
                path.quadraticTo(mx, my + item.thickness * 2, item.x2 + dx, item.y2);
                path.quadraticTo(mx, my + item.thickness * 2 - thick, item.x + dx, item.y);
                path.closeSubPath();
                g.fillPath(path);
            }
        }
    }

    void paintCaptions(juce::Graphics& g) const
    {
        const auto row = stripHeight();
        g.setColour(style::colours::text);
        g.setFont(style::font(style::metrics::small));
        g.drawText("Score", fold.getRight() + 4, row, 46, toolbar, juce::Justification::centredLeft);
        g.setColour(style::colours::secondary);
        g.drawText("Clean", detail.getX() - 44, row, 40, toolbar, juce::Justification::centredRight);
        g.drawText("Faithful", detail.getRight() + 4, row, 52, toolbar, juce::Justification::centredLeft);
        const auto from = advanced.getRight() + 10, to = applyTiming.getX() - 10;
        const juce::String note = juce::String::fromUTF8("Display only — playback and MIDI unchanged");
        if (to - from >= juce::roundToInt(juce::GlyphArrangement::getStringWidth(style::font(style::metrics::small), note)))
            g.drawText(note, from, row, to - from, toolbar, juce::Justification::centredLeft);
    }

    // The top edge resizes the lane.
    void mouseMove(const juce::MouseEvent& e) override
    {
        setMouseCursor(e.y < 4 && !collapsed() ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        resizing = e.y < 4 && !collapsed();
        heightAtDown = owner.scoreHeight();
        screenDown = e.getScreenY();
        dragging = -1;
        preview.reset();
        drawing = false;
        if (resizing || e.x < owner.keyWidth) return;
        owner.focusEditor();
        owner.cancelGesture();
        if (e.y < stripHeight()) { pressDynamic(e); return; }
        if (e.mods.isPopupMenu() || e.y < stripHeight() + toolbar) return;
        for (const auto& hit : hits)
            if (hit.area.expanded(1.5f).contains(e.position))
            {
                auto selection = e.mods.isShiftDown() ? owner.selection : std::vector<juce::ValueTree>();
                if (std::find(selection.begin(), selection.end(), hit.note) == selection.end()) selection.push_back(hit.note);
                owner.setSelectedNotes(std::move(selection));
                return;
            }
        const auto beat = (e.position.x - originX()) / owner.pixelsPerQuarter;
        const auto result = owner.session.seek(std::max(0.0, beat));
        if (result.failed()) owner.report(result);
        else if (owner.onSeek) owner.onSeek();
    }

    void pressDynamic(const juce::MouseEvent& e)
    {
        const auto part = owner.session.selectedPart();
        if (!part.isValid()) return;
        const auto index = markAt(e.position);
        const auto marks = owner.session.scoreDynamics(part);
        focused = index >= 0 ? std::optional(marks[(size_t) index]) : std::nullopt;
        repaint();
        if (e.mods.isPopupMenu())
        {
            if (index < 0) return;
            if (marks[(size_t) index].hairpin()) hairpinMenu(index);
            else chooseLevel(marks[(size_t) index].beat, index);
        }
        else if (owner.tool == Tool::erase)
        {
            if (index >= 0) deleteDynamic();
        }
        else if (index >= 0)
        {
            dragging = index;
            resizingMark = marks[(size_t) index].hairpin() && e.position.x > markBounds(marks[(size_t) index]).getRight() - 8.0f;
        }
        else if (owner.tool == Tool::draw || owner.tool == Tool::paint)
        {
            drawing = true;
            pressBeat = beatAt(e.position.x, e.mods.isAltDown());
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (drawing)
        {
            const auto beat = beatAt(e.position.x, e.mods.isAltDown());
            if (std::abs(e.getDistanceFromDragStartX()) > 4 && beat != pressBeat)
                preview = dynamics::Mark { std::min(beat, pressBeat), std::abs(beat - pressBeat), 0 };
            else preview.reset();
            repaint();
            return;
        }
        if (dragging >= 0)
        {
            auto mark = owner.session.scoreDynamics(owner.session.selectedPart())[(size_t) dragging];
            if (resizingMark)
                mark.length = std::max(0.125, beatAt(e.position.x, e.mods.isAltDown()) - mark.beat);
            else
                mark.beat = beatAt(markX(mark.beat) + (float) e.getDistanceFromDragStartX(), e.mods.isAltDown());
            preview = mark;
            repaint();
            return;
        }
        if (!resizing) return;
        auto view = owner.session.scoreRollView();
        view.height = juce::jlimit(80, 800, heightAtDown - (e.getScreenY() - screenDown));
        owner.session.setScoreRollView(view);
        owner.resized();
        owner.repaint();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        const auto drawn = std::exchange(drawing, false);
        const auto index = std::exchange(dragging, -1);
        const auto made = std::exchange(preview, std::nullopt);
        if (made)
        {
            auto marks = owner.session.scoreDynamics(owner.session.selectedPart());
            if (index >= 0 && index < (int) marks.size()) marks[(size_t) index] = *made;
            else marks.push_back(*made);
            writeMarks(std::move(marks), index >= 0 ? "Move dynamic" : "Add hairpin", *made);
        }
        else if (drawn) chooseLevel(pressBeat, -1);
        if (std::exchange(resizing, false) && owner.scoreHeight() != heightAtDown && owner.onPartsChanged) owner.onPartsChanged();
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (std::abs(wheel.deltaX) > std::abs(wheel.deltaY))
        {
            owner.viewport->setViewPosition(std::max(0, owner.viewport->getViewPositionX() - juce::roundToInt(wheel.deltaX * 200.0f)),
                                            owner.viewport->getViewPositionY());
            return;
        }
        scroll = juce::jlimit(0, std::max(0, contentHeight - body().getHeight()), scroll - juce::roundToInt(wheel.deltaY * 120.0f));
        repaint();
    }

    PianoRoll& owner;
    std::optional<score::Metrics> metrics;
    juce::Typeface::Ptr bravura;
    juce::TextButton fold, concert { "Concert" }, transposed { "Transposed" }, advanced { juce::String::fromUTF8("Advanced…") },
        applyTiming { "Apply written timing to MIDI" }, close { juce::String::fromUTF8("✕") };
    juce::Slider detail;
    std::vector<Written> written;
    std::vector<Hit> hits;
    std::vector<juce::ValueTree> sounding;
    int scroll = 0, contentHeight = 0, heightAtDown = 0, screenDown = 0;
    bool resizing = false, drawing = false, resizingMark = false;
    // Dynamics gestures: the mark pressed last (commands act on it), the one being dragged and its preview.
    std::optional<dynamics::Mark> focused, preview;
    int dragging = -1;
    double pressBeat = 0;
    style::ScopedDialog dialog;
};

bool PianoRoll::scoreShown() const { return session.scoreRollView().shown; }
bool PianoRoll::canUseScore() const { return session.selectedPart().isValid(); }
juce::Component* PianoRoll::scoreLaneComponent() const { return scoreLane.get(); }
std::vector<std::pair<juce::Rectangle<float>, juce::ValueTree>> PianoRoll::scoreHeads() const
{
    std::vector<std::pair<juce::Rectangle<float>, juce::ValueTree>> result;
    for (const auto& hit : scoreLane->hits) result.emplace_back(hit.area, hit.note);
    return result;
}

int PianoRoll::scoreHeight() const
{
    const auto view = session.scoreRollView();
    if (view.collapsed) return ScoreLane::collapsedHeight;
    // The notes keep at least a third of the editor. noteTop() depends on the lane stack, so it is not used here.
    return std::min(view.height, std::max(80, (getHeight() - rulerHeight() - transposeRowExtent()) * 2 / 3 - velocityLaneHeight));
}

bool PianoRoll::hasScoreDynamic(bool hairpinOnly) const
{
    return scoreShown() && scoreLane->focusedMark() >= 0 && (!hairpinOnly || scoreLane->focused->hairpin());
}
void PianoRoll::insertScoreDynamic()
{
    if (!canUseScore()) return;
    if (!scoreShown() || session.scoreRollView().collapsed)
    {
        auto view = session.scoreRollView();
        view.shown = true;
        view.collapsed = false;
        scoreLane->apply(view);
    }
    const auto local = session.positionInBeats() - scoreLane->partStart();
    scoreLane->chooseLevel(std::max(0.0, quantise(local)), -1);
}
void PianoRoll::reverseScoreHairpin() { scoreLane->reverseHairpin(); }
void PianoRoll::deleteScoreDynamic() { scoreLane->deleteDynamic(); }

void PianoRoll::toggleScore()
{
    auto view = session.scoreRollView();
    view.shown = !view.shown;
    scoreLane->apply(view);
}

void PianoRoll::toggleScoreTransposed()
{
    auto view = session.scoreRollView();
    view.transposed = !view.transposed;
    scoreLane->apply(view);
}

void PianoRoll::changeScoreDetail(double delta)
{
    if (const auto track = scoreLane->activeTrack(); track.isValid())
        scoreLane->setDetail(juce::jlimit(0.0, 1.0, session.scoreSettings(track).display.faithful + delta));
}

void PianoRoll::applyScoreTiming()
{
    cancelGesture();
    const auto result = session.applyWrittenTiming(selection);
    report(result);
    if (result.wasOk())
    {
        refresh();
        if (onEdited) onEdited();
    }
}

void PianoRoll::editScoreSettings()
{
    const auto track = scoreLane->activeTrack();
    if (!track.isValid()) return;
    const auto settings = session.scoreSettings(track);
    const auto& s = settings.display;
    static const int values[] { 4, 8, 16, 32, 64 };
    static const int splits[] { 0, 60, 55 };
    static const int transpositions[] { 0, 2, 3, 7, 9, 14, 21, 12, -12, -5 };
    const auto indexOf = [](const auto& table, int value, int fallback)
    {
        const auto found = std::find(std::begin(table), std::end(table), value);
        return found == std::end(table) ? fallback : (int) (found - std::begin(table));
    };
    const juce::StringArray onOff { "On", "Off" };
    const auto options = style::Dialog::Options()
        .withTitle(juce::String::fromUTF8("Score settings"))
        .withMessage("Saved with this track. Changes the written score only; playback and MIDI stay as recorded.")
        .withChoice("smallest", "Smallest note value", { "1/4", "1/8", "1/16", "1/32", "1/64" }, indexOf(values, s.smallestValue, 2))
        .withChoice("tuplets", "Tuplets", onOff, s.tuplets ? 0 : 1)
        .withChoice("short", "Remove very short notes", onOff, s.removeShortNotes ? 0 : 1)
        .withChoice("overlaps", "Remove overlaps", onOff, s.removeOverlaps ? 0 : 1)
        .withChoice("clef", "Clef", { "Auto", "Treble", "Bass", "Grand staff", "Alto", "Tenor", "Rhythmic" }, (int) s.clef)
        .withChoice("split", "Hand split", { "Auto", "At C4", "At G3" }, indexOf(splits, s.handSplit, 0))
        .withChoice("transposition", "Transposition (written above concert)",
                    { "None (C)", juce::String::fromUTF8("B♭ (major 2nd)"), "A (minor 3rd)", "F (perfect 5th)",
                      juce::String::fromUTF8("E♭ (major 6th)"), juce::String::fromUTF8("B♭ tenor (major 9th)"),
                      juce::String::fromUTF8("E♭ baritone (major 13th)"), "Octave above (basses)", "Octave below (piccolo)",
                      "G alto flute (perfect 4th below)" },
                    indexOf(transpositions, settings.transposition, 0))
        .withButton("Done", 1)
        .withButton("Reset to defaults", 2)
        .withButton("Cancel", 0)
        .withAssociatedComponent(this);
    scoreLane->dialog = style::Dialog::showScopedAsync(options, [this, track](const style::Dialog::Answer& answer)
    {
        if (answer.result == 0) return;
        auto changed = session.scoreSettings(track);
        if (answer.result == 2)
            changed = {};
        else
        {
            auto& display = changed.display;
            display.smallestValue = values[juce::jlimit(0, 4, answer.index("smallest"))];
            display.tuplets = answer.index("tuplets") == 0;
            display.removeShortNotes = answer.index("short") == 0;
            display.removeOverlaps = answer.index("overlaps") == 0;
            display.clef = static_cast<score::ClefChoice>(juce::jlimit(0, 6, answer.index("clef")));
            display.handSplit = splits[juce::jlimit(0, 2, answer.index("split"))];
            changed.transposition = transpositions[juce::jlimit(0, 9, answer.index("transposition"))];
        }
        report(session.setScoreSettings(track, changed));
        scoreLane->read();
        if (onPartsChanged) onPartsChanged();
    });
}
}
