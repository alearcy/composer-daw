#include "PianoRoll.h"
#include "ChordLane.h"
#include "VelocityEntry.h"
#include "Playhead.h"
#include "TimelineRows.h"
#include "LocatorBand.h"
#include "MarkerLanes.h"
#include "AutomationLane.h"
#include "AutomationMenu.h"
#include "Commands.h"

namespace composer
{
namespace
{
juce::String pitchName(int pitch) { return juce::MidiMessage::getMidiNoteName(pitch, true, true, 4); }
}

struct PianoRoll::ScrollingViewport : juce::Viewport
{
    explicit ScrollingViewport(PianoRoll& p) : owner(p) {}
    void visibleAreaChanged(const juce::Rectangle<int>&) override { owner.repaintAll(); if (owner.onViewChanged) owner.onViewChanged(); }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    { if (!owner.scrollBars || !owner.scrollBars->wheel(e, wheel)) juce::Viewport::mouseWheelMove(e, wheel); }
    PianoRoll& owner;
};

struct PianoRoll::Canvas : juce::Component
{
    explicit Canvas(PianoRoll& p) : owner(p)
    {
        setWantsKeyboardFocus(true);
        setTitle("Piano roll");
        setDescription("N adds a note. Tab cycles notes. F6 opens the numeric values. Arrows move the selection. Delete removes. Shift extends the selection.");
        setMouseCursor(style::toolCursor(owner.currentToolIcon()));
    }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
    }
    void paint(juce::Graphics& g) override
    {
        const auto clip = g.getClipBounds();
        // Rows carry the pitch class: thanks to the kit, a white key's row is the lighter surface and a
        // black key's row stays on the canvas. The keybed is a piano, so the rows cannot follow its key
        // edges; this tint is what tells the composer which key a row belongs to.
        if (owner.rowCount() == 128) style::paintPitchRows(g, { 0, 0, getWidth(), 128 * owner.rowHeight }, 0, 127, owner.rowHeight);
        else style::paintPitchRows(g, { 0, 0, getWidth(), owner.rowCount() * owner.rowHeight }, owner.rowPitches, owner.rowHeight);
        // D43: bar lines come from the document's meter map and from the part's position in it, so
        // 3/4, 6/8 and a meter change inside one part all land where the ruler says they do.
        const auto partStart = owner.session.editorOriginInBeats();
        const auto shift = owner.displayShiftInBeats();
        const auto project = [partStart, shift](double canvasBeat) { return canvasBeat - shift + partStart; };
        const auto canvas = [partStart, shift](double projectBeat) { return projectBeat + shift - partStart; };
        // D06.3: rows outside the scale in force, segment by segment along the scale changes: a faint
        // red tint and a 3-pixel red edge at the segment's visible left (revised 2026-11-13, option C).
        if (owner.session.chordRollView().scaleRows)
        {
            std::vector<std::pair<double, chord::Scale>> segments { { 0.0, owner.session.scaleAt(0.0) } };
            for (const auto& change : owner.session.scaleChanges())
                if (change.start > chord::epsilon) segments.push_back({ change.start, change.scale });
            const int firstRow = std::max(0, clip.getY() / owner.rowHeight);
            const int lastRow = std::min(owner.rowCount() - 1, clip.getBottom() / owner.rowHeight);
            const auto tint = style::colours::outOfScale.withAlpha(0.05f);
            const auto visibleLeft = (float) owner.viewport->getViewPositionX();
            for (size_t i = 0; i < segments.size(); ++i)
            {
                const auto start = std::max(visibleLeft, (float) (canvas(segments[i].first) * owner.pixelsPerQuarter));
                const auto end = i + 1 < segments.size() ? (float) (canvas(segments[i + 1].first) * owner.pixelsPerQuarter) : (float) getWidth();
                const auto left = std::max((float) clip.getX(), start);
                const auto right = std::min((float) clip.getRight(), end);
                if (right <= left) continue;
                const auto edgeRight = std::min(right, std::min(end, start + 3.0f));
                for (int row = firstRow; row <= lastRow; ++row)
                    if (!chord::inScale(segments[i].second, owner.rowPitches[(size_t) row]))
                    {
                        const auto y = (float) (row * owner.rowHeight);
                        g.setColour(tint);
                        g.fillRect(left, y, right - left, (float) owner.rowHeight);
                        if (edgeRight > left)
                        {
                            g.setColour(style::colours::outOfScale);
                            g.fillRect(left, y + 1.0f, edgeRight - left, (float) owner.rowHeight - 2.0f);
                        }
                    }
            }
        }
        // D39: grid lines restart at every bar; a grid finer than 4 px is left undrawn but still snaps.
        const auto step = owner.gridStep();
        if (step <= 0 || step * owner.pixelsPerQuarter >= 4)
        {
            g.setColour(palette::grid);
            const auto lastBeat = std::min(owner.displayLengthInBeats(), clip.getRight() / owner.pixelsPerQuarter + 1.0);
            for (const auto beat : owner.session.gridLines(project(std::max(0.0, clip.getX() / owner.pixelsPerQuarter)),
                                                           project(lastBeat), owner.pixelsPerQuarter))
                g.drawVerticalLine(juce::roundToInt(canvas(beat) * owner.pixelsPerQuarter),
                                   static_cast<float>(clip.getY()), static_cast<float>(clip.getBottom()));
        }
        const auto bars = meter::thinned(owner.session.barsInRange(project(clip.getX() / owner.pixelsPerQuarter) - 1.0,
                                                                   project(clip.getRight() / owner.pixelsPerQuarter) + 1.0),
                                         owner.pixelsPerQuarter, 8);
        g.setColour(palette::barLine);
        for (const auto& bar : bars)
            g.drawVerticalLine(juce::roundToInt(canvas(bar.start) * owner.pixelsPerQuarter),
                               static_cast<float>(clip.getY()), static_cast<float>(clip.getBottom()));
        // D45: every marker is a thin line across the grid; the ruler names it.
        for (const auto& m : owner.session.markers())
        {
            g.setColour(MarkerLanes::colourOf(owner.session, m).withAlpha(0.8f));
            g.drawVerticalLine(juce::roundToInt(canvas(m.start) * owner.pixelsPerQuarter),
                               static_cast<float>(clip.getY()), static_cast<float>(clip.getBottom()));
        }
        // D34: the part boundary stays visible beyond the last bar line, and turns accent while
        // the ruler handle is being dragged.
        const auto partEndX = static_cast<float>(owner.partEndInBeats() * owner.pixelsPerQuarter);
        if (partEndX >= static_cast<float>(clip.getX()) && partEndX <= static_cast<float>(clip.getRight()))
        {
            g.setColour(owner.isPartResizing() ? palette::accent : palette::barLine);
            g.drawVerticalLine(juce::roundToInt(partEndX), static_cast<float>(clip.getY()),
                               static_cast<float>(clip.getBottom()));
        }
        // D46: ghost parts are dimmed, read-only reference under the editable notes.
        for (const auto& note : owner.session.ghostNotes())
        {
            const auto bounds = owner.noteBounds(note.value).reduced(0.5f, 1.0f);
            if (!bounds.intersects(clip.toFloat())) continue;
            g.setColour(owner.session.trackColour(owner.session.partOfNote(note.identity).getParent()).withAlpha(0.22f));
            g.fillRoundedRectangle(bounds, 2);
        }
        auto notes = owner.visibleNotes();
        const auto partColour = owner.partTrackColour();
        // UI09: notes displaced by a move drag lift: they paint last, over one shared shadow.
        const bool lifting = owner.gesture == Gesture::move && owner.preview.size() == owner.starting.size()
            && !std::equal(owner.preview.begin(), owner.preview.end(), owner.starting.begin(),
                           [](const auto& a, const auto& b) { return a.value.start == b.value.start && a.value.pitch == b.value.pitch; });
        const auto isLifted = [&](const NoteEdit& note)
        {
            return lifting && note.identity.isValid() && std::any_of(owner.preview.begin(), owner.preview.end(),
                                                                     [&](const auto& p) { return p.identity == note.identity; });
        };
        const auto firstLifted = std::stable_partition(notes.begin(), notes.end(), [&](const auto& n) { return !isLifted(n); });
        // D59.3b: the range of each note's track (its first Range Guard), looked up once per track.
        std::vector<std::pair<juce::ValueTree, std::optional<std::pair<int, int>>>> ranges;
        const auto outOfRange = [&](const auto& note)
        {
            const auto part = note.identity.isValid() ? owner.session.partOfNote(note.identity) : owner.session.selectedPart();
            const auto track = part.isValid() ? part.getParent() : juce::ValueTree();
            auto found = std::find_if(ranges.begin(), ranges.end(), [&](const auto& entry) { return entry.first == track; });
            if (found == ranges.end()) found = ranges.insert(ranges.end(), { track, track.isValid() ? owner.session.instrumentRange(track) : std::nullopt });
            return found->second && (note.value.pitch < found->second->first || note.value.pitch > found->second->second);
        };
        // A note's colour is its part's: looked up once per part a paint shows, never per note.
        std::vector<std::pair<juce::ValueTree, juce::Colour>> partColours;
        const auto colourOf = [&](const juce::ValueTree& identity)
        {
            const auto part = identity.isValid() ? owner.session.partOfNote(identity) : juce::ValueTree();
            for (const auto& [known, colour] : partColours) if (known == part) return colour;
            return partColours.emplace_back(part, owner.noteColour(identity)).second;
        };
        for (auto it = notes.begin(); it != notes.end(); ++it)
        {
            const auto& note = *it;
            if (it == firstLifted)
            {
                juce::Path lifted;
                for (auto l = firstLifted; l != notes.end(); ++l)
                    lifted.addRoundedRectangle(owner.noteBounds(l->value).reduced(0.5f, 1.0f), 2.0f);
                style::paintLiftShadow(g, lifted);
            }
            auto bounds = owner.noteBounds(note.value).reduced(0.5f, 1.0f);
            if (!bounds.intersects(clip.toFloat())) continue;
            const auto noteColour = colourOf(note.identity);
            // Every note keeps its part's track colour; selected and transient notes add a white
            // outline (composer, 2026-11-13: no red selection). Only the primary selected note carries
            // the two handles.
            const bool selected = note.identity.isValid() && owner.isSelected(note.identity);
            const bool primary = selected && note.identity == owner.primaryNote;
            if (note.identity.isValid() && owner.isEraseTarget(note.identity))
            {
                // Erase shows the notes that the stroke will remove once the pointer is released.
                g.setColour(noteColour.withAlpha(0.3f));
                g.fillRoundedRectangle(bounds, 2);
                g.setColour(palette::danger);
                g.drawRoundedRectangle(bounds, 2, 1.0f);
                continue;
            }
            const bool outlined = !note.identity.isValid() || selected;
            auto fill = noteColour;
            // D66 addition: a note of the edited take that the comp does not play is dimmed (selected: 50 %).
            if (note.identity.isValid() && !owner.session.notePlays(note.identity)) fill = fill.withMultipliedAlpha(selected ? 0.5f : 0.35f);
            const auto fg = foregroundOn(fill.isOpaque() ? fill : palette::surface.interpolatedWith(fill.withAlpha(1.0f), fill.getFloatAlpha()));
            g.setColour(fill);
            g.fillRoundedRectangle(bounds, 2);
            if (outlined)
            {
                g.setColour(style::colours::capLight);
                g.drawRoundedRectangle(bounds.reduced(0.75f), 2.0f, 1.5f);
            }
            if (outOfRange(note))
            {
                // Outside the instrument's range (Range Guard): a dashed danger edge over the fill.
                juce::Path edge, dashed;
                edge.addRoundedRectangle(bounds.reduced(0.75f), 2.0f);
                const float dashes[] { 3.0f, 2.0f };
                juce::PathStrokeType(1.5f).createDashedStroke(dashed, edge, dashes, 2);
                g.setColour(palette::danger);
                g.fillPath(dashed);
            }
            if (bounds.getWidth() > 30)
            {
                g.setColour(fg);
                g.setFont(11.0f);
                g.drawText(pitchName(note.value.pitch), bounds.reduced(4, 0), juce::Justification::centredLeft, false);
            }
            if (primary)
            {
                // Both ends promise the same gesture: move the edge, keep the opposite one fixed.
                g.setColour(fg.withAlpha(0.9f));
                g.fillRect(bounds.getX() + 2.5f, bounds.getY() + 3, 1.5f, bounds.getHeight() - 6);
                g.fillRect(bounds.getRight() - 4, bounds.getY() + 3, 1.5f, bounds.getHeight() - 6);
            }
        }
        if (owner.ghost)
        {
            auto bounds = owner.noteBounds(*owner.ghost).reduced(0.5f, 1.0f);
            if (bounds.intersects(clip.toFloat()))
                style::paintNote(g, bounds, partColour, style::NoteState::ghost,
                                 pitchName(owner.ghost->pitch));
        }
        owner.paintBuild(g);
        if (notes.empty() && !owner.ghost)
        {
            g.setColour(palette::secondary);
            g.setFont(16.0f);
            auto area = owner.viewport->getViewArea().reduced(24);
            g.drawFittedText("Write the first note\nClick the grid to insert; drag to move or lengthen.",
                             area, juce::Justification::centred, 3);
        }
        if (owner.tool == Tool::cut)
        {
            if (owner.gesture == Gesture::cut) owner.paintCuts(g, owner.cutTargets, owner.cutBeats);
            else if (owner.pointerInside && owner.gesture == Gesture::none)
                owner.paintCuts(g, owner.cutTargetsAt(owner.pointerInCanvas),
                                { owner.cutBeatAt(owner.pointerInCanvas.x, owner.pointerAlt) });
        }
        if (owner.gesture == Gesture::marquee)
        {
            composer::style::paintRangeOverlay(g, owner.marquee, true);
        }
        if (hasKeyboardFocus(false))
        {
            g.setColour(palette::accent);
            g.drawRect(owner.viewport->getViewArea().reduced(1), 1);
        }
    }
    void focusGained(juce::Component::FocusChangeType) override { owner.leaveArticulations(); repaint(); }
    void focusLost(juce::Component::FocusChangeType) override { repaint(); }
    bool keyPressed(const juce::KeyPress& key) override { return owner.handleKey(key); }
    void mouseDown(const juce::MouseEvent& e) override
    {
        // D06.3: ⌃ (the setting's modifier) on a note builds a chord, with ⌥ strums one. On macOS a
        // Control-click is also a popup-menu click, so this is decided first.
        if (owner.chordModifier(e.mods) && owner.beginChordGesture(e)) { grabKeyboardFocus(); return; }
        // With Draw or Paint a modified press on empty grid starts the stroke: the chord follows in the drag.
        const bool chordStroke = owner.chordModifier(e.mods) && (owner.tool == Tool::draw || owner.tool == Tool::paint);
        if (e.mods.isPopupMenu() && !chordStroke) { owner.popupNoteMenu(e); return; }
        grabKeyboardFocus();
        owner.cancelGesture();
        owner.down = e.position;
        if (owner.tool == Tool::erase)
        {
            owner.collectErase(e, true);
            return;
        }
        if (owner.tool == Tool::cut)
        {
            owner.beginCut(e);
            return;
        }
        auto notes = owner.session.notes();
        for (auto it = notes.rbegin(); it != notes.rend(); ++it)
        {
            const auto bounds = owner.noteBounds(it->value);
            if (!bounds.contains(e.position)) continue;
            // D46: a note of another shown part hands it the active role; the selection survives.
            if (const auto part = owner.session.partOfNote(it->identity); part.isValid() && part != owner.session.selectedPart())
            {
                const auto kept = owner.selection;
                const auto primary = owner.primaryNote;
                owner.activatePart(part);
                owner.selection = kept;
                owner.primaryNote = primary;
            }
            if (e.mods.isShiftDown() && owner.isSelected(it->identity))
            {
                std::erase(owner.selection, it->identity);
                if (owner.primaryNote == it->identity) owner.primaryNote = {};
                owner.selectionChanged();
                return;
            }
            if (!owner.isSelected(it->identity))
            {
                if (!e.mods.isShiftDown()) owner.selection.clear();
                owner.selection.push_back(it->identity);
            }
            owner.anchor = it->value;
            owner.primaryNote = it->identity;
            owner.starting = owner.selectedNotes();
            const auto handle = std::min(7.0f, bounds.getWidth() * 0.4f);
            if (e.position.x <= bounds.getX() + handle) owner.gesture = Gesture::resizeStart;
            else if (e.position.x >= bounds.getRight() - handle) owner.gesture = Gesture::resize;
            else owner.gesture = Gesture::move;
            owner.selectionChanged();
            return;
        }
        if (owner.tool == Tool::paint && !e.mods.isShiftDown())
            owner.beginPaint(e);
        else if (owner.tool == Tool::draw && !e.mods.isShiftDown())
            owner.beginDraw(e);
        else
        {
            owner.marqueeBase = e.mods.isShiftDown() ? owner.selection : std::vector<juce::ValueTree>{};
            owner.selection = owner.marqueeBase;
            owner.marquee = {};
            owner.gesture = Gesture::marquee;
            owner.selectionChanged();
        }
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (owner.gesture == Gesture::marquee) owner.beginDraw(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        owner.setHoverPitch(owner.pitchAtRow(e.position.y));
        if (owner.gesture == Gesture::erase) { owner.collectErase(e, false); return; }
        // D06.3 follow-up: inside a Draw or Paint stroke the modifier shapes a chord on the drawn note(s).
        if ((owner.gesture == Gesture::draw || owner.gesture == Gesture::paint) && owner.chordModifier(e.mods))
        { owner.updateDrawnChord(e); return; }
        owner.leaveDrawnChordModifier(e);
        if (owner.gesture == Gesture::paint) { owner.extendPaint(e); owner.refreshDrawnChords(); return; }
        if (owner.gesture == Gesture::cut) { owner.extendCut(e); return; }
        if (owner.gesture == Gesture::build) { owner.updateBuild(e); return; }
        if (owner.gesture == Gesture::strum) { owner.updateStrum(e); return; }
        const auto dx = (e.position.x - owner.down.x) / owner.pixelsPerQuarter;
        switch (owner.gesture)
        {
            case Gesture::move:
                owner.preview = movedNotes(owner.starting, owner.session.editorLengthInBeats(),
                    owner.quantise(owner.anchor.start + dx, e.mods.isAltDown()) - owner.anchor.start,
                    owner.pitchRowsAbove(owner.anchor.pitch, juce::roundToInt((owner.down.y - e.position.y) / owner.rowHeight)) - owner.anchor.pitch,
                    owner.session.editorOriginInBeats());
                break;
            case Gesture::resize:
                owner.preview = resizedNotes(owner.starting, owner.session.editorLengthInBeats(),
                    owner.quantise(owner.anchor.start + owner.anchor.duration + dx, e.mods.isAltDown())
                        - owner.anchor.start - owner.anchor.duration);
                break;
            case Gesture::resizeStart:
                owner.preview = resizedNotesFromStart(owner.starting, owner.session.editorLengthInBeats(),
                    owner.quantise(owner.anchor.start + dx, e.mods.isAltDown()) - owner.anchor.start,
                    owner.session.editorOriginInBeats());
                break;
            case Gesture::draw:
                owner.preview.front().value.duration = std::clamp(
                    owner.quantise(e.position.x / owner.pixelsPerQuarter, e.mods.isAltDown()) - owner.anchor.start,
                    1.0 / 960.0, owner.session.editorLengthInBeats() - owner.anchor.start);
                owner.refreshDrawnChords();
                break;
            case Gesture::marquee:
                owner.marquee = juce::Rectangle<float>(owner.down, e.position);
                owner.selection = owner.marqueeBase;
                for (const auto& note : owner.session.notes())
                    if (owner.noteBounds(note.value).intersects(owner.marquee) && !owner.isSelected(note.identity))
                        owner.selection.push_back(note.identity);
                break;
            default: return;
        }
        owner.selectionChanged();
        auto point = e.getEventRelativeTo(owner.viewport.get()).position;
        owner.viewport->autoScroll(juce::roundToInt(point.x), juce::roundToInt(point.y), 20, 8);
    }
    void mouseUp(const juce::MouseEvent& e) override
    {
        owner.commitGesture();
        owner.pointerInCanvas = e.position;
        owner.pointerAlt = e.mods.isAltDown();
        owner.updateGhost(e.position);
    }
    void mouseExit(const juce::MouseEvent& e) override
    {
        owner.pointerInside = false;
        owner.pointerAlt = e.mods.isAltDown();
        owner.clearGhost();
        owner.setHoverPitch(-1);
    }
    void mouseMove(const juce::MouseEvent& e) override
    {
        owner.pointerInCanvas = e.position;
        owner.pointerInside = true;
        owner.pointerAlt = e.mods.isAltDown();
        owner.setHoverPitch(owner.pitchAtRow(e.position.y));
        owner.updateGhost(e.position);
        bool resize = false;
        for (const auto& note : owner.session.notes())
        {
            const auto bounds = owner.noteBounds(note.value);
            if (!bounds.contains(e.position)) continue;
            const auto handle = std::min(7.0f, bounds.getWidth() * 0.4f);
            resize |= e.position.x <= bounds.getX() + handle
                   || e.position.x >= bounds.getRight() - handle;
        }
        // The armed tool owns the pointer; either resize handle still wins, except for Erase, which
        // removes the note it is over instead of resizing it.
        resize = resize && owner.tool != Tool::erase && owner.tool != Tool::cut;
        setMouseCursor(resize ? juce::MouseCursor::LeftRightResizeCursor
                              : style::toolCursor(owner.currentToolIcon()));
    }
    PianoRoll& owner;
};

struct PianoRoll::Keyboard : juce::Component
{
    explicit Keyboard(PianoRoll& p) : owner(p)
    {
        setTitle("MIDI pitches");
        setDescription("Click a key to hear it on the selected track. Louder on the left, softer on the right.");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
    void paint(juce::Graphics& g) override
    {
        // Piano-key keybed from the shared kit. A key whose pitch is sounding keeps its key
        // geometry and takes the part's track colour, so live input and playback read alike; the
        // pitch under the pointer gets its own weaker cue.
        const auto area = juce::Rectangle<int>(0, -owner.viewport->getViewPositionY(), getWidth(),
                                              owner.rowCount() * owner.rowHeight);
        if (owner.rowCount() == 128)
            composer::style::paintKeybed(g, area, 0, 127, owner.rowHeight, owner.sounding, owner.partTrackColour(),
                                         owner.hoverPitch);
        else
            composer::style::paintKeyRows(g, area, owner.rowPitches, owner.rowHeight, owner.sounding, owner.partTrackColour(),
                                          owner.hoverPitch);
        // D06.3: every in-scale key carries a mark: the scale in force at the playhead.
        if (owner.session.chordRollView().scaleRows)
        {
            const auto scale = owner.session.scaleAt(owner.session.editorOriginInBeats() + std::max(0.0, owner.playheadBeat));
            for (int row = 0; row < owner.rowCount(); ++row)
                if (chord::inScale(scale, owner.rowPitches[(size_t) row]))
                    style::paintScaleMark(g, { area.getX(), area.getY() + row * owner.rowHeight, area.getWidth(), owner.rowHeight });
        }
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!e.mods.isLeftButtonDown() || e.mods.isPopupMenu()) return;
        held = true;
        owner.auditionKeyAt(e.position);
    }
    // Dragging across the keys retriggers the key it crosses, like a glissando; dragging off the keys
    // releases the note so nothing can hang.
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (held) owner.auditionKeyAt(e.position);
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        held = false;
        owner.endAudition();
    }
    void mouseExit(const juce::MouseEvent&) override
    {
        if (held) owner.endAudition();
    }
    // The wheel over the keys scrolls the pitch rows (and ⌘-zooms) like the grid, never sideways.
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        auto vertical = wheel;
        if (!e.mods.isCommandDown()) vertical.deltaX = 0.0f; // ⌘⇧ zoom may arrive as a horizontal delta
        owner.viewport->mouseWheelMove(e.getEventRelativeTo(owner.viewport.get()), vertical);
    }
    PianoRoll& owner;
    bool held = false;
};

