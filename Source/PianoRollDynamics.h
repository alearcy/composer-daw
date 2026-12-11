#pragma once
// D86: the notation dynamics lane of the MIDI editor, included by PianoRoll.cpp. It edits the marks of the active
// part with the editor's tools; they change the written score only, never the sound.
namespace composer
{
struct PianoRoll::DynamicsLane : juce::Component
{
    static constexpr int height = 40;
    static constexpr float markWidth = 34.0f;

    explicit DynamicsLane(PianoRoll& p) : owner(p)
    {
        setTitle("Notation dynamics of the active part. They change the score, not the sound.");
    }

    bool collapsed() const { return owner.session.scoreRollView().dynamicsCollapsed; }
    juce::Rectangle<int> header() const { return { 0, 0, owner.keyWidth, getHeight() }; }
    void apply(const ProjectSession::ScoreRollView& view)
    {
        owner.session.setScoreRollView(view);
        owner.resized();
        owner.repaintAll();
        if (owner.onPartsChanged) owner.onPartsChanged();
    }

    // The x of a project beat in this component.
    double originX() const
    {
        return owner.keyWidth - owner.viewport->getViewPositionX()
             - (owner.session.editorOriginInBeats() - owner.displayShiftInBeats()) * owner.pixelsPerQuarter;
    }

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
        owner.refresh(); // the score lane rewrites its marks
        repaint();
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
        menu.addSeparator();
        if (index >= 0) menu.addItem(100, "Delete dynamic");
        else
        {
            menu.addItem(101, "Crescendo");
            menu.addItem(102, "Diminuendo");
        }
        menu.showMenuAsync(juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<DynamicsLane>(this), beat, index](int chosen)
        {
            if (safe == nullptr || chosen == 0) return;
            auto marks = safe->owner.session.scoreDynamics(safe->owner.session.selectedPart());
            if (chosen == 100) { safe->focused = marks[(size_t) index]; safe->deleteDynamic(); return; }
            if (chosen > 100)
            {
                // One bar of the meter in force; a Select drag on its right edge resizes it.
                const auto meter = safe->owner.session.timeSignatureAt(safe->partStart() + beat);
                const dynamics::Mark hairpin { beat, meter.numerator * 4.0 / meter.denominator, chosen - 101 };
                marks.push_back(hairpin);
                safe->writeMarks(std::move(marks), "Add hairpin", hairpin);
                return;
            }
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
        menu.showMenuAsync(juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<DynamicsLane>(this)](int chosen)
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

    void paint(juce::Graphics& g) override
    {
        style::paintLaneHeader(g, header(), "Dynamics", {}, "notation", collapsed(), false, true, owner.partTrackColour());
        const auto area = getLocalBounds().withTrimmedLeft(owner.keyWidth);
        g.setColour(style::colours::automationLane);
        g.fillRect(area);
        const auto part = owner.session.selectedPart();
        if (!part.isValid() || collapsed()) return;
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(area);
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

    void mouseMove(const juce::MouseEvent& e) override { applyCursor(e.getPosition()); }
    // The armed tool, where it edits.
    void applyCursor(juce::Point<int> at)
    {
        const auto edits = owner.tool == Tool::draw || owner.tool == Tool::paint || owner.tool == Tool::erase;
        if (edits && !collapsed() && at.x >= owner.keyWidth) setMouseCursor(style::toolCursor(owner.currentToolIcon()));
        else setMouseCursor(juce::MouseCursor::NormalCursor);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        dragging = -1;
        preview.reset();
        drawing = false;
        owner.focusEditor();
        owner.cancelGesture();
        if (e.x < owner.keyWidth)
        {
            if (e.mods.isPopupMenu()) return;
            const auto rects = style::layoutLaneHeader(header(), true);
            auto view = owner.session.scoreRollView();
            if (rects.remove.contains(e.getPosition())) view.dynamicsShown = false;
            else if (rects.collapse.contains(e.getPosition())) view.dynamicsCollapsed = !view.dynamicsCollapsed;
            else return;
            apply(view);
            return;
        }
        if (!collapsed()) pressDynamic(e);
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
        if (dragging < 0) return;
        auto mark = owner.session.scoreDynamics(owner.session.selectedPart())[(size_t) dragging];
        if (resizingMark)
            mark.length = std::max(0.125, beatAt(e.position.x, e.mods.isAltDown()) - mark.beat);
        else
            mark.beat = beatAt(markX(mark.beat) + (float) e.getDistanceFromDragStartX(), e.mods.isAltDown());
        preview = mark;
        repaint();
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
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (std::abs(wheel.deltaX) <= std::abs(wheel.deltaY)) { juce::Component::mouseWheelMove(e, wheel); return; }
        owner.viewport->setViewPosition(std::max(0, owner.viewport->getViewPositionX() - juce::roundToInt(wheel.deltaX * 200.0f)),
                                        owner.viewport->getViewPositionY());
    }

    PianoRoll& owner;
    bool drawing = false, resizingMark = false;
    // The mark pressed last (commands act on it), the one being dragged and its preview.
    std::optional<dynamics::Mark> focused, preview;
    int dragging = -1;
    double pressBeat = 0;
};

bool PianoRoll::dynamicsShown() const { return session.scoreRollView().dynamicsShown; }
juce::Component* PianoRoll::dynamicsLaneComponent() const { return dynamicsLane.get(); }
int PianoRoll::dynamicsHeight() const { return dynamicsLane->collapsed() ? collapsedLaneHeight : DynamicsLane::height; }
void PianoRoll::toggleDynamicsLane()
{
    auto view = session.scoreRollView();
    view.dynamicsShown = !view.dynamicsShown;
    view.dynamicsCollapsed = false;
    dynamicsLane->apply(view);
}
bool PianoRoll::hasScoreDynamic(bool hairpinOnly) const
{
    return dynamicsShown() && dynamicsLane->focusedMark() >= 0 && (!hairpinOnly || dynamicsLane->focused->hairpin());
}
void PianoRoll::insertScoreDynamic()
{
    if (!canUseScore()) return;
    if (!dynamicsShown() || dynamicsLane->collapsed())
    {
        auto view = session.scoreRollView();
        view.dynamicsShown = true;
        view.dynamicsCollapsed = false;
        dynamicsLane->apply(view);
    }
    const auto local = session.positionInBeats() - dynamicsLane->partStart();
    dynamicsLane->chooseLevel(std::max(0.0, quantise(local)), -1);
}
void PianoRoll::reverseScoreHairpin() { dynamicsLane->reverseHairpin(); }
void PianoRoll::deleteScoreDynamic() { dynamicsLane->deleteDynamic(); }
}