struct PianoRoll::Ruler : juce::Component
{
    explicit Ruler(PianoRoll& p) : owner(p)
    {
        setTitle("Bars and grid; the current bar is written left of the ruler");
        setDescription("Click or drag to move the playhead. Drag the part end handle to resize the part. "
                       "In the Loop and Punch rows drag to draw a range, its body to move it and an edge to resize it; "
                       "in the Project row drag the start or end. Alt bypasses the grid; Escape cancels.");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
    bool nearPartEnd(float x) const
    {
        if (owner.session.editorLengthInBeats() <= 0) return false;
        const auto end = static_cast<float>(owner.partEndInBeats() * owner.pixelsPerQuarter
                                          - owner.viewport->getViewPositionX());
        return end >= -3.0f && end <= static_cast<float>(getWidth()) + 3.0f && std::abs(x - end) <= 6.0f;
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (owner.onRulerMenu) owner.onRulerMenu(e.getScreenPosition()); return; }
        if (!e.mods.isLeftButtonDown()) return;
        scrubbing = false;
        // D90: the locator band is the ruler's bottom; it never scrubs.
        if (const int y = juce::roundToInt(e.position.y) - owner.locatorTop(); y >= 0)
        {
            locatorGesture = locatorBand::begin(owner.session, y, e.position.x, beatAt(e.position.x), xOf());
            return;
        }
        if (nearPartEnd(e.position.x)) { owner.beginPartResize(e.position.x); return; }
        // D45: a marker label locates to its marker; the markers themselves are edited in the arrangement.
        // D06.3: a chord in the chord band locates to its start the same way.
        // A drag carries it into the grid, written as notes (D06.3 follow-up).
        if (const int y = juce::roundToInt(e.position.y) - owner.chordRowTop(); y >= 0 && y < owner.locatorTop() - owner.chordRowTop())
            if (const auto pressed = chord::at(owner.bandChords, beatAt(e.position.x)))
            {
                bandPress = pressed;
                bandDown = e.position;
                return;
            }
        for (const auto& [box, beat] : markerLabels)
            if (box.contains(e.position))
            {
                const auto result = owner.session.seek(beat);
                if (result.failed()) { if (owner.onStatus) owner.onStatus(result.getErrorMessage()); }
                else if (owner.onSeek) owner.onSeek();
                return;
            }
        scrubbing = true;
        scrubTo(e.position.x, true);
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (bandPress)
        {
            if (e.position.getDistanceFrom(bandDown) < 5.0f) return;
            const auto pressed = *std::exchange(bandPress, std::nullopt);
            if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this))
                container->startDragging(ChordLane::dragDescription({ pressed.id }, beatAt(bandDown.x) - pressed.start), this,
                                         ChordLane::dragChip(chord::name(pressed.chord, owner.session.scaleAt(pressed.start))), false);
            return;
        }
        if (locatorGesture)
        {
            locatorBand::update(*locatorGesture, beatAt(e.position.x), [this, alt = e.mods.isAltDown()](double beat)
            { return alt ? beat : owner.session.snapToGrid(beat, owner.pixelsPerQuarter); });
            repaint();
            return;
        }
        if (owner.isPartResizing()) { owner.updatePartResize(e.position.x, e.mods.isAltDown()); return; }
        if (scrubbing) scrubTo(e.position.x, false);
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (bandPress)
        {
            const auto pressed = *std::exchange(bandPress, std::nullopt);
            const auto result = owner.session.seek(pressed.start);
            if (result.failed()) { if (owner.onStatus) owner.onStatus(result.getErrorMessage()); }
            else if (owner.onSeek) owner.onSeek();
            return;
        }
        if (locatorGesture)
        {
            const auto gesture = *locatorGesture;
            locatorGesture.reset();
            repaint();
            if (gesture.moved) owner.report(locatorBand::commit(owner.session, gesture));
            if (owner.onLocatorsChanged) owner.onLocatorsChanged();
            return;
        }
        if (owner.isPartResizing()) { owner.commitPartResize(); return; }
        scrubbing = false;
    }
    void mouseMove(const juce::MouseEvent& e) override
    {
        if (const int y = juce::roundToInt(e.position.y) - owner.locatorTop(); y >= 0)
        {
            setMouseCursor(locatorBand::cursor(owner.session, y, e.position.x, xOf()));
            return;
        }
        setMouseCursor(nearPartEnd(e.position.x) ? juce::MouseCursor::LeftRightResizeCursor
                                                 : juce::MouseCursor::PointingHandCursor);
    }
    // D90: project beats on this ruler; the canvas is the selected part's local time.
    double canvasOffset() const { return owner.displayShiftInBeats() - owner.session.editorOriginInBeats(); }
    double beatAt(float x) const
    {
        return std::max(0.0, (x + owner.viewport->getViewPositionX()) / owner.pixelsPerQuarter - canvasOffset());
    }
    locatorBand::XOf xOf() const
    {
        return [this](double beat)
        { return static_cast<float>((beat + canvasOffset()) * owner.pixelsPerQuarter - owner.viewport->getViewPositionX()); };
    }
    void cancelLocator() { if (locatorGesture) { locatorGesture.reset(); repaint(); } }
    std::optional<locatorBand::Gesture> locatorGesture;
    void scrubTo(float x, bool press)
    {
        const auto localBeat = std::clamp((x + owner.viewport->getViewPositionX()) / owner.pixelsPerQuarter,
                                          0.0, owner.session.editorLengthInBeats());
        const auto result = press ? owner.session.seekInSelectedPart(localBeat)
                                 : owner.session.scrubInSelectedPart(localBeat);
        if (result.failed()) { if (owner.onStatus) owner.onStatus(result.getErrorMessage()); }
        else if (owner.onSeek) owner.onSeek();
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(palette::surface);
        const auto offset = owner.viewport->getViewPositionX();
        const auto partStart = owner.session.editorOriginInBeats();
        const auto shift = owner.displayShiftInBeats();
        const auto project = [partStart, shift](double canvasBeat) { return canvasBeat - shift + partStart; };
        const auto canvas = [partStart, shift](double projectBeat) { return projectBeat + shift - partStart; };
        const auto changes = owner.session.timeSignatures();
        // D43: bar numbers follow the meter map; a bar that starts a change also shows that meter.
        const auto bars = meter::thinned(owner.session.barsInRange(project(offset / owner.pixelsPerQuarter) - 1.0,
                                                                   project((offset + getWidth()) / owner.pixelsPerQuarter) + 1.0),
                                         owner.pixelsPerQuarter, 40);
        g.setColour(palette::secondary);
        g.setFont(13.0f);
        for (const auto& row : timelineRows::layout(owner.session.rulerRows(), rulerBase))
        {
            if (row.format != timecode::Format::bars) continue;
            for (const auto& bar : bars)
            {
                const int x = juce::roundToInt(canvas(bar.start) * owner.pixelsPerQuarter) - offset;
                const bool startsChange = std::any_of(changes.begin(), changes.end(), [&bar](const meter::Change& change)
                { return std::abs(change.startBeat - bar.start) < 1.0e-6; });
                auto label = juce::String(bar.number);
                if (startsChange) label += "  " + juce::String(bar.numerator) + "/" + juce::String(bar.denominator);
                g.drawText(label, x + 7, row.top, 90, row.height, juce::Justification::centredLeft);
                g.drawVerticalLine(x, static_cast<float>(row.top + row.height * 2 / 3), static_cast<float>(row.top + row.height));
            }
        }
        // D44: the time rows label the same instants as the arrangement, in project time.
        timelineRows::paintExtraRows(g, owner.session, rulerBase, getLocalBounds(),
                                     std::max(0.0, project(offset / owner.pixelsPerQuarter)),
                                     project((offset + getWidth()) / owner.pixelsPerQuarter),
                                     [&](double projectBeat) { return static_cast<float>(canvas(projectBeat) * owner.pixelsPerQuarter - offset); });
        // D66 addition: editing a take, a 3-pixel accent strip under the timeline rows marks where the comp plays it.
        if (const auto take = owner.session.editedTake())
        {
            g.setColour(palette::accent.withAlpha(0.7f));
            for (const auto& [a, b] : owner.session.takeRanges(owner.session.selectedPart(), *take))
            {
                const auto x = static_cast<float>(canvas(a) * owner.pixelsPerQuarter - offset);
                g.fillRect(x, static_cast<float>(owner.markerRowTop() - 3), static_cast<float>((b - a) * owner.pixelsPerQuarter), 3.0f);
            }
        }
        // D45: marker labels have their own row under the timeline rows, ranges a band along its bottom.
        markerLabels.clear();
        const auto rowTop = static_cast<float>(owner.markerRowTop());
        if (!owner.session.markers().empty())
        {
            g.setColour(palette::divider);
            g.drawHorizontalLine(owner.markerRowTop(), 0, static_cast<float>(getWidth()));
        }
        g.setFont(11.0f);
        for (const auto& m : owner.session.markers())
        {
            const auto colour = MarkerLanes::colourOf(owner.session, m);
            const auto x = static_cast<float>(canvas(m.start) * owner.pixelsPerQuarter - offset);
            if (m.range)
            {
                const auto right = static_cast<float>(canvas(m.end) * owner.pixelsPerQuarter - offset);
                g.setColour(colour.withAlpha(0.6f));
                g.fillRect(x, rowTop + PianoRoll::markerRowHeight - 3, std::max(1.0f, right - x), 3.0f);
            }
            const auto text = juce::String(m.id) + "  " + m.name;
            const juce::Rectangle<float> box(x, rowTop + 1, juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text) + 8, 12);
            if (box.getRight() < 0 || box.getX() > getWidth()) continue;
            g.setColour(colour);
            g.fillRect(box);
            g.setColour(foregroundOn(colour));
            g.drawText(text, box.reduced(4, 0), juce::Justification::centredLeft, false);
            markerLabels.push_back({ box, m.start });
        }
        // The scale row above the chord band (2026-11-13): the scale in force from each change, read-only.
        if (owner.hasScaleRow())
        {
            const auto top = static_cast<float>(owner.scaleRowTop());
            g.setColour(palette::globalLane);
            g.fillRect(0.0f, top, static_cast<float>(getWidth()), static_cast<float>(PianoRoll::chordRowHeight));
            std::vector<std::pair<double, chord::Scale>> segments { { 0.0, owner.session.scaleAt(0.0) } };
            for (const auto& change : owner.session.scaleChanges())
                if (change.start > chord::epsilon) segments.push_back({ change.start, change.scale });
            g.setFont(style::font(10.0f));
            for (size_t i = 0; i < segments.size(); ++i)
            {
                const auto left = static_cast<float>(canvas(segments[i].first) * owner.pixelsPerQuarter - offset);
                const auto right = i + 1 < segments.size() ? static_cast<float>(canvas(segments[i + 1].first) * owner.pixelsPerQuarter - offset)
                                                           : static_cast<float>(getWidth());
                if (right < 0 || left > getWidth()) continue;
                const juce::Rectangle<float> box(left, top, std::max(2.0f, right - left - 1.0f), static_cast<float>(PianoRoll::chordRowHeight));
                g.setColour(palette::accent);
                g.fillRect(box.withWidth(2.0f));
                g.setColour(palette::secondary);
                g.drawText(chord::scaleName(segments[i].second), box.withTrimmedLeft(5.0f), juce::Justification::centredLeft, true);
            }
        }
        // D06.3: the chord band, read-only like the markers: name and numeral over each chord's range.
        if (!owner.bandChords.empty())
        {
            const auto top = static_cast<float>(owner.chordRowTop());
            g.setColour(palette::globalLane);
            g.fillRect(0.0f, top, static_cast<float>(getWidth()), static_cast<float>(PianoRoll::chordRowHeight));
            g.setFont(style::font(10.0f));
            for (const auto& c : owner.bandChords)
            {
                const auto left = static_cast<float>(canvas(c.start) * owner.pixelsPerQuarter - offset);
                const auto right = static_cast<float>(canvas(c.end) * owner.pixelsPerQuarter - offset);
                if (right < 0 || left > getWidth()) continue;
                const juce::Rectangle<float> box(left, top, std::max(2.0f, right - left - 1.0f), static_cast<float>(PianoRoll::chordRowHeight));
                g.setColour(palette::field);
                g.fillRect(box);
                g.setColour(palette::accent);
                g.fillRect(box.withWidth(2.0f));
                const auto scale = owner.session.scaleAt(c.start);
                auto text = chord::name(c.chord, scale);
                if (const auto numeral = chord::numeral(c.chord, scale); numeral.isNotEmpty())
                    text << juce::String::fromUTF8(" · ") << numeral;
                g.setColour(palette::text);
                g.drawText(text, box.withTrimmedLeft(5.0f), juce::Justification::centredLeft, true);
            }
        }
        locatorBand::paint(g, owner.session, { 0, owner.locatorTop(), getWidth(), locator::bandHeight }, xOf(), locatorGesture);
        // D78 revision: the Transpose row. Notes stay at their written pitch; the row says what the open part's
        // track sounds: the offset and sounding key from each change, tinted as the arrangement's lane.
        if (owner.transposeRowExtent() > 0)
        {
            const auto top = static_cast<float>(owner.rulerHeight());
            const auto height = static_cast<float>(PianoRoll::transposeRowHeight);
            g.setColour(palette::globalLane);
            g.fillRect(0.0f, top, static_cast<float>(getWidth()), height);
            g.setFont(style::font(10.0f));
            const auto track = owner.session.selectedPart().getParent();
            if (track.isValid() && !owner.session.followsTransposition(track))
            {
                g.setColour(palette::secondary);
                g.drawText("Plays as written", juce::Rectangle<float>(5.0f, top, 200.0f, height), juce::Justification::centredLeft, true);
            }
            else
            {
                const auto events = owner.session.transpositions();
                std::vector<transpose::Event> segments { { 0, 0.0, 0 } };
                for (const auto& e : events)
                    if (e.start > chord::epsilon) segments.push_back(e);
                    else segments.front().semitones = e.semitones;
                for (size_t i = 0; i < segments.size(); ++i)
                {
                    const auto left = static_cast<float>(canvas(segments[i].start) * owner.pixelsPerQuarter - offset);
                    const auto right = i + 1 < segments.size() ? static_cast<float>(canvas(segments[i + 1].start) * owner.pixelsPerQuarter - offset)
                                                               : static_cast<float>(getWidth());
                    if (right < 0 || left > getWidth()) continue;
                    const juce::Rectangle<float> box(left, top, std::max(2.0f, right - left - 1.0f), height);
                    const int semitones = segments[i].semitones;
                    if (semitones != 0)
                    {
                        g.setColour((semitones > 0 ? palette::accent : palette::midi).withAlpha(0.08f));
                        g.fillRect(box);
                    }
                    if (i > 0 || semitones != 0)
                    {
                        g.setColour(palette::accent);
                        g.fillRect(box.withWidth(2.0f));
                    }
                    const auto scale = transpose::sounding(owner.session.scaleAt(segments[i].start), semitones);
                    g.setColour(palette::secondary);
                    g.drawText(transpose::offsetText(semitones) + juce::String::fromUTF8(" \xc2\xb7 ") + chord::scaleName(scale),
                               box.withTrimmedLeft(5.0f), juce::Justification::centredLeft, true);
                }
            }
        }
        // The part end is the only ruler object that is not the playhead: one line plus a grip.
        if (owner.session.editorLengthInBeats() > 0)
        {
            const auto end = static_cast<float>(owner.partEndInBeats() * owner.pixelsPerQuarter - offset);
            if (end >= 0.0f && end <= static_cast<float>(getWidth()))
            {
                g.setColour(owner.isPartResizing() ? palette::accent : palette::barLine);
                g.fillRect(end - 1.0f, 0.0f, 2.0f, static_cast<float>(getHeight()));
                g.setColour(owner.isPartResizing() ? palette::accent : palette::secondary);
                g.fillRoundedRectangle(end - 4.0f, 5.0f, 8.0f, 7.0f, 2.0f);
            }
        }
    }
    PianoRoll& owner;
    bool scrubbing = false;
    std::vector<std::pair<juce::Rectangle<float>, double>> markerLabels;
    std::optional<chord::Event> bandPress; // a chord pressed in the chord band, until it is dragged or released
    juce::Point<float> bandDown;
};

struct PianoRoll::Velocity : juce::Component
{
    explicit Velocity(PianoRoll& p) : owner(p)
    {
        setTitle("Note velocity. Drag a dot to change it; double-click to type the value.");
        addChildComponent(field);
        field.onCommit = [this](int value) { apply(value); };
        field.onClose = [this] { owner.focusEditor(); };
    }
    float xOf(const NoteValue& n) const { return static_cast<float>(n.start * owner.pixelsPerQuarter - owner.viewport->getViewPositionX()); }
    float yOf(int value) const { return getHeight() - (getHeight() - 12.0f) * value / 127.0f; }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(style::colours::automationLane); // the same darker ground as the controller lanes
        g.setColour(palette::divider);
        g.drawHorizontalLine(getHeight() / 2, 0, static_cast<float>(getWidth()));
        const auto partColour = owner.partTrackColour();
        std::optional<std::pair<juce::Point<float>, int>> bubble;
        // Only the stems the repainted area crosses (a stem and its dot span x - 2 to x + 5); the pointed dot always
        // counts, since its bubble is wider than its stem.
        const auto clip = g.getClipBounds().toFloat();
        for (const auto& note : owner.visibleNotes())
        {
            const float x = xOf(note.value);
            if ((x + 5 < clip.getX() || x - 2 > clip.getRight()) && !(shown.isValid() && note.identity == shown)) continue;
            if (!owner.isActivePartNote(note.identity)) continue;
            const float height = (getHeight() - 12.0f) * note.value.velocity / 127.0f;
            const auto selected = owner.isSelected(note.identity);
            const float alpha = owner.session.notePlays(note.identity) ? 1.0f : 0.35f;
            g.setColour(partColour.withMultipliedAlpha(alpha));
            g.fillRect(x, getHeight() - height, 3.0f, height);
            g.setColour(selected ? foregroundOn(partColour).withMultipliedAlpha(alpha) : partColour.withAlpha(0.85f * alpha));
            g.fillEllipse(x - 2, getHeight() - height - 3, 7, 7);
            if (note.identity.isValid() && note.identity == shown) bubble = std::pair { juce::Point<float>(x + 1.5f, getHeight() - height), note.value.velocity };
        }
        // D49: the value of the dot under the pointer, or of the dot being dragged.
        if (bubble && !field.isVisible()) velocity::paintBubble(g, bubble->first, bubble->second, getLocalBounds().toFloat());
    }
    std::optional<NoteEdit> dotAt(juce::Point<float> position, float best = 18) const
    {
        std::optional<NoteEdit> found;
        for (const auto& note : owner.session.notes())
        {
            if (!owner.isActivePartNote(note.identity)) continue;
            if (const auto d = position.getDistanceFrom({ xOf(note.value), yOf(note.value.velocity) }); d < best) { best = d; found = note; }
        }
        return found;
    }
    void mouseMove(const juce::MouseEvent& e) override
    {
        const auto dot = dotAt(e.position, 8);
        const auto id = dot ? dot->identity : juce::ValueTree();
        if (id == shown) return;
        shown = id;
        if (dot && owner.onReadout) owner.onReadout(velocity::readout({}, { *dot }));
        repaint();
    }
    void mouseExit(const juce::MouseEvent&) override
    {
        if (owner.gesture == Gesture::velocity || !shown.isValid()) return;
        shown = {};
        repaint();
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) return;
        owner.focusEditor();
        owner.cancelGesture();
        const auto found = dotAt(e.position);
        if (!found) return;
        if (!owner.isSelected(found->identity)) owner.selection = { found->identity };
        owner.starting = owner.selectedNotes();
        owner.down = e.position;
        owner.gesture = Gesture::velocity;
        shown = found->identity;
        owner.selectionChanged();
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (owner.gesture != Gesture::velocity) return;
        int low = 127, high = 1;
        for (const auto& note : owner.starting) { low = std::min(low, note.value.velocity); high = std::max(high, note.value.velocity); }
        const int delta = std::clamp(juce::roundToInt((owner.down.y - e.position.y) * 127 / (getHeight() - 12)), 1 - low, 127 - high);
        owner.preview = owner.starting;
        for (auto& note : owner.preview) note.value.velocity += delta;
        if (owner.onReadout) owner.onReadout(velocity::readout(owner.starting, owner.preview));
        owner.selectionChanged();
    }
    void mouseUp(const juce::MouseEvent&) override { owner.commitGesture(); }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (const auto found = dotAt(e.position)) edit(*found);
    }
    // Opens the field on a dot: it writes the selection when the note is part of it, else that note.
    void edit(const NoteEdit& note)
    {
        owner.cancelGesture();
        editing = velocity::targets(owner.selectedNotes(), note);
        owner.selection.clear();
        for (const auto& n : editing) owner.selection.push_back(n.identity);
        owner.selectionChanged();
        shown = {};
        field.open({ xOf(note.value) + 1.5f, std::clamp(yOf(note.value.velocity), 10.0f, getHeight() - 10.0f) }, note.value.velocity);
    }
    void apply(int value)
    {
        const auto targets = velocity::withVelocity(editing, value);
        editing.clear();
        owner.report(owner.session.editNotes(targets));
        owner.refresh();
    }
    PianoRoll& owner;
    velocity::Field field;
    std::vector<NoteEdit> editing;
    juce::ValueTree shown;
};

// D28: one lane per controller. Values are read from and written to the part's MidiList; the lane
// itself only paints and gestures. A whole stroke is committed on release as one Tracktion transaction,
// and the Select tool turns points into a selection the shared copy/paste/delete commands understand.
struct PianoRoll::Controller : juce::Component
{
    Controller(PianoRoll& p, ProjectSession::ControllerLaneView v, int index)
        : owner(p), lane(v), laneIndex(index)
    { setTitle(controller::name(v.type) + " controller lane"); applyCursor(); }

    ProjectSession::ControllerLaneView lane;
    PianoRoll& owner;
    int laneIndex = 0;
    std::vector<controller::Point> committed, working;
    std::optional<int> inherited;
    std::vector<double> selectedBeats;
    // Moving a selection drags every selected point by the same time and value offset.
    bool movingPoints = false;
    juce::Point<float> moveDown;
    std::vector<controller::Point> moveStart;
    std::vector<double> moveSelected, moveResultBeats;
    bool gestureActive = false, marqueeActive = false, marqueeExtends = false;
    double lastBeat = 0;
    int lastValue = 0;
    juce::Point<float> downPosition;
    juce::Rectangle<float> marquee;
    // D28 follow-up: Select drags a segment's bend handle; the segment pressed last stays focused for the
    // curvature commands (its first point's beat), and a segment between two selected points is selected.
    std::optional<double> focusedSegment;
    bool bending = false;
    size_t bendIndex = 0;
    std::vector<controller::Point> bendStart;

    double scrollX() const { return owner.viewport ? static_cast<double>(owner.viewport->getViewPositionX()) : 0.0; }
    int maximum() const { return controller::maximumValue(lane.type); }
    // D46: points are in the active part's local time; the lane scrolls in the editor frame.
    double offset() const { return owner.activeOffsetInBeats(); }
    double beatAt(float x) const { return (x + scrollX()) / std::max(1.0, owner.pixelsPerQuarter) - offset(); }
    float xForBeat(double beat) const { return static_cast<float>((beat + offset()) * owner.pixelsPerQuarter - scrollX()); }
    double quantise(double beat, bool alt) const { return owner.quantise(beat + offset(), alt) - offset(); }
    float yForValue(int value) const
    {
        const auto inset = 5.0f;
        return juce::jmap(1.0f - static_cast<float>(value) / static_cast<float>(maximum()), inset, getHeight() - inset);
    }
    int valueAt(float y) const
    {
        const auto inset = 5.0f;
        const auto fraction = 1.0f - juce::jlimit(0.0f, 1.0f, (y - inset) / std::max(1.0f, getHeight() - 2.0f * inset));
        return juce::jlimit(0, maximum(), juce::roundToInt(fraction * maximum()));
    }
    bool isSelected(double beat) const { return isSelectedIn(selectedBeats, beat); }
    double viewStart() const { return scrollX() / std::max(1.0, owner.pixelsPerQuarter) - offset(); }
    double viewLength() const { return getWidth() / std::max(1.0, owner.pixelsPerQuarter); }
    // The kit's own mapping, so handles are hit where they are painted.
    juce::Point<float> lanePosition(double beat, double value) const
    {
        return style::controllerLanePosition(getLocalBounds(), beat, static_cast<float>(value / maximum()), viewStart(), viewLength());
    }
    bool segmentSelected(const std::vector<controller::Point>& points, size_t i) const
    {
        return i + 1 < points.size() && isSelected(points[i].beat) && isSelected(points[i + 1].beat);
    }
    // A segment too short on screen or too flat to bend shows no handle, as on automation lanes.
    bool showsHandle(const std::vector<controller::Point>& points, size_t i) const
    {
        return ! lane.collapsed && i + 1 < points.size() && controller::bendable(lane.type, points[i], points[i + 1])
            && lanePosition(points[i + 1].beat, 0).x - lanePosition(points[i].beat, 0).x >= 18.0f;
    }
    juce::Point<float> handlePosition(const std::vector<controller::Point>& points, size_t i) const
    {
        const auto [beat, value] = curve::middle(controller::segment(points[i], points[i + 1]));
        return lanePosition(beat, value);
    }
    std::optional<size_t> hitHandle(juce::Point<float> position) const
    {
        for (size_t i = 0; i + 1 < committed.size(); ++i)
            if (showsHandle(committed, i) && handlePosition(committed, i).getDistanceFrom(position) <= 6.0f) return i;
        return std::nullopt;
    }
    bool isFocusedSegment(size_t i) const { return focusedSegment && i < committed.size() && std::abs(committed[i].beat - *focusedSegment) <= 1.0e-6; }
    // The curvature commands act on every selected segment, else on the focused one.
    std::vector<size_t> curveTargets() const
    {
        std::vector<size_t> targets;
        for (size_t i = 0; i + 1 < committed.size(); ++i)
            if (controller::bendable(lane.type, committed[i], committed[i + 1]) && segmentSelected(committed, i)) targets.push_back(i);
        if (targets.empty())
            for (size_t i = 0; i + 1 < committed.size(); ++i)
                if (isFocusedSegment(i) && controller::bendable(lane.type, committed[i], committed[i + 1])) targets.push_back(i);
        return targets;
    }
    void bendTo(float y)
    {
        // The bend whose handle sits closest to the pointer, like an automation bend.
        auto candidate = bendStart;
        auto best = bendStart[bendIndex].curve;
        auto bestDistance = std::numeric_limits<float>::max();
        for (int step = -20; step <= 20; ++step)
        {
            candidate[bendIndex].curve = curve::maximumBend * step / 20.0;
            const auto distance = std::abs(handlePosition(candidate, bendIndex).y - y);
            if (distance < bestDistance) { bestDistance = distance; best = candidate[bendIndex].curve; }
        }
        working = bendStart;
        working[bendIndex].curve = best;
        if (segmentSelected(bendStart, bendIndex))
            for (size_t i = 0; i + 1 < working.size(); ++i)
                if (segmentSelected(bendStart, i) && controller::bendable(lane.type, working[i], working[i + 1])) working[i].curve = best;
        gestureActive = std::abs(best - bendStart[bendIndex].curve) > 1.0e-9 || gestureActive;
        repaint();
    }
    static bool isSelectedIn(const std::vector<double>& beats, double beat)
    {
        return std::any_of(beats.begin(), beats.end(),
                           [beat](double selected) { return std::abs(selected - beat) <= 1.0e-6; });
    }
    void applyCursor()
    {
        setMouseCursor(owner.tool == Tool::select ? juce::MouseCursor::NormalCursor
                                                  : juce::MouseCursor::CrosshairCursor);
    }
    void readModel()
    {
        const auto part = owner.session.selectedPart();
        committed = owner.session.controllerPoints(part, lane.type);
        inherited = owner.session.inheritedControllerValue(part, lane.type);
        working = committed;
    }
    std::vector<style::ControllerPoint> displayPoints() const
    {
        std::vector<style::ControllerPoint> points;
        const auto& source = gestureActive ? working : committed;
        points.reserve(source.size());
        for (size_t i = 0; i < source.size(); ++i)
        {
            const auto& point = source[i];
            style::ControllerPoint shown { point.beat, static_cast<float>(point.value) / static_cast<float>(maximum()),
                                           gestureActive && ! bending ? false : isSelected(point.beat) };
            if (i + 1 < source.size() && controller::bendable(lane.type, point, source[i + 1]))
                if (const auto bent = controller::segment(point, source[i + 1]); bent.curved)
                {
                    shown.controlBeat = bent.xb;
                    shown.controlValue = static_cast<float>(bent.yb / maximum());
                }
            points.push_back(shown);
        }
        return points;
    }
    std::vector<style::ControllerBendHandle> displayHandles() const
    {
        std::vector<style::ControllerBendHandle> handles;
        const auto& source = gestureActive ? working : committed;
        for (size_t i = 0; i + 1 < source.size(); ++i)
            if (showsHandle(source, i))
            {
                const auto [beat, value] = curve::middle(controller::segment(source[i], source[i + 1]));
                const bool focused = focusedSegment && std::abs(source[i].beat - *focusedSegment) <= 1.0e-6;
                handles.push_back({ beat, static_cast<float>(value / maximum()), segmentSelected(source, i) || focused });
            }
        return handles;
    }
    int hitPoint(juce::Point<float> position) const
    {
        int best = -1;
        auto distance = 9.0f;
        for (int i = 0; i < static_cast<int>(committed.size()); ++i)
        {
            const juce::Point<float> at(xForBeat(committed[(size_t) i].beat), yForValue(committed[(size_t) i].value));
            const auto candidate = position.getDistanceFrom(at);
            if (candidate < distance) { distance = candidate; best = i; }
        }
        return best;
    }
    void paint(juce::Graphics& g) override
    {
        const auto colour = owner.partTrackColour();
        style::ControllerLaneStyle laneStyle;
        laneStyle.name = controller::name(lane.type);
        laneStyle.colour = colour;
        laneStyle.ccNumber = controller::isControllerNumber(lane.type) ? lane.type : 0;
        laneStyle.shape = controller::isSwitch(lane.type) ? style::ControllerShape::steps
                                                          : style::ControllerShape::continuous;
        const auto points = displayPoints();
        const auto ppq = std::max(1.0, owner.pixelsPerQuarter);
        // A collapsed lane keeps an overview of its curve instead of an empty strip.
        const auto handles = displayHandles();
        style::paintControllerLane(g, getLocalBounds(), points, laneStyle, scrollX() / ppq - offset(), getWidth() / ppq, handles);
        if (inherited && ! lane.collapsed)
        {
            const auto y = yForValue(*inherited);
            g.setColour(colour.withAlpha(0.45f));
            g.drawHorizontalLine(juce::roundToInt(y), 0.0f, static_cast<float>(getWidth()));
            g.setFont(10.0f);
            g.drawText("PRE " + juce::String(*inherited), 4, juce::roundToInt(y) - 13, 80, 12,
                       juce::Justification::centredLeft);
        }
        if (marqueeActive && ! marquee.isEmpty())
        {
            g.setColour(palette::accent.withAlpha(0.25f));
            g.fillRect(marquee);
            g.setColour(palette::accent);
            g.drawRect(marquee, 1.0f);
        }
        if (owner.focusedLane == laneIndex)
        {
            g.setColour(palette::accent.withAlpha(0.7f));
            g.drawRect(getLocalBounds(), 1);
        }
    }
    void mouseMove(const juce::MouseEvent&) override { applyCursor(); }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            owner.focusControllerLane(laneIndex);
            if (const auto handle = hitHandle(e.position)) { focusedSegment = committed[*handle].beat; repaint(); }
            if (owner.onControllerLaneMenu) owner.onControllerLaneMenu(laneIndex);
            return;
        }
        owner.focusEditor();
        owner.focusControllerLane(laneIndex);
        if (lane.collapsed) return;
        if (owner.tool == Tool::select || owner.tool == Tool::shape)
        {
            const auto index = hitPoint(e.position);
            const auto extend = e.mods.isShiftDown() || e.mods.isCommandDown();
            if (index >= 0)
            {
                const auto beat = committed[(size_t) index].beat;
                if (extend)
                {
                    if (isSelected(beat))
                        std::erase_if(selectedBeats, [beat](double selected) { return std::abs(selected - beat) <= 1.0e-6; });
                    else
                        selectedBeats.push_back(beat);
                    marqueeActive = false;
                    repaint();
                    return;
                }
                // A plain click selects the point and arms a move, so it can be dragged right away.
                if (! isSelected(beat)) selectedBeats = { beat };
                marqueeActive = false;
                movingPoints = true;
                moveDown = e.position;
                moveStart = committed;
                moveSelected = selectedBeats;
                working = committed;
                moveResultBeats = selectedBeats;
                repaint();
                return;
            }
            if (const auto handle = hitHandle(e.position); handle && owner.tool == Tool::select)
            {
                // A press focuses the segment; a vertical drag bends it (every selected segment with it).
                focusedSegment = committed[*handle].beat;
                bending = true;
                bendIndex = *handle;
                bendStart = committed;
                working = committed;
                marqueeActive = false;
                repaint();
                return;
            }
            if (! extend) selectedBeats.clear();
            focusedSegment.reset();
            marqueeExtends = extend;
            marqueeActive = true;
            downPosition = e.position;
            marquee = {};
            repaint();
            return;
        }
        gestureActive = true;
        working = committed;
        selectedBeats.clear();
        if (owner.tool == Tool::erase) { eraseAt(e.position); return; }
        lastBeat = quantise(beatAt(e.position.x), e.mods.isAltDown());
        lastValue = valueAt(e.position.y);
        appendAt(e.position, e.mods.isAltDown());
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (marqueeActive)
        {
            marquee = juce::Rectangle<float>(downPosition, e.position).getSmallestIntegerContainer().toFloat();
            repaint();
            return;
        }
        if (bending) { bendTo(e.position.y); return; }
        if (movingPoints)
        {
            const auto alt = e.mods.isAltDown();
            // A delta keeps whole grid steps; only positions are anchored to bars.
            auto beatDelta = (e.position.x - moveDown.x) / std::max(1.0, owner.pixelsPerQuarter);
            if (const auto step = owner.gridStep(); step > 0 && !alt) beatDelta = std::round(beatDelta / step) * step;
            auto valueDelta = static_cast<double>((moveDown.y - e.position.y) / std::max(1.0f, getHeight() - 10.0f) * maximum());
            double lowest = std::numeric_limits<double>::max(), highest = 0;
            int lowValue = maximum(), highValue = 0;
            for (const auto& point : moveStart)
                if (isSelectedIn(moveSelected, point.beat))
                {
                    lowest = std::min(lowest, point.beat);
                    highest = std::max(highest, point.beat);
                    lowValue = std::min(lowValue, point.value);
                    highValue = std::max(highValue, point.value);
                }
            if (highest < lowest) { movingPoints = false; return; }
            const auto limit = std::max(0.0, owner.session.lengthInBeats() - 1.0e-6);
            beatDelta = juce::jlimit(-lowest, std::max(-lowest, limit - highest), beatDelta);
            valueDelta = juce::jlimit(-static_cast<double>(lowValue), static_cast<double>(maximum() - highValue), valueDelta);
            gestureActive = true;
            working.clear();
            std::vector<double> movedBeats;
            for (const auto& point : moveStart)
            {
                if (! isSelectedIn(moveSelected, point.beat)) continue;
                auto moved = point;
                moved.beat = juce::jlimit(0.0, limit, point.beat + beatDelta);
                moved.value = juce::jlimit(0, maximum(), point.value + juce::roundToInt(valueDelta));
                working.push_back(moved);
                movedBeats.push_back(moved.beat);
            }
            // A moved point overwrites whatever was already on its beat.
            for (const auto& point : moveStart)
                if (! isSelectedIn(moveSelected, point.beat) && ! isSelectedIn(movedBeats, point.beat))
                    working.push_back(point);
            std::sort(working.begin(), working.end(),
                      [](const controller::Point& a, const controller::Point& b) { return a.beat < b.beat; });
            selectedBeats = movedBeats;
            moveResultBeats = movedBeats;
            repaint();
            return;
        }
        if (! gestureActive) return;
        if (owner.tool == Tool::erase) { eraseAt(e.position); return; }
        appendAt(e.position, e.mods.isAltDown());
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (marqueeActive)
        {
            marqueeActive = false;
            if (! marquee.isEmpty())
            {
                if (! marqueeExtends) selectedBeats.clear();
                for (const auto& point : committed)
                    if (marquee.contains(xForBeat(point.beat), yForValue(point.value)) && ! isSelected(point.beat))
                        selectedBeats.push_back(point.beat);
            }
            marquee = {};
            repaint();
            return;
        }
        if (bending)
        {
            bending = false;
            if (! gestureActive) { repaint(); return; }
            gestureActive = false;
            const auto result = owner.session.setControllerPoints(owner.session.selectedPart(), lane.type, working, "Bend controller curve");
            owner.refresh();
            repaint();
            owner.report(result);
            return;
        }
        if (movingPoints)
        {
            movingPoints = false;
            if (! gestureActive) return;
            gestureActive = false;
            const auto result = owner.session.setControllerPoints(owner.session.selectedPart(), lane.type,
                                                                  working, "Move controller points");
            owner.refresh();
            // The refreshed lane drops the selection, so restore it on the moved beats.
            for (int i = 0; i < static_cast<int>(owner.laneContent.size()); ++i)
                if (owner.laneContent[(size_t) i].get() == this)
                {
                    owner.focusControllerLane(i);
                    selectedBeats = moveResultBeats;
                }
            repaint();
            owner.report(result);
            return;
        }
        if (! gestureActive) return;
        gestureActive = false;
        const auto part = owner.session.selectedPart();
        const auto result = owner.tool == Tool::erase
            ? owner.session.setControllerPoints(part, lane.type, working, "Erase controller data")
            : owner.session.setControllerPoints(part, lane.type, working, "Draw controller lane");
        owner.refresh();
        owner.report(result);
    }
    void eraseAt(juce::Point<float> position)
    {
        const auto beat = beatAt(position.x);
        const auto before = working.size();
        const auto tolerance = 5.0 / std::max(1.0, owner.pixelsPerQuarter);
        std::erase_if(working, [&](const controller::Point& point) { return std::abs(point.beat - beat) <= tolerance; });
        if (working.size() != before) repaint();
    }
    void appendAt(juce::Point<float> position, bool alt)
    {
        const auto beat = juce::jlimit(0.0, std::max(0.0, owner.session.lengthInBeats() - 1.0e-6),
                                       quantise(beatAt(position.x), alt));
        auto value = valueAt(position.y);
        if (controller::isSwitch(lane.type)) value = value >= controller::switchThreshold(lane.type) ? maximum() : 0;
        // Fill between the previous sample and this one so a stroke is a curve, not a dotted line.
        const auto gridStep = owner.gridStep();
        const auto step = gridStep > 0 && ! alt ? gridStep : 1.0 / 64.0;
        std::vector<controller::Point> stroke;
        const auto from = std::min(lastBeat, beat), to = std::max(lastBeat, beat);
        int samples = 0;
        for (auto current = from; current <= to + 1.0e-9 && samples < 512; current += step, ++samples)
        {
            const auto fraction = to - from > 0 ? (current - from) / (to - from) : 1.0;
            const auto interpolated = beat >= lastBeat ? juce::roundToInt(lastValue + (value - lastValue) * fraction)
                                                      : juce::roundToInt(value + (lastValue - value) * fraction);
            stroke.push_back({ current, interpolated });
        }
        stroke.push_back({ beat, value });
        working = controller::merge(working, stroke);
        lastBeat = beat;
        lastValue = value;
        repaint();
    }
};

// D61.2: one Region lane of the shown part's track: the arrangement lane's editor and painting, in the
// roll's frame (part-local beats, the roll's zoom and scroll), confined to the part.
struct PianoRoll::RegionLane : juce::Component
{
    RegionLane(PianoRoll& p, const juce::ValueTree& t, const juce::String& k) : owner(p), track(t), key(k)
    { setTitle("Region automation lane"); applyCursor(); }
    PianoRoll& owner;
    juce::ValueTree track;
    juce::String key;
    int index = 0;
    automationLane::Editor editor;

    double offset() const { return owner.activeOffsetInBeats(); }
    double scrollX() const { return owner.viewport ? static_cast<double>(owner.viewport->getViewPositionX()) : 0.0; }
    bool steps() const { const auto target = owner.session.automationTarget(track, key); return target && target->discrete; }
    automationLane::Editor::Context context() const
    {
        const auto ppq = std::max(1.0, owner.pixelsPerQuarter);
        automationLane::Frame frame { getLocalBounds().toFloat().reduced(0.0f, static_cast<float>(automationLane::padding)),
                                      static_cast<float>(offset() * ppq - scrollX()), ppq };
        automationLane::Editor::Context c { track, key, frame, steps(),
            [this](double beat) { return owner.quantise(beat + offset()) - offset(); }, {} };
        if (const auto step = owner.gridStep(); step > 0)
            c.gridLines = [this, step](double from, double to)
            {
                std::vector<double> lines;
                auto line = owner.quantise(from + offset()) - offset();
                if (line < from) line += step;
                for (; line <= to + 1.0e-9 && lines.size() < 4096; line += step) lines.push_back(line);
                return lines;
            };
        c.part = owner.session.selectedPart();
        c.lowest = 0.0;
        c.highest = owner.partEndInBeats();
        std::tie(c.period, c.periodName) = automationLane::shapePeriod(owner.session, owner.session.selectedPartStartInBeats(), ppq);
        return c;
    }
    void applyCursor()
    {
        setMouseCursor(owner.tool == Tool::select ? juce::MouseCursor::NormalCursor : juce::MouseCursor::CrosshairCursor);
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(style::colours::automationLane);
        const auto c = context();
        const auto left = c.frame.x(0.0), right = c.frame.x(c.highest);
        // Outside the part no Region point can live: the board's darker band.
        g.setColour(style::colours::automationOutside);
        if (left > 0.0f) g.fillRect(0.0f, 0.0f, left, static_cast<float>(getHeight()));
        if (right < static_cast<float>(getWidth())) g.fillRect(right, 0.0f, static_cast<float>(getWidth()) - right, static_cast<float>(getHeight()));
        const auto points = editor.pointsFor(owner.session, track, key, c.part);
        {
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(juce::Rectangle<float>(left, 0.0f, std::max(0.0f, right - left), static_cast<float>(getHeight())).getSmallestIntegerContainer());
            if (points.empty() && !editor.shapeFor(track, key, c.part)) automationLane::paintEmpty(g, { c.frame.band.withX(std::max(0.0f, left)), c.frame.originX, c.frame.pixelsPerBeat },
                                                           "No Region automation yet: draw with the Draw or Paint tool");
            else if (!points.empty())
            {
                automationLane::Look look;
                const auto custom = owner.session.automationLaneColour(track, key);
                look.colour = custom.isTransparent() ? owner.session.trackColour(track) : custom;
                look.steps = c.steps;
                look.read = owner.session.automationLaneRead(track, key) && owner.session.automationRead();
                look.selected = editor.selectionFor(track, key, c.part);
                look.doomed = editor.doomedFor(track, key, c.part);
                automationLane::paint(g, points, c.frame, look);
            }
            if (const auto preview = editor.shapeFor(track, key, c.part)) automationLane::paintShape(g, preview->points, c.frame, c.steps, preview->readout);
        }
        if (const auto area = editor.marquee()) style::paintRangeOverlay(g, *area, true);
        if (owner.focusedRegion == index)
        {
            g.setColour(palette::accent.withAlpha(0.7f));
            g.drawRect(getLocalBounds(), 1);
        }
    }
    void mouseMove(const juce::MouseEvent&) override { applyCursor(); }
    void mouseDown(const juce::MouseEvent& e) override
    {
        owner.focusRegionLane(index);
        if (e.mods.isPopupMenu())
        {
            if (owner.onRegionLaneMenu) owner.onRegionLaneMenu(track, key, e.getScreenPosition());
            return;
        }
        owner.focusEditor();
        using T = automationLane::Editor::Tool;
        const auto tool = owner.tool == Tool::draw ? T::draw : owner.tool == Tool::paint ? T::paint
                        : owner.tool == Tool::erase ? T::erase : owner.tool == Tool::cut ? T::cut
                        : owner.tool == Tool::shape ? T::shape : T::select;
        editor.press(owner.session, context(), tool, e);
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!editor.active()) return;
        editor.drag(e);
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (!editor.active()) return;
        const auto result = editor.release(owner.session);
        owner.refresh();
        owner.report(result);
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        const auto c = context();
        if (const auto point = editor.pointUnder(owner.session, c, e.position); point && owner.onRegionPointEdit)
            owner.onRegionPointEdit(track, key, *point, e.getScreenPosition(), c.part);
    }
};

// Headers live in the left column, one per lane, with the add affordance as the last strip of the
// stack. A lane is resized by its top border, exactly like a track header: the boundary follows the
// pointer, so dragging up makes it taller and down makes it smaller. A lane is renamed inline by
// double-clicking its name, and Tab moves to the next lane while editing.
struct PianoRoll::LaneHeaders : juce::Component
{
    explicit LaneHeaders(PianoRoll& p) : owner(p), nameEditor(*this)
    {
        setTitle("Controller lane headers");
        addChildComponent(nameEditor);
    }
    static constexpr int edge = 3;
    juce::Rectangle<int> addBounds(int height) const
    { return { 0, height - PianoRoll::addLaneRowHeight, owner.keyWidth, PianoRoll::addLaneRowHeight }; }
    juce::Rectangle<int> headerRect(int index) const
    {
        const auto rect = owner.laneRects[(size_t) index];
        return { 0, rect.getY() - getY(), owner.keyWidth, rect.getHeight() };
    }
    juce::Rectangle<int> velocityRect() const { return { 0, 0, owner.keyWidth, owner.velocityLaneHeight }; }
    // The grab band is the top border of a lane: the gutter above it plus its first pixels.
    juce::Rectangle<int> topBorder(int index) const
    {
        const auto rect = headerRect (index);
        return { 0, rect.getY() - style::roll::laneGutterHeight, owner.keyWidth,
                 style::roll::laneGutterHeight + edge };
    }
    juce::Rectangle<int> velocityTopBorder() const { return { 0, 0, owner.keyWidth, edge }; }
    int laneAtBorder (juce::Point<int> point) const noexcept
    {
        if (velocityTopBorder().contains (point)) return -2;
        for (int i = 0; i < static_cast<int>(owner.laneRects.size()); ++i)
            if (topBorder (i).contains (point)) return i;
        return -3;
    }
    juce::String displayName (int index) const
    {
        const auto& lane = owner.lanes[(size_t) index];
        const auto base = lane.name.isNotEmpty() ? lane.name : controller::name (lane.type);
        return controller::isControllerNumber (lane.type) ? base + " CC" + juce::String (lane.type) : base;
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(palette::canvas);
        g.setColour(style::colours::automationHeader); // the same dark header as the controller lanes
        g.fillRect(velocityRect());
        g.setColour(palette::secondary);
        g.setFont(11.0f);
        g.drawText("Velocity", 6, 6, owner.keyWidth - 12, 16, juce::Justification::centredLeft);
        // D49: the lane's range, top to bottom, as on every controller lane header.
        if (owner.velocityLaneHeight >= 34)
        {
            g.setFont(10.0f);
            g.drawText("127", 6, 22, owner.keyWidth - 12, 12, juce::Justification::centredRight);
            g.drawText("1", 6, owner.velocityLaneHeight - 14, owner.keyWidth - 12, 12, juce::Justification::centredRight);
            g.setFont(11.0f);
        }
        for (int i = 0; i < static_cast<int>(owner.laneRects.size()); ++i)
        {
            const auto rect = headerRect(i);
            if (rect.getBottom() <= 0 || rect.getY() >= getHeight()) continue;
            const auto& lane = owner.lanes[(size_t) i];
            style::paintLaneHeader(g, rect, displayName (i), juce::String (controller::maximumValue (lane.type)), "0",
                                   lane.collapsed, owner.focusedLane == i, true, owner.partTrackColour());
        }
        for (int i = 0; i < static_cast<int>(owner.regionRects.size()); ++i)
            paintRegionHeader (g, i);
        const auto add = addBounds (getHeight());
        g.setColour(palette::secondary);
        g.setFont(10.0f);
        g.drawText("+ Add lane", add.reduced (6, 0), juce::Justification::centredLeft);
    }
    // D61.2, the board: name, REGION and the value at the playhead; ✕ hides the lane (its curve plays on).
    juce::Rectangle<int> regionHeaderRect (int index) const
    {
        const auto rect = owner.regionRects[(size_t) index];
        return { 0, rect.getY() - getY(), owner.keyWidth, rect.getHeight() };
    }
    void paintRegionHeader (juce::Graphics& g, int index)
    {
        const auto rect = regionHeaderRect (index);
        if (rect.getBottom() <= 0 || rect.getY() >= getHeight()) return;
        const auto& lane = owner.regionLanes[(size_t) index];
        g.setColour (style::colours::automationHeader);
        g.fillRect (rect);
        g.setColour (owner.partTrackColour());
        g.fillRect (rect.getX(), rect.getY(), 2, rect.getHeight());
        const auto layout = style::layoutLaneHeader (rect, true);
        style::drawIcon (g, style::Icon::close, layout.remove.toFloat().reduced (2.0f), palette::secondary);
        const auto target = owner.session.automationTarget (owner.regionTrack, lane.key);
        auto text = rect.reduced (6, 4).withTrimmedRight (style::roll::laneHeaderButton + 4);
        g.setColour (palette::text);
        g.setFont (style::font (10.0f));
        g.drawFittedText (target ? automationMenu::displayName (*target) : lane.key, text.removeFromTop (13), juce::Justification::centredLeft, 1);
        if (rect.getHeight() >= 34)
        {
            g.setColour (palette::accent);
            g.setFont (style::font (9.0f));
            g.drawText ("REGION", text.removeFromTop (12), juce::Justification::centredLeft, false);
        }
        if (rect.getHeight() >= 46)
        {
            g.setColour (palette::secondary);
            g.drawText (owner.session.automationValueText (owner.regionTrack, lane.key,
                                                           owner.session.automationCurrentValue (owner.regionTrack, lane.key)),
                        text.removeFromTop (12), juce::Justification::centredLeft, false);
        }
        if (owner.focusedRegion == index)
        {
            g.setColour (palette::accent.withAlpha (0.7f));
            g.drawRect (rect, 1);
        }
    }
    void mouseMove(const juce::MouseEvent& e) override
    {
        setMouseCursor (laneAtBorder (e.getPosition()) != -3 ? juce::MouseCursor::UpDownResizeCursor
                                                             : juce::MouseCursor::NormalCursor);
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        // D28 follow-up: the lane header answers the context menu too, so right-clicking the lane
        // where its name is reads the same menu as right-clicking the curve.
        for (int i = 0; i < static_cast<int>(owner.regionRects.size()); ++i)
            if (regionHeaderRect (i).contains (e.getPosition()))
            {
                const auto track = owner.regionTrack;
                const auto key = owner.regionLanes[(size_t) i].key;
                owner.focusRegionLane (i);
                if (e.mods.isPopupMenu()) { if (owner.onRegionLaneMenu) owner.onRegionLaneMenu (track, key, e.getScreenPosition()); }
                else if (style::layoutLaneHeader (regionHeaderRect (i), true).remove.contains (e.getPosition()))
                {
                    owner.report (owner.session.hideAutomationLane (track, key));
                    owner.refresh();
                }
                return;
            }
        if (e.mods.isPopupMenu())
        {
            for (int i = 0; i < static_cast<int>(owner.laneRects.size()); ++i)
                if (headerRect (i).contains (e.getPosition()))
                {
                    owner.focusControllerLane (i);
                    if (owner.onControllerLaneMenu) owner.onControllerLaneMenu (i);
                    return;
                }
            return;
        }
        down = e.position;
        resizing = -3;
        pressed = -3;
        pressedAdd = false;
        if (const auto at = laneAtBorder (e.getPosition()); at != -3)
        {
            resizing = at;
            resizeStartHeight = at == -2 ? owner.velocityLaneHeight : owner.lanes[(size_t) at].height;
            resizeDownY = e.getScreenY();
            return;
        }
        if (addBounds (getHeight()).contains (e.getPosition())) { pressedAdd = true; return; }
        for (int i = 0; i < static_cast<int>(owner.laneRects.size()); ++i)
            if (headerRect (i).contains (e.getPosition())) { pressed = i; return; }
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (resizing == -3) return;
        // The top boundary follows the pointer: up is taller, down is smaller.
        const auto height = juce::jlimit (style::roll::laneMinimumHeight, style::roll::laneMaximumHeight,
                                          resizeStartHeight + resizeDownY - e.getScreenY());
        if (resizing == -2) owner.velocityLaneHeight = height;
        else owner.lanes[(size_t) resizing].height = height;
        owner.resized();
        owner.repaintAll();
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (resizing != -3)
        {
            const auto lane = resizing;
            resizing = -3;
            const auto part = owner.session.selectedPart();
            if (lane == -2)
                owner.report (owner.session.setVelocityLaneHeight (part, owner.velocityLaneHeight));
            else
                owner.report (owner.session.setControllerLaneHeight (part, owner.lanes[(size_t) lane].type,
                                                                     owner.lanes[(size_t) lane].height));
            owner.refresh();
            return;
        }
        if (pressedAdd)
        {
            pressedAdd = false;
            if (owner.onAddControllerLane) owner.onAddControllerLane();
            return;
        }
        if (pressed < 0) return;
        const auto index = pressed;
        pressed = -3;
        owner.focusControllerLane (index);
        // Only the chevron collapses; the name just focuses (and a double-click renames it).
        const auto rects = style::layoutLaneHeader (headerRect (index), true);
        if (rects.remove.contains (down.toInt()))
        {
            owner.report (owner.session.removeControllerLane (owner.session.selectedPart(),
                                                              owner.lanes[(size_t) index].type));
            owner.refresh();
            return;
        }
        if (rects.collapse.contains (down.toInt())) { collapsePressed (index); return; }
        repaint();
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        for (int i = 0; i < static_cast<int>(owner.laneRects.size()); ++i)
            if (headerRect (i).contains (e.getPosition())) { beginRename (i); return; }
    }
    void collapsePressed (int index)
    {
        const auto& lane = owner.lanes[(size_t) index];
        owner.report (owner.session.setControllerLaneCollapsed (owner.session.selectedPart(), lane.type,
                                                                ! lane.collapsed));
        owner.refresh();
    }
    void beginRename (int index)
    {
        if (! juce::isPositiveAndBelow (index, static_cast<int>(owner.lanes.size()))) return;
        renameIndex = index;
        nameEditor.setText (displayName (index), false);
        const auto rect = nameArea (index);
        nameEditor.setBounds (rect);
        nameEditor.setVisible (true);
        nameEditor.toFront (false);
        if (isShowing()) nameEditor.grabKeyboardFocus();
        nameEditor.selectAll();
    }
    void closeRename()
    {
        renameIndex = -1;
        const auto focused = nameEditor.hasKeyboardFocus (true);
        nameEditor.setVisible (false);
        if (focused && isShowing()) grabKeyboardFocus();
    }
    bool finishRename (int direction = 0)
    {
        if (! juce::isPositiveAndBelow (renameIndex, static_cast<int>(owner.lanes.size()))) { closeRename(); return true; }
        const auto type = owner.lanes[(size_t) renameIndex].type;
        const auto result = owner.session.renameControllerLane (owner.session.selectedPart(), type, nameEditor.getText());
        if (result.failed())
        {
            nameEditor.setDescription (result.getErrorMessage());
            if (owner.onStatus) owner.onStatus (result.getErrorMessage());
            return false;
        }
        const auto next = direction != 0 ? renameIndex + direction : -1;
        owner.refresh();
        closeRename();
        if (juce::isPositiveAndBelow (next, static_cast<int>(owner.lanes.size()))) beginRename (next);
        return true;
    }
    juce::Rectangle<int> nameArea (int index) const
    {
        const auto header = headerRect (index);
        const auto rects = style::layoutLaneHeader (header, false);
        return rects.name.expanded (0, 2).getIntersection (header);
    }

    struct NameEditor : juce::TextEditor
    {
        explicit NameEditor (LaneHeaders& h) : headers (h)
        {
            setTitle ("Controller lane name");
            setFont (juce::Font (juce::FontOptions (11.0f)));
            setMultiLine (false);
            setSelectAllWhenFocused (true);
            setIndents (3, 0);
            setBorder (juce::BorderSize<int> (1));
            setColour (backgroundColourId, palette::field);
            setColour (textColourId, palette::text);
            setColour (focusedOutlineColourId, palette::accent);
            setColour (highlightColourId, palette::content);
            setColour (highlightedTextColourId, juce::Colours::white);
            setDescription ("Enter commits; Escape cancels; Tab edits the next lane.");
        }
        void focusLost (juce::Component::FocusChangeType cause) override
        {
            juce::TextEditor::focusLost (cause);
            if (isVisible()) headers.finishRename();
        }
        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key.getKeyCode() == juce::KeyPress::escapeKey) { headers.closeRename(); return true; }
            if (key.getKeyCode() == juce::KeyPress::returnKey) { headers.finishRename(); return true; }
            if (key.getKeyCode() == juce::KeyPress::tabKey)
            { headers.finishRename (key.getModifiers().isShiftDown() ? -1 : 1); return true; }
            return juce::TextEditor::keyPressed (key);
        }
        LaneHeaders& headers;
    };

    PianoRoll& owner;
    NameEditor nameEditor;
    juce::Point<float> down;
    int pressed = -3, resizing = -3, resizeStartHeight = 0, resizeDownY = 0, renameIndex = -1;
    bool pressedAdd = false;
};

// D46: the open parts, one row each, at the left of the keybed. A row click makes that part active;
// the visibility mark cycles shown, ghost and hidden; the right edge resizes the column.
struct PianoRoll::PartColumn : juce::Component
{
    explicit PartColumn(PianoRoll& p) : owner(p)
    {
        setTitle("Open parts");
        setDescription("Click a part to make it active. Click its visibility mark to cycle shown, ghost and hidden.");
    }
    static constexpr int rowHeight = 26, markWidth = 22, edge = 4;
    int rowAt(float y) const { return y < owner.rulerHeight() ? -1 : static_cast<int>((y - owner.rulerHeight()) / rowHeight); }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(palette::surface);
        g.setColour(palette::secondary);
        g.setFont(11.0f);
        g.drawText("Parts", 8, 0, getWidth() - 16, owner.rulerBase, juce::Justification::centredLeft);
        const auto parts = owner.session.selectedParts();
        const auto active = owner.session.selectedPart();
        for (int i = 0; i < static_cast<int>(parts.size()); ++i)
        {
            const auto& part = parts[(size_t) i];
            const juce::Rectangle<int> row(0, owner.rulerHeight() + i * rowHeight, getWidth() - edge, rowHeight);
            const auto colour = owner.session.trackColour(part.getParent());
            const auto visibility = owner.session.partVisibility(part);
            if (part == active)
            {
                g.setColour(palette::selection.withAlpha(0.35f));
                g.fillRect(row);
            }
            g.setColour(colour);
            g.fillRect(row.getX(), row.getY() + 3, 3, row.getHeight() - 6);
            // Visibility mark: filled when shown, a ring for a ghost, a dash when hidden.
            const auto mark = juce::Rectangle<float>(static_cast<float>(row.getX() + 9), row.getCentreY() - 4.0f, 8.0f, 8.0f);
            g.setColour(visibility == ProjectSession::PartVisibility::hidden ? palette::secondary : colour);
            if (visibility == ProjectSession::PartVisibility::shown) g.fillEllipse(mark);
            else if (visibility == ProjectSession::PartVisibility::ghost) g.drawEllipse(mark, 1.5f);
            else g.fillRect(mark.withSizeKeepingCentre(8.0f, 1.5f));
            auto text = row.withTrimmedLeft(markWidth + 4).reduced(2, 0);
            g.setColour(visibility == ProjectSession::PartVisibility::shown ? palette::text : palette::secondary);
            g.setFont(12.0f);
            g.drawText(owner.session.partName(part), text.removeFromTop(rowHeight / 2 + 2), juce::Justification::bottomLeft, true);
            // D66 addition: the edited take replaces the track name, in accent.
            const auto take = part == active ? owner.session.editedTake() : std::nullopt;
            g.setColour(take ? palette::accent : palette::secondary);
            g.setFont(take ? juce::Font(juce::FontOptions(10.0f)).boldened() : juce::Font(juce::FontOptions(10.0f)));
            const auto takeName = take ? owner.session.takeLaneName(part.getParent(), *take) : juce::String();
            const auto number = take ? "Take " + juce::String(*take + 1) : juce::String();
            g.drawText(take ? (takeName == number ? number : number + juce::String::fromUTF8(" \xc2\xb7 ") + takeName)
                            : owner.session.trackName(part.getParent()),
                       text, juce::Justification::topLeft, true);
        }
        g.setColour(palette::divider);
        g.drawVerticalLine(getWidth() - 1, 0.0f, static_cast<float>(getHeight()));
    }
    void mouseMove(const juce::MouseEvent& e) override
    {
        setMouseCursor(e.x >= getWidth() - edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        resizeFrom = -1;
        if (e.x >= getWidth() - edge) { resizeFrom = owner.partColumnPreferred; return; }
        const auto parts = owner.session.selectedParts();
        const auto index = rowAt(e.position.y);
        if (!juce::isPositiveAndBelow(index, static_cast<int>(parts.size()))) return;
        const auto& part = parts[(size_t) index];
        owner.partColumnTarget = part;
        if (e.x < markWidth + 4) owner.cyclePartVisibility();
        else owner.activatePart(part);
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (resizeFrom < 0) return;
        owner.partColumnPreferred = juce::jlimit(100, 320, resizeFrom + e.getDistanceFromDragStartX());
        owner.resized();
        owner.repaintAll();
    }
    PianoRoll& owner;
    int resizeFrom = -1;
};

#include "PianoRollArticulations.h"

PianoRoll::PianoRoll(ProjectSession& s) : session(s)
{
    rowPitches = chord::foldedPitches(chord::Fold::off, {}, {});
    for (size_t i = 0; i < rowPitches.size(); ++i) pitchRows[(size_t) rowPitches[i]] = static_cast<int>(i);
    canvas = std::make_unique<Canvas>(*this);
    viewport = std::make_unique<ScrollingViewport>(*this);
    keyboard = std::make_unique<Keyboard>(*this);
    ruler = std::make_unique<Ruler>(*this);
    velocity = std::make_unique<Velocity>(*this);
    partColumn = std::make_unique<PartColumn>(*this);
    articulations = std::make_unique<Articulations>(*this);
    viewport->setViewedComponent(canvas.get(), false);
    foldButton.setTitle("Fold the pitch rows");
    foldButton.onClick = [this] { if (onFoldMenu) onFoldMenu(foldButton); };
    addAndMakeVisible(foldButton);
    scrollBars = std::make_unique<ZoomScrollBars>(*this, *viewport, "piano roll");
    scrollBars->onZoom = [this](bool vertical, double steps, std::optional<juce::Point<int>> anchor)
    {
        if (vertical) zoomRows(steps > 0, anchor ? std::optional<int>(anchor->y) : std::nullopt);
        else zoom(std::pow(1.25, steps), anchor ? std::optional<int>(anchor->x) : std::nullopt);
    };
    for (auto* component : std::vector<juce::Component*> { viewport.get(), keyboard.get(), ruler.get(), velocity.get() })
        addAndMakeVisible(component);
    addChildComponent(*partColumn);
    addAndMakeVisible(*articulations);
    refresh();
}
PianoRoll::~PianoRoll()
{
    scrollBars.reset();
    viewport->setViewedComponent(nullptr, false);
}

void PianoRoll::paint(juce::Graphics& g)
{
    g.fillAll(palette::canvas);
    g.setColour(palette::secondary);
    g.setFont(11.0f);
    g.setOrigin(partColumnWidth(), 0);
    // D43: the label reports the meter in force where the playhead is, not a fixed 4/4.
    const auto meter = session.timeSignatureAt(session.editorOriginInBeats() + std::max(0.0, playheadBeat));
    for (const auto& row : timelineRows::layout(session.rulerRows(), rulerBase))
        if (row.format == timecode::Format::bars)
            g.drawText(juce::String(meter.numerator) + "/" + juce::String(meter.denominator),
                       0, row.top, keyWidth - 8, row.height, juce::Justification::centredRight);
    timelineRows::paintCaptions(g, session, rulerBase, { 0, 0, keyWidth, rulerHeight() });
    if (scaleRowTop() > markerRowTop())
        g.drawText("Markers", 8, markerRowTop(), keyWidth - 14, markerRowHeight, juce::Justification::centredRight);
    if (hasScaleRow())
        g.drawText("Scale", 8, scaleRowTop(), keyWidth - 14, chordRowHeight, juce::Justification::centredRight);
    if (locatorTop() > chordRowTop())
        g.drawText("Chords", 8, chordRowTop(), keyWidth - 14, chordRowHeight, juce::Justification::centredRight);
    locatorBand::paintCaptions(g, { 0, locatorTop(), keyWidth, locator::bandHeight });
    if (transposeRowExtent() > 0)
        g.drawText("Transpose", 8, rulerHeight(), keyWidth - 14, transposeRowHeight, juce::Justification::centredRight);
    // The velocity and controller headers are painted by LaneHeaders so they share one column.
}

void PianoRoll::setPlayhead(double projectBeat)
{
    const auto beat = projectBeat - session.editorOriginInBeats();
    // Keybed feedback: live-held input, a key the pointer is holding down, plus committed notes under
    // a running playhead.
    auto next = session.liveSoundingPitches();
    {
        const auto auditioned = session.auditionedPitches();
        for (size_t pitch = 0; pitch < next.size(); ++pitch)
            next[pitch] = next[pitch] || auditioned[pitch];
    }
    // The pressed key is the editor's own pointer state, so it stays lit even when the track has
    // nothing to play it through: the light answers the finger, not the instrument.
    if (auditionPitch >= 0) next[(size_t) auditionPitch] = true;
    if (session.isPlaying() || session.isRecording())
        for (const auto& note : session.notes())
            if (note.value.pitch >= 0 && note.value.pitch < 128
                && beat >= note.value.start && beat < note.value.start + note.value.duration)
                next[(size_t) note.value.pitch] = true;
    if (next != sounding)
    {
        sounding = next;
        if (keyboard) keyboard->repaint();
    }
    if (session.isRecording())
    {
        // The take's preview notes only widen the canvas and draw in the note and velocity areas.
        if (std::max(viewport->getMaximumVisibleWidth(), juce::roundToInt(displayLengthInBeats() * pixelsPerQuarter)) != canvas->getWidth()) resized();
        canvas->repaint();
        if (velocity) velocity->repaint();
    }
    // D61.2: a Region header shows the value at the playhead; repaint only when one of those texts changes.
    bool regionChanged = regionValues.size() != regionLanes.size();
    regionValues.resize(regionLanes.size());
    for (size_t i = 0; i < regionLanes.size(); ++i)
        if (auto text = session.automationValueText(regionTrack, regionLanes[i].key, session.automationCurrentValue(regionTrack, regionLanes[i].key)); text != regionValues[i])
        {
            regionValues[i] = std::move(text);
            regionChanged = true;
        }
    if (regionChanged && laneHeaders) laneHeaders->repaint();
    // D06.3: the keybed's scale marks follow the scale at the playhead.
    if (const auto scale = session.scaleAt(projectBeat); scale != markScale) { markScale = scale; if (keyboard) keyboard->repaint(); }
    if (beat == playheadBeat) return;
    if (onHarmonyChanged) onHarmonyChanged();
    const auto invalidate = [this](double position)
    {
        const auto left = leftWidth();
        const auto x = left + position * pixelsPerQuarter - viewport->getViewPositionX();
        if (x >= left - 4 && x <= left + viewport->getMaximumVisibleWidth() + 4)
            repaint(juce::Rectangle<float>(static_cast<float>(x - 5), 0, 10, static_cast<float>(getHeight())).getSmallestIntegerContainer());
    };
    invalidate(playheadBeat);
    playheadBeat = beat;
    invalidate(playheadBeat);
}
void PianoRoll::revealPlayhead(double projectBeat)
{
    const int x = juce::roundToInt((projectBeat - session.editorOriginInBeats()) * pixelsPerQuarter);
    const int viewX = viewport->getViewPositionX();
    if (x >= viewX && x < viewX + viewport->getMaximumVisibleWidth() - 8) return;
    viewport->setViewPosition(std::max(0, x - 24), viewport->getViewPositionY());
}
int PianoRoll::pitchAtRow(float canvasY) const
{
    if (!std::isfinite(canvasY) || canvasY < 0.0f || canvasY >= (float) (rowCount() * rowHeight)) return -1;
    return rowPitches[(size_t) juce::jlimit(0, rowCount() - 1, (int) std::floor(canvasY / (float) rowHeight))];
}
void PianoRoll::rebuildRows()
{
    const auto& view = session.chordRollView();
    std::vector<chord::Scale> scales;
    std::vector<int> used;
    if (view.fold != chord::Fold::off)
    {
        // Scale folds keep the tones of every scale in force over the open parts' range.
        const auto from = session.editorOriginInBeats(), to = from + session.editorLengthInBeats();
        scales.push_back(session.scaleAt(from));
        for (const auto& change : session.scaleChanges())
            if (change.start > from + chord::epsilon && change.start < to - chord::epsilon) scales.push_back(change.scale);
        for (const auto& note : session.notes()) used.push_back(note.value.pitch);
    }
    auto next = chord::foldedPitches(view.fold, scales, used);
    if (next == rowPitches) return;
    // The pitch at the top of the view stays there when rows open or close.
    const auto topPitch = rowPitches.empty() || !viewport ? -1 : pitchNear((float) viewport->getViewPositionY());
    rowPitches = std::move(next);
    pitchRows.fill(-1);
    for (size_t i = 0; i < rowPitches.size(); ++i) pitchRows[(size_t) rowPitches[i]] = static_cast<int>(i);
    if (topPitch >= 0 && viewport && canvas)
    {
        canvas->setSize(canvas->getWidth(), std::max(1, rowCount()) * rowHeight);
        viewport->setViewPosition(viewport->getViewPositionX(), rowOf(topPitch) * rowHeight);
    }
}
// A pitch folded away takes the row of the nearest shown pitch below it (else above), so a note moved
// onto it during a drag stays in view until the rows are rebuilt.
int PianoRoll::rowOf(int pitch) const
{
    pitch = juce::jlimit(0, 127, pitch);
    if (rowPitches.empty()) return 127 - pitch;
    for (int p = pitch; p >= 0; --p) if (pitchRows[(size_t) p] >= 0) return pitchRows[(size_t) p];
    for (int p = pitch + 1; p < 128; ++p) if (pitchRows[(size_t) p] >= 0) return pitchRows[(size_t) p];
    return 0;
}
int PianoRoll::pitchRowsAbove(int pitch, int rows) const
{
    if (rows == 0 || rowPitches.empty()) return juce::jlimit(0, 127, pitch + rows);
    return rowPitches[(size_t) juce::jlimit(0, rowCount() - 1, rowOf(pitch) - rows)];
}
void PianoRoll::setFold(chord::Fold fold)
{
    auto view = session.chordRollView();
    syncFoldButton();
    if (view.fold == fold) return;
    view.fold = fold;
    session.setChordRollView(view);
    rebuildRows();
    syncFoldButton();
    resized();
    repaintAll();
}
void PianoRoll::toggleTransposeRow()
{
    auto view = session.chordRollView();
    view.transposeRow = !view.transposeRow;
    session.setChordRollView(view);
    resized();
    repaintAll();
}
void PianoRoll::toggleScaleRows()
{
    auto view = session.chordRollView();
    view.scaleRows = !view.scaleRows;
    session.setChordRollView(view);
    repaintAll();
}
int PianoRoll::pitchNear(float canvasY) const
{
    if (rowPitches.empty() || !std::isfinite(canvasY)) return 60;
    return rowPitches[(size_t) juce::jlimit(0, rowCount() - 1, (int) std::floor(canvasY / (float) rowHeight))];
}
void PianoRoll::setHoverPitch(int pitch)
{
    const auto next = juce::jlimit(-1, 127, pitch);
    if (next == hoverPitch) return;
    hoverPitch = next;
    if (keyboard) keyboard->repaint();
}
int PianoRoll::keybedPitchAt(juce::Point<float> point) const
{
    if (keyboard == nullptr || viewport == nullptr) return -1;
    const auto width = keyboard->getWidth();
    if (width <= 0 || !std::isfinite(point.x) || !std::isfinite(point.y)) return -1;
    // The keybed paints these keys, so the pointer is resolved against the same geometry: the whole
    // column, scrolled by the note area's own offset.
    const juce::Rectangle<int> area(0, -viewport->getViewPositionY(), width, rowCount() * rowHeight);
    if (!area.toFloat().contains(point)) return -1;
    const auto row = pitchAtRow(point.y - (float) area.getY());
    if (row < 0) return -1;
    if (rowCount() != 128) return row; // D06.3: a folded keybed has one key per row
    // Black keys are painted over the deck, so they are hit first; the white key below only answers
    // where the black key does not reach.
    for (int pitch = juce::jmax(0, row - 2); pitch <= juce::jmin(127, row + 2); ++pitch)
    {
        if (!style::isBlackKey(pitch)) continue;
        if (const auto key = style::keybedKeyBounds(area, pitch, 0, 127, rowHeight); key && key->contains(point))
            return pitch;
    }
    for (int pitch = juce::jmax(0, row - 2); pitch <= juce::jmin(127, row + 2); ++pitch)
    {
        if (style::isBlackKey(pitch)) continue;
        if (const auto key = style::keybedKeyBounds(area, pitch, 0, 127, rowHeight); key && key->contains(point))
            return pitch;
    }
    return -1;
}
void PianoRoll::auditionKeyAt(juce::Point<float> keybedPoint)
{
    const auto pitch = keybedPitchAt(keybedPoint);
    if (pitch == auditionPitch) return;
    endAudition();
    if (pitch < 0) return;
    // The key lights from the press itself, so the composer sees the key even when the track has
    // nothing to play it through; the reason is reported in the status bar instead.
    auditionPitch = pitch;
    sounding[(size_t) pitch] = true;
    if (keyboard) keyboard->repaint();
    const auto velocity = keybedVelocity(keybedPoint.x, keyboard != nullptr ? keyboard->getWidth() : 1);
    if (const auto result = session.auditionKeyDown(pitch, velocity); result.failed())
        if (onStatus) onStatus(result.getErrorMessage());
}
int PianoRoll::keybedVelocity(float x, int width)
{
    if (width <= 1 || !std::isfinite(x)) return 127;
    const auto clamped = juce::jlimit(0.0f, (float) (width - 1), x);
    return juce::jlimit(1, 127, juce::roundToInt(juce::jmap(clamped, 0.0f, (float) (width - 1), 127.0f, 1.0f)));
}
void PianoRoll::endAudition()
{
    if (auditionPitch < 0) return;
    const auto pitch = auditionPitch;
    auditionPitch = -1;
    sounding[(size_t) pitch] = false;
    session.auditionKeyUp(pitch);
    if (keyboard) keyboard->repaint();
}
bool PianoRoll::isInterestedInDragSource(const SourceDetails& details)
{
    return session.selectedPart().isValid() && !ChordLane::draggedChords(details.description).empty();
}
void PianoRoll::itemDragMove(const SourceDetails& details)
{
    const auto at = details.localPosition.toFloat();
    chordDrop.clear();
    if (at.x >= static_cast<float>(leftWidth()) && session.selectedPart().isValid())
    {
        // The pointer's beat in the editor frame, snapped like a drawn note, then in project beats.
        const double local = (at.x - leftWidth() + viewport->getViewPositionX()) / pixelsPerQuarter - displayShiftInBeats();
        // The chord keeps where it was grabbed, so dragged straight down it lands on its own beat.
        const double grabbed = local - ChordLane::dragGrabOffset(details.description);
        const double beat = session.editorOriginInBeats() + quantise(grabbed, juce::ModifierKeys::currentModifiers.isAltDown());
        chordDrop = ChordLane::movedTo(session, ChordLane::draggedChords(details.description), beat);
    }
    repaint();
}
void PianoRoll::itemDragExit(const SourceDetails&)
{
    chordDrop.clear();
    repaint();
}
void PianoRoll::itemDropped(const SourceDetails& details)
{
    itemDragMove(details);
    auto dropped = std::exchange(chordDrop, {});
    repaint();
    if (!dropped.empty() && onChordsDropped) onChordsDropped(std::move(dropped));
}

void PianoRoll::paintOverChildren(juce::Graphics& g)
{
    if (!chordDrop.empty())
    {
        // The ghost of a chord drag: the notes the drop would write, over the grid only.
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(leftWidth(), noteTop(), viewport->getMaximumVisibleWidth(), viewport->getMaximumVisibleHeight());
        const auto origin = session.editorOriginInBeats();
        const auto colour = partTrackColour();
        for (const auto& note : chord::render(chordDrop, session.chordWriteSettings()))
            style::paintNote(g, noteBounds({ note.start - origin, note.length, note.pitch, note.velocity })
                                    .translated(static_cast<float>(leftWidth() - viewport->getViewPositionX()),
                                                static_cast<float>(noteTop() - viewport->getViewPositionY())),
                             colour, style::NoteState::ghost);
    }
    if (playheadBeat < 0 || playheadBeat > displayLengthInBeats()) return;
    g.reduceClipRegion(ruler->getX(), 0, ruler->getWidth(), getHeight());
    g.excludeClipRegion(scrollBars->horizontalStrip());
    const auto x = static_cast<float>(leftWidth() + playheadBeat * pixelsPerQuarter - viewport->getViewPositionX());
    // D103: while step input is on, a translucent accent band one step wide follows the cursor.
    if (stepCursor)
    {
        g.setColour(palette::accent.withAlpha(0.12f));
        g.fillRect(x, static_cast<float>(noteTop()), static_cast<float>(*stepCursor * pixelsPerQuarter),
                   static_cast<float>(getHeight() - noteTop()));
    }
    drawPlayhead(g, x, 0, static_cast<float>(getHeight()), palette::accent);
}

int PianoRoll::markerRowTop() const { return timecode::rulerHeight(session.rulerRows(), rulerBase); }
int PianoRoll::scaleRowTop() const { return markerRowTop() + (session.markers().empty() ? 0 : markerRowHeight); }
bool PianoRoll::hasScaleRow() const { return !bandChords.empty() || !session.scaleChanges().empty(); }
int PianoRoll::chordRowTop() const { return scaleRowTop() + (hasScaleRow() ? chordRowHeight : 0); }
// D06.3: the chord band sits under the marker row while the project has chords.
int PianoRoll::locatorTop() const { return chordRowTop() + (bandChords.empty() ? 0 : chordRowHeight); }
int PianoRoll::rulerHeight() const { return locatorTop() + locator::bandHeight; }

void PianoRoll::resized()
{
    keyWidth = articulationsShown() ? std::clamp(articulations->captionWidth, 120, std::max(120, (getWidth() - partColumnWidth()) / 2)) : 120;
    const auto stack = laneStackHeight();
    const auto contentHeight = std::max(1, getHeight() - noteTop() - stack);
    const auto column = partColumnWidth(), left = leftWidth();
    partColumn->setVisible(column > 0);
    partColumn->setBounds(0, 0, column, getHeight());
    scrollBars->layout({ left, noteTop(), getWidth() - left, contentHeight });
    keyboard->setBounds(column, noteTop(), keyWidth, viewport->getMaximumVisibleHeight());
    // D78: the ruler also paints the Transpose row under its locator band.
    ruler->setBounds(left, 0, viewport->getMaximumVisibleWidth(), rulerHeight() + transposeRowExtent());
    // D06.3 follow-up: Fold sits by the keys, in the column beside the ruler's bars row.
    foldButton.setBounds(column + 4, 3, std::min(86, keyWidth - 40), rulerBase - 8);
    articulations->setBounds(column, rulerHeight() + transposeRowExtent(), keyWidth + viewport->getMaximumVisibleWidth(), articulationHeight());
    const auto laneWidth = viewport->getMaximumVisibleWidth();
    laneRects.assign(lanes.size(), {});
    int cursor = getHeight() - stack;
    velocity->setBounds(left, cursor, laneWidth, velocityLaneHeight);
    cursor += velocityLaneHeight;
    for (int i = 0; i < static_cast<int>(laneContent.size()); ++i)
    {
        const auto& lane = lanes[(size_t) i];
        const auto height = lane.collapsed ? collapsedLaneHeight : lane.height;
        const auto gutter = style::roll::laneGutterHeight;
        cursor += gutter;
        laneContent[(size_t) i]->setBounds(left, cursor, laneWidth, height);
        laneRects[(size_t) i] = { column, cursor, keyWidth + laneWidth, height };
        cursor += height;
    }
    regionRects.assign(regionContent.size(), {});
    for (size_t i = 0; i < regionContent.size(); ++i)
    {
        const auto height = regionHeight(regionLanes[i]);
        cursor += style::roll::laneGutterHeight;
        regionContent[i]->setBounds(left, cursor, laneWidth, height);
        regionRects[i] = { column, cursor, keyWidth + laneWidth, height };
        cursor += height;
    }
    if (laneHeaders) laneHeaders->setBounds(column, getHeight() - stack, keyWidth, stack);
    canvas->setSize(std::max(viewport->getMaximumVisibleWidth(), juce::roundToInt(displayLengthInBeats() * pixelsPerQuarter)), std::max(1, rowCount()) * rowHeight);
    if (initialScroll && viewport->getHeight() > 0)
    {
        viewport->setViewPosition(0, rowOf(72) * rowHeight);
        initialScroll = false;
    }
}

juce::Rectangle<float> PianoRoll::noteBounds(const NoteValue& v) const
{
    const auto shift = displayShiftInBeats();
    return { static_cast<float>((v.start + shift) * pixelsPerQuarter), static_cast<float>(rowOf(v.pitch) * rowHeight),
             static_cast<float>(std::max(5.0, v.duration * pixelsPerQuarter)), static_cast<float>(rowHeight) };
}
juce::Colour PianoRoll::noteColour(const juce::ValueTree& note) const
{
    // D46: a note keeps its own track's colour; notes of the other open parts are dimmed.
    const auto part = note.isValid() ? session.partOfNote(note) : juce::ValueTree();
    if (!part.isValid() || part == session.selectedPart()) return partTrackColour();
    return session.trackColour(part.getParent()).withMultipliedAlpha(0.7f);
}
juce::Colour PianoRoll::partTrackColour() const
{
    // The part's own track (its parent tree), not a scan of every part: this is asked per painted note.
    const auto track = session.selectedPart().getParent();
    return track.isValid() ? session.trackColour(track) : defaultTrackColour;
}
bool PianoRoll::isActivePartNote(const juce::ValueTree& note) const
{
    return !note.isValid() || session.partOfNote(note) == session.selectedPart();
}
bool PianoRoll::isSelected(const juce::ValueTree& id) const { return std::find(selection.begin(), selection.end(), id) != selection.end(); }
std::vector<NoteEdit> PianoRoll::selectedNotes() const
{
    if (!preview.empty()) return preview;
    auto notes = session.notes();
    std::erase_if(notes, [&](const auto& note) { return !isSelected(note.identity); });
    return notes;
}
void PianoRoll::editVelocity()
{
    const auto selected = selectedNotes();
    const auto it = std::find_if(selected.begin(), selected.end(), [this](const auto& n) { return n.identity == primaryNote; });
    if (!selected.empty() && velocity) velocity->edit(it != selected.end() ? *it : selected.front());
}
void PianoRoll::setSelectedNotes(std::vector<juce::ValueTree> notes)
{
    cancelGesture();
    selection = std::move(notes);
    selectionChanged();
}
std::vector<NoteEdit> PianoRoll::visibleNotes() const
{
    auto result = session.notes();
    // D06.3 follow-up: while a stroke shapes chords, the chords (roots included) draw as the build.
    const bool shaped = !built.empty() && (gesture == Gesture::draw || gesture == Gesture::paint);
    for (const auto& note : preview)
    {
        if (shaped) break;
        // A Paint stroke has many transient notes with no identity. Merging them by identity would
        // collapse the stroke to its last note; only a resize/move preview replaces a real note.
        if (note.identity.isValid())
        {
            auto it = std::find_if(result.begin(), result.end(), [&](const auto& existing)
            { return existing.identity == note.identity; });
            if (it != result.end()) { *it = note; continue; }
        }
        result.push_back(note);
    }
    if (const auto recording = session.recordingPreview())
        for (const auto& part : session.parts())
            if (part.identity == session.selectedPart() && part.track == recording->part.track)
                for (auto note : recording->notes)
                {
                    note.value.start += recording->part.start - session.editorOriginInBeats();
                    if (note.value.start + note.value.duration <= 0) continue;
                    if (note.value.start < 0) { note.value.duration += note.value.start; note.value.start = 0; }
                    result.push_back(note);
                }
    return result;
}
double PianoRoll::displayShiftInBeats() const
{
    if (preview.empty()) return 0;
    double minimum = 0;
    for (const auto& note : visibleNotes()) minimum = std::min(minimum, note.value.start);
    return minimum < 0 ? -minimum : 0;
}
double PianoRoll::displayLengthInBeats() const
{
    auto length = session.editorLengthInBeats();
    if (partResizePreview) length = std::max(length, activeOffsetInBeats() + *partResizePreview);
    if (!preview.empty() || session.isRecording())
        for (const auto& note : visibleNotes()) length = std::max(length, note.value.start + note.value.duration);
    return length + displayShiftInBeats();
}
void PianoRoll::repaintAll()
{
    repaint();
    if (canvas) canvas->repaint();
    if (keyboard) keyboard->repaint();
    if (ruler) ruler->repaint();
    if (articulations) articulations->repaint();
    if (velocity) velocity->repaint();
    for (auto& lane : laneContent) lane->repaint();
    for (auto& lane : regionContent) lane->repaint();
    if (laneHeaders) laneHeaders->repaint();
}
void PianoRoll::selectionChanged()
{
    // A selection always has one primary note for the two resize handles, even after marquee or
    // Cmd+A; removing that note hands the handles to another selected note instead of vanishing.
    if (selection.empty()) primaryNote = {};
    else if (!isSelected(primaryNote)) primaryNote = selection.back();
    canvas->setTitle("Piano roll: " + juce::String(static_cast<int>(selection.size())) + " selected notes");
    repaintAll();
    if (onSelectionChanged) onSelectionChanged();
    if (onHarmonyChanged) onHarmonyChanged();
}
PianoRoll::Controller* PianoRoll::focusedController() const
{
    if (focusedLane < 0 || focusedLane >= static_cast<int>(laneContent.size())) return nullptr;
    return laneContent[(size_t) focusedLane].get();
}
bool PianoRoll::hasControllerSelection() const
{
    const auto* lane = focusedController();
    return lane != nullptr && ! lane->selectedBeats.empty();
}
bool PianoRoll::canPasteControllerPoints() const
{
    return controllerClip.has_value() && ! controllerClip->points.empty();
}
void PianoRoll::selectAllControllerPoints()
{
    if (auto* lane = focusedController())
    {
        lane->selectedBeats.clear();
        for (const auto& point : lane->committed) lane->selectedBeats.push_back(point.beat);
        lane->repaint();
        if (onStatus) onStatus(juce::String(lane->selectedBeats.size()) + " controller points selected");
    }
}
void PianoRoll::deleteControllerSelection()
{
    auto* lane = focusedController();
    if (lane == nullptr || lane->selectedBeats.empty()) return;
    std::vector<controller::Point> kept;
    for (const auto& point : lane->committed)
        if (! lane->isSelected(point.beat)) kept.push_back(point);
    const auto result = session.setControllerPoints(session.selectedPart(), lane->lane.type, kept,
                                                   "Delete controller points");
    lane->selectedBeats.clear();
    refresh();
    report(result);
}
void PianoRoll::copyControllerSelection()
{
    auto* lane = focusedController();
    if (lane == nullptr || lane->selectedBeats.empty()) return;
    std::vector<controller::Point> points;
    for (const auto& point : lane->committed)
        if (lane->isSelected(point.beat)) points.push_back(point);
    if (points.empty()) return;
    const auto first = points.front().beat;
    for (auto& point : points) point.beat -= first;
    controllerClip = ControllerClip { lane->lane.type, points };
    if (onStatus) onStatus(juce::String(points.size()) + " controller points copied");
}
void PianoRoll::pasteControllerPoints()
{
    if (! controllerClip.has_value() || controllerClip->points.empty()) return;
    auto part = session.selectedPart();
    if (! part.isValid()) return;
    const auto type = controllerClip->type;
    // Paste into the lane of that controller; open it when the part has none yet.
    bool hasLane = false;
    for (const auto& lane : session.controllerLanes(part)) if (lane.type == type) hasLane = true;
    if (! hasLane) session.addControllerLane(part, type);
    refresh();
    for (int i = 0; i < static_cast<int>(lanes.size()); ++i) if (lanes[(size_t) i].type == type) focusControllerLane(i);
    auto* lane = focusedController();
    if (lane == nullptr) return;
    // The copied block lands with its first point on the playhead, inside the part.
    const auto playhead = std::max(0.0, session.positionInBeats() - session.selectedPartStartInBeats());
    const auto limit = std::max(0.0, session.lengthInBeats() - 1.0e-6);
    std::vector<controller::Point> stroke;
    for (auto point : controllerClip->points)
    {
        point.beat = juce::jlimit(0.0, limit, playhead + point.beat);
        stroke.push_back(point);
    }
    // Paste replaces the automation it covers; points outside the pasted span stay as they are.
    double firstBeat = std::numeric_limits<double>::max(), lastBeat = 0;
    for (const auto& point : stroke) { firstBeat = std::min(firstBeat, point.beat); lastBeat = std::max(lastBeat, point.beat); }
    std::vector<controller::Point> kept;
    for (const auto& point : lane->committed)
        if (point.beat < firstBeat - 1.0e-6 || point.beat > lastBeat + 1.0e-6) kept.push_back(point);
    auto merged = controller::merge(kept, stroke);
    const auto result = session.setControllerPoints(part, type, merged, "Paste controller points");
    refresh();
    report(result);
    if (result.wasOk())
    {
        auto* pasted = focusedController();
        if (pasted != nullptr)
        {
            pasted->selectedBeats.clear();
            for (const auto& point : stroke) pasted->selectedBeats.push_back(point.beat);
            pasted->repaint();
        }
    }
}
void PianoRoll::duplicateControllerSelection()
{
    auto* lane = focusedController();
    if (lane == nullptr || lane->selectedBeats.empty()) return;
    std::vector<controller::Point> points;
    for (const auto& point : lane->committed)
        if (lane->isSelected(point.beat)) points.push_back(point);
    if (points.empty()) return;
    const auto first = points.front().beat;
    auto last = first;
    for (const auto& point : points) last = std::max(last, point.beat);
    const auto shift = last - first + std::max(1.0 / 64.0, gridStep());
    const auto limit = std::max(0.0, session.lengthInBeats() - 1.0e-6);
    std::vector<controller::Point> stroke;
    for (auto point : points) { point.beat = juce::jlimit(0.0, limit, point.beat + shift); stroke.push_back(point); }
    auto merged = controller::merge(lane->committed, stroke);
    const auto result = session.setControllerPoints(session.selectedPart(), lane->lane.type, merged,
                                                   "Duplicate controller points");
    refresh();
    report(result);
    if (result.wasOk())
    {
        auto* duplicated = focusedController();
        if (duplicated != nullptr)
        {
            duplicated->selectedBeats.clear();
            for (const auto& point : stroke) duplicated->selectedBeats.push_back(point.beat);
            duplicated->repaint();
        }
    }
}
bool PianoRoll::hasControllerCurveTarget() const
{
    const auto* lane = focusedController();
    return lane != nullptr && ! lane->lane.collapsed && ! lane->curveTargets().empty();
}
double PianoRoll::controllerCurvature() const
{
    const auto* lane = focusedController();
    if (lane == nullptr) return 0;
    const auto targets = lane->curveTargets();
    // Tracktion's positive bend sags below the straight join; the percentage reads the other way.
    return targets.empty() ? 0.0 : -lane->committed[targets.front()].curve / curve::maximumBend * 100.0;
}
juce::Result PianoRoll::setControllerCurvature(double percent)
{
    if (! std::isfinite(percent) || percent < -100.0 || percent > 100.0)
        return juce::Result::fail("Curvature must be a number from -100 to 100 percent.");
    auto* lane = focusedController();
    const auto targets = lane != nullptr ? lane->curveTargets() : std::vector<size_t>();
    if (targets.empty()) return juce::Result::fail("Select a controller segment to change its curvature.");
    auto points = lane->committed;
    for (auto i : targets) points[i].curve = -percent / 100.0 * curve::maximumBend;
    const auto result = session.setControllerPoints(session.selectedPart(), lane->lane.type, points,
                                                    std::abs(percent) < 1.0e-9 ? "Reset controller curvature" : "Edit controller curvature");
    refresh();
    return result;
}
void PianoRoll::renameControllerLane()
{
    if (laneHeaders == nullptr) return;
    const auto index = focusedLane >= 0 ? focusedLane : (lanes.empty() ? -1 : 0);
    if (index >= 0) laneHeaders->beginRename (index);
}
int PianoRoll::laneStackHeight() const
{
    int total = velocityLaneHeight + addLaneRowHeight;
    for (const auto& lane : lanes)
        total += style::roll::laneGutterHeight + (lane.collapsed ? collapsedLaneHeight : lane.height);
    for (const auto& lane : regionLanes)
        total += style::roll::laneGutterHeight + regionHeight(lane);
    return total;
}
juce::Rectangle<int> PianoRoll::keybedBounds() const
{
    return keyboard != nullptr ? keyboard->getBounds() : juce::Rectangle<int>();
}
juce::Rectangle<int> PianoRoll::velocityLaneBounds() const
{
    return velocity != nullptr ? velocity->getBounds() : juce::Rectangle<int>();
}
juce::Rectangle<int> PianoRoll::controllerLaneBounds(int index) const
{
    return juce::isPositiveAndBelow(index, static_cast<int>(laneContent.size()))
        ? laneContent[(size_t) index]->getBounds() : juce::Rectangle<int>();
}
// The note grid plus its horizontal scroll bar strip (D91), as the viewport alone measured before.
int PianoRoll::noteAreaHeight() const { return viewport != nullptr ? viewport->getHeight() + ZoomScrollBars::thickness : 0; }
int PianoRoll::controllerLaneType() const
{
    if (lanes.empty()) return -1;
    const auto index = juce::jlimit(0, static_cast<int>(lanes.size()) - 1, focusedLane < 0 ? 0 : focusedLane);
    return lanes[(size_t) index].type;
}
void PianoRoll::focusControllerLaneType(int type)
{
    for (int i = 0; i < static_cast<int>(lanes.size()); ++i)
        if (lanes[(size_t) i].type == type) { focusControllerLane(i); return; }
}
void PianoRoll::focusRegionLane(int index)
{
    leaveArticulations();
    focusedLane = -1;
    focusedRegion = juce::jlimit(-1, static_cast<int>(regionLanes.size()) - 1, index);
    repaintAll();
}
int PianoRoll::regionHeight(const ProjectSession::AutomationLane& lane)
{
    return juce::jlimit(style::roll::laneMinimumHeight, style::roll::laneMaximumHeight, lane.height);
}
bool PianoRoll::hasAutomationSelection() const
{
    return juce::isPositiveAndBelow(focusedRegion, static_cast<int>(regionContent.size()))
        && regionContent[(size_t) focusedRegion]->editor.hasSelection();
}
void PianoRoll::deleteAutomationSelection()
{
    if (!hasAutomationSelection()) return;
    const auto result = regionContent[(size_t) focusedRegion]->editor.deleteSelection(session);
    refresh();
    report(result);
}
bool PianoRoll::canPasteAutomation() const
{
    return juce::isPositiveAndBelow(focusedRegion, static_cast<int>(regionContent.size())) && automationLane::Editor::canPaste();
}
void PianoRoll::automationClipboard(int id)
{
    if (!juce::isPositiveAndBelow(focusedRegion, static_cast<int>(regionContent.size()))) return;
    auto& lane = *regionContent[(size_t) focusedRegion];
    auto result = juce::Result::ok();
    if (id == command::copy) lane.editor.copySelection(session);
    else if (id == command::cutSelection) result = lane.editor.cutSelection(session);
    else if (id == command::paste) result = lane.editor.paste(session, std::pair { lane.track, lane.key }, session.positionInBeats());
    else if (id == command::duplicate) result = lane.editor.duplicateSelection(session, gridStep());
    refresh();
    report(result);
}
juce::Component* PianoRoll::regionLane(int index) const
{
    return juce::isPositiveAndBelow(index, static_cast<int>(regionContent.size())) ? regionContent[(size_t) index].get() : nullptr;
}
automationLane::Frame PianoRoll::regionLaneFrame(int index) const
{
    return juce::isPositiveAndBelow(index, static_cast<int>(regionContent.size())) ? regionContent[(size_t) index]->context().frame : automationLane::Frame {};
}
juce::Rectangle<int> PianoRoll::regionLaneBounds(int index) const
{
    return juce::isPositiveAndBelow(index, static_cast<int>(regionContent.size())) ? regionContent[(size_t) index]->getBounds() : juce::Rectangle<int>();
}
void PianoRoll::focusControllerLane(int index)
{
    leaveArticulations();
    if (focusedRegion >= 0) { focusedRegion = -1; repaintAll(); }
    const auto next = juce::jlimit(-1, static_cast<int>(lanes.size()) - 1, index);
    if (next == focusedLane) return;
    focusedLane = next;
    if (laneHeaders) laneHeaders->repaint();
    for (auto& lane : laneContent) lane->repaint();
}
void PianoRoll::rebuildLanes()
{
    const auto current = session.controllerLanes(session.selectedPart());
    auto same = current.size() == lanes.size();
    for (size_t i = 0; same && i < lanes.size(); ++i) same = current[i].type == lanes[i].type;
    lanes = current;
    velocityLaneHeight = session.velocityLaneHeight (session.selectedPart());
    if (! same)
    {
        for (auto& lane : laneContent) removeChildComponent(lane.get());
        laneContent.clear();
        for (int i = 0; i < static_cast<int>(lanes.size()); ++i)
        {
            auto lane = std::make_unique<Controller>(*this, lanes[(size_t) i], i);
            addAndMakeVisible(*lane);
            laneContent.push_back(std::move(lane));
        }
        if (focusedLane >= static_cast<int>(lanes.size())) focusedLane = -1;
    }
    for (size_t i = 0; i < laneContent.size(); ++i)
    {
        laneContent[i]->laneIndex = static_cast<int>(i);
        laneContent[i]->lane = lanes[i];
        laneContent[i]->applyCursor();
    }
    // D61.2: the shown part's track's Region lanes, kept while the same so their editors keep the selection.
    regionTrack = session.selectedPart().isValid() ? session.selectedPart().getParent() : juce::ValueTree();
    std::vector<ProjectSession::AutomationLane> region;
    for (const auto& lane : session.automationLanes(regionTrack)) if (lane.region) region.push_back(lane);
    auto sameRegion = region.size() == regionLanes.size();
    for (size_t i = 0; sameRegion && i < region.size(); ++i) sameRegion = region[i].key == regionLanes[i].key && regionContent[i]->track == regionTrack;
    regionLanes = region;
    if (! sameRegion)
    {
        for (auto& lane : regionContent) removeChildComponent(lane.get());
        regionContent.clear();
        for (const auto& lane : regionLanes)
        {
            auto content = std::make_unique<RegionLane>(*this, regionTrack, lane.key);
            addAndMakeVisible(*content);
            regionContent.push_back(std::move(content));
        }
        if (focusedRegion >= static_cast<int>(regionLanes.size())) focusedRegion = -1;
    }
    for (size_t i = 0; i < regionContent.size(); ++i) { regionContent[i]->index = static_cast<int>(i); regionContent[i]->applyCursor(); }
    if (laneHeaders == nullptr)
    {
        laneHeaders = std::make_unique<LaneHeaders>(*this);
        addAndMakeVisible(*laneHeaders);
    }
    laneHeaders->toFront(false);
}
void PianoRoll::refresh()
{
    // D48: the session owns the zoom, so a reopened document brings its own.
    pixelsPerQuarter = session.viewZoom().rollPixelsPerQuarter;
    rowHeight = session.viewZoom().rollRowHeight;
    setPlayhead(session.positionInBeats());
    preview.clear();
    ghost.reset();
    partResizePreview.reset();
    partResizeTarget = {};
    partResizeStartInBeats = 0;
    gesture = Gesture::none;
    auto notes = session.notes();
    std::erase_if(selection, [&](const auto& id)
    {
        return std::none_of(notes.begin(), notes.end(), [&](const auto& note) { return note.identity == id; });
    });
    bandChords = session.chords();
    transposed = !session.transpositions().empty();
    rebuildRows();
    syncFoldButton();
    rebuildLanes();
    articulations->read();
    for (auto& lane : laneContent) { lane->readModel(); lane->repaint(); }
    if (laneHeaders) laneHeaders->repaint();
    if (partColumn) partColumn->repaint();
    resized();
    selectionChanged();
}
style::Icon PianoRoll::currentToolIcon() const
{
    switch (tool)
    {
        case Tool::draw: return style::Icon::draw;
        case Tool::paint: return style::Icon::paint;
        case Tool::erase: return style::Icon::erase;
        case Tool::cut: return style::Icon::scissors;
        case Tool::shape: return style::Icon::shape;
        case Tool::select: break;
    }
    return style::Icon::select;
}
void PianoRoll::applyToolCursor()
{
    if (canvas) canvas->setMouseCursor(style::toolCursor(currentToolIcon()));
    // Lane cursors follow the same armed tool.
    for (auto& lane : laneContent) lane->applyCursor();
    for (auto& lane : regionContent) lane->applyCursor();
}
void PianoRoll::setTool(Tool value)
{
    cancelGesture();
    tool = value;
    applyToolCursor();
    if (pointerInside) updateGhost(pointerInCanvas);
    selectionChanged();
}
bool PianoRoll::isEraseTarget(const juce::ValueTree& identity) const
{
    return std::find(eraseTargets.begin(), eraseTargets.end(), identity) != eraseTargets.end();
}
void PianoRoll::collectErase(const juce::MouseEvent& e, bool begin)
{
    if (begin)
    {
        eraseTargets.clear();
        gesture = Gesture::erase;
    }
    auto notes = session.notes();
    for (auto it = notes.rbegin(); it != notes.rend(); ++it)
        if (noteBounds(it->value).contains(e.position) && !isEraseTarget(it->identity))
            eraseTargets.push_back(it->identity);
    if (begin) selectionChanged();
    else repaintAll();
}
std::vector<juce::ValueTree> PianoRoll::cutTargetsAt(juce::Point<float> point) const
{
    const auto notes = session.notes();
    for (auto it = notes.rbegin(); it != notes.rend(); ++it)
        if (noteBounds(it->value).contains(point))
            return isSelected(it->identity) ? selection : std::vector<juce::ValueTree> { it->identity };
    return {};
}
double PianoRoll::cutBeatAt(float x, bool alt) const
{
    return alt || session.gridSetting().mode == grid::Mode::free ? std::round(x / pixelsPerQuarter * 960.0) / 960.0
                                                                  : quantise(x / pixelsPerQuarter, false);
}
void PianoRoll::beginCut(const juce::MouseEvent& e)
{
    clearGhost();
    cutTargets = cutTargetsAt(e.position);
    if (cutTargets.empty()) return;
    cutBeats = { cutBeatAt(e.position.x, e.mods.isAltDown()) };
    gesture = Gesture::cut;
    repaintAll();
}
void PianoRoll::extendCut(const juce::MouseEvent& e)
{
    const bool alt = e.mods.isAltDown();
    const auto beat = cutBeatAt(e.position.x, alt);
    const auto last = cutBeats.back();
    const auto add = [this](double value)
    {
        if (cutBeats.size() < 512 && std::none_of(cutBeats.begin(), cutBeats.end(), [&](double b) { return std::abs(b - value) < 1.0e-6; }))
            cutBeats.push_back(value);
    };
    if (alt || session.gridSetting().mode == grid::Mode::free) { if (std::abs(beat - last) * pixelsPerQuarter >= 4.0) add(beat); }
    else
    {
        // Every grid line between the last cut and the pointer, whichever way the stroke goes.
        const auto origin = session.editorOriginInBeats();
        const auto low = std::min(last, beat) + origin, high = std::max(last, beat) + origin;
        for (const auto line : session.gridLines(low, high, pixelsPerQuarter))
            if (line >= low - 1.0e-6 && line <= high + 1.0e-6) add(line - origin);
    }
    repaintAll();
}
void PianoRoll::paintCuts(juce::Graphics& g, const std::vector<juce::ValueTree>& targets, const std::vector<double>& beats) const
{
    g.setColour(palette::accent);
    for (const auto& note : session.notes())
        if (std::find(targets.begin(), targets.end(), note.identity) != targets.end())
        {
            const auto bounds = noteBounds(note.value);
            for (const auto beat : beats)
                if (beat > note.value.start + 1.0e-6 && beat < note.value.start + note.value.duration - 1.0e-6)
                {
                    const auto x = static_cast<float>(beat * pixelsPerQuarter);
                    g.drawLine(x, bounds.getY() - 2, x, bounds.getBottom() + 2, 1.5f);
                }
        }
}
void PianoRoll::splitAtPlayhead()
{
    auto targets = selection;
    if (targets.empty())
        for (const auto& note : session.notes()) targets.push_back(note.identity);
    const auto result = session.splitNotes(targets, { session.positionInBeats() - session.editorOriginInBeats() });
    refresh();
    report(result);
}
void PianoRoll::beginPaint(const juce::MouseEvent& e)
{
    clearGhost();
    const auto start = std::clamp(cellStart(e.position.x / pixelsPerQuarter, e.mods.isAltDown()),
                                  0.0, session.editorLengthInBeats() - 1.0 / 960.0);
    const int pitch = pitchNear(e.position.y);
    const auto duration = proposedNoteLength();
    if (duration <= 0) return;
    anchor = { start, duration, pitch, 80 };
    preview = { { {}, anchor } };
    down = e.position;
    selection.clear();
    // Remember the painted cell so a stroke repeats only once per grid step.
    paintCell = start;
    paintPitch = pitch;
    gesture = Gesture::paint;
    selectionChanged();
}
void PianoRoll::extendPaint(const juce::MouseEvent& e)
{
    if (gesture != Gesture::paint) return;
    const auto duration = proposedNoteLength();
    if (duration <= 0) return;
    const auto cell = cellStart(e.position.x / pixelsPerQuarter, e.mods.isAltDown());
    const auto start = std::clamp(paintStepStart(anchor.start, cell, duration),
                                  0.0, session.editorLengthInBeats() - 1.0 / 960.0);
    // After a chord was shaped, the roots keep the pitch they had where the modifier was let go.
    const int pitch = juce::jlimit(0, 127, pitchNear(e.position.y) - paintPitchShift);
    if (start == paintCell && pitch == paintPitch) return;
    if (preview.size() >= 512) return;
    // Going back over the stroke must not stack a second note on one already painted.
    if (std::any_of(preview.begin(), preview.end(), [&](const auto& n) { return n.value.start == start && n.value.pitch == pitch; }))
        return;
    paintCell = start;
    paintPitch = pitch;
    preview.push_back({ {}, { start, duration, pitch, 80 } });
    selectionChanged();
}
void PianoRoll::leaveArticulations() { if (articulations) { articulations->focused = false; articulations->repaint(); } }
void PianoRoll::focusEditor() { leaveArticulations(); if (isShowing()) canvas->grabKeyboardFocus(); }
void PianoRoll::setKeyboardHelp(const juce::String& text) { canvas->setDescription(text); }
double PianoRoll::quantise(double value, bool bypass, grid::Rounding rounding) const
{
    if (bypass) return value;
    const auto partStart = session.editorOriginInBeats();
    return session.snapToGrid(value + partStart, pixelsPerQuarter, rounding) - partStart;
}
double PianoRoll::cellStart(double value, bool bypass) const
{
    if (bypass || session.gridSetting().mode == grid::Mode::free) return std::floor(value * 960.0) / 960.0;
    return quantise(value, false, grid::Rounding::down);
}
int PianoRoll::gridValue() const { return session.gridValue(session.editorOriginInBeats(), pixelsPerQuarter); }
double PianoRoll::gridStep() const { return session.gridStep(session.editorOriginInBeats(), pixelsPerQuarter); }
int PianoRoll::gridValueInView() const { return session.gridValue(session.editorOriginInBeats(), pixelsPerQuarter); }
double PianoRoll::snapDown(double beat) const { return session.snapToGrid(beat, pixelsPerQuarter, grid::Rounding::down); }
void PianoRoll::setStepCursor(std::optional<double> length)
{
    if (stepCursor == length) return;
    stepCursor = length;
    repaint();
}
double PianoRoll::activeOffsetInBeats() const { return session.selectedPartStartInBeats() - session.editorOriginInBeats(); }
double PianoRoll::partEndInBeats() const
{
    const auto offset = activeOffsetInBeats();
    if (partResizePreview) return offset + *partResizePreview;
    auto end = offset + session.lengthInBeats();
    if (preview.empty()) return end;
    // D46: only the active part's notes (and new ones, which go into it) push its end.
    const auto active = session.selectedPart();
    for (const auto& note : visibleNotes())
        if (!note.identity.isValid() || session.partOfNote(note.identity) == active)
            end = std::max(end, note.value.start + note.value.duration);
    return end + displayShiftInBeats();
}
void PianoRoll::beginPartResize(float rulerX)
{
    cancelGesture();
    const auto length = session.lengthInBeats();
    if (length <= 0 || !session.selectedPart().isValid()) return;
    partResizeTarget = session.selectedPart();
    partResizeOriginalLength = length;
    partResizeStartInBeats = session.selectedPartStartInBeats();
    partResizeDownX = rulerX;
    partResizePreview = length;
    repaintAll();
}
void PianoRoll::updatePartResize(float rulerX, bool alt)
{
    if (!partResizePreview) return;
    const auto delta = (rulerX - partResizeDownX) / pixelsPerQuarter;
    auto length = partResizeOriginalLength + delta;
    length = quantise(activeOffsetInBeats() + length, alt) - activeOffsetInBeats();
    const auto minimum = gridStep() > 0 ? gridStep() : 1.0 / 960.0;
    const auto maximum = std::max(minimum, 1000000.0 - partResizeStartInBeats);
    const auto next = std::clamp(length, minimum, maximum);
    if (std::abs(next - *partResizePreview) < 1.0e-9) return;
    partResizePreview = next;
    resized();
    repaintAll();
}
void PianoRoll::commitPartResize()
{
    if (!partResizePreview) return;
    const auto target = partResizeTarget;
    const auto length = *partResizePreview;
    partResizePreview.reset();
    partResizeTarget = {};
    const auto result = target.isValid()
        ? session.resizePart(target, length)
        : juce::Result::fail("No part selected.");
    report(result);
    refresh();
}
void PianoRoll::cancelPartResize()
{
    if (!partResizePreview) return;
    partResizePreview.reset();
    partResizeTarget = {};
    partResizeStartInBeats = 0;
    resized();
    repaintAll();
}
void PianoRoll::setGrid(grid::Setting setting)
{
    session.setGridSetting(setting);
    if (onGridChanged) onGridChanged();
    if (setting.mode == grid::Mode::fixed)
    {
        noteLength = gridStep();
        drawLastLength.reset();
        if (onProposedLengthChanged) onProposedLengthChanged(noteLength);
    }
    if (pointerInside) updateGhost(pointerInCanvas);
    repaintAll();
}
void PianoRoll::setNoteLength(double beats)
{
    if (!std::isfinite(beats) || beats <= 0) return;
    noteLength = beats;
    drawLastLength.reset();
    if (onProposedLengthChanged) onProposedLengthChanged(noteLength);
    if (pointerInside) updateGhost(pointerInCanvas);
}
void PianoRoll::resetProposedNoteLength()
{
    drawLastLength.reset();
    if (pointerInside) updateGhost(pointerInCanvas);
}
void PianoRoll::rememberDrawLength(double beats)
{
    if (!std::isfinite(beats) || beats <= 0) return;
    drawLastLength = beats;
    if (pointerInside) updateGhost(pointerInCanvas);
}
void PianoRoll::clearGhost()
{
    if (!ghost) return;
    ghost.reset();
    if (canvas) canvas->repaint();
}
void PianoRoll::updateGhost(juce::Point<float> canvasPoint)
{
    std::optional<NoteValue> next;
    const auto insideNoteArea = canvasPoint.x >= 0.0f && canvasPoint.y >= 0.0f
                             && canvasPoint.y < (float) (rowCount() * rowHeight);
    if (pointerInside && insideNoteArea && gesture == Gesture::none
        && (tool == Tool::draw || tool == Tool::paint))
    {
        const auto start = std::clamp(cellStart(canvasPoint.x / pixelsPerQuarter, pointerAlt),
                                      0.0, std::max(0.0, session.editorLengthInBeats() - 1.0 / 960.0));
        const auto pitch = pitchNear(canvasPoint.y);
        // A click over a committed note selects or moves it, so no insertion is being proposed there.
        bool overNote = false;
        for (const auto& note : session.notes())
            if (noteBounds(note.value).contains(canvasPoint)) { overNote = true; break; }
        const auto duration = proposedNoteLength();
        if (!overNote && duration > 0)
            next = NoteValue { start, duration, pitch, 80 };
    }
    if (tool == Tool::cut && canvas) canvas->repaint();
    if (next != ghost)
    {
        ghost = next;
        if (canvas) canvas->repaint();
    }
}
void PianoRoll::beginDraw(const juce::MouseEvent& e)
{
    clearGhost();
    const auto start = std::clamp(cellStart(e.position.x / pixelsPerQuarter, e.mods.isAltDown()),
                                  0.0, session.editorLengthInBeats() - 1.0 / 960.0);
    anchor = { start, proposedNoteLength(),
               pitchNear(e.position.y), 80 };
    preview = { { {}, anchor } };
    down = e.position;
    selection.clear();
    gesture = Gesture::draw;
    selectionChanged();
}
void PianoRoll::report(const juce::Result& result)
{
    if (result.failed() && onStatus) onStatus(result.getErrorMessage());
    if (result.wasOk() && onEdited) onEdited();
}
void PianoRoll::commitGesture()
{
    auto result = juce::Result::ok();
    bool edited = false;
    std::optional<double> drawInsertedLength;
    if (gesture == Gesture::erase)
    {
        const auto targets = eraseTargets;
        eraseTargets.clear();
        if (!targets.empty())
        {
            result = session.deleteNotes(targets);
            edited = result.wasOk();
            if (edited)
            {
                std::erase_if(selection, [&](const auto& id)
                { return std::find(targets.begin(), targets.end(), id) != targets.end(); });
            }
        }
    }
    else if (gesture == Gesture::cut)
    {
        const auto targets = cutTargets;
        const auto beats = cutBeats;
        cutTargets.clear();
        cutBeats.clear();
        if (!targets.empty() && !beats.empty())
        {
            result = session.splitNotes(targets, beats);
            edited = result.wasOk();
        }
    }
    else if ((gesture == Gesture::paint || gesture == Gesture::draw) && !built.empty())
    {
        // D06.3 follow-up: the drawn or painted chords, strummed or not, in one step.
        result = session.addNotes(built, selection, gesture == Gesture::draw ? "Draw chord" : "Paint chords");
        edited = result.wasOk();
    }
    else if (gesture == Gesture::paint && !preview.empty())
    {
        std::vector<NoteValue> values;
        for (const auto& note : preview) values.push_back(note.value);
        result = session.addNotes(values, selection);
        edited = result.wasOk();
    }
    else if (gesture == Gesture::draw && !preview.empty())
    {
        result = session.addNotes({preview.front().value}, selection);
        edited = result.wasOk();
        if (edited) drawInsertedLength = preview.front().value.duration;
    }
    else if (gesture == Gesture::build)
    {
        // D06.3: the ghosts become notes in one step; the chord stays selected for a strum.
        if (!built.empty())
        {
            std::vector<juce::ValueTree> added;
            result = session.addNotes(built, added, "Build chord");
            edited = result.wasOk();
            if (edited) selection.insert(selection.end(), added.begin(), added.end());
        }
    }
    else if (gesture == Gesture::strum)
    {
        if (!preview.empty())
        {
            result = session.editNotes(preview, "Strum chord");
            edited = result.wasOk();
        }
    }
    else if (!preview.empty() && gesture != Gesture::marquee)
    {
        result = session.editNotes(preview);
        edited = result.wasOk();
    }
    cancelGesture();
    // Only Draw's last inserted note defines the next Draw proposal; Paint always uses Durata.
    if (drawInsertedLength) rememberDrawLength(*drawInsertedLength);
    if (edited || result.failed()) report(result);
}
void PianoRoll::cancelGesture()
{
    cancelPartResize();
    if (ruler) ruler->cancelLocator();
    if (articulations) articulations->cancel();
    const bool active = gesture != Gesture::none || !preview.empty();
    const bool building = !built.empty();
    preview.clear(); starting.clear(); marquee = {}; eraseTargets.clear(); cutTargets.clear(); cutBeats.clear(); gesture = Gesture::none;
    built.clear(); builtSource.clear(); buildSteps = 0;
    drawSteps = 0; drawStrum = 0; drawStrumUp = true; strumRefX.reset(); paintPitchShift = 0; drawModifierHeld = false;
    if (building && canvas) canvas->repaint();
    clearGhost();
    if (active) selectionChanged();
}
void PianoRoll::setZoom(double quarter, int row, juce::Point<int> view)
{
    clearGhost();
    auto zoom = session.viewZoom();
    zoom.rollPixelsPerQuarter = quarter;
    zoom.rollRowHeight = row;
    session.setViewZoom(zoom);
    pixelsPerQuarter = session.viewZoom().rollPixelsPerQuarter;
    rowHeight = session.viewZoom().rollRowHeight;
    resized();
    viewport->setViewPosition(view);
    if (session.gridSetting().mode == grid::Mode::automatic && onGridChanged) onGridChanged();
    repaintAll();
    if (onViewChanged) onViewChanged();
}
void PianoRoll::zoom(double factor, std::optional<int> anchorX)
{
    const auto anchor = anchorX.value_or(0);
    const auto beat = (viewport->getViewPositionX() + anchor) / pixelsPerQuarter;
    const auto quarter = std::clamp(pixelsPerQuarter * factor, ProjectSession::ViewZoom::minRoll, ProjectSession::ViewZoom::maxRoll);
    setZoom(quarter, rowHeight, { juce::roundToInt(beat * quarter) - anchor, viewport->getViewPositionY() });
}
void PianoRoll::zoomRows(bool in, std::optional<int> anchorY)
{
    // Every step moves at least one pixel; the pitch at the centre (or under the pointer) stays put.
    const auto row = std::clamp(in ? std::max(rowHeight + 1, juce::roundToInt(rowHeight * 1.25))
                                   : std::min(rowHeight - 1, juce::roundToInt(rowHeight / 1.25)),
                                ProjectSession::ViewZoom::minRow, ProjectSession::ViewZoom::maxRow);
    if (row == rowHeight) return;
    const auto anchor = anchorY.value_or(viewport->getMaximumVisibleHeight() / 2);
    const auto pitchY = static_cast<double>(viewport->getViewPositionY() + anchor) / rowHeight;
    setZoom(pixelsPerQuarter, row, { viewport->getViewPositionX(), std::max(0, juce::roundToInt(pitchY * row) - anchor) });
}
bool PianoRoll::fitActive(bool width) const { return fitCommand == (width ? 1 : 2) && fitState() == afterFit; }
PianoRoll::Fit PianoRoll::fitState() const
{
    return { pixelsPerQuarter, rowHeight, viewport->getViewPosition(), viewport->getMaximumVisibleWidth(), viewport->getMaximumVisibleHeight() };
}
bool PianoRoll::restoreFit(bool width)
{
    if (!fitActive(width)) return false;
    fitCommand = 0;
    setZoom(beforeFit.quarter, beforeFit.row, beforeFit.view);
    return true;
}
void PianoRoll::fitWidth()
{
    if (restoreFit(true)) return;
    const auto width = viewport->getMaximumVisibleWidth();
    if (width <= 0 || !(displayLengthInBeats() > 0)) return;
    const auto before = fitState();
    setZoom(width / displayLengthInBeats(), rowHeight, { 0, viewport->getViewPositionY() });
    fitCommand = 1;
    beforeFit = before;
    afterFit = fitState();
    if (onViewChanged) onViewChanged();
}
void PianoRoll::fitHeight()
{
    if (restoreFit(false)) return;
    auto notes = selectedNotes();
    if (notes.empty()) notes = visibleNotes();
    if (notes.empty()) return;
    const auto [low, high] = std::minmax_element(notes.begin(), notes.end(),
        [](const auto& a, const auto& b) { return a.value.pitch < b.value.pitch; });
    const auto span = rowOf(low->value.pitch) - rowOf(high->value.pitch) + 1;
    const auto height = viewport->getMaximumVisibleHeight();
    // A range too narrow to fill the area even at the largest row height leaves the view alone.
    if (height <= 0 || height / span > ProjectSession::ViewZoom::maxRow) return;
    const auto before = fitState();
    const auto row = std::max(ProjectSession::ViewZoom::minRow, height / span);
    // Centre the range: the spare pixels split above and below it.
    const auto top = rowOf(high->value.pitch) * row - (height - span * row) / 2;
    setZoom(pixelsPerQuarter, row, { viewport->getViewPositionX(), std::max(0, top) });
    fitCommand = 2;
    beforeFit = before;
    afterFit = fitState();
    if (onViewChanged) onViewChanged();
}
void PianoRoll::selectAll()
{
    cancelGesture(); selection.clear();
    for (const auto& note : session.notes()) selection.push_back(note.identity);
    selectionChanged();
}
void PianoRoll::deleteSelection()
{
    cancelGesture();
    const auto result = session.deleteNotes(selection);
    if (result.wasOk()) selection.clear();
    refresh(); report(result);
}
void PianoRoll::duplicateSelection()
{
    cancelGesture();
    auto notes = selectedNotes();
    if (notes.empty()) return;
    double first = session.editorLengthInBeats(), last = 0;
    for (const auto& note : notes) { first = std::min(first, note.value.start); last = std::max(last, note.value.start + note.value.duration); }
    std::vector<NoteValue> values;
    for (const auto& note : notes) { auto value = note.value; value.start += last - first; values.push_back(value); }
    std::vector<juce::ValueTree> added;
    const auto result = session.addNotes(values, added);
    if (result.wasOk()) selection = std::move(added);
    refresh(); report(result);
}
void PianoRoll::addNote()
{
    const auto length = proposedNoteLength();
    if (length <= 0) return;
    const auto start = std::clamp(quantise(viewport->getViewPositionX() / pixelsPerQuarter),
                                  0.0, std::max(0.0, session.editorLengthInBeats() - 1.0 / 960.0));
    report(session.addNotes({{ start, length, 60, 80 }}, selection));
    refresh();
}
bool PianoRoll::handleKey(const juce::KeyPress& key)
{
    const auto code = key.getKeyCode();
    if (onCommandKey && onCommandKey(key)) return true;
    if (onUserKey) onUserKey();
    if (code == juce::KeyPress::escapeKey) { cancelGesture(); return true; }
    if (!onCommandKey && code == juce::KeyPress::F6Key) { if (onFocusInspector) onFocusInspector(); return true; }
    if (!onCommandKey && key.getModifiers().isCommandDown())
    {
        if (code == 'A') { selectAll(); return true; }
        if (code == 'D') { duplicateSelection(); return true; }
        return false;
    }
    if (!onCommandKey && (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)) { deleteSelection(); return true; }
    if (code == juce::KeyPress::tabKey)
    {
        auto notes = session.notes();
        if (notes.empty()) return false;
        std::stable_sort(notes.begin(), notes.end(), [](const auto& a, const auto& b)
        { return a.value.start == b.value.start ? a.value.pitch < b.value.pitch : a.value.start < b.value.start; });
        auto it = std::find_if(notes.begin(), notes.end(), [&](const auto& n) { return isSelected(n.identity); });
        int index = it == notes.end() ? (key.getModifiers().isShiftDown() ? 0 : -1) : static_cast<int>(it - notes.begin());
        index = (index + (key.getModifiers().isShiftDown() ? -1 : 1) + static_cast<int>(notes.size())) % static_cast<int>(notes.size());
        selection = { notes[static_cast<size_t>(index)].identity };
        const auto bounds = noteBounds(notes[static_cast<size_t>(index)].value);
        viewport->setViewPosition(std::max(0, static_cast<int>(bounds.getX()) - 40),
                                  std::max(0, static_cast<int>(bounds.getY()) - viewport->getHeight() / 2));
        selectionChanged();
        return true;
    }
    if (!onCommandKey && code == 'N') { addNote(); return true; }
    auto notes = selectedNotes();
    if (notes.empty()) return false;
    // D39: Auto nudges by the remembered note length, never by the zoom-dependent grid.
    const auto automatic = session.gridSetting().mode == grid::Mode::automatic;
    const double step = key.getModifiers().isShiftDown() ? 4
                      : automatic ? proposedNoteLength() : (gridStep() > 0 ? gridStep() : 0.25);
    const int pitchStep = key.getModifiers().isShiftDown() ? 12 : 1;
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
        notes = movedNotes(notes, session.editorLengthInBeats(), code == juce::KeyPress::leftKey ? -step : step, 0,
                           session.editorOriginInBeats());
    else if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
        notes = movedNotes(notes, session.editorLengthInBeats(), 0, code == juce::KeyPress::upKey ? pitchStep : -pitchStep,
                           session.editorOriginInBeats());
    else return false;
    report(session.editNotes(notes));
    refresh(); return true;
}
void PianoRoll::partsChanged()
{
    if (onPartsChanged) onPartsChanged();
    else refresh();
}
int PianoRoll::partColumnWidth() const
{
    // D66 addition: editing a take, the column names it even for a single part.
    return !partColumnHidden && (session.selectedParts().size() > 1 || session.editedTake()) ? partColumnPreferred : 0;
}
int PianoRoll::leftWidth() const { return partColumnWidth() + keyWidth; }
bool PianoRoll::isPartColumnShown() const { return partColumnWidth() > 0; }
void PianoRoll::togglePartColumn()
{
    partColumnHidden = !partColumnHidden;
    resized();
    repaintAll();
}
void PianoRoll::activatePart(const juce::ValueTree& part)
{
    cancelGesture();
    if (!session.setActivePart(part)) return;
    partColumnTarget = part;
    partsChanged();
}
void PianoRoll::stepActivePart(int direction)
{
    std::vector<juce::ValueTree> shown;
    for (const auto& part : session.selectedParts())
        if (session.partVisibility(part) == ProjectSession::PartVisibility::shown) shown.push_back(part);
    if (shown.size() < 2) return;
    const auto at = std::find(shown.begin(), shown.end(), session.selectedPart()) - shown.begin();
    const auto count = static_cast<long>(shown.size());
    activatePart(shown[(size_t) (((at + direction) % count + count) % count)]);
}
void PianoRoll::cyclePartVisibility()
{
    auto target = partColumnTarget;
    if (!session.isPartSelected(target)) target = session.selectedPart();
    if (!target.isValid()) return;
    using V = ProjectSession::PartVisibility;
    const auto current = session.partVisibility(target);
    const auto next = current == V::shown ? V::ghost : current == V::ghost ? V::hidden : V::shown;
    cancelGesture();
    const auto result = session.setPartVisibility(target, next);
    if (result.failed() && onStatus) onStatus(result.getErrorMessage());
    partsChanged();
}
void PianoRoll::showParts(bool onlyActive)
{
    cancelGesture();
    const auto active = session.selectedPart();
    for (const auto& part : session.selectedParts())
        session.setPartVisibility(part, onlyActive && part != active ? ProjectSession::PartVisibility::ghost
                                                                    : ProjectSession::PartVisibility::shown);
    partsChanged();
}
}

// ---- D06.3: harmony in the piano roll -------------------------------------------------------------

namespace composer
{
juce::String PianoRoll::harmonyReadout() const
{
    std::vector<int> pitches;
    double at = playheadBeat;
    if (const auto chosen = selectedNotes(); !chosen.empty())
    {
        at = chosen.front().value.start;
        for (const auto& note : chosen) { pitches.push_back(note.value.pitch); at = std::min(at, note.value.start); }
    }
    else
        for (const auto& note : session.notes())
            if (isActivePartNote(note.identity) && playheadBeat >= note.value.start - chord::epsilon
                && playheadBeat < note.value.start + note.value.duration - chord::epsilon)
                pitches.push_back(note.value.pitch);
    const auto found = chord::recognise(pitches);
    if (!found) return {};
    const auto scale = session.scaleAt(session.editorOriginInBeats() + at);
    auto text = chord::name(*found, scale);
    if (const auto numeral = chord::numeral(*found, scale); numeral.isNotEmpty()) text << juce::String::fromUTF8(" · ") << numeral;
    return text;
}

bool PianoRoll::chordModifier(const juce::ModifierKeys& mods) const
{
    return mods.isLeftButtonDown() && (session.chordGesturesUseCommand() ? mods.isCommandDown() : mods.isCtrlDown());
}

void PianoRoll::popupNoteMenu(const juce::MouseEvent& e)
{
    // The event is the note grid's own, the frame noteBounds draws in.
    const auto notes = session.notes();
    for (auto it = notes.rbegin(); it != notes.rend(); ++it)
    {
        if (!noteBounds(it->value).contains(e.position)) continue;
        if (!isSelected(it->identity))
        {
            if (const auto part = session.partOfNote(it->identity); part.isValid() && part != session.selectedPart()) activatePart(part);
            selection = { it->identity };
            primaryNote = it->identity;
            selectionChanged();
        }
        break;
    }
    if (!selection.empty() && onNoteMenu) onNoteMenu(e.getScreenPosition());
}
bool PianoRoll::beginChordGesture(const juce::MouseEvent& e)
{
    if (tool == Tool::erase || tool == Tool::cut) return false;
    const auto notes = session.notes();
    auto pressed = notes.rend();
    for (auto it = notes.rbegin(); it != notes.rend(); ++it)
        if (noteBounds(it->value).contains(e.position)) { pressed = it; break; }
    if (pressed == notes.rend()) return false;
    cancelGesture();
    // New notes go into the active part: a note of another open part makes it active first.
    if (const auto part = session.partOfNote(pressed->identity); part.isValid() && part != session.selectedPart())
    {
        const auto kept = selection;
        activatePart(part);
        selection = kept;
    }
    down = e.position;
    anchor = pressed->value;
    const auto inActivePart = [this](std::vector<NoteEdit> list)
    {
        std::erase_if(list, [this](const NoteEdit& n) { return !isActivePartNote(n.identity); });
        return list;
    };
    if (e.mods.isAltDown())
    {
        // A strum acts on the selected chord when the pressed note belongs to it, else on the notes
        // of the active part that start with the pressed note.
        std::vector<NoteEdit> chordNotes;
        if (isSelected(pressed->identity) && selection.size() >= 2) chordNotes = inActivePart(selectedNotes());
        else
            for (const auto& note : notes)
                if (isActivePartNote(note.identity) && std::abs(note.value.start - anchor.start) < chord::epsilon) chordNotes.push_back(note);
        if (chordNotes.size() < 2)
        {
            if (onStatus) onStatus("A strum needs a chord: two or more notes.");
            return true;
        }
        selection.clear();
        strumAnchor = chordNotes.front().value.start;
        for (const auto& note : chordNotes) { selection.push_back(note.identity); strumAnchor = std::min(strumAnchor, note.value.start); }
        primaryNote = pressed->identity;
        starting = chordNotes;
        gesture = Gesture::strum;
        selectionChanged();
        return true;
    }
    if (!isSelected(pressed->identity)) selection = { pressed->identity };
    primaryNote = pressed->identity;
    starting = inActivePart(selectedNotes());
    gesture = Gesture::build;
    selectionChanged();
    return true;
}

void PianoRoll::updateBuild(const juce::MouseEvent& e)
{
    ladderRoot = anchor;
    buildChromatic = e.mods.isShiftDown();
    const auto origin = session.editorOriginInBeats();
    const auto pointer = e.position.y < 0 ? 127 : pitchNear(e.position.y);
    buildSteps = chord::stepsReaching(anchor.pitch, pointer, session.scaleAt(origin + anchor.start), buildChromatic);
    built.clear();
    builtSource.clear();
    const auto existing = session.notes();
    for (const auto& source : starting)
        for (const auto pitch : chord::stackTones(source.value.pitch, buildSteps, session.scaleAt(origin + source.value.start), buildChromatic))
        {
            const auto same = [&](const NoteValue& v) { return v.pitch == pitch && std::abs(v.start - source.value.start) < chord::epsilon; };
            if (std::any_of(existing.begin(), existing.end(), [&](const NoteEdit& n) { return same(n.value); })
                || std::any_of(built.begin(), built.end(), same))
                continue;
            built.push_back({ source.value.start, source.value.duration, pitch, source.value.velocity });
            builtSource.push_back(source.value.pitch);
        }
    if (onReadout) onReadout(buildLadder());
    canvas->repaint();
}

juce::String PianoRoll::buildLadder() const
{
    if (gesture != Gesture::build && gesture != Gesture::draw && gesture != Gesture::paint) return {};
    if (buildSteps <= 0) return {};
    const auto scale = session.scaleAt(session.editorOriginInBeats() + ladderRoot.start);
    const auto tones = chord::stackTones(ladderRoot.pitch, buildSteps, scale, buildChromatic);
    if (tones.empty()) return {};
    std::vector<int> all { ladderRoot.pitch };
    all.insert(all.end(), tones.begin(), tones.end());
    juce::String text = buildChromatic ? chord::intervalName(tones.back() - ladderRoot.pitch) : chord::stepName(static_cast<int>(tones.size()));
    if (const auto found = chord::recognise(all))
    {
        text << juce::String::fromUTF8(" · ") << chord::name(*found, scale);
        if (const auto numeral = chord::numeral(*found, scale); numeral.isNotEmpty()) text << juce::String::fromUTF8(" · ") << numeral;
    }
    return text;
}

void PianoRoll::updateStrum(const juce::MouseEvent& e)
{
    if (starting.size() < 2) return;
    const auto dx = (e.position.x - down.x) / pixelsPerQuarter;
    const auto offset = std::abs(dx) / static_cast<double>(starting.size() - 1);
    std::vector<chord::StrumNote> notes;
    for (const auto& note : starting) notes.push_back({ note.value.start, note.value.start + note.value.duration, note.value.pitch });
    const auto starts = chord::strumStarts(notes, strumAnchor, offset, dx >= 0, 1.0 / 960.0);
    preview = starting;
    for (size_t i = 0; i < preview.size(); ++i)
    {
        preview[i].value.start = starts[i];
        preview[i].value.duration = notes[i].end - starts[i];
    }
    const auto origin = session.editorOriginInBeats();
    const auto ms = (session.secondsAtBeat(origin + strumAnchor + offset) - session.secondsAtBeat(origin + strumAnchor)) * 1000.0;
    if (onReadout) onReadout(juce::String(dx >= 0 ? "Up-strum: " : "Down-strum: ") + juce::String(juce::roundToInt(ms)) + " ms per note");
    selectionChanged();
}

void PianoRoll::paintBuild(juce::Graphics& g) const
{
    if (gesture != Gesture::build && built.empty()) return;
    g.setFont(style::font(10.0f));
    for (size_t i = 0; i < built.size(); ++i)
    {
        const auto bounds = noteBounds(built[i]).reduced(0.5f, 1.0f);
        if (built[i].pitch == builtSource[i])
        {
            // A drawn root: the stroke's own transient note (track colour, white outline).
            g.setColour(partTrackColour());
            g.fillRoundedRectangle(bounds, 2.0f);
            g.setColour(style::colours::capLight);
            g.drawRoundedRectangle(bounds.reduced(0.75f), 2.0f, 1.5f);
            continue;
        }
        g.setColour(palette::accent);
        g.drawRoundedRectangle(bounds, 2.0f, 1.0f);
        g.drawText(chord::intervalName(built[i].pitch - builtSource[i]) + juce::String::fromUTF8(" · ") + style::pitchName(built[i].pitch),
                   juce::Rectangle<float>(bounds.getRight() + 6, bounds.getY() - 2, 90, bounds.getHeight() + 4),
                   juce::Justification::centredLeft, false);
    }
    // The ladder: each diatonic step with its chord, the one reached lit; chromatic, the interval reached.
    const auto scale = session.scaleAt(session.editorOriginInBeats() + ladderRoot.start);
    std::vector<juce::String> rows;
    int lit = -1;
    if (buildChromatic) { rows.push_back(buildLadder().isEmpty() ? juce::String("Drag up") : buildLadder()); lit = buildSteps > 0 ? 0 : -1; }
    else
        for (int step = 1; step <= chord::maximumDiatonicSteps; ++step)
        {
            const auto tones = chord::stackTones(ladderRoot.pitch, step, scale, false);
            if ((int) tones.size() < step) break;
            std::vector<int> all { ladderRoot.pitch };
            all.insert(all.end(), tones.begin(), tones.end());
            juce::String text = chord::stepName(step);
            if (const auto found = chord::recognise(all))
            {
                text << juce::String::fromUTF8(" · ") << chord::name(*found, scale);
                if (const auto numeral = chord::numeral(*found, scale); step == buildSteps && numeral.isNotEmpty())
                    text << juce::String::fromUTF8(" · ") << numeral;
            }
            rows.push_back(text);
            if (step == buildSteps) lit = step - 1;
        }
    const auto view = viewport->getViewArea();
    auto box = juce::Rectangle<int>(view.getRight() - 222, view.getY() + 10, 210, 16 + (int) rows.size() * 20);
    g.setColour(palette::background.withAlpha(0.9f));
    g.fillRoundedRectangle(box.toFloat(), 2.0f);
    g.setColour(palette::secondary);
    g.drawText(buildChromatic ? juce::String::fromUTF8("DRAG UP · semitones") : juce::String::fromUTF8("DRAG UP · thirds in ") + chord::scaleName(scale),
               box.removeFromTop(16).reduced(6, 0), juce::Justification::centredLeft, true);
    g.setFont(style::font(11.0f));
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        auto row = box.removeFromTop(20).reduced(4, 1);
        if (i == lit) { g.setColour(palette::content); g.fillRoundedRectangle(row.toFloat(), 2.0f); }
        g.setColour(i == lit ? palette::text : palette::secondary);
        g.drawText(rows[(size_t) i], row.reduced(4, 0), juce::Justification::centredLeft, true);
    }
}
}

namespace composer
{
void PianoRoll::syncFoldButton()
{
    static const char* names[] { "Off", "Scale", "Used" };
    foldButton.setButtonText(juce::String("Fold: ") + names[static_cast<int>(session.chordRollView().fold)] + juce::String::fromUTF8(" \xe2\x96\xbe"));
}
}

namespace composer
{
// D06.3 follow-up: Draw and Paint shape chords on their own notes. ⌃ (the setting's modifier) dragged
// up stacks steps on the drawn note (⇧ by semitone), ⌃⌥ dragged sideways strums; let go and Paint
// carries the same chord along the stroke, Draw lengthens it.
void PianoRoll::updateDrawnChord(const juce::MouseEvent& e)
{
    if (preview.empty()) return;
    drawModifierHeld = true;
    const auto& root = gesture == Gesture::draw ? preview.front().value : preview.back().value;
    ladderRoot = root;
    const auto origin = session.editorOriginInBeats();
    if (e.mods.isAltDown())
    {
        if (!strumRefX) strumRefX = e.position.x;
        const auto dx = (e.position.x - *strumRefX) / pixelsPerQuarter;
        drawStrumUp = dx >= 0;
        drawStrum = drawSteps > 0 ? std::abs(dx) / drawSteps : 0.0;
        const auto ms = (session.secondsAtBeat(origin + root.start + drawStrum) - session.secondsAtBeat(origin + root.start)) * 1000.0;
        if (onReadout) onReadout(juce::String(drawStrumUp ? "Up-strum: " : "Down-strum: ") + juce::String(juce::roundToInt(ms)) + " ms per note");
    }
    else
    {
        strumRefX.reset();
        buildChromatic = e.mods.isShiftDown();
        const auto pointer = e.position.y < 0 ? 127 : pitchNear(e.position.y);
        drawSteps = chord::stepsReaching(root.pitch, pointer, session.scaleAt(origin + root.start), buildChromatic);
    }
    buildSteps = drawSteps;
    refreshDrawnChords();
    if (!e.mods.isAltDown() && onReadout) onReadout(buildLadder());
}

void PianoRoll::leaveDrawnChordModifier(const juce::MouseEvent& e)
{
    if (!drawModifierHeld) return;
    drawModifierHeld = false;
    strumRefX.reset();
    // Paint goes on from the last root's pitch, wherever the pointer stands after shaping the chord.
    if (gesture == Gesture::paint && !preview.empty()) paintPitchShift = pitchNear(e.position.y) - preview.back().value.pitch;
}

void PianoRoll::refreshDrawnChords()
{
    built.clear();
    builtSource.clear();
    if ((gesture != Gesture::draw && gesture != Gesture::paint) || drawSteps <= 0) { if (canvas) canvas->repaint(); return; }
    const auto origin = session.editorOriginInBeats();
    for (const auto& note : preview)
    {
        const auto& root = note.value;
        std::vector<chord::StrumNote> chordNotes { { root.start, root.start + root.duration, root.pitch } };
        for (const auto pitch : chord::stackTones(root.pitch, drawSteps, session.scaleAt(origin + root.start), buildChromatic))
            chordNotes.push_back({ root.start, root.start + root.duration, pitch });
        auto starts = chord::strumStarts(chordNotes, root.start, drawStrum, drawStrumUp, 1.0 / 960.0);
        for (size_t i = 0; i < chordNotes.size(); ++i)
        {
            built.push_back({ starts[i], chordNotes[i].end - starts[i], chordNotes[i].pitch, root.velocity });
            builtSource.push_back(root.pitch);
        }
    }
    if (canvas) canvas->repaint();
}
}
