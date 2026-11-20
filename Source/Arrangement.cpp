#include "Arrangement.h"
#include "TrackCreationMenu.h"
#include "ColourPicker.h"
#include "GridControls.h"
#include "MenuAnchor.h"
#include "Playhead.h"
#include "NotePreview.h"
#include "InlineNotes.h"
#include "VelocityEntry.h"
#include "TempoLane.h"
#include "MarkerLanes.h"
#include "ChordLane.h"
#include "TransposeLane.h"
#include "ChordWriteDialog.h"
#include "ArrangementLane.h"
#include "TimelineRows.h"
#include "LocatorBand.h"
#include "PinnedMacros.h"
#include "AutomationLane.h"
#include "AutomationControls.h"
#include "PresetList.h"
#include "PluginList.h"
#include "AudioFileList.h"
#include "AudioImportViews.h"
#include "AudioProcessViews.h"
#include "AudioMedia.h"
#include "WaveformDrawing.h"
#include "MonitorButtonState.h"
#include "TrackFilter.h"
#include <charconv>
#include <iterator>
#include <optional>
#include <unordered_map>

namespace composer
{
namespace
{
juce::KeyPress partShortcut(int action)
{
    switch (action)
    {
        case 1: return juce::KeyPress('C', juce::ModifierKeys::commandModifier, 0);
        case 2: return juce::KeyPress(juce::KeyPress::returnKey);
        case 3: return juce::KeyPress('D', juce::ModifierKeys::commandModifier, 0);
        case 4: return juce::KeyPress(juce::KeyPress::backspaceKey);
        case 5: return juce::KeyPress('V', juce::ModifierKeys::commandModifier, 0);
        case 6: return juce::KeyPress(juce::KeyPress::F2Key, juce::ModifierKeys::shiftModifier, 0);
        default: return {};
    }
}
}
struct Arrangement::Timeline : juce::Component, juce::Timer, juce::DragAndDropTarget, juce::FileDragAndDropTarget, juce::TooltipClient
{
    explicit Timeline(Arrangement& a)
        : lane(a.session, a.session.viewZoom().arrangementPixelsPerBeat, rulerBase),
          markers(a.session, a.session.viewZoom().arrangementPixelsPerBeat),
          chords(a.session, a.session.viewZoom().arrangementPixelsPerBeat),
          transposition(a.session, a.session.viewZoom().arrangementPixelsPerBeat),
          blocks(a.session, a.session.viewZoom().arrangementPixelsPerBeat), scale(a.session.viewZoom().arrangementPixelsPerBeat), owner(a)
    {
        setTitle("MIDI arrangement");
        setWantsKeyboardFocus(true);
        startTimerHz(25);
        setDescription("Select, Draw, Paint and Erase tools. Draw creates one part per click; Paint continues the run of parts while dragging; Erase removes every part the pointer crosses in one undoable step. Drag a track lower edge to resize; Escape cancels. Track Height presets and Increase/Decrease Track Height commands are keyboard-accessible via Commands and Keyboard. Click or drag the ruler to move the playhead; playback continues from the new position. Double-click a track name to edit inline; Enter commits, Escape cancels, Tab/Shift-Tab edits the next/previous track. Double-click empty track-column space to add a track. Shift-click headers to select a range; Delete removes selected tracks. Click a part for Copy, Rename Part, Open in Piano Roll, Duplicate and Delete shortcuts shown in its context menu. Rename Part edits the part name over its label; Enter commits, Escape cancels. Paste inserts on the selected track at the playhead.");
        addAndMakeVisible(divider);
        addAndMakeVisible(lane);
        lane.paintRuler = [this](juce::Graphics& g) { paintRuler(g); };
        lane.onLayout = [this] { updateHeight(); };
        lane.onChanged = [this] { if (owner.onChanged) owner.onChanged(); };
        lane.onError = [this](juce::String text) { if (owner.onError) owner.onError(text); };
        lane.onCommandKey = [this](const juce::KeyPress& key) { return owner.onCommandKey && owner.onCommandKey(key, false); };
        lane.commandShortcut = [this](int id) { return owner.commandShortcut ? owner.commandShortcut(id) : juce::String(); };
        addAndMakeVisible(markers);
        addChildComponent(blocks);
        blocks.onChanged = [this] { if (owner.onChanged) owner.onChanged(); };
        blocks.onError = [this](juce::String text) { if (owner.onError) owner.onError(text); };
        blocks.onCommand = [this](int id) { if (owner.onCommand) owner.onCommand(id); };
        blocks.onCommandKey = [this](const juce::KeyPress& key) { return owner.onCommandKey && owner.onCommandKey(key, false); };
        blocks.commandShortcut = [this](int id) { return owner.commandShortcut ? owner.commandShortcut(id) : juce::String(); };
        blocks.onReveal = [this](double start, double)
        {
            const auto x = xOfBeatExact(start);
            const int viewX = owner.viewport.getViewPositionX();
            if (x < viewX + labelWidth || x + 80 > viewX + owner.viewport.getMaximumVisibleWidth())
                owner.layoutAxis(x + axisOffset - labelWidth - 24);
        };
        blocks.onChooseColour = [this](const juce::String& what, juce::Colour initial, std::function<void(juce::Colour)> apply)
        { owner.chooseColour(what, initial, std::move(apply)); };
        // D06.1: the chord lane follows the marker lanes in the sticky header.
        addAndMakeVisible(chords);
        chords.onLayout = [this] { updateHeight(); };
        chords.onChanged = [this] { if (owner.onChanged) owner.onChanged(); };
        chords.onError = [this](juce::String text) { if (owner.onError) owner.onError(text); };
        chords.onCommandKey = [this](const juce::KeyPress& key) { return owner.onCommandKey && owner.onCommandKey(key, false); };
        chords.commandShortcut = [this](int id) { return owner.commandShortcut ? owner.commandShortcut(id) : juce::String(); };
        chords.onCommand = [this](int id) { if (owner.onCommand) owner.onCommand(id); };
        chords.onPreview = [this] { repaint(); };
        // D78: the Transpose lane follows the chord lane.
        addAndMakeVisible(transposition);
        transposition.onLayout = [this] { updateHeight(); };
        transposition.onChanged = [this] { chords.repaint(); repaint(); if (owner.onChanged) owner.onChanged(); };
        transposition.onError = [this](juce::String text) { if (owner.onError) owner.onError(text); };
        transposition.onCommandKey = [this](const juce::KeyPress& key) { return owner.onCommandKey && owner.onCommandKey(key, false); };
        transposition.commandShortcut = [this](int id) { return owner.commandShortcut ? owner.commandShortcut(id) : juce::String(); };
        transposition.onCommand = [this](int id) { if (owner.onCommand) owner.onCommand(id); };
        markers.onLayout = [this] { updateHeight(); };
        markers.onChanged = [this] { if (owner.onChanged) owner.onChanged(); };
        markers.onError = [this](juce::String text) { if (owner.onError) owner.onError(text); };
        markers.onCommandKey = [this](const juce::KeyPress& key) { return owner.onCommandKey && owner.onCommandKey(key, false); };
        markers.commandShortcut = [this](int id) { return owner.commandShortcut ? owner.commandShortcut(id) : juce::String(); };
        markers.onCommand = [this](int id) { if (owner.onCommand) owner.onCommand(id); };
        markers.onPreview = [this] { repaint(); };
        markers.onChooseColour = [this](const juce::String& what, juce::Colour initial, std::function<void(juce::Colour)> apply)
        { owner.chooseColour(what, initial, std::move(apply)); };
        // D101: the track band: search first, then the "+" creation menu.
        addAndMakeVisible(band);
        search.setTitle("Find track by name");
        search.onTextChange = [this] { applySearch(); };
        search.onEscape = [this] { grabKeyboardFocus(); };
        addAndMakeVisible(search);
        addButton.setTitle("Add track");
        addButton.setRestColour(style::colours::create);
        addButton.setWantsKeyboardFocus(false);
        addButton.onClick = [this] { owner.showAddTrackMenu(); };
        addAndMakeVisible(addButton);
        addChildComponent(nameEditor);
        addChildComponent(partNameEditor);
        addChildComponent(velocityField);
        velocityField.onCommit = [this](int value) { applyVelocityEntry(value); };
        velocityField.onClose = [this] { if (isShowing()) grabKeyboardFocus(); };
    }
    ~Timeline() override { abortStatePaint(); }
    struct RouteButton : juce::TextButton
    {
        explicit RouteButton(const juce::String& text) : juce::TextButton(text) {}
        void paintButton(juce::Graphics& g, bool over, bool down) override
        {
            getLookAndFeel().drawButtonBackground(g, *this, palette::field, over, down);
            g.setColour(isEnabled() ? palette::text : palette::disabled);
            g.setFont(11.0f);
            g.drawText(getButtonText(), getLocalBounds().reduced(4, 0), juce::Justification::centredLeft, true);
        }
    };
    struct Controls : juce::Component
    {
        struct StateButton : style::MuteSoloButton
        {
            StateButton(Controls& c, bool s) : style::MuteSoloButton(s), controls(c), solo(s)
            {
                onClick = [this] { controls.timeline.toggleState(controls.target, solo); };
            }
            void mouseDown(const juce::MouseEvent& e) override
            {
                if (!e.mods.isLeftButtonDown() || e.mods.isPopupMenu()) return;
                if (isShowing()) grabKeyboardFocus();
                controls.timeline.beginStatePaint(controls.target, solo, e.getEventRelativeTo(&controls.timeline).position);
                beginDragAutoRepeat(50);
            }
            void mouseDrag(const juce::MouseEvent& e) override
            { controls.timeline.dragStatePaint(e.getEventRelativeTo(&controls.timeline)); }
            void mouseUp(const juce::MouseEvent&) override { controls.timeline.endStatePaint(); }
            bool keyPressed(const juce::KeyPress& key) override
            {
                if (controls.timeline.paintingState)
                { controls.timeline.endStatePaint(); return true; }
                return juce::TextButton::keyPressed(key);
            }
            Controls& controls;
            bool solo;
        };

        // D55: post-fader stereo meter at the header's right edge; a clip latches until clicked.
        struct HeaderMeter : juce::Component, juce::SettableTooltipClient
        {
            static constexpr int width = 9;
            ProjectSession::MeterBallistics ballistics;
            bool clipped = false;
            void update(const ProjectSession::MeterReading& reading)
            {
                const auto before = std::tuple(ballistics.peakL, ballistics.peakR, ballistics.holdL, ballistics.holdR, clipped);
                ballistics.update(reading);
                clipped = clipped || reading.clipped;
                if (before != std::tuple(ballistics.peakL, ballistics.peakR, ballistics.holdL, ballistics.holdR, clipped)) repaint();
            }
            void paint(juce::Graphics& g) override
            {
                // No frame: the two bars stand on the header's own background.
                const auto bar = getLocalBounds().toFloat().reduced(1.0f).withWidth(3.0f);
                style::paintLevelMeter(g, bar, style::LevelMeterState { ballistics.peakL, ballistics.holdL, clipped });
                style::paintLevelMeter(g, bar.withX(5.0f), style::LevelMeterState { ballistics.peakR, ballistics.holdR, clipped });
            }
            void mouseDown(const juce::MouseEvent&) override { clipped = false; repaint(); }
        };
        HeaderMeter meter;
        Controls(Timeline& t, juce::ValueTree identity) : timeline(t), target(identity)
        {
            setInterceptsMouseClicks(false, true);
            addAndMakeVisible(meter);
            // D59.2: the macro-lane chip, left of the M/S block on tracks with pinned macros.
            addChildComponent(macrosToggle);
            macrosToggle.setClickingTogglesState(false);
            macrosToggle.onClick = [this] { run(command::showPinnedMacros); };
            // D61: the automation chip shows or hides the lanes; without lanes it opens the picker.
            addAndMakeVisible(automationToggle);
            automationToggle.setClickingTogglesState(false);
            automationToggle.onClick = [this]
            {
                auto& session = timeline.owner.session;
                if (session.automationLanes(target).empty()) timeline.owner.showAutomationPicker(target, &automationToggle);
                else run(command::automationShowLanes);
            };
            // D66: "T n" after A n shows or hides the take lanes; absent below two takes.
            addChildComponent(takesToggle);
            takesToggle.setClickingTogglesState(false);
            takesToggle.onClick = [this] { run(command::takeLanes); };
            // D62: the mode chip after A n; it opens the mode menu.
            addChildComponent(modeChip);
            modeChip.onClick = [this] { if (timeline.owner.onAutomationModeMenu) timeline.owner.onAutomationModeMenu(target, modeChip); };
            meter.setTitle("Track level");
            meter.setTooltip("Post-fader level. Click to clear the clip indicator.");
            for (auto* button : std::initializer_list<juce::Button*> {&mute, &solo, &freeze, &power, &arm, &monitor, &notes, &input, &output, &fx, &mono})
            {
                addAndMakeVisible(button);
                button->setWantsKeyboardFocus(true);
                button->setMouseClickGrabsKeyboardFocus(true);
            }
            // Hybrid tracks keep input/output/instrument slots. FX returns and buses
            // expose their sends, audio-effect inserts and bus destination instead.
            // D81: the clicked track, or every selected track when it is one of them.
            freeze.onClick = [this] { run(command::toggleFreeze); };
            power.onClick = [this] { run(command::toggleTrackEnabled); }; // D83: same targets as freeze
            arm.onClick = [this] { run(command::trackArm); };
            // D100: one monitor button per track: MIDI monitoring on a MIDI track, audio monitoring on an audio track.
            monitor.onClick = [this] { run(audio() ? command::trackAudioMonitor : command::monitor); };
            notes.onClick = [this] { run(command::inlineEditing); };
            // The route slots' menus open beside the slot itself, not beside the inspector's copy.
            input.onClick = [this] { const menuAnchor::ScopedAnchor at(input); run(hybrid() ? command::trackInput : command::trackSends); };
            output.onClick = [this] { const menuAnchor::ScopedAnchor at(output); run(hybrid() || isMaster() ? command::trackOutput : command::trackBusOutput); };
            fx.onClick = [this] { const menuAnchor::ScopedAnchor at(fx); run(midi() ? command::instruments : command::trackEffect); };
            // The master listens in mono from its own header row, exactly like mute sits there.
            mono.onClick = [this] { run(command::masterMono); };
        }
        void focusOfChildComponentChanged(juce::Component::FocusChangeType) override
        {
            if (hasKeyboardFocus(true)) timeline.partKeyboardTarget = false;
        }
        void run(int id)
        {
            if (timeline.owner.onTrackCommand) timeline.owner.onTrackCommand(id, target);
        }
        bool folderHeader = false;
        void setFolderHeader(bool value)
        {
            if (folderHeader == value) return;
            folderHeader = value;
            resized();
        }
        void resized() override
        {
            // The meter always owns a full-height column at the right edge; the controls sit left of it.
            meter.setBounds(getWidth() - HeaderMeter::width - 2, 2, HeaderMeter::width, std::max(4, getHeight() - 4));
            // UI10.5: every control on the name line, in the list's shared columns (kit layout).
            const bool masterRow = isMaster();
            const auto kind = Timeline::headerKind(role(), folderHeader);
            const auto layout = timeline.headerLayout(getWidth(), getHeight(), kind);
            const auto& s = timeline.owner.session;
            const auto place = [&](juce::Component& c, style::HeaderSlot slot, bool wanted = true)
            {
                const auto r = layout.slot(slot);
                c.setVisible(wanted && !r.isEmpty());
                // A hidden control keeps an intact 22 × 20 target, reached again by keyboard and the context menu.
                c.setBounds(r.isEmpty() ? juce::Rectangle<int>(0, 0, 22, 20) : r);
            };
            place(mute, style::HeaderSlot::mute);
            place(solo, style::HeaderSlot::solo, !masterRow);
            mono.setVisible(masterRow && !layout.mono.isEmpty());
            mono.setBounds(layout.mono);
            place(freeze, style::HeaderSlot::freeze, hybrid());
            place(power, style::HeaderSlot::power, !masterRow);
            place(arm, style::HeaderSlot::arm, hybrid());
            place(monitor, style::HeaderSlot::monitor, hybrid());
            place(notes, style::HeaderSlot::notes, midi());
            place(modeChip, style::HeaderSlot::mode, !folderHeader);
            place(automationToggle, style::HeaderSlot::automation);
            place(takesToggle, style::HeaderSlot::takes, midi() && s.trackTakeCount(target) >= 2);
            place(macrosToggle, style::HeaderSlot::macros, s.hasPinnedMacros(target));
            // Large rows: the route slots on the second line, from the name to the meter.
            const auto routes = layout.routes.withTrimmedLeft(6).withTrimmedRight(2);
            const bool showRoutes = !routes.isEmpty() && !folderHeader;
            const int count = masterRow ? 2 : 3;
            const int width = std::max(8, routes.getWidth() / count);
            input.setVisible(showRoutes && !masterRow);
            output.setVisible(showRoutes);
            fx.setVisible(showRoutes);
            if (masterRow)
            {
                output.setBounds(routes.getX(), routes.getY(), width - 2, 20);
                fx.setBounds(routes.getX() + width, routes.getY(), width - 2, 20);
            }
            else
            {
                input.setBounds(routes.getX(), routes.getY(), width - 2, 20);
                output.setBounds(routes.getX() + width, routes.getY(), width - 2, 20);
                fx.setBounds(routes.getX() + width * 2, routes.getY(), width - 2, 20);
            }
        }
        ProjectSession::TrackRole role() const { return timeline.owner.session.role(target); }
        bool hybrid() const { return trackRole::acceptsClips(role()); }
        bool midi() const { return trackKind::isMidi(target); }
        bool audio() const { return trackKind::isAudio(target); }
        bool isMaster() const { return role() == ProjectSession::TrackRole::master; }
        void refresh()
        {
            auto& s = timeline.owner.session;
            const bool masterRow = isMaster();
            resized();
            const auto name = s.trackName(target);
            const bool recording = s.recordingOn(target), armed = s.recordArmed(target);
            arm.setCapturing(recording);
            arm.setToggleState(armed || recording, juce::dontSendNotification);
            auto monitorState = juce::String();
            if (audio())
            {
                monitor.setToggleState(s.audioMonitoring(target), juce::dontSendNotification);
                monitor.setMonitorMark(style::TrackStateButton::MonitorMark::manual);
                monitorState = "Audio Monitoring: " + juce::String(s.audioMonitoring(target) ? "On" : "Off") + " | " + s.audioInputName(target);
            }
            else monitorState = showMonitorState(monitor, s, target);
            // A routing row (bus, FX return) never arms or monitors; set once, so an unchanged row repaints nothing.
            const bool clips = masterRow || midi() || audio();
            // D81: a frozen track neither arms nor monitors; D83: nor does a disabled one.
            const bool frozen = s.trackFrozen(target), disabled = s.trackDisabled(target);
            arm.setEnabled(clips && !s.isRecording() && !frozen && !disabled); monitor.setEnabled(clips && !s.isRecording() && !frozen && !disabled);
            input.setEnabled(!s.isRecording());
            // D83: a disabled row's chips are dimmed like its name; they stay usable.
            for (auto* chip : std::initializer_list<juce::Component*> { &modeChip, &automationToggle, &takesToggle, &macrosToggle })
                chip->setAlpha(disabled ? 0.45f : 1.0f);
            const auto hint = [&](juce::Button& b, int id, juce::String text)
            {
                b.setTitle(name + ": " + text);
                b.setTooltip(withShortcut(b.getTitle(), timeline.owner.commandShortcut ? timeline.owner.commandShortcut(id) : juce::String()));
            };
            if (s.hasPinnedMacros(target))
            {
                // Lit while the lane is open; the count is the number of pinned macros.
                const auto count = static_cast<int>(s.pinnedMacros(target).size());
                const bool shown = s.pinnedMacrosShown(target);
                macrosToggle.setButtonText(juce::String::fromUTF8("◆") + juce::String(count));
                macrosToggle.setToggleState(shown, juce::dontSendNotification);
                hint(macrosToggle, command::showPinnedMacros, juce::String(shown ? "Hide" : "Show") + " the macro lane ("
                     + juce::String(count) + (count == 1 ? " pinned macro)" : " pinned macros)"));
            }
            {
                // D61: "A n", n = parameters with a curve; lit while the lanes are open.
                const int automated = s.automatedParameterCount(target);
                const bool open = s.automationLanesShown(target) && !s.automationLanes(target).empty();
                automationToggle.setButtonText(automated > 0 ? "A " + juce::String(automated) : juce::String("A"));
                automationToggle.setToggleState(open, juce::dontSendNotification);
                hint(automationToggle, s.automationLanes(target).empty() ? command::automationAddParameter : command::automationShowLanes,
                     s.automationLanes(target).empty() ? juce::String("Add an automation lane")
                        : juce::String(open ? "Hide" : "Show") + " the automation lanes (" + juce::String(automated)
                          + (automated == 1 ? " parameter with a curve)" : " parameters with a curve)"));
            }
            if (const int takes = s.trackTakeCount(target); takes >= 2)
            {
                const bool open = s.takeLanesShown(target);
                takesToggle.setButtonText("T " + juce::String(takes));
                takesToggle.setToggleState(open, juce::dontSendNotification);
                hint(takesToggle, command::takeLanes, juce::String(open ? "Hide" : "Show") + " the take lanes (" + juce::String(takes) + " takes)");
            }
            modeChip.show(s.automationMode(target), s.automationWriting(target), s.automationRead(),
                          timeline.owner.commandShortcut ? timeline.owner.commandShortcut(command::automationModeCycle) : juce::String());
            modeChip.setTitle(name + ": " + modeChip.getTitle());
            mute.setToggleState(s.trackMuted(target), juce::dontSendNotification);
            solo.setToggleState(s.trackSoloed(target), juce::dontSendNotification);
            hint(mute, command::trackMute, s.trackMuted(target) ? "Mute on" : "Mute off");
            hint(solo, command::trackSolo, s.trackSoloed(target) ? "Solo on" : "Solo off");
            mute.setDescription("Toggle Track Mute. Hold and sweep the M column to apply the same state.");
            solo.setDescription("Toggle Track Solo. Solo is additive. Hold and sweep the S column to apply the same state.");
            if (hybrid())
            {
                const bool stale = frozen && s.freezeStale(target);
                const auto refusal = frozen ? juce::String() : s.freezeRefusal(target);
                freeze.setToggleState(frozen, juce::dontSendNotification);
                freeze.setStale(stale);
                freeze.setEnabled(frozen || refusal.isEmpty());
                hint(freeze, command::toggleFreeze, stale ? "Freeze is out of date" : frozen ? "Unfreeze track" : refusal.isEmpty() ? "Freeze track" : refusal);
                freeze.setDescription("Freeze or unfreeze the track. A frozen track plays one audio file and its plugins before the freeze point are unloaded.");
            }
            if (!masterRow)
            {
                // D83: lit while disabled by itself; a folder that disables it makes the button unavailable.
                const auto by = s.disablingFolder(target);
                const auto refusal = s.disableRefusal(target);
                power.setToggleState(disabled && by.isEmpty(), juce::dontSendNotification);
                power.setByFolder(by.isNotEmpty());
                power.setEnabled(refusal.isEmpty());
                hint(power, command::toggleTrackEnabled, by.isNotEmpty() ? "Disabled by folder " + s.folder(by).name
                     : refusal.isNotEmpty() ? refusal.trimCharactersAtEnd(".") : disabled ? "Enable track" : "Disable track");
                power.setDescription("Disable or enable the track. A disabled track is silent and its plugins are unloaded; its parts stay editable.");
            }
            hint(arm, command::trackArm, recording ? "Recording" : armed ? "Armed — disarm recording" : "Arm recording");
            hint(monitor, audio() ? command::trackAudioMonitor : command::monitor, monitorState);
            notes.setToggleState(s.inlineEditing(target), juce::dontSendNotification);
            hint(notes, command::inlineEditing, s.inlineEditing(target) ? "Inline note editing on" : "Inline note editing off");
            auto inputName = juce::String("None");
            const auto inputID = s.midiInputID(target);
            if (inputID.isNotEmpty())
            {
                inputName = "Unavailable input";
                for (const auto& d : s.midiInputs()) if (d.identifier == inputID) inputName = d.name;
            }
            const auto outputName = s.audioOutputName(target);
            // D100: In names the one input of the track's kind.
            const auto inputText = audio() ? s.audioInputName(target) : "MIDI " + inputName;
            input.setButtonText("In: " + inputText);
            output.setButtonText("Out: " + outputName);
            hint(input, command::trackInput, "Choose Track Input: " + inputText);
            hint(output, command::trackOutput, "Choose Track Output: " + outputName);
            if (masterRow)
            {
                // The master ends the path: inserts before its fader, hardware output after it.
                const auto effects = s.effectNames(target);
                fx.setButtonText(effects.isEmpty() ? juce::String("FX: none") : "FX: " + effects.joinIntoString(", "));
                hint(fx, command::trackEffect, "Master audio effects: "
                    + (effects.isEmpty() ? juce::String("none") : effects.joinIntoString(", ")));
                hint(output, command::trackOutput, "Master audio output: " + outputName);
                mono.setToggleState(s.masterMono(), juce::dontSendNotification);
                hint(mono, command::masterMono, s.masterMono() ? "Mono listening on" : "Mono listening off");
                mono.setDescription("Listen to the master in mono. The fold is applied after the fader and shown by the master meter.");
                return;
            }
            if (midi())
            {
                fx.setButtonText("Plugin: " + s.instrumentName(target));
                hint(fx, command::instruments, "Plugin slot: " + s.instrumentName(target)
                    + (s.midiOutputID(target).isNotEmpty() ? " | Legacy MIDI retained — choose VirtualExternal to migrate" : " | For hardware, choose VirtualExternal"));
            }
            else if (audio())
            {
                // D100: an audio track has no Plugin slot; its third field lists the inserts.
                const auto effects = s.effectNames(target);
                fx.setButtonText(effects.isEmpty() ? juce::String("FX: none") : "FX: " + effects.joinIntoString(", "));
                hint(fx, command::trackEffect, "Audio effects: " + (effects.isEmpty() ? juce::String("none") : effects.joinIntoString(", ")));
            }
            else
            {
                const auto channels = static_cast<int>(s.sends(target).size());
                const auto sends = juce::String("Sends: ") + (channels > 0 ? juce::String(channels) : "none");
                input.setButtonText(sends);
                hint(input, command::trackSends, sends + " into FX returns");
                const auto effects = s.effectNames(target);
                fx.setButtonText(effects.isEmpty() ? juce::String("FX: none") : "FX: " + effects.joinIntoString(", "));
                hint(fx, command::trackEffect, "Audio effects: " + (effects.isEmpty() ? juce::String("none") : effects.joinIntoString(", ")));
                hint(output, command::trackBusOutput, "Output: " + outputName);
            }
            // UI10 Fix 6: an audio track's lit monitor marks a missing input ("A!"); a MIDI track never monitors audio (D100).
            if (hybrid())
                monitor.setBadge(audio() && s.audioMonitoring(target) && s.audioInputName(target).startsWith("Unavailable:")
                                 ? juce::String("A!") : juce::String(), palette::danger);
        }
        Timeline& timeline;
        juce::ValueTree target;
        juce::TextButton macrosToggle, automationToggle, takesToggle;
        AutomationModeChip modeChip;
        StateButton mute {*this, false}, solo {*this, true};
        style::FreezeButton freeze; // D81
        style::DisableButton power; // D83
        style::TrackStateButton arm { style::TrackStateButton::Kind::record }, monitor { style::TrackStateButton::Kind::monitor },
            notes { style::TrackStateButton::Kind::notes };
        RouteButton input {"In"}, output {"Out"}, fx {"FX 1"};
        juce::TextButton mono {"MONO"};
    };
    struct NameEditor : juce::TextEditor
    {
        explicit NameEditor(Timeline& t) : timeline(t)
        {
            setTitle("Track name");
            setFont(juce::Font(juce::FontOptions(13.0f)));
            setMultiLine(false);
            setSelectAllWhenFocused(true);
            setIndents(3, 1);
            setBorder(juce::BorderSize<int>(1));
            setColour(backgroundColourId, palette::field);
            setColour(textColourId, palette::text);
            setColour(focusedOutlineColourId, palette::accent);
            setColour(highlightColourId, palette::content);
            setColour(highlightedTextColourId, juce::Colours::white);
            onTextChange = [this] { setDescription("Enter commits; Escape cancels; Tab edits next track; Shift-Tab edits previous track."); };
        }
        void focusLost(juce::Component::FocusChangeType cause) override
        {
            juce::TextEditor::focusLost(cause);
            // Commit synchronously: JUCE's deferred onFocusLost may arrive after Tab has opened the next row.
            if (isVisible()) timeline.finishRename();
        }
        bool keyPressed(const juce::KeyPress& key) override
        {
            if (key.getKeyCode() == juce::KeyPress::escapeKey) { timeline.closeRename(); return true; }
            if (key.getKeyCode() == juce::KeyPress::returnKey) { timeline.finishRename(); return true; }
            if (key.getKeyCode() == juce::KeyPress::tabKey)
            { timeline.finishRename(key.getModifiers().isShiftDown() ? -1 : 1); return true; }
            return juce::TextEditor::keyPressed(key);
        }
        Timeline& timeline;
    };
    NameEditor nameEditor {*this};
    juce::ValueTree renameTarget;
    juce::String folderRenameTarget;
    int renameTake = -1; // D66 addition: with renameTarget, the take lane being renamed
    int renameRow() const
    {
        if (folderRenameTarget.isNotEmpty()) return rowOfFolder(folderRenameTarget);
        if (renameTake >= 0)
        {
            for (int r = 0; r < static_cast<int>(rows.size()); ++r)
                if (const auto& row = rows[static_cast<size_t>(r)]; row.takeLane() && row.take == renameTake
                    && owner.session.trackIdentity(row.laneOf) == renameTarget)
                    return r;
            return -1;
        }
        for (int i = 0; i < owner.session.trackNames().size(); ++i)
            if (owner.session.trackIdentity(i) == renameTarget) return rowOfTrack(i);
        return -1;
    }
    void closeRename()
    {
        renameTarget = {};
        folderRenameTarget = {};
        renameTake = -1;
        const bool focused = nameEditor.hasKeyboardFocus(true);
        nameEditor.setVisible(false);
        if (focused && isShowing()) grabKeyboardFocus();
    }
    // The sticky header, the track band, the divider and an open name editor stay over the rows' controls, in this
    // order. A toFront that reorders repaints the child's whole bounds, so nothing moves while the order holds.
    void keepInFront()
    {
        std::vector<juce::Component*> front { &lane, &blocks, &markers, &chords, &transposition, &band, &search, &addButton, &divider };
        if (nameEditor.isVisible()) front.push_back(&nameEditor);
        if (partNameEditor.isVisible()) front.push_back(&partNameEditor);
        const int first = getNumChildComponents() - static_cast<int>(front.size());
        bool held = first >= 0;
        for (size_t i = 0; held && i < front.size(); ++i) held = getChildComponent(first + static_cast<int>(i)) == front[i];
        if (!held) for (auto* child : front) child->toFront(false);
    }
    void positionNameEditor()
    {
        if (!renameTarget.isValid() && folderRenameTarget.isEmpty()) return;
        const int row = renameRow();
        if (row < 0) { closeRename(); return; }
        if (renameTake >= 0)
        {
            // Over the lane header's name, clear of its ▾.
            const int indent = (rows[static_cast<size_t>(row)].depth + 1) * indentStep;
            const int laneTop = top(row) + automationLane::gutter, laneHeight = height(row) - automationLane::gutter;
            nameEditor.setBounds(owner.viewport.getViewPositionX() + indent + 6,
                                 laneHeight >= 34 ? laneTop + 3 : laneTop + (laneHeight - 18) / 2, labelWidth - indent - 40, 18);
            keepInFront();
            return;
        }
        const auto role = renameTarget.isValid() ? owner.session.role(renameTarget) : ProjectSession::TrackRole::hybrid;
        const int indent = rows[static_cast<size_t>(row)].depth * indentStep;
        nameEditor.setBounds(owner.viewport.getViewPositionX() + 4 + indent, top(row) + 1,
            headerNameWidth(labelWidth - indent, height(row), role, rows[static_cast<size_t>(row)].isFolder),
            std::min(22, height(row) - 2));
        keepInFront();
    }
    void beginRename(const juce::ValueTree& target)
    {
        if (owner.session.role(target) == ProjectSession::TrackRole::master) return;
        if (renameTarget == target && renameTake < 0 && nameEditor.isVisible()) return;
        if (renameTarget.isValid() && !finishRename()) return;
        folderRenameTarget.clear();
        renameTarget = target;
        renameTake = -1;
        const int row = renameRow();
        if (row < 0) { closeRename(); return; }
        cancel();
        partKeyboardTarget = false;
        const int viewY = owner.viewport.getViewPositionY();
        const int visibleHeight = owner.viewport.getMaximumVisibleHeight();
        if (top(row) < viewY + headerHeight()) owner.viewport.setViewPosition(owner.viewport.getViewPositionX(), top(row) - headerHeight());
        else if (top(row + 1) > viewY + visibleHeight)
            owner.viewport.setViewPosition(owner.viewport.getViewPositionX(), top(row + 1) - visibleHeight);
        nameEditor.setText(owner.session.trackName(target), false);
        nameEditor.setDescription("Enter commits; Escape cancels; Tab edits next track; Shift-Tab edits previous track.");
        nameEditor.setTooltip({});
        nameEditor.setVisible(true);
        positionNameEditor();
        if (isShowing()) nameEditor.grabKeyboardFocus();
        nameEditor.selectAll();
    }
    void beginTakeRename(const juce::ValueTree& track, int take)
    {
        if (renameTarget == track && renameTake == take && nameEditor.isVisible()) return;
        if ((renameTarget.isValid() || folderRenameTarget.isNotEmpty()) && !finishRename()) return;
        folderRenameTarget.clear();
        renameTarget = track;
        renameTake = take;
        const int row = renameRow();
        if (row < 0) { closeRename(); return; }
        cancel();
        partKeyboardTarget = false;
        const int viewY = owner.viewport.getViewPositionY();
        const int visibleHeight = owner.viewport.getMaximumVisibleHeight();
        if (top(row) < viewY + headerHeight()) owner.viewport.setViewPosition(owner.viewport.getViewPositionX(), top(row) - headerHeight());
        else if (top(row + 1) > viewY + visibleHeight)
            owner.viewport.setViewPosition(owner.viewport.getViewPositionX(), top(row + 1) - visibleHeight);
        nameEditor.setText(owner.session.takeLaneName(track, take), false);
        nameEditor.setDescription("Enter commits; Escape cancels; a blank name restores the default; Tab edits the next name; Shift-Tab edits the previous name.");
        nameEditor.setTooltip({});
        nameEditor.setVisible(true);
        positionNameEditor();
        if (isShowing()) nameEditor.grabKeyboardFocus();
        nameEditor.selectAll();
    }
    // Tab order through names: tracks and their open take lanes, in row order (folders and the master skipped).
    void renameAlong(int fromRow, int direction)
    {
        for (int r = fromRow + direction; r >= 0 && r < static_cast<int>(rows.size()); r += direction)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (row.takeLane()) { beginTakeRename(owner.session.trackIdentity(row.laneOf), row.take); return; }
            if (row.isFolder || row.track < 0 || row.laneOf >= 0) continue;
            const auto identity = owner.session.trackIdentity(row.track);
            if (owner.session.role(identity) == ProjectSession::TrackRole::master) continue;
            beginRename(identity);
            return;
        }
    }
    void beginFolderRename(const juce::String& id)
    {
        if (folderRenameTarget == id && nameEditor.isVisible()) return;
        if ((renameTarget.isValid() || folderRenameTarget.isNotEmpty()) && !finishRename()) return;
        if (owner.session.folder(id).id.isEmpty()) return;
        renameTarget = {};
        folderRenameTarget = id;
        const int row = renameRow();
        if (row < 0) { closeRename(); return; }
        cancel();
        partKeyboardTarget = false;
        nameEditor.setText(owner.session.folder(id).name, false);
        nameEditor.setDescription("Enter commits; Escape cancels; Tab edits the next track.");
        nameEditor.setTooltip({});
        nameEditor.setVisible(true);
        positionNameEditor();
        if (isShowing()) nameEditor.grabKeyboardFocus();
        nameEditor.selectAll();
    }
    bool finishRename(int direction = 0)
    {
        const int row = renameRow();
        if (row < 0) { closeRename(); return true; }
        if (folderRenameTarget.isNotEmpty())
        {
            const auto result = owner.session.renameFolder(folderRenameTarget, nameEditor.getText());
            if (result.failed()) { if (owner.onError) owner.onError(result.getErrorMessage()); return false; }
            closeRename();
            if (owner.onChanged) owner.onChanged();
            return true;
        }
        if (renameTake >= 0)
        {
            const auto result = owner.session.renameTakeLane(renameTarget, renameTake, nameEditor.getText());
            closeRename();
            owner.apply(result);
            owner.refresh();
            if (direction != 0) renameAlong(row, direction);
            return true;
        }
        const auto result = owner.session.renameTrack(renameTarget, nameEditor.getText());
        if (result.failed())
        {
            nameEditor.setDescription(result.getErrorMessage() + " Enter a non-blank track name.");
            nameEditor.setTooltip(nameEditor.getDescription());
            if (auto* handler = nameEditor.getAccessibilityHandler())
                handler->notifyAccessibilityEvent(juce::AccessibilityEvent::titleChanged);
            juce::Component::SafePointer<Timeline> safe(this);
            juce::MessageManager::callAsync([safe] { if (safe && safe->nameEditor.isVisible() && safe->isShowing()) safe->nameEditor.grabKeyboardFocus(); });
            if (owner.onError) owner.onError(nameEditor.getDescription());
            return false;
        }
        closeRename();
        owner.apply(result);
        if (direction != 0) renameAlong(row, direction);
        return true;
    }
    struct PartNameEditor : juce::TextEditor
    {
        explicit PartNameEditor(Timeline& t) : timeline(t)
        {
            setTitle("Part name");
            setFont(juce::Font(juce::FontOptions(11.0f)));
            setMultiLine(false);
            setSelectAllWhenFocused(true);
            setIndents(3, 0);
            setBorder(juce::BorderSize<int>(1));
            setColour(backgroundColourId, palette::field);
            setColour(textColourId, palette::text);
            setColour(focusedOutlineColourId, palette::accent);
            setColour(highlightColourId, palette::content);
            setColour(highlightedTextColourId, juce::Colours::white);
        }
        void focusLost(juce::Component::FocusChangeType cause) override
        {
            juce::TextEditor::focusLost(cause);
            // Commit synchronously so a focus change cannot leave an uncommitted edit behind.
            if (isVisible()) timeline.finishPartRename();
        }
        bool keyPressed(const juce::KeyPress& key) override
        {
            if (key.getKeyCode() == juce::KeyPress::escapeKey) { timeline.closePartRename(); return true; }
            if (key.getKeyCode() == juce::KeyPress::returnKey) { timeline.finishPartRename(); return true; }
            return juce::TextEditor::keyPressed(key);
        }
        Timeline& timeline;
    };
    PartNameEditor partNameEditor {*this};
    juce::ValueTree partRenameTarget;
    // By value: the session builds parts() on demand, so a pointer into it would dangle.
    std::optional<PartInfo> findPartInfo(const juce::ValueTree& identity) const
    {
        if (!identity.isValid()) return {};
        for (const auto& part : owner.session.parts())
            if (part.identity == identity) return part;
        return {};
    }
    void closePartRename()
    {
        partRenameTarget = {};
        const bool focused = partNameEditor.hasKeyboardFocus(true);
        partNameEditor.setVisible(false);
        if (focused && isShowing()) grabKeyboardFocus();
    }
    // The editor follows its part through scrolling, column or height changes; a removed
    // part closes it instead of retargeting the edit.
    void positionPartNameEditor()
    {
        if (!partRenameTarget.isValid()) return;
        const auto part = findPartInfo(partRenameTarget);
        if (!part) { closePartRename(); return; }
        const auto area = bounds(*part);
        partNameEditor.setBounds(juce::roundToInt(area.getX()) + 2, top(part->track) + 1,
            std::clamp(juce::roundToInt(area.getWidth()) - 4, 40, 220),
            std::min(20, height(part->track) - 2));
        keepInFront();
    }
    void beginPartRename(const juce::ValueTree& target)
    {
        if (partRenameTarget == target && partNameEditor.isVisible()) return;
        if (partNameEditor.isVisible() && !finishPartRename()) return;
        if (nameEditor.isVisible() && !finishRename()) return;
        const auto part = findPartInfo(target);
        partRenameTarget = target;
        if (!part) { closePartRename(); return; }
        cancel();
        partKeyboardTarget = true;
        // Scroll the part label into view without moving the fixed track column.
        const int viewX = owner.viewport.getViewPositionX();
        const auto startX = xOfBeatExact(part->start);
        const int visibleWidth = owner.viewport.getMaximumVisibleWidth();
        if (startX < viewX + labelWidth)
            owner.layoutAxis(startX + axisOffset - labelWidth);
        else if (startX + 224 > viewX + visibleWidth)
            owner.layoutAxis(startX + axisOffset + 224 - visibleWidth);
        partNameEditor.setText(owner.session.partName(target), false);
        partNameEditor.setDescription("Enter commits; Escape cancels. The track and other parts keep their names.");
        partNameEditor.setTooltip({});
        partNameEditor.setVisible(true);
        positionPartNameEditor();
        if (isShowing()) partNameEditor.grabKeyboardFocus();
        partNameEditor.selectAll();
    }
    bool finishPartRename()
    {
        if (!partRenameTarget.isValid()) { closePartRename(); return true; }
        if (!findPartInfo(partRenameTarget).has_value()) { closePartRename(); return true; }
        const auto result = owner.session.renamePart(partRenameTarget, partNameEditor.getText());
        if (result.failed())
        {
            partNameEditor.setDescription(result.getErrorMessage() + " Enter a non-blank part name.");
            partNameEditor.setTooltip(partNameEditor.getDescription());
            if (auto* handler = partNameEditor.getAccessibilityHandler())
                handler->notifyAccessibilityEvent(juce::AccessibilityEvent::titleChanged);
            juce::Component::SafePointer<Timeline> safe(this);
            juce::MessageManager::callAsync([safe]
                { if (safe && safe->partNameEditor.isVisible() && safe->isShowing()) safe->partNameEditor.grabKeyboardFocus(); });
            if (owner.onError) owner.onError(partNameEditor.getDescription());
            return false;
        }
        closePartRename();
        owner.apply(result);
        return true;
    }
    std::vector<std::unique_ptr<Controls>> controls;
    // D83: a visual folder row's disable button (a bus folder's row is its bus channel's controls).
    std::map<juce::String, std::unique_ptr<style::DisableButton>> folderPowers;
    void updateFolderPowers(bool contentChanged)
    {
        juce::StringArray shown;
        auto& s = owner.session;
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (!row.isFolder || row.track >= 0) continue;
            const auto id = row.folderID;
            shown.add(id);
            auto& button = folderPowers[id];
            const bool created = button == nullptr;
            if (created)
            {
                button = std::make_unique<style::DisableButton>();
                button->setWantsKeyboardFocus(true);
                button->onClick = [this, id] { owner.apply(owner.session.setTracksDisabled({}, { id }, !owner.session.folderDisabled(id))); };
                addAndMakeVisible(*button);
            }
            const int indent = row.depth * indentStep;
            // On the folder's name line (its top 22 pixels), as a track row's controls.
            const auto slot = headerLayout(labelWidth - indent, std::min(height(r), 22), style::HeaderRowKind::folder).slot(style::HeaderSlot::power);
            button->setVisible(!slot.isEmpty() && !underTopBlock(r));
            button->setBounds(slot.translated(owner.viewport.getViewPositionX() + indent, top(r)));
            if (!contentChanged && !created) continue;
            const auto by = s.folderDisablingParent(id);
            const bool off = s.folderDisabled(id);
            button->setToggleState(off && by.isEmpty(), juce::dontSendNotification);
            button->setByFolder(by.isNotEmpty());
            button->setEnabled(by.isEmpty() && !s.isRecording());
            const auto text = by.isNotEmpty() ? "Disabled by folder " + s.folder(by).name : off ? juce::String("Enable folder") : juce::String("Disable folder");
            button->setTitle(s.folder(id).name + ": " + text);
            button->setTooltip(withShortcut(button->getTitle(), owner.commandShortcut ? owner.commandShortcut(command::toggleTrackEnabled) : juce::String()));
        }
        for (auto it = folderPowers.begin(); it != folderPowers.end();)
            it = shown.contains(it->first) ? std::next(it) : folderPowers.erase(it);
    }
    // D55: header meters read their own client per track; hidden rows do not poll.
    void timerCallback() override
    {
        if (!isShowing()) return;
        for (auto& c : controls)
            if (c->isVisible())
            {
                c->meter.update(owner.session.trackMeter(c->target, 1));
                // D62: the chip's writing dot follows the pass.
                if (c->modeChip.isVisible() && c->modeChip.writing() != owner.session.automationWriting(c->target)) c->refresh();
            }
        updateAutomationValues();
        repaintWritingLanes();
        if (std::exchange(audioPreparing, false)) repaint(); // D71: the preparing bar follows the render
    }
    // UI10.5: the optional header columns any track of the list uses; every row keeps them, so the
    // controls line up from the first track to the master.
    style::HeaderColumns listColumns;
    void updateHeaderColumns()
    {
        auto& s = owner.session;
        style::HeaderColumns columns;
        // The master is always listed and its MONO spans the arm and monitor columns, so the list
        // keeps them even without a clip track; otherwise MONO would cover the mode chip.
        columns.arm = true;
        for (int i = 0; i < s.trackNames().size(); ++i)
        {
            const auto identity = s.trackIdentity(i);
            if (trackRole::acceptsClips(s.role(identity))) columns.notes = true;
            if (s.trackTakeCount(identity) >= 2) columns.takes = true;
            if (s.hasPinnedMacros(identity)) columns.macros = true;
        }
        listColumns = columns;
    }
    static style::HeaderRowKind headerKind(ProjectSession::TrackRole role, bool folder)
    {
        return folder ? style::HeaderRowKind::folder : role == ProjectSession::TrackRole::master ? style::HeaderRowKind::master
             : trackRole::acceptsClips(role) ? style::HeaderRowKind::track : style::HeaderRowKind::routing;
    }
    // The header's controls for a row of `width` (the controls' own width, meter included).
    style::HeaderControls headerLayout(int width, int height, style::HeaderRowKind kind) const
    {
        // UI10 Fix 6: the controls end 8 px left of the meter (meter width plus its 2 px inset).
        constexpr int meterReserve = Controls::HeaderMeter::width + 2 + 8;
        return style::layoutHeaderControls({ 0, 0, std::max(0, width - meterReserve), height }, 6, kind, listColumns,
                                           std::max(0, labelWidth - meterReserve));
    }
    int headerNameWidth(int width, int height, ProjectSession::TrackRole role, bool folder = false) const
    {
        return std::max(20, headerLayout(width, height, headerKind(role, folder)).nameRight - 6);
    }
    // `contentChanged` false (a scroll) only moves the sticky controls: what they show is read on the refreshes that
    // follow a change, and reading every header again on each scroll step cost a sixth of the step.
    void updateControls(bool contentChanged = true)
    {
        if (contentChanged) updateHeaderColumns();
        const int count = owner.session.trackNames().size();
        bool changed = static_cast<int>(controls.size()) != count;
        for (int i = 0; !changed && i < count; ++i) changed = controls[i]->target != owner.session.trackIdentity(i);
        if (changed)
        {
            abortStatePaint();
            controls.clear();
            for (int i = 0; i < count; ++i)
            {
                auto c = std::make_unique<Controls>(*this, owner.session.trackIdentity(i));
                addAndMakeVisible(*c);
                controls.push_back(std::move(c));
            }
        }
        for (int i = 0; i < count; ++i)
        {
            // A hidden (collapsed) channel keeps its state but shows no controls.
            const int row = rowOfTrack(i);
            controls[i]->setVisible(row >= 0 && !underTopBlock(row));
            if (row >= 0)
            {
                controls[i]->setFolderHeader(rows[static_cast<size_t>(row)].isFolder);
                const int indent = rows[static_cast<size_t>(row)].depth * indentStep;
                controls[i]->setBounds(owner.viewport.getViewPositionX() + indent, top(row), labelWidth - keybedWidthFor(i) - indent, height(row));
            }
            if (contentChanged || changed) controls[i]->refresh();
        }
        updateFolderPowers(contentChanged || changed);
        // D59.2: one grid of pinned macros in each open macro lane's header.
        juce::StringArray lanesShown;
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (!row.macroLane()) continue;
            const auto identity = owner.session.trackIdentity(row.laneOf);
            const auto id = identity[tracktion::IDs::id].toString();
            lanesShown.add(id);
            auto& grid = laneGrids[id];
            if (grid == nullptr)
            {
                grid = std::make_unique<PinnedMacroGrid>(owner.session);
                grid->onChanged = [this] { if (owner.onMacrosChanged) owner.onMacrosChanged(); };
                grid->onResult = [this](const juce::Result& result) { if (result.failed() && owner.onError) owner.onError(result.getErrorMessage()); };
                grid->commandShortcut = [this](int id) { return owner.commandShortcut ? owner.commandShortcut(id) : juce::String(); };
                addAndMakeVisible(*grid);
            }
            grid->show(identity);
            const int indent = row.depth * indentStep;
            grid->setBounds(owner.viewport.getViewPositionX() + indent + 6, top(r) + laneCaption, labelWidth - indent - 12, height(r) - laneCaption - 2);
            grid->setVisible(!underTopBlock(r));
        }
        for (auto it = laneGrids.begin(); it != laneGrids.end();)
            it = lanesShown.contains(it->first) ? std::next(it) : laneGrids.erase(it);
        updateAutomationControls();
        updateTakeControls();
        // D42: ruler and tempo row stay at the top of the visible area, above scrolled row controls.
        lane.setBounds(0, owner.viewport.getViewPositionY(), getWidth(), rulerHeight() + lane.laneHeight());
        lane.setView(labelWidth, owner.viewport.getViewPositionX(), axisOffset);
        // D45: the marker lanes sit under the tempo row in the same sticky header.
        markers.setBounds(0, lane.getBottom(), getWidth(), markers.totalHeight());
        markers.setView(labelWidth, owner.viewport.getViewPositionX(), axisOffset);
        chords.setBounds(0, markers.getBottom(), getWidth(), chords.totalHeight());
        chords.setVisible(chords.totalHeight() > 0);
        chords.setView(labelWidth, owner.viewport.getViewPositionX(), axisOffset);
        // D53: the arrangement track closes the sticky header.
        transposition.setBounds(0, chords.getBottom(), getWidth(), transposition.totalHeight());
        transposition.setVisible(transposition.totalHeight() > 0);
        transposition.setView(labelWidth, owner.viewport.getViewPositionX(), axisOffset);
        blocks.setBounds(0, transposition.getBottom(), getWidth(), blocks.totalHeight());
        blocks.setVisible(blocks.totalHeight() > 0);
        blocks.setView(labelWidth, owner.viewport.getViewPositionX(), axisOffset);
        // D101: the track band closes the sticky header: search, then "+", in the header column.
        {
            const int bandY = bodyTop() - style::trackBandHeight, viewX = owner.viewport.getViewPositionX();
            band.setBounds(viewX, bandY, owner.viewport.getMaximumVisibleWidth(), style::trackBandHeight);
            // The field's edge is the header column's edge (the rows' and the selection outline's), so its
            // glass lands on the names' inset; the "+" shares the global lanes' "+" column.
            // The field's raised body is 20 px (its bounds keep a 2-px shadow strip below): 8 px above the
            // body and 8 px below it, so the top and bottom margins mirror each other; the "+" centres on it.
            const int field = 22, y = bandY + (style::trackBandHeight - 20) / 2;
            addButton.setBounds(viewX + labelWidth - 24, y, 20, 20);
            search.setBounds(viewX, y, std::max(40, addButton.getX() - 6 - viewX), field);
        }
        divider.setBounds(owner.viewport.getViewPositionX() + labelWidth - 4, 0, 8, getHeight());
        if (const juce::Range<int> band(bodyTop() - style::trackBandHeight + 1, bodyTop()); band != divider.gap)
        { divider.gap = band; divider.repaint(); }
        positionNameEditor();
        positionPartNameEditor();
        keepInFront();
    }
    bool paintingState = false, paintSolo = false, paintValue = false, paintDirty = false;
    juce::Point<float> lastPaintPoint;
    void toggleState(const juce::ValueTree& target, bool solo)
    {
        endStatePaint();
        auto& s = owner.session;
        owner.apply(s.setTrackState({target}, solo, !(solo ? s.trackSoloed(target) : s.trackMuted(target))));
        updateControls();
    }
    // Painting applies to the model immediately but must not run the global
    // refresh: that refresh (Arrangement::refresh) cancels gestures. The outside
    // world is notified once, when the sweep ends.
    void applyPaintState(const std::vector<juce::ValueTree>& targets)
    {
        if (targets.empty()) return;
        const auto result = owner.session.setTrackState(targets, paintSolo, paintValue);
        if (result.failed())
        {
            if (owner.onError) owner.onError(result.getErrorMessage());
            return;
        }
        paintDirty = true;
        updateControls();
    }
    void beginStatePaint(const juce::ValueTree& target, bool solo, juce::Point<float> point)
    {
        if (nameEditor.isVisible() && !finishRename()) return;
        cancel();
        partKeyboardTarget = false;
        auto& s = owner.session;
        paintSolo = solo;
        paintValue = !(solo ? s.trackSoloed(target) : s.trackMuted(target));
        paintingState = true;
        paintDirty = false;
        s.beginTrackStateGesture(solo);
        lastPaintPoint = point;
        applyPaintState({target});
    }
    void endStatePaint()
    {
        if (!paintingState) return;
        paintingState = false;
        owner.session.endTrackStateGesture();
        if (!paintDirty) return;
        paintDirty = false;
        if (owner.onChanged) owner.onChanged();
    }
    // A structural or global refresh aborts the sweep without re-entering it.
    void abortStatePaint()
    {
        if (!paintingState) return;
        paintingState = false;
        paintDirty = false;
        owner.session.endTrackStateGesture();
    }
    static bool crosses(juce::Point<float> a, juce::Point<float> b, juce::Rectangle<float> r)
    {
        float lo = 0, hi = 1;
        const auto axis = [&](float start, float delta, float min, float max)
        {
            if (std::abs(delta) < 0.001f) return start >= min && start <= max;
            float x = (min - start) / delta, y = (max - start) / delta;
            if (x > y) std::swap(x, y);
            lo = std::max(lo, x); hi = std::min(hi, y);
            return lo <= hi;
        };
        return axis(a.x, b.x - a.x, r.getX(), r.getRight())
            && axis(a.y, b.y - a.y, r.getY(), r.getBottom());
    }
    void dragStatePaint(const juce::MouseEvent& e)
    {
        if (!paintingState) return;
        if (!e.mods.isLeftButtonDown()) { endStatePaint(); return; }
        const auto viewPoint = e.getEventRelativeTo(&owner.viewport).position;
        // Never scroll horizontally when painting the fixed header.
        if (viewPoint.x >= 0 && viewPoint.x < labelWidth)
            owner.viewport.autoScroll(labelWidth / 2, juce::roundToInt(viewPoint.y), 16, 12);
        const auto a = lastPaintPoint;
        const auto b = getLocalPoint(&owner.viewport, viewPoint);
        std::vector<juce::ValueTree> targets;
        for (auto& c : controls)
        {
            auto& button = paintSolo ? c->solo : c->mute;
            const auto rect = getLocalArea(&button, button.getLocalBounds()).toFloat();
            if (crosses(a, b, rect)) targets.push_back(c->target);
        }
        lastPaintPoint = b;
        if (!targets.empty()) applyPaintState(targets);
        updateControls();
    }
    static constexpr int rulerBase = 24;
    // D90: the timeline rows, then the locator band at the ruler's bottom.
    int rowsHeight() const { return timecode::rulerHeight(owner.session.rulerRows(), rulerBase); }
    int rulerHeight() const { return rowsHeight() + locator::bandHeight; }
    int labelWidth = 320; // UI10.5: the board's 320 px case, so the mode chip and A n keep their columns
    TempoLane lane; // built from the constructor argument: `owner` is declared later
    MarkerLanes markers;
    ChordLane chords;
    TransposeLane transposition;
    ArrangementLane blocks;
    // D48: the horizontal zoom in pixels per beat; the session owns it as document view state.
    double scale;
    void setScale(double pixelsPerBeat)
    {
        scale = pixelsPerBeat;
        lane.setScale(pixelsPerBeat);
        markers.setScale(pixelsPerBeat);
        chords.setScale(pixelsPerBeat);
        transposition.setScale(pixelsPerBeat);
        blocks.setScale(pixelsPerBeat);
    }
    // The sticky header: the ruler band, the tempo row and the marker lanes. Rows start under it in
    // content coordinates.
    // The sticky header: ruler, the global band (tempo, markers, arrangement) and the seam closing it.
    int headerHeight() const { return rulerHeight() + lane.laneHeight() + markers.totalHeight() + chords.totalHeight() + transposition.totalHeight() + blocks.totalHeight() + style::trackBandHeight; }
    // D101: the track band closes the global band. It is a child in front of the rows' controls, so a row scrolled
    // under it never shows through; it paints the band, its top rule and the filter's count.
    struct TrackBand : juce::Component
    {
        explicit TrackBand(Timeline& t) : timeline(t) {}
        void paint(juce::Graphics& g) override
        {
            g.fillAll(palette::background);
            g.setColour(palette::divider);
            g.fillRect(0, 0, getWidth(), 1);
            if (timeline.filter.isEmpty()) return;
            g.setColour(palette::secondary);
            g.setFont(style::font(style::metrics::small));
            g.drawText(timeline.filterCount(), timeline.labelWidth + 10, 0, 260, getHeight(), juce::Justification::centredLeft, true);
        }
        Timeline& timeline;
    };
    TrackBand band { *this };
    // D101: the track band's search field and "+" menu button; `filter` is its normalised text.
    style::SearchField search;
    style::ToolButton addButton { style::Icon::plus, "Add track" };
    juce::String filter;
    void applySearch()
    {
        const auto next = trackFilter::normalised(search.getText());
        if (next == filter) return;
        filter = next;
        owner.refresh();
    }
    int bodyTop() const { return owner.viewport.getViewPositionY() + headerHeight(); }
    struct ColumnDivider : juce::Component
    {
        explicit ColumnDivider(Timeline& t) : timeline(t)
        {
            setTitle("Resize track column");
            setDescription("Drag horizontally. Escape cancels. Widen/Narrow/Reset track column are available in Commands.");
            setWantsKeyboardFocus(true);
            setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
        }
        void mouseDown(const juce::MouseEvent& e) override
        {
            original = timeline.labelWidth; startX = e.getScreenX(); dragging = true;
            if (isShowing()) grabKeyboardFocus();
        }
        void mouseDrag(const juce::MouseEvent& e) override
        {
            if (dragging) timeline.owner.setTrackColumnWidth(original + e.getScreenX() - startX);
        }
        void mouseUp(const juce::MouseEvent&) override { dragging = false; }
        bool keyPressed(const juce::KeyPress& key) override
        {
            if (dragging)
            {
                if (key.getKeyCode() == juce::KeyPress::escapeKey)
                {
                    dragging = false; timeline.owner.setTrackColumnWidth(original);
                }
                return true;
            }
            if (key.getKeyCode() == juce::KeyPress::leftKey) { timeline.owner.setTrackColumnWidth(timeline.labelWidth - 24); return true; }
            if (key.getKeyCode() == juce::KeyPress::rightKey) { timeline.owner.setTrackColumnWidth(timeline.labelWidth + 24); return true; }
            return false;
        }
        void paint(juce::Graphics& g) override
        {
            g.setColour(hasKeyboardFocus(true) ? palette::accent : palette::divider);
            // D101: the track band is one open strip; the column line skips it.
            g.fillRect(getWidth() / 2, 0, 1, std::max(0, gap.getStart()));
            g.fillRect(getWidth() / 2, gap.getEnd(), 1, std::max(0, getHeight() - gap.getEnd()));
        }
        juce::Range<int> gap;
        Timeline& timeline;
        int original = 130, startX = 0;
        bool dragging = false;
    };
    ColumnDivider divider {*this};
    // Derived geometry only. Rows are channels and folder headers in presentation order;
    // membership, nesting, routing and undo history stay in the session.
    struct Row
    {
        bool isFolder = false;
        juce::String folderID;
        int track = -1;   // channel row, or the bus channel that stands for a bus folder
        int depth = 0;    // indent level from folder nesting
        bool pinned = false; // row belongs to the fixed bottom block (bus, FX, master)
        // D59.2: a macro lane under channel laneOf (track stays -1, so no part, note or track
        // gesture ever lands on it); its header holds that channel's pinned macros.
        int laneOf = -1;
        // D61: an automation lane (its parameter key and lane height) or the "+ Lane" gap under laneOf.
        juce::String automation;
        int automationHeight = 0;
        bool addLane = false;
        // D66: a take lane (its take index) under laneOf.
        int take = -1;
        bool takeLane() const { return take >= 0; }
        bool macroLane() const { return laneOf >= 0 && automation.isEmpty() && !addLane && take < 0; }
        bool automationLane() const { return laneOf >= 0 && automation.isNotEmpty(); }
        int owner() const { return track >= 0 ? track : laneOf; }
    };
    // D59.2: the lane's header grid of pinned macros, one per channel with an open lane.
    std::map<juce::String, std::unique_ptr<PinnedMacroGrid>> laneGrids;
    // D61: automation lanes. One header per open lane, one "+ Lane" button per gap, keyed by
    // channel ID (and parameter key); the editor holds the one gesture and the point selection.
    std::map<juce::String, std::unique_ptr<AutomationLaneHeader>> automationHeaders;
    // Review 2026-11-05: "+ Add lane" is flat secondary text, as in the piano roll's lane stack.
    struct AddLaneButton final : juce::Button
    {
        AddLaneButton() : juce::Button("+ Add lane") {}
        void paintButton(juce::Graphics& g, bool over, bool down) override
        {
            g.setColour(over || down ? palette::text : palette::secondary);
            g.setFont(10.0f);
            g.drawText(getButtonText(), getLocalBounds(), juce::Justification::centredLeft, false);
            if (style::showsFocusRing(*this)) { g.setColour(palette::accent); g.drawRect(getLocalBounds(), 1); }
        }
    };
    std::map<juce::String, std::unique_ptr<AddLaneButton>> addLaneButtons;
    // D66: a take lane's header (board "D66 · Takes"): recessed like an automation lane's, indented one step,
    // with the track stripe, "Take n" and where the comp plays it. A click plays the whole take; ▾ opens the
    // lane menu.
    struct TakeLaneHeader final : juce::Button
    {
        struct MenuButton final : juce::Button
        {
            MenuButton() : juce::Button("Take lane menu") {}
            void paintButton(juce::Graphics& g, bool over, bool down) override
            {
                g.setColour(over || down ? palette::text : palette::secondary);
                g.setFont(10.0f);
                g.drawText(juce::String::fromUTF8("\xe2\x96\xbe"), getLocalBounds(), juce::Justification::centred, false);
                if (style::showsFocusRing(*this)) { g.setColour(palette::accent); g.drawRect(getLocalBounds(), 1); }
            }
        };
        // D76: Solo take, a raised glyph-sized toggle whose lit state is a peacock body with a text "S".
        struct SoloButton final : juce::Button
        {
            SoloButton() : juce::Button("Solo take") {}
            void paintButton(juce::Graphics& g, bool over, bool down) override
            {
                const bool lit = getToggleState();
                style::paintControlBody(g, getLocalBounds(), lit ? palette::content : palette::field, style::ControlDepth::raised, isEnabled(), over, lit || down);
                g.setColour(lit || over ? palette::text : palette::secondary);
                g.setFont(style::font(10.0f).boldened());
                g.drawText("S", getLocalBounds(), juce::Justification::centred, false);
            }
        };
        TakeLaneHeader() : juce::Button("Take")
        {
            addAndMakeVisible(menu);
            addChildComponent(solo);
            addChildComponent(gain);
            setWantsKeyboardFocus(true);
        }
        void resized() override
        {
            menu.setBounds(getWidth() - 28, (getHeight() - 20) / 2, 20, 20);
            const bool twoLines = getHeight() >= 34;
            solo.setVisible(audio);
            gain.setVisible(audio && twoLines);
            solo.setBounds(getWidth() - 50, twoLines ? 3 : (getHeight() - 16) / 2, 18, 16);
            gain.setBounds(getWidth() - 152, 20, 122, 18);
        }
        juce::Rectangle<int> nameArea() const
        {
            const bool twoLines = getHeight() >= 34;
            return { 6, twoLines ? 3 : 0, getWidth() - 40, twoLines ? 18 : getHeight() };
        }
        // A click on the name waits out the double-click time, so a double-click renames without first
        // playing the whole take; elsewhere (and from the keyboard) the click acts at once.
        void mouseUp(const juce::MouseEvent& e) override
        {
            clicksOnName = nameArea().contains(e.getPosition()) ? e.getNumberOfClicks() : 0;
            juce::Button::mouseUp(e);
            clicksOnName = 0;
        }
        void mouseDoubleClick(const juce::MouseEvent& e) override
        {
            if (!nameArea().contains(e.getPosition())) return;
            pendingUse.stopTimer();
            if (onRename) onRename();
        }
        void clicked() override
        {
            if (clicksOnName == 1) pendingUse.startTimer(juce::MouseEvent::getDoubleClickTimeout());
            else if (clicksOnName == 0 && onUse) onUse();
        }
        struct PendingUse final : juce::Timer
        {
            std::function<void()> fire;
            void timerCallback() override { stopTimer(); if (fire) fire(); }
        };
        void paintButton(juce::Graphics& g, bool over, bool) override
        {
            g.setColour(over ? style::colours::automationHeader.brighter(0.15f) : style::colours::automationHeader);
            g.fillRect(getLocalBounds());
            g.setColour(colour);
            g.fillRect(0, 0, 2, getHeight());
            const bool twoLines = getHeight() >= 34;
            g.setColour(palette::text);
            g.setFont(style::font(11.0f).boldened());
            g.drawText(name, 10, twoLines ? 4 : 0, getWidth() - 44, twoLines ? 16 : getHeight(), juce::Justification::centredLeft, true);
            if (twoLines)
            {
                g.setColour(palette::secondary);
                g.setFont(10.0f);
                g.drawText(caption, 10, 20, getWidth() - (audio ? 160 : 44), 14, juce::Justification::centredLeft, true);
            }
            // D76: the take group's link glyph and its size after the name.
            if (linked > 0)
            {
                g.setFont(style::font(11.0f).boldened());
                const float x = 10.0f + std::min(static_cast<float>(getWidth() - 110), juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), name) + 8.0f);
                const float y = twoLines ? 7.0f : getHeight() / 2.0f - 4.0f;
                g.setColour(palette::secondary);
                g.drawRoundedRectangle(x + 0.6f, y + 1.0f, 6.0f, 4.6f, 2.3f, 1.2f);
                g.drawRoundedRectangle(x + 5.2f, y + 1.0f, 6.0f, 4.6f, 2.3f, 1.2f);
                g.setFont(10.0f);
                g.drawText(juce::String(linked), juce::Rectangle<float>(x + 14, y - 3, 20, 13).toNearestInt(), juce::Justification::centredLeft, false);
            }
            if (hasKeyboardFocus(false) || focused)
            {
                g.setColour(palette::accent.withAlpha(0.8f));
                g.drawRect(getLocalBounds().toFloat().reduced(0.75f), 1.5f);
            }
        }
        MenuButton menu;
        SoloButton solo;
        juce::Slider gain;
        bool audio = false; // D76: the lane shows audio parts (Solo take and its gain)
        int linked = 0;     // D76: the size of the lane's take group
        juce::Colour colour;
        juce::String name, caption;
        bool focused = false;
        int clicksOnName = 0;
        std::function<void()> onUse, onRename;
        PendingUse pendingUse;
    };
    std::map<juce::String, std::unique_ptr<TakeLaneHeader>> takeHeaders;
    // The take lane pressed last: the target of the take commands. A Select drag on a lane comps its range.
    juce::ValueTree focusedTakeTrack, focusedTakePart;
    int focusedTakeIndex = -1;
    int compRow = -1;
    double compAnchor = 0, compEnd = 0;
    // D76: the audio comp cut pressed or pointed at last (the target of the shape commands), a cut's crossfade
    // length dragged on its part, and a take slipped on its lane (Cmd-drag).
    std::optional<std::pair<juce::ValueTree, double>> focusedCut;
    struct CompFade { juce::ValueTree part; double beat = 0, seconds = 0; bool equalGain = false; };
    std::optional<CompFade> hoverFade, draggingFade;
    double fadePreview = 0;
    struct TakeSlip { juce::ValueTree part; int row = -1, take = 0; double downBeat = 0, beats = 0; bool snapped = false; };
    std::optional<TakeSlip> takeSlip;
    automationLane::Editor automationEditor;
    // D77: the flat gain line's drag (a part without points): the part gain follows, one undo step.
    struct GainDrag { juce::ValueTree part; double startDb = 0, db = 0; float downY = 0; juce::Rectangle<float> band; bool moved = false; };
    std::optional<GainDrag> gainDrag;
    juce::ValueTree resizingLaneTrack;
    juce::String resizingLaneKey;
    juce::ValueTree resizingTakeTrack;
    int resizingTakeIndex = -1;
    // The lane the composer last pressed: the target of the lane commands.
    juce::ValueTree focusedLaneTrack;
    juce::String focusedLaneKey;
    // The last press landed on a lane: the track height commands resize that lane.
    bool laneKeyboardTarget = false;
    static juce::String laneID(const juce::ValueTree& track, const juce::String& key) { return track[tracktion::IDs::id].toString() + "|" + key; }
    automationLane::Frame frameFor(int r) const
    {
        const float bandTop = static_cast<float>(top(r) + automationLane::gutter + automationLane::padding);
        const float bandHeight = static_cast<float>(std::max(4, height(r) - automationLane::gutter - automationLane::padding * 2));
        return { { static_cast<float>(labelWidth), bandTop, static_cast<float>(std::max(1, getWidth() - labelWidth)), bandHeight },
                 xOfBeatExact(0), scale };
    }
    bool laneSteps(const juce::ValueTree& track, const juce::String& key) const
    {
        const auto target = owner.session.automationTarget(track, key);
        return target && target->discrete;
    }
    // D61.2: the parts on a lane's channel, and the one under an x.
    std::vector<PartInfo> partsOn(int channel) const
    {
        std::vector<PartInfo> result;
        for (const auto& part : partsNow()) if (part.track == channel) result.push_back(part);
        return result;
    }
    std::optional<PartInfo> partAt(int channel, float x) const
    {
        const auto beat = beatOfX(x);
        for (const auto& part : partsOn(channel))
            if (beat >= part.start - 1.0e-9 && beat <= part.start + part.length + 1.0e-9) return part;
        return {};
    }
    // A Track lane edits the track's curve; a Region lane the points of the part under x, in its
    // part-local beats. Nothing when a Region lane has no part there.
    std::optional<automationLane::Editor::Context> laneContext(int r, float x) const
    {
        const auto& row = rows[static_cast<size_t>(r)];
        const auto track = owner.session.trackIdentity(row.laneOf);
        automationLane::Editor::Context context { track, row.automation, frameFor(r), laneSteps(track, row.automation),
            [this](double beat) { return owner.session.snapToGrid(beat, scale); },
            [this](double from, double to) { return owner.session.gridLines(from, to, scale); } };
        const auto beat = std::max(0.0, static_cast<double>(beatOfX(x)));
        std::tie(context.period, context.periodName) = automationLane::shapePeriod(owner.session, beat, scale);
        context.lanesIn = [this](juce::Rectangle<float> area) { return lanesIn(area); };
        if (!owner.session.automationLaneRegion(track, row.automation)) return context;
        const auto part = partAt(row.laneOf, x);
        if (!part) return std::nullopt;
        regionFrame(context, *part);
        return context;
    }
    // D61.3: a marquee covers the points of every lane row it crosses (each part of a Region lane).
    std::vector<automationLane::Editor::Context> lanesIn(juce::Rectangle<float> area) const
    {
        std::vector<automationLane::Editor::Context> result;
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (!row.automationLane() || underTopBlock(r)) continue;
            if (static_cast<float>(top(r) + height(r)) < area.getY() || static_cast<float>(top(r)) > area.getBottom()) continue;
            const auto track = owner.session.trackIdentity(row.laneOf);
            automationLane::Editor::Context context;
            context.track = track;
            context.key = row.automation;
            context.frame = frameFor(r);
            if (!owner.session.automationLaneRegion(track, row.automation)) { result.push_back(context); continue; }
            for (const auto& part : partsOn(row.laneOf))
            {
                auto inPart = context;
                regionFrame(inPart, part);
                result.push_back(inPart);
            }
        }
        return result;
    }
    // ---- D77 gain lines -------------------------------------------------------------------------------------
    // The gain line's band on an audio part: its waveform area under the name row.
    automationLane::Frame gainFrame(const PartInfo& part) const
    {
        return { previewBounds(bounds(part)), xOfBeatExact(part.start), scale };
    }
    automationLane::Editor::Context gainContext(const PartInfo& part) const
    {
        automationLane::Editor::Context context;
        context.track = owner.session.trackIdentity(part.track);
        context.key = ProjectSession::gainLaneKey;
        regionFrame(context, part);
        context.frame = gainFrame(part);
        std::tie(context.period, context.periodName) = automationLane::shapePeriod(owner.session, part.start, scale);
        // A marquee stays on the part it starts on.
        context.lanesIn = [this, part](juce::Rectangle<float>) { return std::vector<automationLane::Editor::Context> { gainContext(part) }; };
        return context;
    }
    bool gainPointsSelected() const
    {
        const auto& picked = automationEditor.selection();
        return std::any_of(picked.begin(), picked.end(), [](const auto& lane) { return lane.key == ProjectSession::gainLaneKey && !lane.indices.empty(); });
    }
    bool editingGain(const PartInfo& part) const
    {
        return automationEditor.editing(owner.session.trackIdentity(part.track), ProjectSession::gainLaneKey, part.identity);
    }
    // The line's position (0…1) at an arrangement beat. Exact (through the part's stretch, warp and reverse) from the
    // stored points; the editor's working copy while a gesture runs.
    std::function<double(double)> gainPositionAt(const PartInfo& part, bool stored = false) const
    {
        const auto gain = owner.session.partGainDb(part.identity);
        if (!stored && editingGain(part))
        {
            const auto lane = automationEditor.pointsFor(owner.session, owner.session.trackIdentity(part.track), ProjectSession::gainLaneKey, part.identity);
            if (!lane.empty())
                return [lane, start = part.start](double beat) { return automationLane::valueAt(lane, beat - start, false); };
        }
        const auto points = owner.session.gainCurvePoints(part.identity);
        const auto mapping = owner.session.gainCurveMapping(part.identity);
        if (points.empty() || !mapping) return [level = gainCurve::positionOf(gain)](double) { return level; };
        return [points, gain, map = *mapping, &session = owner.session](double beat)
        { return gainCurve::positionAt(points, gain, map.anchorOf(session.secondsAtBeat(beat))); };
    }
    // The waveform's scale by the curve at an original-file second (relative to the part gain); empty without points.
    std::pair<std::function<float(double)>, std::uint64_t> gainScale(const PartInfo& part) const
    {
        const auto points = owner.session.gainCurvePoints(part.identity);
        if (points.empty() && !editingGain(part)) return {};
        const auto mapping = owner.session.gainCurveMapping(part.identity);
        if (!mapping) return {};
        const auto gain = owner.session.partGainDb(part.identity);
        const auto at = gainPositionAt(part);
        std::uint64_t key = 1469598103934665603ull;
        const auto mix = [&key](double value) { key = (key ^ std::hash<double> {}(value)) * 1099511628211ull; };
        mix(gain);
        if (editingGain(part))
            for (const auto& p : automationEditor.pointsFor(owner.session, owner.session.trackIdentity(part.track), ProjectSession::gainLaneKey, part.identity))
            { mix(p.beat); mix(p.value); mix(p.curve); }
        else
            for (const auto& p : points) { mix(p.time); mix(p.db); mix(p.bend); }
        mix(mapping->origin);
        return { [at, map = *mapping, gain, &session = owner.session](double source)
                 {
                     const auto total = gainCurve::dbOf(at(session.beatAtSeconds(map.editOf(source))));
                     return static_cast<float>(gainCurve::gainOf(total) / gainCurve::gainOf(gain));
                 }, key };
    }
    // Paints the line over an audio part: the dashed 0 dB level, the total as it plays, the points (selected in oxblood),
    // the bend handles and, while a point or the flat line is dragged, its readout.
    void paintGainLine(juce::Graphics& g, const PartInfo& part, juce::Rectangle<float> rect)
    {
        const auto frame = gainFrame(part);
        const auto band = frame.band;
        if (band.getHeight() < 8 || rect.getWidth() < 4) return;
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(rect.toNearestInt());
        const bool live = owner.session.canEditGainCurve(part.identity);
        const auto zeroY = frame.y(gainCurve::unityPosition);
        {
            juce::Path zero;
            zero.startNewSubPath(rect.getX(), zeroY);
            zero.lineTo(rect.getRight(), zeroY);
            const float dashes[] { 3.0f, 3.0f };
            juce::Path dashed;
            juce::PathStrokeType(1.0f).createDashedStroke(dashed, zero, dashes, 2);
            g.setColour(palette::text.withAlpha(0.28f));
            g.fillPath(dashed);
        }
        const auto at = gainPositionAt(part);
        const auto clip = g.getClipBounds().toFloat().getIntersection(rect);
        const auto trace = [&](const std::function<double(double)>& position)
        {
            juce::Path path;
            for (float x = clip.getX(); ; x += 2.0f)
            {
                const auto px = std::min(x, clip.getRight());
                const auto y = frame.y(position(beatOfX(px)));
                if (x == clip.getX()) path.startNewSubPath(px, y); else path.lineTo(px, y);
                if (px >= clip.getRight()) break;
            }
            return path;
        };
        // Board 2: while a point moves, the line before the drag stays dashed until release.
        if (automationEditor.active() && editingGain(part))
        {
            const float dashes[] { 4.0f, 3.0f };
            juce::Path dashed;
            juce::PathStrokeType(1.0f).createDashedStroke(dashed, trace(gainPositionAt(part, true)), dashes, 2);
            g.setColour(style::colours::capLight.withAlpha(0.5f));
            g.fillPath(dashed);
        }
        const auto line = trace(at);
        g.setColour(live ? style::colours::capLight : palette::disabled);
        if (live) g.strokePath(line, juce::PathStrokeType(1.5f));
        else
        {
            const float dashes[] { 4.0f, 3.0f };
            juce::Path dashed;
            juce::PathStrokeType(1.5f).createDashedStroke(dashed, line, dashes, 2);
            g.fillPath(dashed);
        }
        const auto track = owner.session.trackIdentity(part.track);
        const auto lane = automationEditor.pointsFor(owner.session, track, ProjectSession::gainLaneKey, part.identity);
        const auto selected = automationEditor.selectionFor(track, ProjectSession::gainLaneKey, part.identity);
        const auto doomed = automationEditor.doomedFor(track, ProjectSession::gainLaneKey, part.identity);
        for (size_t i = 0; i + 1 < lane.size(); ++i)
            if (automationLane::bendable(lane, i) && std::abs(lane[i].curve) > 1.0e-6)
            {
                const auto handle = automationLane::bendHandle(lane, i, frame);
                g.setColour(style::colours::capLight.withAlpha(0.75f));
                g.drawEllipse(juce::Rectangle<float>(6, 6).withCentre(handle), 1.0f);
            }
        for (size_t i = 0; i < lane.size(); ++i)
        {
            const auto centre = juce::Point<float>(frame.x(lane[i].beat), frame.y(lane[i].value));
            const auto dot = juce::Rectangle<float>(8, 8).withCentre(centre);
            const bool chosen = selected.count(i) > 0;
            g.setColour(doomed.count(i) ? palette::danger : chosen ? palette::selection : palette::canvas);
            g.fillEllipse(dot);
            g.setColour(live ? style::colours::capLight : palette::disabled);
            g.drawEllipse(dot.reduced(0.75f), 1.5f);
        }
        // Readouts: the dragged (first selected) point, or the flat line's part gain.
        if (gainDrag && gainDrag->part == part.identity && gainDrag->moved)
            paintFadeChip(g, juce::jlimit(rect.getX() + 2, std::max(rect.getX() + 2, rect.getRight() - 110), clip.getCentreX() - 50),
                          std::max(band.getY() + 2, frame.y(gainCurve::positionOf(gainDrag->db)) - 26),
                          "Part gain " + ProjectSession::gainText(gainDrag->db));
        else if (automationEditor.active() && editingGain(part) && !selected.empty() && *selected.begin() < lane.size())
        {
            const auto& p = lane[*selected.begin()];
            const auto x = frame.x(p.beat), y = frame.y(p.value);
            paintFadeChip(g, x + 8, std::max(band.getY() + 2, y - 26),
                          ProjectSession::gainText(gainCurve::dbOf(p.value)) + juce::String::fromUTF8(" \xc2\xb7 ")
                          + owner.session.formatPosition(timecode::Format::bars, part.start + p.beat));
        }
    }
    // A press on a gain line (Show Gain Lines on): the armed tool edits the part's curve; Select only near the line
    // or a point, where a part without points drags its part gain. Name row, edges, fade handles and Scissors keep
    // their part gestures.
    bool beginGainGesture(const juce::MouseEvent& e)
    {
        if (!owner.session.showGainLines() || owner.tool == Arrangement::Tool::cut || owner.tool == Arrangement::Tool::glue || e.mods.isPopupMenu()) return false;
        const auto part = partAt(e.position);
        if (!part || !part->audio) return false;
        const auto frame = gainFrame(*part);
        if (e.position.y < frame.band.getY() - 3 || fadeHandleAt(e.position) || partStartAt(e.position) || partEndAt(e.position)) return false;
        const bool select = owner.tool != Arrangement::Tool::draw && owner.tool != Arrangement::Tool::paint
                         && owner.tool != Arrangement::Tool::erase && owner.tool != Arrangement::Tool::shape;
        const auto lane = owner.session.gainLanePoints(part->identity);
        const auto lineY = frame.y(gainPositionAt(*part)(beatOfX(e.position.x)));
        const bool near = std::abs(e.position.y - lineY) <= automationLane::hitRadius
                       || automationLane::pointAt(lane, frame, e.position).has_value()
                       || automationLane::bendAt(lane, frame, e.position, false).has_value();
        if (select && !near) return false;
        if (!owner.session.canEditGainCurve(part->identity))
        {
            owner.apply(juce::Result::fail(owner.session.isAraPart(part->identity)
                ? "Render the part's ARA edits to audio before drawing its gain."
                : part->missing ? "Relink the file to edit its gain curve." : "Stop recording to edit the gain curve."));
            return true;
        }
        // Selecting refreshes the timeline and cancels gestures: select first, then start.
        if (!owner.session.isPartSelected(part->identity))
        {
            partKeyboardTarget = true;
            owner.session.selectPart(part->identity);
            if (owner.onChanged) owner.onChanged();
        }
        if (select && lane.empty())
        {
            if (owner.session.isAudioTakePart(part->identity)) return true; // D76: a part with takes has no part gain
            const auto db = owner.session.partGainDb(part->identity);
            gainDrag = GainDrag { part->identity, db, db, e.position.y, frame.band };
            setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
            return true;
        }
        const auto tool = owner.tool == Arrangement::Tool::draw ? automationLane::Editor::Tool::draw
                        : owner.tool == Arrangement::Tool::paint ? automationLane::Editor::Tool::paint
                        : owner.tool == Arrangement::Tool::erase ? automationLane::Editor::Tool::erase
                        : owner.tool == Arrangement::Tool::shape ? automationLane::Editor::Tool::shape
                                                                : automationLane::Editor::Tool::select;
        automationEditor.press(owner.session, gainContext(*part), tool, e);
        repaint();
        return true;
    }
    void dragGain(const juce::MouseEvent& e)
    {
        auto& drag = *gainDrag;
        // ⇧ fine: a tenth of the travel.
        const auto fine = e.mods.isShiftDown() ? 0.1f : 1.0f;
        const auto y = drag.downY + (e.position.y - drag.downY) * fine;
        const auto startY = drag.band.getBottom() - static_cast<float>(gainCurve::positionOf(drag.startDb)) * drag.band.getHeight();
        const auto value = juce::jlimit(0.0, 1.0, static_cast<double>((drag.band.getBottom() - (startY + (y - drag.downY))) / std::max(1.0f, drag.band.getHeight())));
        const auto db = std::max(audioAnalysis::minimumGain, gainCurve::dbOf(value));
        if (std::abs(db - drag.db) < 1.0e-4) return;
        owner.apply(owner.session.changeAudioPartGains({ { drag.part, db } }, drag.moved));
        drag.db = db;
        drag.moved = true;
        repaint();
    }

    void regionFrame(automationLane::Editor::Context& context, const PartInfo& part) const
    {
        const auto origin = part.start;
        context.part = part.identity;
        context.frame.originX = xOfBeatExact(origin);
        context.lowest = 0.0;
        context.highest = part.length;
        // The grid is the project's: snap in arrangement beats, then back to the part's.
        context.snap = [this, origin](double beat) { return owner.session.snapToGrid(beat + origin, scale) - origin; };
        context.gridLines = [this, origin](double from, double to)
        {
            auto lines = owner.session.gridLines(from + origin, to + origin, scale);
            for (auto& line : lines) line -= origin;
            return lines;
        };
    }
    juce::String noPartMessage(int r, float x) const
    {
        const auto beat = std::max(0.0, static_cast<double>(beatOfX(x)));
        const auto bar = owner.session.formatPosition(timecode::Format::bars, beat).upToFirstOccurrenceOf(".", false, false);
        return juce::String::fromUTF8("Region automation lives in a part \xe2\x80\x94 there is no part at bar ") + bar + " on "
             + owner.session.trackName(owner.session.trackIdentity(rows[static_cast<size_t>(r)].laneOf)) + ".";
    }
    // The bottom seam of an automation lane resizes it (it is the next lane's gutter, or the gap).
    // D66 addition: a take lane's own height, or the live preview while its seam is dragged.
    int takeLaneHeightOf(const Row& row) const
    {
        const auto track = owner.session.trackIdentity(row.laneOf);
        return track == resizingTakeTrack && row.take == resizingTakeIndex ? resizePreview : owner.session.takeLaneHeight(track, row.take);
    }
    int takeEdgeAt(juce::Point<float> point) const
    {
        if (point.y < bodyTop()) return -1;
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            if (!rows[static_cast<size_t>(r)].takeLane() || underTopBlock(r)) continue;
            if (std::abs(point.y - static_cast<float>(top(r) + height(r))) <= 3.0f) return r;
        }
        return -1;
    }
    // D66 addition: a comp cut on a take lane: a boundary of the part's comp where this lane's take starts or ends,
    // within 4 pixels. With Select it is dragged between its neighbouring cuts.
    struct CompCut { juce::ValueTree part, track; double beat = 0, low = 0, high = 0; int take = -1; };
    std::optional<CompCut> compCutAt(juce::Point<float> point) const
    {
        if (owner.tool != Arrangement::Tool::select || point.x < owner.viewport.getViewPositionX() + labelWidth) return std::nullopt;
        const int r = rowAt(point.y);
        if (r < 0 || !rows[static_cast<size_t>(r)].takeLane() || point.y < top(r) + automationLane::gutter) return std::nullopt;
        const auto& row = rows[static_cast<size_t>(r)];
        for (const auto& part : partsOn(row.laneOf))
        {
            if (owner.session.partTakeCount(part.identity) <= row.take) continue;
            const auto cuts = owner.session.compBoundaries(part.identity);
            const auto ranges = owner.session.takeRanges(part.identity, row.take);
            for (size_t i = 0; i < cuts.size(); ++i)
            {
                const double beat = cuts[i];
                const bool edge = std::any_of(ranges.begin(), ranges.end(), [beat](const auto& range)
                    { return std::abs(range.first - beat) < 1.0e-6 || std::abs(range.second - beat) < 1.0e-6; });
                if (!edge || std::abs(point.x - xOfBeat(beat)) > 4.0f) continue;
                return CompCut { part.identity, owner.session.trackIdentity(row.laneOf), beat,
                                 i > 0 ? cuts[i - 1] : part.start, i + 1 < cuts.size() ? cuts[i + 1] : part.start + part.length, row.take };
            }
        }
        return std::nullopt;
    }
    std::optional<CompCut> hoverCut, draggingCut;
    double cutPreview = 0;
    // A take's ranges as painted: while a cut is dragged, the edges at it follow the preview.
    std::vector<std::pair<double, double>> shownTakeRanges(const juce::ValueTree& part, int take) const
    {
        auto ranges = owner.session.takeRanges(part, take);
        if (draggingCut && draggingCut->part == part)
            for (auto& [a, b] : ranges)
            {
                if (std::abs(a - draggingCut->beat) < 1.0e-6) a = cutPreview;
                if (std::abs(b - draggingCut->beat) < 1.0e-6) b = cutPreview;
            }
        return ranges;
    }
    int laneEdgeAt(juce::Point<float> point) const
    {
        if (point.y < bodyTop()) return -1;
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            if (!rows[static_cast<size_t>(r)].automationLane() || underTopBlock(r)) continue;
            if (std::abs(point.y - static_cast<float>(top(r) + height(r))) <= 3.0f) return r;
        }
        return -1;
    }
    void paintAutomationLanes(juce::Graphics& g, juce::Rectangle<int> area)
    {
        for (int r = 0; r < (paintingTopBlock ? topEnd : static_cast<int>(rows.size())); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (!row.automationLane()) continue;
            const juce::Rectangle<int> laneArea(labelWidth, top(r) + automationLane::gutter, std::max(0, getWidth() - labelWidth),
                                                std::max(0, height(r) - automationLane::gutter));
            if (!laneArea.intersects(area)) continue;
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(laneArea);
            const auto track = owner.session.trackIdentity(row.laneOf);
            const auto frame = frameFor(r);
            const auto runs = owner.session.automationWriteRuns(track, row.automation);
            if (owner.session.automationLaneRegion(track, row.automation))
            {
                paintRegionLane(g, r, laneArea);
                paintWriting(g, runs, frame);
                continue;
            }
            const auto points = automationEditor.pointsFor(owner.session, track, row.automation);
            if (points.empty() && automationEditor.shapeFor(track, row.automation)) continue;
            if (points.empty())
            {
                if (runs.empty())
                    automationLane::paintEmpty(g, frame.band.toNearestInt().getX() < area.getX()
                        ? automationLane::Frame { frame.band.withX(static_cast<float>(area.getX())), frame.originX, frame.pixelsPerBeat } : frame,
                        "No automation yet: draw with the Draw or Paint tool");
                paintWriting(g, runs, frame);
                continue;
            }
            automationLane::Look look;
            const auto custom = owner.session.automationLaneColour(track, row.automation);
            look.colour = custom.isTransparent() ? owner.session.trackColour(track) : custom;
            look.steps = laneSteps(track, row.automation);
            look.read = owner.session.automationLaneRead(track, row.automation) && owner.session.automationRead();
            look.selected = automationEditor.selectionFor(track, row.automation);
            look.doomed = automationEditor.doomedFor(track, row.automation);
            if (owner.session.automationWriting(track, row.automation))
            {
                // D62, the board: while the lane writes, the old curve ahead of the playhead is a dashed guide.
                const auto split = juce::roundToInt(frame.x(playheadBeat));
                {
                    const juce::Graphics::ScopedSaveState left(g);
                    g.reduceClipRegion(laneArea.withRight(std::max(laneArea.getX(), split)));
                    automationLane::paint(g, points, frame, look);
                }
                const juce::Graphics::ScopedSaveState right(g);
                g.reduceClipRegion(laneArea.withLeft(std::min(laneArea.getRight(), split)));
                automationLane::paintGuide(g, points, frame, look.steps);
            }
            else automationLane::paint(g, points, frame, look);
            paintWriting(g, runs, frame);
        }
        paintShapePreview(g);
    }
    // D62: what the pass has written so far, a 2 px danger stroke (it lands on stop, thinned).
    static void paintWriting(juce::Graphics& g, const std::vector<std::vector<ProjectSession::AutomationPoint>>& runs, const automationLane::Frame& frame)
    {
        g.setColour(palette::danger);
        for (const auto& run : runs)
        {
            if (run.empty()) continue;
            juce::Path stroke;
            stroke.startNewSubPath(frame.x(run.front().beat), frame.y(run.front().value));
            for (const auto& point : run) stroke.lineTo(frame.x(point.beat), frame.y(point.value));
            g.strokePath(stroke, juce::PathStrokeType(2.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
        }
    }
    // The lanes a pass writes repaint while it runs, and once more when it lands.
    void repaintWritingLanes()
    {
        std::set<int> now;
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (row.automationLane() && !owner.session.automationWriteRuns(owner.session.trackIdentity(row.laneOf), row.automation).empty())
                now.insert(r);
        }
        for (const auto r : now) repaint(0, top(r), getWidth(), height(r));
        for (const auto r : writingRows)
            if (now.count(r) == 0 && r < static_cast<int>(rows.size())) repaint(0, top(r), getWidth(), height(r));
        writingRows = std::move(now);
    }
    std::set<int> writingRows;
    // D61.3: the Shape preview over its lane, and the marquee across lanes.
    void paintShapePreview(juce::Graphics& g)
    {
        if (const auto area = automationEditor.marquee()) style::paintRangeOverlay(g, *area, true);
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (!row.automationLane()) continue;
            const auto track = owner.session.trackIdentity(row.laneOf);
            const auto steps = laneSteps(track, row.automation);
            if (const auto preview = automationEditor.shapeFor(track, row.automation))
                automationLane::paintShape(g, preview->points, frameFor(r), steps, preview->readout);
            for (const auto& part : partsOn(row.laneOf))
                if (const auto preview = automationEditor.shapeFor(track, row.automation, part.identity))
                {
                    automationLane::Editor::Context context;
                    context.frame = frameFor(r);
                    regionFrame(context, part);
                    automationLane::paintShape(g, preview->points, context.frame, steps, preview->readout);
                }
        }
    }
    automationLane::Look laneLook(const juce::ValueTree& track, const juce::String& key) const
    {
        automationLane::Look look;
        const auto custom = owner.session.automationLaneColour(track, key);
        look.colour = custom.isTransparent() ? owner.session.trackColour(track) : custom;
        look.steps = laneSteps(track, key);
        look.read = owner.session.automationLaneRead(track, key) && owner.session.automationRead();
        return look;
    }
    // D61.2, the board: parts are a faint track-colour band holding their Region curves; elsewhere a
    // darker band where the Track curve plays as a dashed guide.
    void paintRegionLane(juce::Graphics& g, int r, juce::Rectangle<int> laneArea)
    {
        const auto& row = rows[static_cast<size_t>(r)];
        const auto track = owner.session.trackIdentity(row.laneOf);
        const auto frame = frameFor(r);
        const auto colour = owner.session.trackColour(track);
        const auto parts = partsOn(row.laneOf);
        juce::RectangleList<int> outside(laneArea), guide(laneArea);
        std::vector<std::pair<PartInfo, juce::Rectangle<int>>> curved;
        bool anyPoints = false;
        for (const auto& part : parts)
        {
            const auto left = juce::roundToInt(frame.x(part.start)), right = juce::roundToInt(frame.x(part.start + part.length));
            const auto band = laneArea.withLeft(std::max(laneArea.getX(), left)).withRight(std::min(laneArea.getRight(), right));
            if (right <= laneArea.getX() || left >= laneArea.getRight()) continue;
            outside.subtract(band);
            g.setColour(colour.withAlpha(0.10f));
            g.fillRect(band);
            if (!automationEditor.pointsFor(owner.session, track, row.automation, part.identity).empty())
            {
                guide.subtract(band);
                curved.push_back({ part, band });
                anyPoints = true;
            }
        }
        g.setColour(style::colours::automationOutside);
        g.fillRectList(outside);
        {
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(guide);
            automationLane::paintGuide(g, owner.session.automationPoints(track, row.automation), frame, laneSteps(track, row.automation));
        }
        auto look = laneLook(track, row.automation);
        for (const auto& [part, band] : curved)
        {
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(band);
            automationLane::Editor::Context context;
            context.frame = frame;
            regionFrame(context, part);
            look.selected = automationEditor.selectionFor(track, row.automation, part.identity);
            look.doomed = automationEditor.doomedFor(track, row.automation, part.identity);
            automationLane::paint(g, automationEditor.pointsFor(owner.session, track, row.automation, part.identity), context.frame, look);
        }
        if (!anyPoints && owner.session.automationPoints(track, row.automation).empty())
            automationLane::paintEmpty(g, frame.band.toNearestInt().getX() < laneArea.getX()
                ? automationLane::Frame { frame.band.withX(static_cast<float>(laneArea.getX())), frame.originX, frame.pixelsPerBeat } : frame,
                parts.empty() ? "Region automation lives in parts: add a part to this track"
                              : "No Region automation yet: draw in a part with the Draw or Paint tool");
    }
    void updateAutomationControls()
    {
        juce::StringArray shown, gaps;
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (!row.automationLane() && !row.addLane) continue;
            const auto track = owner.session.trackIdentity(row.laneOf);
            const int indent = row.depth * indentStep;
            const juce::Rectangle<int> bounds(owner.viewport.getViewPositionX() + indent, top(r), labelWidth - indent, height(r));
            if (row.addLane)
            {
                const auto id = track[tracktion::IDs::id].toString();
                gaps.add(id);
                auto& button = addLaneButtons[id];
                if (button == nullptr)
                {
                    button = std::make_unique<AddLaneButton>();
                    addAndMakeVisible(*button);
                }
                button->setTitle(owner.session.trackName(track) + ": add an automation lane");
                button->setTooltip("Add an automation lane (Automation: add parameter" + juce::String::fromUTF8("\xe2\x80\xa6")
                                   + withShortcut({}, owner.commandShortcut ? owner.commandShortcut(command::automationAddParameter) : juce::String(), ", ", {}) + ")");
                button->onClick = [this, track, id] { if (auto* b = addLaneButtons[id].get()) owner.showAutomationPicker(track, b); };
                // Alone in the 28 px gap, aligned with the lane names' indent.
                button->setBounds(bounds.getX() + 20, bounds.getY() + 4, 64, 20);
                button->setVisible(!underTopBlock(r));
                continue;
            }
            const auto id = laneID(track, row.automation);
            shown.add(id);
            auto& header = automationHeaders[id];
            if (header == nullptr)
            {
                header = std::make_unique<AutomationLaneHeader>();
                addAndMakeVisible(*header);
            }
            const auto key = row.automation;
            const auto target = owner.session.automationTarget(track, key);
            const auto name = !target ? key : target->group == "Channel" ? target->name
                                                : target->group + juce::String::fromUTF8(" \xe2\x80\xba ") + target->name;
            const bool hasCurve = owner.session.hasAutomation(track, key);
            header->show(track, key, name, owner.session.trackColour(track), owner.session.automationLaneRead(track, key), hasCurve,
                         owner.session.automationLaneRegion(track, key),
                         owner.session.automationValueText(track, key, owner.session.automationCurrentValue(track, key)));
            showValue(*header);
            header->setShortcuts(owner.commandShortcut ? owner.commandShortcut(command::automationLaneRead) : juce::String(),
                                 owner.commandShortcut ? owner.commandShortcut(command::automationHideLane) : juce::String(),
                                 owner.commandShortcut ? owner.commandShortcut(command::automationLaneRegion) : juce::String());
            header->onMode = [this, track, key](bool region)
            {
                focusLane(track, key);
                automationEditor.clearSelection();
                owner.apply(owner.session.setAutomationLaneRegion(track, key, region));
                owner.refresh();
            };
            header->onFocus = [this, track, key] { focusLane(track, key); };
            header->onMenu = [this, track, key](juce::Point<int> screen) { owner.showAutomationLaneMenu(track, key, screen); };
            header->onPicker = [this, track, key, id]
            {
                focusLane(track, key);
                if (auto* h = automationHeaders[id].get()) owner.showAutomationPicker(track, h);
            };
            header->onRead = [this, track, key]
            {
                focusLane(track, key);
                owner.apply(owner.session.setAutomationLaneRead(track, key, !owner.session.automationLaneRead(track, key)));
            };
            header->onHide = [this, track, key]
            {
                owner.apply(owner.session.hideAutomationLane(track, key));
                owner.refresh();
            };
            header->setBounds(bounds.withTrimmedTop(automationLane::gutter));
            header->setVisible(!underTopBlock(r));
        }
        for (auto it = automationHeaders.begin(); it != automationHeaders.end();)
            it = shown.contains(it->first) ? std::next(it) : automationHeaders.erase(it);
        for (auto it = addLaneButtons.begin(); it != addLaneButtons.end();)
            it = gaps.contains(it->first) ? std::next(it) : addLaneButtons.erase(it);
    }
    // D66: "Plays 9.1–11.1, 14.1–17.1" (bar.beat), or that the comp does not play the take.
    juce::String takeCaption(const juce::ValueTree& track, int take) const
    {
        const auto at = [this](double beat)
        {
            const auto text = owner.session.formatPosition(timecode::Format::bars, beat);
            return text.upToLastOccurrenceOf(".", false, false).upToLastOccurrenceOf(".", false, false);
        };
        juce::StringArray spans;
        for (const auto& part : owner.session.partsWithTake(track, take))
            for (const auto& [a, b] : owner.session.takeRanges(part, take))
                spans.add(at(a) + juce::String::fromUTF8("\xe2\x80\x93") + at(b));
        if (spans.isEmpty()) return owner.session.trackTakeCount(track) > take ? "Not in the comp" : juce::String();
        if (spans.size() > 3) { spans.removeRange(3, spans.size()); spans.add(juce::String::fromUTF8("\xe2\x80\xa6")); }
        return "Plays " + spans.joinIntoString(", ");
    }
    void updateTakeControls()
    {
        juce::StringArray shown;
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (!row.takeLane()) continue;
            const auto track = owner.session.trackIdentity(row.laneOf);
            const int take = row.take;
            const auto id = laneID(track, "take:" + juce::String(take));
            shown.add(id);
            auto& header = takeHeaders[id];
            if (header == nullptr)
            {
                header = std::make_unique<TakeLaneHeader>();
                addAndMakeVisible(*header);
                // The id fixes track and take, so the callbacks are set once: a refresh they cause (selecting the
                // track) must not replace the function that is running.
                header->onUse = [this, track, take]
                {
                    focusTake(track, take);
                    owner.apply(owner.session.useWholeTake(owner.session.partsWithTake(track, take), take));
                    owner.refresh();
                };
                header->pendingUse.fire = header->onUse;
                // D76: Solo take and the take gain (one undo step per drag or wheel step, none while dragging).
                header->solo.onClick = [this, track, take]
                {
                    focusTake(track, take);
                    owner.apply(owner.session.setSoloTake(track, owner.session.soloTake(track) == take ? std::nullopt : std::optional<int>(take)));
                    owner.refresh();
                };
                auto& gain = header->gain;
                gain.setRange(audioTakes::minimumGain, audioTakes::maximumGain, 0.1);
                style::makeValueSlider(gain, 0, true);
                gain.textFromValueFunction = [](double v)
                {
                    const auto text = juce::String(std::abs(v) < 0.05 ? 0.0 : v, 1) + " dB";
                    return v > 0.05 ? "+" + text : text.replace("-", juce::String::fromUTF8("\xe2\x88\x92"));
                };
                gain.valueFromTextFunction = [](const juce::String& text) { return text.replace(juce::String::fromUTF8("\xe2\x88\x92"), "-").getDoubleValue(); };
                gain.updateText();
                gain.onValueChange = [this, track, take, &gain]
                {
                    if (gain.isMouseButtonDown()) return;
                    focusTake(track, take);
                    owner.apply(owner.session.setTakeGain(track, take, gain.getValue()));
                    owner.refresh();
                };
                gain.onDragEnd = [this, track, take, &gain]
                {
                    owner.apply(owner.session.setTakeGain(track, take, gain.getValue()));
                    owner.refresh();
                };
                header->onRename = [this, track, take] { focusTake(track, take); beginTakeRename(track, take); };
                header->menu.onClick = [this, track, take, id]
                {
                    focusTake(track, take);
                    if (auto* h = takeHeaders[id].get()) owner.showTakeLaneMenu(h->menu.getScreenBounds().getBottomLeft());
                };
            }
            const auto shortcut = [this](int command) { return owner.commandShortcut ? owner.commandShortcut(command) : juce::String(); };
            const auto name = owner.session.takeLaneName(track, take);
            header->colour = owner.session.trackColour(track);
            header->name = name;
            {
                bool audio = false;
                int linked = 0;
                for (const auto& part : owner.session.partsWithTake(track, take))
                    if (owner.session.isAudioTakePart(part)) { audio = true; linked = std::max(linked, owner.session.takeGroupSize(part)); }
                header->audio = audio;
                header->linked = linked;
                header->solo.setToggleState(owner.session.soloTake(track) == take, juce::dontSendNotification);
                header->solo.setTitle(owner.session.trackName(track) + ": solo " + name);
                header->solo.setTooltip(withShortcut("Solo take: play " + name + " over the whole part instead of the comp", shortcut(command::takeSolo)));
                header->gain.setTitle(owner.session.trackName(track) + ": " + name + " gain");
                header->gain.setTooltip(name + juce::String::fromUTF8(" gain, −30…+12 dB; double-click resets"));
                if (!header->gain.isMouseButtonDown()) header->gain.setValue(owner.session.takeGain(track, take), juce::dontSendNotification);
            }
            header->caption = takeCaption(track, take);
            header->focused = focusedTakeTrack == track && focusedTakeIndex == take;
            header->setTitle(owner.session.trackName(track) + ": " + name + ", use the whole take");
            header->setTooltip("Use whole take: " + name + (shortcut(command::takeUseWhole).isNotEmpty() ? " (" + shortcut(command::takeUseWhole) + ")" : juce::String())
                               + juce::String::fromUTF8(" \xc2\xb7 double-click the name to rename"));
            header->menu.setTitle(owner.session.trackName(track) + ": " + name + " menu");
            const int indent = (row.depth + 1) * indentStep;
            header->setBounds(owner.viewport.getViewPositionX() + indent, top(r) + automationLane::gutter,
                              labelWidth - indent, height(r) - automationLane::gutter);
            header->setVisible(!underTopBlock(r));
            header->repaint();
        }
        for (auto it = takeHeaders.begin(); it != takeHeaders.end();)
            it = shown.contains(it->first) ? std::next(it) : takeHeaders.erase(it);
    }
    void focusTake(const juce::ValueTree& track, int take)
    {
        focusedTakeTrack = track;
        focusedTakeIndex = take;
        partKeyboardTarget = false;
        laneKeyboardTarget = false;
        for (int i = 0; i < owner.session.trackNames().size(); ++i)
            if (owner.session.trackIdentity(i) == track)
            {
                const auto& selected = owner.session.selectedTrackIdentities();
                if (std::find(selected.begin(), selected.end(), track) == selected.end() && owner.session.selectTrack(i) && owner.onChanged)
                    owner.onChanged();
                break;
            }
        const auto focusedID = laneID(track, "take:" + juce::String(take));
        for (auto& [id, header] : takeHeaders) { header->focused = id == focusedID; header->repaint(); }
    }
    // D66: each part's take on its lane: an 8 % band, 24 % where the comp plays the take, its notes at full
    // strength there and at 35 % elsewhere; the comp drag shows the shared range overlay and its readout.
    void paintTakeLanes(juce::Graphics& g, juce::Rectangle<int> area)
    {
        const auto x = [this](double beat) { return static_cast<float>(xOfBeatExact(beat)); };
        for (int r = 0; r < (paintingTopBlock ? topEnd : static_cast<int>(rows.size())); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (!row.takeLane() || underTopBlock(r)) continue;
            const auto track = owner.session.trackIdentity(row.laneOf);
            const auto colour = owner.session.trackColour(track);
            const float bandTop = static_cast<float>(top(r) + automationLane::gutter + 2);
            const float bandHeight = static_cast<float>(height(r) - automationLane::gutter - 4);
            for (const auto& part : partsOn(row.laneOf))
            {
                const int takes = owner.session.partTakeCount(part.identity);
                if (row.take >= std::max(1, takes)) continue;
                const juce::Rectangle<float> band(x(part.start), bandTop, static_cast<float>(part.length * scale), bandHeight);
                if (!band.intersects(area.toFloat())) continue;
                const juce::Graphics::ScopedSaveState saved(g);
                g.reduceClipRegion(band.toNearestInt());
                g.setColour(colour.withAlpha(0.08f));
                g.fillRect(band);
                g.setColour(colour.withAlpha(0.24f));
                if (takes == 0) g.fillRect(band);
                const auto shown = shownTakeRanges(part.identity, row.take);
                for (const auto& [a, b] : shown)
                    g.fillRect(juce::Rectangle<float>(x(a), bandTop, static_cast<float>((b - a) * scale), bandHeight));
                if (owner.session.isAudioTakePart(part.identity))
                {
                    // D76: the take's audio, at full strength where the comp plays it and at 35 % elsewhere; while it
                    // slips, the audio follows the drag and its former place stays as a faint outline.
                    const double slipBeats = takeSlip && takeSlip->part == part.identity && takeSlip->take == row.take ? takeSlip->beats : 0.0;
                    const auto wave = juce::Rectangle<float>(band.getX(), bandTop + 2, band.getWidth(), std::max(2.0f, bandHeight - 4));
                    const auto ink = colour.brighter(0.35f);
                    for (const auto& piece : owner.session.takeAudio(part.identity, row.take))
                    {
                        const auto draw = [&](double shift, juce::Colour c)
                        {
                            const float x0 = x(piece.start + shift), x1 = x(piece.end + shift);
                            const auto area = wave.withLeft(x0).withRight(x1);
                            const double seconds = owner.session.secondsAtBeat(piece.end) - owner.session.secondsAtBeat(piece.start);
                            paintWaveform(g, area, piece.file, piece.fileOffset, piece.fileOffset + seconds, c, false,
                                          static_cast<float>(audioAnalysis::dbToGain(piece.gainDb)));
                        };
                        if (std::abs(slipBeats) > 1.0e-9) draw(0, ink.withAlpha(0.15f));
                        {
                            const juce::Graphics::ScopedSaveState dim(g);
                            draw(slipBeats, ink.withAlpha(0.35f));
                        }
                        for (const auto& [a, b] : shown)
                        {
                            const juce::Graphics::ScopedSaveState bright(g);
                            g.reduceClipRegion(juce::Rectangle<float>(x(a), bandTop, static_cast<float>((b - a) * scale), bandHeight).toNearestInt());
                            draw(slipBeats, ink);
                        }
                    }
                    if (const double db = owner.session.takeGain(track, row.take); std::abs(db) > 1.0e-9 && band.getWidth() > 80)
                    {
                        const auto text = (db > 0 ? juce::String("+") : juce::String::fromUTF8("\xe2\x88\x92")) + juce::String(std::abs(db), 1) + " dB";
                        g.setFont(10.0f);
                        const float w = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text) + 10;
                        const auto chip = juce::Rectangle<float>(std::min(band.getRight(), static_cast<float>(getWidth())) - w - 6, bandTop + 1, w, 14);
                        g.setColour(palette::field);
                        g.fillRoundedRectangle(chip, 2);
                        g.setColour(palette::text);
                        g.drawText(text, chip, juce::Justification::centred, false);
                    }
                    if (takeSlip && takeSlip->part == part.identity && takeSlip->take == row.take)
                    {
                        const auto sign = takeSlip->beats > 1.0e-9 ? juce::String("+") : takeSlip->beats < -1.0e-9 ? juce::String::fromUTF8("\xe2\x88\x92") : juce::String();
                        const double ms = (owner.session.secondsAtBeat(takeSlip->downBeat + std::abs(takeSlip->beats)) - owner.session.secondsAtBeat(takeSlip->downBeat)) * 1000.0;
                        g.setFont(style::font(10.0f));
                        paintFadeChip(g, std::max(band.getX(), x(takeSlip->downBeat + takeSlip->beats)) + 4, bandTop + 1,
                                      "Slip " + sign + barsLength(part.start, std::abs(takeSlip->beats)) + juce::String::fromUTF8(" \xc2\xb7 ") + sign
                                      + juce::String(juce::roundToInt(ms)) + " ms" + (takeSlip->snapped ? juce::String::fromUTF8(" \xc2\xb7 grid") : juce::String()));
                    }
                    continue;
                }
                auto notes = owner.session.takeNotes(part.identity, row.take);
                if (draggingCut && draggingCut->part == part.identity)
                    for (auto& n : notes)
                        n.playing = std::any_of(shown.begin(), shown.end(), [&n](const auto& range) { return n.start >= range.first - 1.0e-9 && n.start < range.second - 1.0e-9; });
                int low = 127, high = 0;
                for (const auto& n : notes) { low = std::min(low, n.pitch); high = std::max(high, n.pitch); }
                const float spread = static_cast<float>(std::max(1, high - low));
                for (const auto& n : notes)
                {
                    g.setColour(colour.withAlpha(n.playing ? 1.0f : 0.35f));
                    g.fillRect(juce::Rectangle<float>(x(n.start), bandTop + 3.0f + (high - n.pitch) / spread * (bandHeight - 9.0f),
                                                      std::max(2.0f, static_cast<float>(n.length * scale) - 1.0f), 3.0f));
                }
            }
            if (const auto& cut = draggingCut ? draggingCut : hoverCut;
                cut && owner.session.trackIdentity(row.laneOf) == cut->track && owner.session.partTakeCount(cut->part) > row.take)
            {
                const double beat = draggingCut ? cutPreview : cut->beat;
                const auto ranges = shownTakeRanges(cut->part, row.take);
                if (std::any_of(ranges.begin(), ranges.end(), [beat](const auto& range)
                        { return std::abs(range.first - beat) < 1.0e-6 || std::abs(range.second - beat) < 1.0e-6; }))
                {
                    g.setColour(palette::accent);
                    g.fillRect(juce::Rectangle<float>(x(beat) - 1.0f, bandTop, 2.0f, bandHeight));
                    if (draggingCut && row.take == draggingCut->take)
                    {
                        const auto text = "Cut " + owner.session.formatPosition(timecode::Format::bars, beat);
                        g.setFont(10.0f);
                        const auto chip = juce::Rectangle<float>(x(beat) + 4, bandTop + 1, juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text) + 12, 16);
                        g.setColour(palette::field);
                        g.fillRoundedRectangle(chip, 2);
                        g.setColour(palette::accent);
                        g.drawText(text, chip, juce::Justification::centred, false);
                    }
                }
            }
            if (r == compRow)
            {
                const double a = std::min(compAnchor, compEnd), b = std::max(compAnchor, compEnd);
                const juce::Rectangle<float> range(x(a), static_cast<float>(top(r) + automationLane::gutter),
                                                   static_cast<float>((b - a) * scale), static_cast<float>(height(r) - automationLane::gutter));
                style::paintRangeOverlay(g, range, true);
                const auto text = owner.session.takeLaneName(owner.session.trackIdentity(row.laneOf), row.take) + juce::String::fromUTF8(" \xc2\xb7 ")
                    + owner.session.formatPosition(timecode::Format::bars, a) + juce::String::fromUTF8(" \xe2\x86\x92 ")
                    + owner.session.formatPosition(timecode::Format::bars, b);
                g.setFont(10.0f);
                const auto chip = juce::Rectangle<float>(range.getX() + 4, range.getY() + 3, juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text) + 12, 16);
                g.setColour(palette::field);
                g.fillRoundedRectangle(chip, 2);
                g.setColour(palette::accent);
                g.drawText(text, chip, juce::Justification::centred, false);
            }
        }
    }
    // D66: on a part with takes, dashed section edges and a "Take n" caption per section.
    void paintCompMarks(juce::Graphics& g, const juce::ValueTree& identity, double partStart, juce::Rectangle<float> rect, juce::Colour ink)
    {
        const int takes = owner.session.partTakeCount(identity);
        if (takes < 2) return;
        std::vector<std::pair<double, int>> sections;
        for (int take = 0; take < takes; ++take)
            for (const auto& [a, b] : shownTakeRanges(identity, take)) sections.emplace_back(a, take);
        std::sort(sections.begin(), sections.end());
        g.setFont(10.0f);
        const float dashes[] { 3.0f, 3.0f };
        for (const auto& [beat, take] : sections)
        {
            juce::ignoreUnused(partStart);
            const float sx = static_cast<float>(std::clamp(xOfBeatExact(beat), -farEdge, getWidth() + farEdge));
            g.setColour(ink.withAlpha(0.55f));
            if (sx > rect.getX() + 1.0f) g.drawDashedLine({ sx, rect.getY() + 16.0f, sx, rect.getBottom() - 2.0f }, dashes, 2, 1.0f);
            g.setColour(ink.withAlpha(0.9f));
            // Captions only where they clear the note marks: a compact part keeps its dashed edges alone.
            if (rect.getHeight() >= 48)
                g.drawText(owner.session.takeLaneName(identity.getParent(), take),
                           juce::Rectangle<float>(sx + 5, rect.getBottom() - 14, 90, 12).toNearestInt(), juce::Justification::centredLeft, true);
        }
    }
    void focusLane(const juce::ValueTree& track, const juce::String& key)
    {
        focusedLaneTrack = track;
        focusedLaneKey = key;
        partKeyboardTarget = false;
        laneKeyboardTarget = true;
        for (int i = 0; i < owner.session.trackNames().size(); ++i)
            if (owner.session.trackIdentity(i) == track)
            {
                const auto& selected = owner.session.selectedTrackIdentities();
                if (std::find(selected.begin(), selected.end(), track) == selected.end() && owner.session.selectTrack(i) && owner.onChanged)
                    owner.onChanged();
                break;
            }
    }
    // The playhead moves: the headers' values follow it.
    void updateAutomationValues()
    {
        for (auto& [id, header] : automationHeaders)
            if (header->isVisible()) showValue(*header);
    }
    // The value at the playhead in its units; D62: a lane that writes says so beside it, in danger.
    void showValue(AutomationLaneHeader& header)
    {
        const bool writing = owner.session.automationWriting(header.track, header.key);
        header.setValue(owner.session.automationValueText(header.track, header.key, owner.session.automationCurrentValue(header.track, header.key))
                        + (writing ? juce::String::fromUTF8(" \xc2\xb7 writing") : juce::String()), writing);
    }
    static constexpr int laneCaption = 18;
    bool hasMacroLane(const juce::ValueTree& identity) const
    {
        return owner.session.hasPinnedMacros(identity) && owner.session.pinnedMacrosShown(identity);
    }
    // Rows of cells as wide as the lane's header, so every pinned macro is always visible.
    int laneHeightFor(int track, int depth) const
    {
        const auto count = static_cast<int>(owner.session.pinnedMacros(owner.session.trackIdentity(track)).size());
        const int per = std::max(1, (labelWidth - depth * indentStep - 12) / PinnedMacroGrid::cellWidth);
        return laneCaption + std::max(1, (count + per - 1) / per) * PinnedMacroGrid::cellHeight + 4;
    }
    std::vector<Row> rows;
    // Pixels a nested row's whole header steps right per folder depth.
    static constexpr int indentStep = 12;
    std::vector<int> rowTops { rulerBase };
    // First pinned row; rows[pinnedStart..] are laid out in the sticky bottom block.
    int pinnedStart = 0;
    // D50: rows[0..topEnd) are pinned to the top and stick under the header.
    int topEnd = 0;
    // While painting the sticky top block, rows below it render nowhere.
    bool paintingTopBlock = false;
    ProjectSession::FolderInfo folderOf(const juce::String& id) const { return owner.session.folder(id); }
    void rebuildRows()
    {
        rows.clear();
        // D61: a channel's open automation lanes, then the "+ Lane" gap, while its lanes are shown.
        const auto emitAutomation = [this](int channel, int depth, bool pinned)
        {
            const auto identity = owner.session.trackIdentity(channel);
            if (!owner.session.automationLanesShown(identity)) return;
            const auto lanes = owner.session.automationLanes(identity);
            if (lanes.empty()) return;
            for (const auto& open : lanes)
            {
                Row lane;
                lane.laneOf = channel;
                lane.depth = depth;
                lane.pinned = pinned;
                lane.automation = open.key;
                lane.automationHeight = identity == resizingLaneTrack && open.key == resizingLaneKey ? resizePreview : open.height;
                rows.push_back(lane);
            }
            Row add;
            add.laneOf = channel;
            add.depth = depth;
            add.pinned = pinned;
            add.addLane = true;
            rows.push_back(add);
        };
        const int count = owner.session.trackNames().size();
        const auto folders = owner.session.folders();
        const auto folderByID = [&folders](const juce::String& id)
        {
            for (const auto& candidate : folders) if (candidate.id == id) return candidate;
            return ProjectSession::FolderInfo();
        };
        const auto depthOf = [&](juce::String id)
        {
            int depth = 0;
            for (auto parent = folderByID(id).parent; parent.isNotEmpty(); parent = folderByID(parent).parent) ++depth;
            return depth;
        };
        const auto hiddenByAncestor = [&](const juce::String& id)
        {
            for (auto parent = folderByID(id).parent; parent.isNotEmpty(); parent = folderByID(parent).parent)
                if (owner.session.folderCollapsed(parent)) return true;
            return false;
        };
        const auto busRowOf = [&](const juce::String& id)
        {
            const auto definition = folderByID(id);
            if (!definition.hasBus()) return -1;
            for (int i = 0; i < count; ++i)
                if (owner.session.trackIdentity(i) == definition.bus) return i;
            return -1;
        };
        // D101: a search keeps the matching channels (a D54-hidden match included) and every folder that
        // encloses one, shown open; the bottom block is never filtered.
        const bool filtering = filter.isNotEmpty();
        juce::StringArray emitted;
        std::function<void(const juce::String&)> emitFolder = [&](const juce::String& id)
        {
            if (id.isEmpty() || emitted.contains(id) || !folderByID(id).id.isNotEmpty()) return;
            const auto definition = folderByID(id);
            if (definition.parent.isNotEmpty()) emitFolder(definition.parent);
            emitted.add(id);
            if (!filtering && hiddenByAncestor(id)) return;
            Row row;
            row.isFolder = true;
            row.folderID = id;
            row.track = busRowOf(id);
            row.depth = depthOf(id);
            rows.push_back(row);
        };
        for (int i = 0; i < count; ++i)
        {
            // A bus folder is drawn by its folder row, so its channel is not a separate row.
            bool folderBus = false;
            for (const auto& definition : folders)
                if (definition.hasBus() && owner.session.trackIdentity(i) == definition.bus) folderBus = true;
            if (folderBus) continue;
            // A pinned channel (bus, FX, master) is drawn in the fixed bottom block instead of
            // scrolling with the music; a folder's bus channel keeps its folder row position.
            if (trackRole::isPinned(owner.session.role(owner.session.trackIdentity(i)))) continue;
            const auto identity = owner.session.trackIdentity(i);
            // D54: a hidden channel keeps playing but has no row (unless a search matches it).
            if (filtering ? !trackFilter::matches(owner.session.trackName(identity), filter) : owner.session.trackHidden(identity)) continue;
            const auto folderID = owner.session.trackFolder(identity);
            if (folderID.isNotEmpty())
            {
                emitFolder(folderID);
                if (!filtering && (owner.session.folderCollapsed(folderID) || hiddenByAncestor(folderID))) continue;
            }
            Row row;
            row.track = i;
            row.depth = folderID.isEmpty() ? 0 : depthOf(folderID) + 1;
            rows.push_back(row);
            // D66: the open take lanes, one per take index, right under the track.
            if (owner.session.takeLanesShown(identity))
                for (int take = 0; take < owner.session.trackTakeCount(identity); ++take)
                {
                    Row lane;
                    lane.laneOf = i;
                    lane.depth = row.depth;
                    lane.take = take;
                    rows.push_back(lane);
                }
            if (hasMacroLane(identity))
            {
                Row lane;
                lane.laneOf = i;
                lane.depth = row.depth;
                rows.push_back(lane);
            }
            emitAutomation(i, row.depth, false);
        }
        // Folders without member channels still need a header row (not under a search).
        if (!filtering) for (const auto& definition : folders) emitFolder(definition.id);
        // D50: a row is pinned when its root folder, or its own root channel, is pinned to the top.
        const auto pinnedRow = [&](const Row& row)
        {
            auto folderID = row.isFolder ? row.folderID
                : owner.session.trackFolder(owner.session.trackIdentity(row.owner()));
            if (folderID.isEmpty()) return owner.session.pinnedTop(owner.session.trackIdentity(row.owner()));
            while (folderByID(folderID).parent.isNotEmpty()) folderID = folderByID(folderID).parent;
            return owner.session.folderPinnedTop(folderID);
        };
        topEnd = static_cast<int>(std::stable_partition(rows.begin(), rows.end(), pinnedRow) - rows.begin());
        pinnedStart = static_cast<int>(rows.size());
        // D29: pinned channels close the list in role order (bus, FX, master). A bus channel that
        // stands for a folder is drawn by its folder row and keeps its place among the music.
        std::vector<std::pair<int, int>> pinned; // rank, track index
        for (int i = 0; i < count; ++i)
        {
            const auto identity = owner.session.trackIdentity(i);
            const auto role = owner.session.role(identity);
            if (!trackRole::isPinned(role) || owner.session.trackHidden(identity)) continue;
            bool folderBus = false;
            for (const auto& definition : folders)
                if (definition.hasBus() && identity == definition.bus) folderBus = true;
            if (folderBus) continue;
            pinned.emplace_back(trackRole::pinnedRank(role), i);
        }
        std::stable_sort(pinned.begin(), pinned.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& entry : pinned)
        {
            Row row;
            row.track = entry.second;
            row.pinned = true;
            rows.push_back(row);
            if (hasMacroLane(owner.session.trackIdentity(entry.second)))
            {
                Row lane;
                lane.laneOf = entry.second;
                lane.pinned = true;
                rows.push_back(lane);
            }
            emitAutomation(entry.second, 0, true);
        }

        rowTops.assign(1, headerHeight());
        for (const auto& row : rows)
        {
            int value = row.isFolder ? (row.folderID == resizingFolder ? resizePreview : owner.session.folderHeight(row.folderID))
                      : row.automationLane() ? row.automationHeight + automationLane::gutter
                      : row.addLane ? automationLane::addRowHeight
                      : row.takeLane() ? takeLaneHeightOf(row) + automationLane::gutter
                      : row.laneOf >= 0 ? laneHeightFor(row.laneOf, row.depth) : 26;
            if (row.track >= 0)
            {
                const auto identity = owner.session.trackIdentity(row.track);
                value = identity == resizingTrack ? resizePreview : owner.session.trackHeight(identity);
                if (row.isFolder) value = std::max(value, 26);
            }
            rowTops.push_back(rowTops.back() + value);
        }
    }
    int top(int row) const
    {
        row = std::clamp(row, 0, static_cast<int>(rows.size()));
        if (row < topEnd) return owner.viewport.getViewPositionY() + rowTops[static_cast<size_t>(row)];
        // Every pinned row, the first one included, is laid out in the sticky block.
        if (row < pinnedStart) return rowTops[static_cast<size_t>(row)];
        return pinnedTop() + rowTops[static_cast<size_t>(row)] - rowTops[static_cast<size_t>(pinnedStart)];
    }
    int height(int row) const { return rowTops[static_cast<size_t>(std::clamp(row + 1, 0, static_cast<int>(rowTops.size()) - 1))]
        - rowTops[static_cast<size_t>(std::clamp(row, 0, static_cast<int>(rowTops.size()) - 1))]; }
    // D50: bottom of the sticky top block (the body top when nothing is pinned).
    int topBlockBottom() const { return owner.viewport.getViewPositionY() + rowTops[static_cast<size_t>(topEnd)]; }
    // A scrolling row whose top slid under the sticky top block.
    bool underTopBlock(int row) const { return row >= topEnd && row < pinnedStart && topEnd > 0 && top(row) < topBlockBottom(); }
    int pinnedHeight() const { return rowTops.back() - rowTops[static_cast<size_t>(pinnedStart)]; }
    // Bottom of the scrolling musical rows in content coordinates.
    int normalContentBottom() const { return rowTops[static_cast<size_t>(pinnedStart)]; }
    // The pinned block hugs the bottom of the visible area, never above its own content.
    int pinnedTop() const
    {
        if (pinnedStart >= static_cast<int>(rows.size())) return normalContentBottom();
        const int visibleBottom = owner.viewport.getViewPositionY() + owner.viewport.getMaximumVisibleHeight();
        return std::max(normalContentBottom(), visibleBottom - pinnedHeight());
    }
    // Scrollable content ends with the pinned block, so the last musical row can clear it.
    int contentHeight() const { return normalContentBottom() + pinnedHeight() + 38; }
    int rowAt(float y) const
    {
        if (y < bodyTop()) return -1;
        if (y < topBlockBottom())
        {
            for (int r = 0; r < topEnd; ++r)
                if (y < top(r) + height(r)) return r;
            return -1;
        }
        if (pinnedStart < static_cast<int>(rows.size()) && y >= pinnedTop())
        {
            for (int r = pinnedStart; r < static_cast<int>(rows.size()); ++r)
                if (y >= top(r) && y < top(r + 1)) return r;
            return -1;
        }
        if (y >= normalContentBottom()) return -1;
        return static_cast<int>(std::upper_bound(rowTops.begin(), rowTops.end(), y) - rowTops.begin()) - 1;
    }
    // Channel index for hit testing; a bus folder row stands for its bus channel.
    int trackAt(float y) const
    {
        const int row = rowAt(y);
        return row < 0 ? -1 : rows[static_cast<size_t>(row)].track;
    }
    int rowOfTrack(int track) const
    {
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].track == track) return static_cast<int>(i);
        return -1;
    }
    int rowOfFolder(const juce::String& id) const
    {
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].isFolder && rows[i].folderID == id) return static_cast<int>(i);
        return -1;
    }
    bool trackVisible(int track) const { return rowOfTrack(track) >= 0; }
    int edgeAt(juce::Point<float> point) const
    {
        if (point.y < bodyTop()) return -1;
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            // Pinned rows keep their fixed block: no resize handle above or below them.
            if ((row.track < 0 && !row.isFolder) || row.pinned) continue;
            // The last musical row ends where the scrolling content ends, not where the pinned
            // block happens to float: its seam stays grabbable unless the footer covers it.
            const bool lastScrollingRow = r + 1 == pinnedStart;
            const auto boundary = lastScrollingRow ? normalContentBottom() : top(r) + height(r);
            // A seam scrolled under the sticky top block belongs to the block, not to the row.
            if (r >= topEnd && boundary < topBlockBottom() + 3) continue;
            if (lastScrollingRow && pinnedStart < static_cast<int>(rows.size()) && pinnedTop() < boundary - 3)
                continue;
            if (std::abs(point.y - boundary) <= 3) return r;
        }
        return -1;
    }
    void updateHeight()
    {
        rebuildRows();
        setSize(getWidth(), std::max(owner.viewport.getMaximumVisibleHeight(), contentHeight()));
        updateControls();
        repaint();
    }
    static juce::Rectangle<float> previewBounds(juce::Rectangle<float> rect)
    {
        const auto offset = std::min(17.0f, rect.getHeight() - 3);
        return {rect.getX(), rect.getY() + offset, rect.getWidth(),
                std::max(1.0f, rect.getHeight() - offset - 4)};
    }
    void mouseExit(const juce::MouseEvent&) override
    {
        if (hoverCut && !draggingCut) { hoverCut.reset(); repaint(); }
        if (hoverFade && !draggingFade) { hoverFade.reset(); repaint(); } // D76
        if (hoverAudio.isValid() || hoverCrossfade.isValid()) { hoverAudio = hoverCrossfade = {}; repaint(); } // D70
        if (stretchHover) { stretchHover.reset(); repaint(); } // D71
        slipHover = false; // D104
    }
    void mouseMove(const juce::MouseEvent& e) override
    {
        hoverVelocity(e.position);
        updateFadeHover(e.position); // D70: handles and the crossfade chip of the part under the pointer
        if (updateStretchHover(e.position, e.mods)) return; // D71: Control over an edge band
        if (updateSlipHover(e.position, e.mods)) return; // D104: Cmd + Option over a part's body
        if (owner.tool == Arrangement::Tool::cut) repaint();
        const bool partEnd = resizingPart.isValid() || trimmingPart.isValid() || (owner.tool != Arrangement::Tool::paint
            && owner.tool != Arrangement::Tool::erase && owner.tool != Arrangement::Tool::cut && owner.tool != Arrangement::Tool::glue
            && (partEndAt(e.position).has_value() || partStartAt(e.position).has_value()) && !inlineAreaAt(e.position));
        if (inLocatorBand(e.position))
        {
            setMouseCursor(locatorBand::cursor(owner.session, locatorRow(e.position), e.position.x,
                                               [this](double beat) { return xOfBeat(beat); }));
            return;
        }
        // D70: the fade handles and, with Option, the fade curves.
        if (owner.tool != Arrangement::Tool::paint && owner.tool != Arrangement::Tool::erase && owner.tool != Arrangement::Tool::cut
            && owner.tool != Arrangement::Tool::glue)
        {
            if (e.mods.isAltDown() && fadeShapeAt(e.position)) { setMouseCursor(juce::MouseCursor::UpDownResizeCursor); return; }
            if (fadeHandleAt(e.position)) { setMouseCursor(juce::MouseCursor::LeftRightResizeCursor); return; }
        }
        // D76: a cut's crossfade on an audio part: the pointed cut is the shape commands' target; its edges drag.
        if (const auto fade = owner.tool == Arrangement::Tool::select ? compFadeAt(e.position) : std::nullopt)
        {
            focusedCut = std::pair { fade->first.part, fade->first.beat };
            const bool edge = fade->second;
            if (edge != hoverFade.has_value() || (edge && (hoverFade->part != fade->first.part || hoverFade->beat != fade->first.beat)))
            {
                hoverFade = edge ? std::optional<CompFade>(fade->first) : std::nullopt;
                repaint();
            }
            if (edge) { setMouseCursor(juce::MouseCursor::LeftRightResizeCursor); return; }
        }
        else if (hoverFade) { hoverFade.reset(); repaint(); }
        const bool noteEdge = !partEnd && inlineEdgeAt(e.position);
        if (const auto cut = takeEdgeAt(e.position) < 0 ? compCutAt(e.position) : std::nullopt;
            cut.has_value() != hoverCut.has_value() || (cut && hoverCut && (cut->part != hoverCut->part || cut->beat != hoverCut->beat)))
        {
            hoverCut = cut;
            repaint();
        }
        if (hoverCut) { setMouseCursor(juce::MouseCursor::LeftRightResizeCursor); return; }
        setMouseCursor(edgeAt(e.position) >= 0 || laneEdgeAt(e.position) >= 0 || takeEdgeAt(e.position) >= 0 || inlineLaneEdgeAt(e.position) ? juce::MouseCursor::UpDownResizeCursor
                      : noteEdge             ? juce::MouseCursor::LeftRightResizeCursor
                      : inRuler(e.position)  ? juce::MouseCursor::PointingHandCursor
                      : partEnd              ? juce::MouseCursor::LeftRightResizeCursor
                                             : style::toolCursor(owner.currentToolIcon()));
    }
    bool inRuler(juce::Point<float> point) const
    {
        const int y = owner.viewport.getViewPositionY();
        return point.y >= y && point.y < y + rowsHeight() && point.x >= owner.viewport.getViewPositionX() + labelWidth;
    }
    bool inLocatorBand(juce::Point<float> point) const
    {
        const int y = owner.viewport.getViewPositionY() + rowsHeight();
        return point.y >= y && point.y < y + locator::bandHeight && point.x >= owner.viewport.getViewPositionX() + labelWidth;
    }
    int locatorRow(juce::Point<float> point) const
    {
        return juce::roundToInt(point.y) - owner.viewport.getViewPositionY() - rowsHeight();
    }
    // D105: the axis is a window of the whole arrangement, at most axisWindow px wide, so every position in it stays
    // exact in float. axisOffset is the window's left edge in whole-arrangement pixels (whole pixels; 0 while the
    // arrangement fits); content x of a beat is labelWidth + beat × scale − axisOffset.
    static constexpr double axisWindow = 4194304.0;
    double axisOffset = 0;
    double axisEnd = 32; // the arrangement's end in beats, set by refresh(); the scroll bar spans to it
    double xOfBeatExact(double beat) const { return labelWidth + beat * scale - axisOffset; }
    static constexpr double farEdge = 8192.0;
    // D105: sample depth, where one sample of the project clock is at least 2 px wide at `beat`. There audio edits
    // land on whole samples instead of a grid that is far coarser; MIDI keeps its grid.
    double pixelsPerSample(double beat) const
    {
        const auto secondsPerBeat = (owner.session.secondsAtBeat(beat + 1.0e-3) - owner.session.secondsAtBeat(beat)) / 1.0e-3;
        const auto rate = owner.session.displaySampleRate();
        return secondsPerBeat > 0 && rate > 0 ? scale / (secondsPerBeat * rate) : 0.0;
    }
    bool atSampleDepth(double beat) const { return pixelsPerSample(beat) >= 2.0; }
    double toWholeSample(double beat) const
    {
        const auto rate = owner.session.displaySampleRate();
        return owner.session.beatAtSeconds(std::round(owner.session.secondsAtBeat(beat) * rate) / rate);
    }
    // A beat delta whose length in seconds, measured from `from`, is a whole number of samples.
    double wholeSampleDelta(double from, double delta) const
    {
        const auto rate = owner.session.displaySampleRate();
        const auto seconds = owner.session.secondsAtBeat(from + delta) - owner.session.secondsAtBeat(from);
        return owner.session.beatAtSeconds(owner.session.secondsAtBeat(from) + std::round(seconds * rate) / rate) - from;
    }
    // Where an audio edit lands: free with Alt, on a whole sample at sample depth, else on the grid.
    double snapAudio(double beat, bool free) const
    {
        return free ? beat : atSampleDepth(beat) ? toWholeSample(beat) : owner.session.snapToGrid(beat, scale);
    }
    // "sample 4 013 701": the project clock's sample at a beat, digits in groups of three.
    juce::String sampleText(double beat) const
    {
        const auto digits = juce::String(timecode::sampleAt(owner.session.secondsAtBeat(beat), owner.session.displaySampleRate()));
        juce::String grouped;
        for (int i = 0; i < digits.length(); ++i)
        {
            if (i > 0 && (digits.length() - i) % 3 == 0) grouped << ' ';
            grouped << digits[i];
        }
        return "sample " + grouped;
    }
    double beatOfX(double x) const { return (x - labelWidth + axisOffset) / scale; }
    float xOfBeat(double beat) const { return static_cast<float>(xOfBeatExact(beat)); }
    // A whole-pixel x for lines, kept in int range for beats far outside the window (D105).
    int xPixel(double beat) const { return juce::roundToInt(std::clamp(xOfBeatExact(beat), -farEdge, getWidth() + farEdge)); }
    std::optional<locatorBand::Gesture> locatorGesture;
    void scrubTo(float x, bool press)
    {
        // The press relocates through seek() (playback continues there); later drag positions use scrub().
        const auto beat = std::max(0.0, beatOfX(x));
        const auto result = press ? owner.session.seek(beat) : owner.session.scrub(beat);
        if (result.failed()) { if (owner.onError) owner.onError(result.getErrorMessage()); }
        else if (owner.onSeek) owner.onSeek();
    }
    juce::Rectangle<float> bounds(const PartInfo& p) const
    {
        // Parts of a hidden (collapsed) channel keep their model position but render nowhere.
        const int row = rowOfTrack(p.track);
        if (row < 0 || (paintingTopBlock && row >= topEnd)) return { 0, -10000, 0, 0 };
        // D105: edges far outside the axis window are clipped to its neighbourhood, so the rect stays exact in
        // float; anything drawn inside a part is placed from beats (xOfBeatExact), never from a clipped edge.
        const auto left = xOfBeatExact(p.start), right = left + std::max(6.0, p.length * scale);
        const auto l = std::max(left, -farEdge), r = std::min(right, getWidth() + farEdge);
        return { static_cast<float>(l), static_cast<float>(top(row) + 3), static_cast<float>(std::max(0.0, r - l)), height(row) - 6.0f };
    }
    void paint(juce::Graphics& g) override
    {
        // The rows paint twice (scrolled, then the sticky block): both passes share one set of model lookups.
        paintModel.emplace();
        // A sliced part leaves hundreds of outlines; past that, the ones no longer on screen go.
        if (++outlinePaint; waveformOutlines.size() > 4096)
            std::erase_if(waveformOutlines, [this](const auto& kept) { return kept.second.used + 2 < outlinePaint; });
        const juce::ScopeGuard forget { [this] { paintModel.reset(); } };
        paintRows(g);
        if (filter.isNotEmpty() && shownTracks() == 0)
        {
            const int left = owner.viewport.getViewPositionX();
            g.setColour(palette::secondary);
            g.setFont(style::font(style::metrics::body));
            g.drawText("No tracks match \"" + search.getText().trim() + "\"", left + labelWidth + 16, bodyTop() + 12, 420, 20,
                       juce::Justification::centredLeft, true);
        }
    }
    int shownTracks() const
    {
        int shown = 0;
        for (const auto& row : rows)
            if (row.track >= 0 && !row.isFolder && !row.pinned) ++shown;
        return shown;
    }
    juce::String filterCount() const
    {
        int total = 0;
        for (int i = 0; i < owner.session.trackNames().size(); ++i)
            if (!trackRole::isPinned(owner.session.role(owner.session.trackIdentity(i)))) ++total;
        return juce::String(shownTracks()) + " of " + juce::String(total) + " tracks" + juce::String::fromUTF8(" \xc2\xb7 ") + "Esc clears";
    }
    // What one paint asks the session more than once, read once: every such question walks the edit's tracks,
    // and a paint asks them per part (its colour, its audio view, its fades) whatever the size of its clip.
    // An audio part's fades as fadeLayout reads them, in seconds.
    struct FadeTimes
    {
        double startSeconds = 0, lengthSeconds = 0, fadeInSeconds = 0, fadeOutSeconds = 0, overlapInSeconds = 0, overlapOutSeconds = 0;
        tracktion::AudioFadeCurve::Type fadeInShape = tracktion::AudioFadeCurve::convex, fadeOutShape = tracktion::AudioFadeCurve::convex;
    };
    struct PaintModel
    {
        std::vector<juce::ValueTree> tracks;
        std::vector<juce::Colour> colours;
        std::optional<std::vector<PartInfo>> parts;
        // By part id: a sliced kit paints hundreds of parts, each asking several times.
        std::unordered_map<juce::String, std::optional<ProjectSession::AudioPartView>> audio;
        std::unordered_map<juce::String, std::optional<FadeTimes>> fades;
    };
    mutable std::optional<PaintModel> paintModel; // set only while paint() runs
    juce::ValueTree trackAt(int index) const
    {
        if (!paintModel) return owner.session.trackIdentity(index);
        if (paintModel->tracks.empty())
            for (int i = 0, count = owner.session.trackNames().size(); i < count; ++i) paintModel->tracks.push_back(owner.session.trackIdentity(i));
        return juce::isPositiveAndBelow(index, static_cast<int>(paintModel->tracks.size())) ? paintModel->tracks[static_cast<size_t>(index)] : juce::ValueTree();
    }
    juce::Colour trackColourAt(int index) const
    {
        if (!paintModel) return owner.session.trackColour(owner.session.trackIdentity(index));
        if (paintModel->colours.empty())
        {
            trackAt(0);
            for (const auto& track : paintModel->tracks) paintModel->colours.push_back(owner.session.trackColour(track));
        }
        // An invalid identity is the selected track to the session, as it was before.
        return juce::isPositiveAndBelow(index, static_cast<int>(paintModel->colours.size())) ? paintModel->colours[static_cast<size_t>(index)]
                                                                                              : owner.session.trackColour({});
    }
    std::vector<PartInfo> partsNow() const
    {
        if (!paintModel) return owner.session.parts();
        if (!paintModel->parts) paintModel->parts = owner.session.parts();
        return *paintModel->parts;
    }
    std::optional<ProjectSession::AudioPartView> audioView(const juce::ValueTree& identity) const
    {
        if (!paintModel) return owner.session.audioPart(identity);
        const auto id = identity[tracktion::IDs::id].toString();
        if (id.isEmpty()) return owner.session.audioPart(identity);
        if (const auto found = paintModel->audio.find(id); found != paintModel->audio.end()) return found->second;
        return paintModel->audio.emplace(id, owner.session.audioPart(identity)).first->second;
    }
    // Caption widths by font and text: shaping a part's name again on every paint costs more than drawing it.
    mutable std::unordered_map<juce::String, float> textWidths;
    float textWidth(const juce::Font& font, const juce::String& text) const
    {
        if (textWidths.size() > 4096) textWidths.clear();
        const auto key = font.toString() + "\n" + text;
        if (const auto found = textWidths.find(key); found != textWidths.end()) return found->second;
        return textWidths[key] = juce::GlyphArrangement::getStringWidth(font, text);
    }
    // Part captions, shaped once per font, text and box size: as Graphics::drawText, whose own cache keeps 128 and
    // so shapes again on every paint once a view shows more captions than that (a sliced drum kit shows hundreds).
    mutable std::unordered_map<juce::String, juce::GlyphArrangement> captionGlyphs;
    void drawCaption(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, bool ellipsis = true) const
    {
        if (text.isEmpty() || !g.clipRegionIntersects(area)) return;
        if (captionGlyphs.size() > 4096) captionGlyphs.clear();
        const auto font = g.getCurrentFont();
        const auto key = font.toString() + "\n" + text + "\n" + juce::String(area.getWidth()) + "x" + juce::String(area.getHeight()) + (ellipsis ? "e" : "");
        auto found = captionGlyphs.find(key);
        if (found == captionGlyphs.end())
        {
            juce::GlyphArrangement glyphs;
            const auto w = static_cast<float>(area.getWidth()), h = static_cast<float>(area.getHeight());
            glyphs.addCurtailedLineOfText(font, text, 0.0f, 0.0f, w, ellipsis);
            glyphs.justifyGlyphs(0, glyphs.getNumGlyphs(), 0.0f, 0.0f, w, h, juce::Justification::centredLeft);
            found = captionGlyphs.emplace(key, std::move(glyphs)).first;
        }
        found->second.draw(g, juce::AffineTransform::translation(static_cast<float>(area.getX()), static_cast<float>(area.getY())));
    }
    void paintRows(juce::Graphics& g)
    {
        // D50: the sticky top block paints over the rows that scroll under it.
        const juce::Rectangle<int> block(0, bodyTop(), getWidth(), topBlockBottom() - bodyTop());
        if (block.isEmpty()) { paintContent(g); return; }
        {
            const juce::Graphics::ScopedSaveState saved(g);
            g.excludeClipRegion(block);
            paintContent(g);
        }
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(block);
        const juce::ScopedValueSetter<bool> topOnly(paintingTopBlock, true);
        paintContent(g);
        // A stronger 2-pixel seam marks where the pinned block ends.
        g.setColour(palette::divider.brighter(0.5f));
        g.fillRect(0, block.getBottom() - 2, getWidth(), 2);
    }
    // The grid, the lanes and the parts: everything the fixed column is painted over.
    void paintTimeline(juce::Graphics& g, juce::Rectangle<int> area)
    {
        // D61.3 review: the project grid draws here as in the piano roll (`grid` lines, bars in `barLine`), so a
        // snap change shows; a grid finer than 8 px (twice the roll's limit: rows of parts, not notes) is left undrawn
        // but still snaps.
        const auto fromBeat = std::max(0.0, beatOfX(area.getX()));
        const auto toBeat = beatOfX(area.getRight()) + 1.0;
        if (const auto step = owner.session.gridStep(fromBeat, scale); step <= 0 || step * scale >= 8)
        {
            g.setColour(palette::grid);
            for (const auto beat : owner.session.gridLines(fromBeat, toBeat, scale))
                g.drawVerticalLine(xPixel(beat), static_cast<float>(headerHeight()), static_cast<float>(getHeight()));
        }
        // D43: bar lines follow the document's meter map; the ruler band itself is painted by the
        // sticky tempo lane through paintRuler.
        const auto bars = meter::thinned(owner.session.barsInRange(fromBeat - 1.0, toBeat), scale, 8);
        for (const auto& bar : bars)
        {
            const int x = xPixel(bar.start);
            g.setColour(palette::barLine);
            g.drawVerticalLine(x, static_cast<float>(headerHeight()), static_cast<float>(getHeight()));
        }
        paintAutomationLanes(g, area);
        paintTakeLanes(g, area);
        const auto selection = owner.session.selectedArrangementParts();
        const auto contains = [](const std::vector<juce::ValueTree>& list, const juce::ValueTree& id)
        { return std::find(list.begin(), list.end(), id) != list.end(); };
        // UI09: parts displaced by a move drag lift: they paint last, over one shared shadow.
        const bool lifting = dragging && (previewStart != moving.start || previewTrack != moving.track);
        auto parts = partsNow();
        // D106: a muted part paints first, under the parts that cover it.
        std::stable_partition(parts.begin(), parts.end(), [](const auto& part) { return part.muted; });
        const bool anyMuted = !parts.empty() && parts.front().muted;
        const auto mutedBelow = [&](const PartInfo& over)
        {
            if (!anyMuted || over.muted) return 0;
            return static_cast<int>(std::count_if(parts.begin(), parts.end(), [&](const auto& under)
            { return under.muted && under.track == over.track && under.start >= over.start - 1.0e-6
                  && under.start + under.length <= over.start + over.length + 1.0e-6; }));
        };
        const auto isMoving = [&](const auto& part)
        { return dragging && (part.identity == moving.identity || (groupDrag && contains(selection, part.identity))); };
        const auto firstLifted = std::stable_partition(parts.begin(), parts.end(),
                                                       [&](const auto& part) { return !(lifting && isMoving(part)); });
        struct Painted { PartInfo part; juce::Rectangle<float> rect; juce::Colour colour; };
        std::vector<Painted> audioPainted; // D70: their overlaps paint over every part
        const auto shown = area.toFloat();
        for (auto it = parts.begin(); it != parts.end(); ++it)
        {
            // A part outside the repaint that no gesture moves or reshapes is skipped before it is copied.
            if (it != firstLifted && !isMoving(*it) && !bounds(*it).intersects(shown) && !stretching(it->identity)
                && it->identity != resizingPart && it->identity != trimmingPart)
                continue;
            auto part = *it;
            const bool selected = contains(selection, part.identity) || contains(marqueeHits, part.identity);
            // D46: a group drag previews every selected part by the dragged part's offset.
            if (isMoving(part))
            {
                part.start += previewStart - moving.start;
                part.track += previewTrack - moving.track;
            }
            if (it == firstLifted)
            {
                juce::Path lifted;
                for (auto l = firstLifted; l != parts.end(); ++l)
                {
                    auto shifted = *l;
                    shifted.start += previewStart - moving.start;
                    shifted.track += previewTrack - moving.track;
                    lifted.addRoundedRectangle(bounds(shifted), 2.0f);
                }
                style::paintLiftShadow(g, lifted);
            }
            if (resizingPart.isValid() && part.identity == resizingPart) part.length = partResizePreview;
            // D71: a stretched part's notes are drawn from its unstretched length into its stretched bounds.
            const auto unstretchedLength = part.length;
            const bool stretched = stretching(part.identity);
            part = stretchedPart(part);
            if (!bounds(part).intersects(area.toFloat()) && !(trimmingPart.isValid() && part.identity == trimmingPart)) continue;
            // Parts inherit their track's colour, including parts created, recorded, imported,
            // duplicated, pasted or moved onto the track; the default is the palette's first colour.
            // D81: a frozen track's parts are attenuated towards the canvas: locked, their audio is the frozen file.
            // D83: a disabled track's parts are attenuated the same way, and stay editable.
            const auto colour = owner.session.partFrozen(part.identity) || owner.session.trackDisabled(owner.session.trackIdentity(part.track))
                                    ? trackColourAt(part.track).interpolatedWith(palette::canvas, 0.58f) : trackColourAt(part.track);
            if (trimmingPart.isValid() && part.identity == trimmingPart)
            {
                // D05: the left trim's preview; the audio being cut away shows at 22 % on the canvas.
                const auto end = part.start + part.length;
                if (trimPreview > part.start) paintTrimmedAway(g, part, colour);
                part.start = trimPreview;
                part.length = end - trimPreview;
            }
            const auto rect = bounds(part);
            // Selection keeps the track colour and adds an outline; the hue is never replaced.
            g.setColour(part.missing ? colour.withAlpha(0.20f) : part.muted ? colour.withAlpha(0.22f) : colour);
            g.fillRoundedRectangle(rect, 2);
            if (part.muted && !part.missing)
            {
                // D106: a muted part keeps a dashed outline in its track colour.
                juce::Path outline, dashed;
                outline.addRoundedRectangle(rect.reduced(0.5f), 2.0f);
                const float dashes[] { 3.0f, 3.0f };
                juce::PathStrokeType(1.0f).createDashedStroke(dashed, outline, dashes, 2);
                g.setColour(colour);
                g.fillPath(dashed);
            }
            g.setColour(part.missing ? colour : part.muted ? palette::text : foregroundOn(colour));
            if (selected || part.missing) g.drawRoundedRectangle(rect.reduced(0.5f), 2, 1);
            if (stretchHover && stretchHover->part == part.identity)
            {
                // D71: the edge band Control would stretch lifts.
                g.setColour(foregroundOn(colour).withAlpha(0.18f));
                g.fillRect(stretchHover->fromLeft ? rect.withWidth(6.0f) : rect.withLeft(rect.getRight() - 6.0f));
                g.setColour(part.missing ? colour : foregroundOn(colour));
            }
            if (isEraseTarget(part.identity))
            {
                // Erase strokes show what will disappear before one undoable commit.
                g.setColour(palette::background.withAlpha(0.6f));
                g.fillRoundedRectangle(rect, 2);
                g.setColour(palette::danger);
                g.drawRoundedRectangle(rect.reduced(0.5f), 2, 1);
                continue;
            }
            if (part.audio)
            {
                paintAudioPart(g, part, rect, colour);
                if (stretched) paintStretchOrigin(g, *it, rect, foregroundOn(colour));
                if (const auto below = mutedBelow(part); below > 0) paintMutedBelow(g, rect, below, palette::text);
                audioPainted.push_back({ part, rect, colour });
                continue;
            }
            g.setFont(11.0f);
            if (part.muted)
            {
                paintMutedCaption(g, part.name, juce::Rectangle<float>(rect.getX() + 7, rect.getY() + 2, std::max(0.0f, rect.getWidth() - 14), 13));
                g.setColour(palette::text.withAlpha(0.4f));
            }
            else g.drawText(part.name, juce::Rectangle<float>(rect.getX() + 7, rect.getY() + 2,
                            std::max(0.0f, rect.getWidth() - 14), 13).toNearestInt(), juce::Justification::centredLeft);
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(rect.toNearestInt());
            const bool slipped = slipping(part.identity); // D104: the notes as the slip moves them
            if (inlinePart(part) && !stretched && !slipped) { paintInline(g, part, colour); continue; }
            const auto previewArea = previewBounds(rect);
            for (const auto& mark : notePreview(slippedNotes(part.identity), stretched ? unstretchedLength : part.length, previewArea))
                g.fillRect(mark);
            if (slipped) continue;
            if (!stretched) paintCompMarks(g, part.identity, it->start, rect, foregroundOn(colour));
            else paintStretchOrigin(g, *it, rect, foregroundOn(colour));
        }
        for (const auto& painted : audioPainted) paintOverlap(g, painted.part, painted.rect, painted.colour);
        paintFolderThumbnails(g, parts, area);
        if (const auto recording = owner.session.recordingPreview())
        {
            const auto rect = bounds(recording->part);
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(rect.toNearestInt());
            g.setColour(palette::selection.withAlpha(0.35f));
            g.fillRoundedRectangle(rect, 2);
            g.setColour(palette::danger);
            g.drawRoundedRectangle(rect.reduced(0.5f), 2, 1);
            const auto previewArea = previewBounds(rect);
            for (const auto& mark : notePreview(recording->notes, recording->part.length, previewArea)) g.fillRect(mark);
            g.setFont(11.0f);
            g.drawText("Recording", rect.reduced(5, 0).removeFromTop(16).toNearestInt(), juce::Justification::centredLeft);
        }
        for (const auto& recording : owner.session.audioRecordingPreviews()) paintAudioRecording(g, recording);
        {
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(static_cast<int>(labelWidth), 0, std::max(0, getWidth() - static_cast<int>(labelWidth)), getHeight());
            paintPendingParts(g);
            paintCuts(g);
            paintGlue(g);
            // D45: every marker crosses the track rows, over the parts; a range also marks its end.
            // The lanes' live preview is drawn, so a line follows the marker while it is dragged.
            paintMarkerLines(g, static_cast<float>(headerHeight()), static_cast<float>(getHeight()));
        }
        if (marqueeArmed && !marqueeRect.isEmpty()) style::paintRangeOverlay(g, marqueeRect, true);
        const int left = owner.viewport.getViewPositionX();
        {
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(left + labelWidth, 0, std::max(0, getWidth() - left - labelWidth), getHeight());
            drawPlayhead(g, static_cast<float>(xOfBeatExact(playheadBeat)), 0, static_cast<float>(getHeight()), palette::accent);
        }
    }
    void paintContent(juce::Graphics& g)
    {
        g.fillAll(palette::canvas);
        const auto area = g.getClipBounds();
        const auto tracks = owner.session.trackNames();
        if (tracks.isEmpty())
        {
            g.setColour(palette::text);
            g.setFont(16.0f);
            g.drawFittedText("No tracks yet\nDouble-click the empty track column, add a track from the command search, or import MIDI.",
                             getLocalBounds().reduced(24), juce::Justification::centred, 2);
            return;
        }
        g.setFont(13.0f);
        // Inside the sticky block only pinned rows draw their seams: scrolled rows pass beneath it.
        for (int i = 0; i < (paintingTopBlock ? topEnd : static_cast<int>(rows.size())); ++i)
        {
            const auto& background = rows[static_cast<size_t>(i)];
            // D59.2: a macro lane is a recessed band (its macros' automation has lanes of its own).
            if (background.macroLane())
            {
                g.setColour(palette::canvas.withAlpha(0.6f));
                g.fillRect(0, top(i), getWidth(), height(i));
            }
            // D61: an automation lane is recessed under its track and opens with its resize gutter;
            // the "+ Lane" gap is the arrangement background. Neither draws a row rule.
            if (background.automationLane())
            {
                g.setColour(style::colours::automationLane);
                g.fillRect(0, top(i), getWidth(), height(i));
                g.setColour(palette::surface);
                g.fillRect(0, top(i), getWidth(), automationLane::gutter);
                continue;
            }
            if (background.addLane)
            {
                g.setColour(palette::background);
                g.fillRect(0, top(i), getWidth(), height(i));
                continue;
            }
            if (background.takeLane())
            {
                g.setColour(style::colours::automationLane);
                g.fillRect(0, top(i), getWidth(), height(i));
                g.setColour(palette::surface);
                g.fillRect(0, top(i), getWidth(), automationLane::gutter);
                continue;
            }
            g.setColour(palette::divider);
            g.drawHorizontalLine(top(i) + height(i), 0, static_cast<float>(getWidth()));
        }
        const int left = owner.viewport.getViewPositionX();
        // The fixed column covers the timeline behind it: a clip inside the column (a header meter, a button)
        // paints no grid and no part.
        if (area.getX() < left || area.getRight() > left + labelWidth) paintTimeline(g, area);
        // Paint after musical content so scrolling parts and the playhead stay behind the fixed column.
        g.setColour(palette::surface);
        g.fillRect(left, 0, labelWidth, getHeight());
        g.setFont(13.0f);
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            if (paintingTopBlock && r >= topEnd) break;
            const auto& row = rows[static_cast<size_t>(r)];
            const int y = top(r), rowHeight = height(r);
            if (y > area.getBottom() + 4 || y + rowHeight < area.getY() - 4) continue; // rows outside the clip
            const int indent = row.depth * indentStep;
            // Children step right as a whole; the gutter left of them carries the folder rails.
            const int x0 = left + indent, width0 = labelWidth - indent;
            if (row.isFolder)
            {
                const auto info = folderOf(row.folderID);
                // D101: a search shows every enclosing folder open, whatever its saved state.
                const bool collapsed = filter.isEmpty() && owner.session.folderCollapsed(row.folderID);
                const bool selectedRow = owner.session.selectedFolder() == row.folderID
                    || (row.track >= 0 && std::find(owner.session.selectedTrackIdentities().begin(),
                           owner.session.selectedTrackIdentities().end(),
                           owner.session.trackIdentity(row.track)) != owner.session.selectedTrackIdentities().end());
                // Selection keeps the surface: a field fill would swallow the row's field controls.
                g.setColour(palette::surface);
                g.fillRect(x0, y, width0, rowHeight);
                if (info.colour.getAlpha() > 0)
                {
                    g.setColour(info.colour);
                    g.fillRect(x0, y, 4, rowHeight);
                }
                else
                {
                    g.setColour(palette::accent);
                    g.fillRect(x0, y, 3, rowHeight);
                }
                if (selectedRow) style::paintSelectionEdge(g, { x0, y, width0, rowHeight });
                // Disclosure triangle: collapsed folders hide every member row.
                juce::Path triangle;
                // Name line on top, like a track header; the subtitle sits under it, never over it.
                const int nameLine = std::min(rowHeight, 22);
                const float cx = static_cast<float>(left + 10 + indent), cy = y + nameLine * 0.5f;
                if (collapsed) { triangle.addTriangle(cx - 3, cy - 4, cx + 4, cy, cx - 3, cy + 4); }
                else { triangle.addTriangle(cx - 4, cy - 3, cx + 4, cy - 3, cx, cy + 4); }
                // D83: a disabled folder's disclosure and name are drawn `disabled`.
                const bool folderOff = owner.session.folderDisabled(row.folderID) || owner.session.folderDisablingParent(row.folderID).isNotEmpty();
                g.setColour(folderOff ? palette::disabled : palette::text);
                g.fillPath(triangle);
                g.setFont(13.0f);
                g.drawText(info.name, left + 20 + indent, y, std::max(20, std::min(labelWidth - 50 - indent, headerLayout(labelWidth - indent, rowHeight, style::HeaderRowKind::folder).nameRight - 20)),
                           nameLine, juce::Justification::centredLeft);
                if (row.track < 0 && rowHeight >= 34)
                {
                    g.setFont(10.0f);
                    g.setColour(palette::secondary);
                    g.drawText("visual folder", left + 20 + indent, y + 19,
                               std::max(20, labelWidth - 30 - indent), 12, juce::Justification::centredLeft);
                    g.setFont(13.0f);
                }
                g.setColour(palette::divider);
                g.drawHorizontalLine(y + rowHeight, static_cast<float>(left), static_cast<float>(left + labelWidth));
                continue;
            }
            if (row.automationLane() || row.addLane)
            {
                // D61: the lane header is its own component; the gap keeps the arrangement background.
                if (row.addLane)
                {
                    g.setColour(palette::background);
                    g.fillRect(x0, y, width0, rowHeight);
                    continue;
                }
                // The lane's 4 px gutter separates it from the row above across the header as well.
                g.setColour(palette::surface);
                g.fillRect(left, y, labelWidth, automationLane::gutter);
                g.setColour(style::colours::automationHeader);
                g.fillRect(x0, y + automationLane::gutter, width0, rowHeight - automationLane::gutter);
                continue;
            }
            if (row.takeLane())
            {
                // D66: the gutter crosses the header; the header component paints the rest, one step in.
                g.setColour(palette::surface);
                g.fillRect(left, y, labelWidth, automationLane::gutter);
                g.fillRect(x0, y + automationLane::gutter, width0, rowHeight - automationLane::gutter);
                continue;
            }
            if (row.laneOf >= 0)
            {
                // D59.2: the macro lane's header: a recessed band with its caption; the grid paints the cells.
                g.setColour(palette::canvas);
                g.fillRect(x0, y, width0, rowHeight);
                g.setColour(trackColourAt(row.laneOf));
                g.fillRect(x0, y, 3, rowHeight);
                g.setColour(palette::secondary);
                g.setFont(style::font(9.0f).boldened());
                g.drawText("MACROS", x0 + 8, y + 3, width0 - 16, laneCaption - 4, juce::Justification::centredLeft, false);
                g.setFont(13.0f);
                g.setColour(palette::divider);
                g.drawHorizontalLine(y + rowHeight, static_cast<float>(left), static_cast<float>(left + labelWidth));
                continue;
            }
            const int track = row.track;
            const auto identity = trackAt(track);
            const auto& selected = owner.session.selectedTrackIdentities();
            const bool rowSelected = std::find(selected.begin(), selected.end(), identity) != selected.end();
            // A custom track colour adds only the 4px strip; the header surface stays neutral.
            if (owner.session.trackHasColour(identity))
            {
                g.setColour(trackColourAt(track));
                g.fillRect(x0, y, 4, rowHeight);
            }
            if (rowSelected) style::paintSelectionEdge(g, { x0, y, width0, rowHeight });
            int nameX = x0 + 6;
            const auto role = owner.session.role(identity);
            auto nameWidth = headerNameWidth(width0 - keybedWidthFor(row.track), rowHeight, role, row.isFolder);
            if (const auto badge = trackRole::label(role); badge.isNotEmpty())
            {
                // The master badge carries a longer word, so its chip grows instead of clipping.
                const int chipWidth = badge == "MASTER" ? 46 : 26;
                const juce::Rectangle<int> chip(nameX, y + (rowHeight >= 70 ? 3 : std::max(2, (rowHeight - 13) / 2)),
                                                chipWidth, 13);
                const auto chipColour = roleColour(role);
                g.setColour(chipColour);
                g.fillRoundedRectangle(chip.toFloat(), 3);
                g.setColour(foregroundOn(chipColour));
                g.setFont(9.0f);
                g.drawText(badge, chip, juce::Justification::centred);
                g.setFont(13.0f);
                nameX = chip.getRight() + 4;
                nameWidth = std::max(20, nameWidth - (chipWidth + 4));
            }
            // D66: a track whose record mode differs from Global says so at the end of its name line.
            if (const auto own = owner.session.trackRecordMode(identity); own && rowHeight >= 70 && trackRole::acceptsClips(role))
            {
                const auto word = takes::name(*own);
                g.setFont(10.0f);
                const int wordWidth = juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), word)) + 2;
                const int capWidth = juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), "REC")) + 5;
                const int right = nameX + nameWidth;
                g.setColour(*own == takes::Mode::replace ? palette::danger : *own == takes::Mode::newTake ? palette::accent : palette::secondary);
                g.drawText(word, right - wordWidth, y, wordWidth, 22, juce::Justification::centredRight, false);
                g.setColour(palette::secondary);
                g.drawText("REC", right - wordWidth - capWidth, y, capWidth, 22, juce::Justification::centredLeft, false);
                nameWidth = std::max(20, nameWidth - wordWidth - capWidth - 6);
                g.setFont(13.0f);
            }
            const int nameLine = rowHeight >= 70 ? 22 : rowHeight;
            // D100: the kind glyph leads a MIDI or audio track's name, in secondary; 14 px, 12 px when compact.
            if (role == ProjectSession::TrackRole::hybrid)
            {
                const float glyph = rowHeight >= 70 ? 14.0f : 12.0f;
                style::drawIcon(g, trackKind::isAudio(identity) ? style::Icon::trackAudio : style::Icon::trackMidi,
                                juce::Rectangle<float>(glyph, glyph).withPosition(static_cast<float>(nameX), y + (nameLine - glyph) * 0.5f),
                                palette::secondary);
                nameX += static_cast<int>(glyph) + 6;
                nameWidth = std::max(20, nameWidth - static_cast<int>(glyph) - 6);
            }
            // D101: a D54-hidden track shown by the search: the crossed-out eye, a dimmed name and HIDDEN.
            const bool hiddenMatch = owner.session.trackHidden(identity);
            if (hiddenMatch)
            {
                style::drawIcon(g, style::Icon::hidden, juce::Rectangle<float>(14.0f, 14.0f)
                                    .withPosition(static_cast<float>(nameX), y + (nameLine - 14) * 0.5f), palette::secondary);
                nameX += 18;
                g.setFont(9.0f);
                const int wordWidth = juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), "HIDDEN")) + 2;
                nameWidth = std::max(20, nameWidth - 18 - wordWidth - 6);
                g.setColour(palette::secondary);
                g.drawText("HIDDEN", nameX + nameWidth + 6, y, wordWidth, nameLine, juce::Justification::centredLeft, false);
                g.setFont(13.0f);
            }
            // The MASTER chip already names the master row, so it carries no track name.
            if (role != ProjectSession::TrackRole::master)
            {
                const auto name = owner.session.trackName(identity);
                const juce::Rectangle<int> nameArea(nameX, y, nameWidth, nameLine);
                style::paintMatchHighlight(g, g.getCurrentFont(), name, trackFilter::find(name, filter), filter.length(),
                                           nameArea.toFloat(), juce::Justification::centredLeft);
                // D83: a disabled track's name is drawn `disabled`.
                g.setColour(owner.session.trackDisabled(identity) ? palette::disabled : hiddenMatch ? palette::secondary : palette::text);
                g.drawText(name, nameArea, juce::Justification::centredLeft);
                // D78 board 1: a track that plays as written while the project is transposed shows the crossed glyph
                // after its name.
                if (role == ProjectSession::TrackRole::hybrid && !owner.session.followsTransposition(identity)
                    && transpose::anyNonZero(owner.session.transpositions()))
                {
                    const auto after = nameX + std::min(nameWidth - 16, juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), name)) + 6);
                    const auto mark = juce::Rectangle<float>(14.0f, 14.0f).withPosition(static_cast<float>(after), y + (nameLine - 14) * 0.5f);
                    style::drawIcon(g, style::Icon::transpose, mark, palette::secondary);
                    g.setColour(palette::danger);
                    g.drawLine(mark.getX() + 1, mark.getBottom() - 1, mark.getRight() - 1, mark.getY() + 1, 1.3f);
                }
            }
            g.setColour(palette::divider);
            g.drawHorizontalLine(y + rowHeight, static_cast<float>(left), static_cast<float>(left + labelWidth));
        }
        // Folder rails: one continuous 3-pixel rail per enclosing folder, at that folder's own indent and
        // in its colour, so a nested group reads as a bracket without crossing any control.
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (row.depth <= 0 || (paintingTopBlock && r >= topEnd)) continue;
            if (top(r) > area.getBottom() || top(r) + height(r) < area.getY()) continue;
            auto folder = row.isFolder ? folderOf(row.folderID).parent
                                       : owner.session.trackFolder(owner.session.trackIdentity(row.owner()));
            for (int level = row.depth - 1; level >= 0 && folder.isNotEmpty(); --level, folder = folderOf(folder).parent)
            {
                const auto colour = folderOf(folder).colour;
                g.setColour(colour.getAlpha() > 0 ? colour : palette::accent);
                g.fillRect(left + level * indentStep, top(r), 3, height(r));
            }
        }
        paintInlineKeybeds(g, left);
        paintDragIndicator(g, left);
        paintChordDrop(g, left);
        g.setColour(palette::divider);
        g.drawVerticalLine(left + labelWidth - 1, 0, static_cast<float>(getHeight()));
        paintPinnedBlock(g, left);
    }
    // D51: a folder row shows its members' parts, nested folders included, as dimmed read-only
    // miniatures: one band per member, merged when the members outnumber readable bands.
    void paintFolderThumbnails(juce::Graphics& g, const std::vector<PartInfo>& parts, juce::Rectangle<int> clip)
    {
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (!row.isFolder || (paintingTopBlock && r >= topEnd)) continue;
            const juce::Rectangle<float> stripe(static_cast<float>(labelWidth), top(r) + 3.0f,
                static_cast<float>(getWidth() - labelWidth), height(r) - 6.0f);
            if (!stripe.intersects(clip.toFloat())) continue;
            const auto members = owner.session.folderTracksDeep(row.folderID);
            const int count = static_cast<int>(members.size());
            if (count == 0) continue;
            const int bands = std::clamp(static_cast<int>(stripe.getHeight() / 3.0f), 1, count);
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(stripe.getSmallestIntegerContainer());
            for (const auto& part : parts)
            {
                const auto member = std::find(members.begin(), members.end(), trackAt(part.track));
                if (member == members.end()) continue;
                style::FolderPart thumb { part.start, part.length,
                    static_cast<int>(member - members.begin()) * bands / count, trackColourAt(part.track) };
                const auto rect = style::folderPartBounds(stripe, thumb, 0, stripe.getWidth() / scale, bands);
                if (!rect || !rect->intersects(clip.toFloat())) continue;
                // Segments only: notes stay in the member rows.
                g.setColour(thumb.colour.withMultipliedAlpha(0.45f));
                g.fillRect(*rect);
            }
        }
    }
    // D43: bar numbers follow the meter map, and a bar that starts a change also shows that meter,
    // so a 6/8 section is readable without a separate lane. Drawn in the sticky lane's coordinates.
    void paintRuler(juce::Graphics& g)
    {
        const int left = owner.viewport.getViewPositionX();
        const int band = rulerHeight();
        g.setColour(palette::canvas);
        g.fillRect(left + labelWidth, 0, std::max(0, getWidth() - left - labelWidth), band);
        g.setColour(palette::surface);
        g.fillRect(left, 0, labelWidth, band);
        const auto fromBeat = std::max(0.0, beatOfX(left + labelWidth) - 1.0);
        const auto toBeat = beatOfX(left + owner.viewport.getMaximumVisibleWidth()) + 1.0;
        const auto changes = owner.session.timeSignatures();
        for (const auto& row : timelineRows::layout(owner.session.rulerRows(), rulerBase))
        {
            if (row.format != timecode::Format::bars) continue;
            g.setFont(13.0f);
            for (const auto& bar : meter::thinned(owner.session.barsInRange(fromBeat, toBeat), scale, 40))
            {
                const int x = xPixel(bar.start);
                if (x < left + labelWidth) continue;
                g.setColour(palette::grid);
                g.drawVerticalLine(x, static_cast<float>(row.top), static_cast<float>(row.top + row.height));
                g.setColour(palette::secondary);
                const bool startsChange = std::any_of(changes.begin(), changes.end(), [&bar](const meter::Change& change)
                { return std::abs(change.startBeat - bar.start) < 1.0e-6; });
                auto label = juce::String(bar.number);
                if (startsChange) label += "  " + juce::String(bar.numerator) + "/" + juce::String(bar.denominator);
                g.drawText(label, x + 4, row.top, 90, row.height, juce::Justification::centredLeft);
            }
            // D105: when a beat is wide enough, beats, then sixteenths and ticks, label the row between the bars
            // ("24.3", "24.3.240"), in the position format of the Bars clock; ticks are the finest.
            const double steps[] { 1.0, 0.5, 0.25, 0.125, 60.0 / 960, 30.0 / 960, 10.0 / 960, 5.0 / 960, 2.0 / 960, 1.0 / 960 };
            constexpr double minPixels = 92;
            if (scale < minPixels) continue;
            double step = steps[0];
            for (const auto candidate : steps) if (candidate * scale >= minPixels) step = candidate;
            g.setFont(11.0f);
            for (auto i = static_cast<std::int64_t>(std::ceil(fromBeat / step - 1.0e-9)); static_cast<double>(i) * step <= toBeat; ++i)
            {
                const auto beat = static_cast<double>(i) * step;
                meter::Bar bar;
                if (meter::barAt(changes, beat, bar) && std::abs(beat - bar.start) < 1.0e-9) continue; // a bar's own label
                const auto x = xOfBeatExact(beat);
                if (x < left + labelWidth || x > left + owner.viewport.getMaximumVisibleWidth()) continue;
                auto label = owner.session.formatPosition(timecode::Format::bars, beat);
                if (step >= 0.25 && label.endsWith(".000")) label = label.dropLastCharacters(4);
                g.setColour(palette::grid);
                g.drawVerticalLine(juce::roundToInt(x), static_cast<float>(row.top + row.height / 2), static_cast<float>(row.top + row.height));
                g.setColour(palette::secondary);
                g.drawText(label, juce::roundToInt(x) + 3, row.top, 90, row.height, juce::Justification::centredLeft);
            }
        }
        // D44: Timecode, Time and Samples stack under the first row with their names in the header column.
        timelineRows::paintExtraRows(g, owner.session, rulerBase, { left + labelWidth, 0, std::max(0, getWidth() - left - labelWidth), band },
                                     fromBeat, toBeat, [this](double beat) { return static_cast<float>(xOfBeatExact(beat)); });
        timelineRows::paintCaptions(g, owner.session, rulerBase, { left, 0, labelWidth, band });
        locatorBand::paint(g, owner.session, { left + labelWidth, rowsHeight(), std::max(0, getWidth() - left - labelWidth), locator::bandHeight },
                           [this](double beat) { return xOfBeat(beat); }, locatorGesture);
        locatorBand::paintCaptions(g, { left, rowsHeight(), labelWidth, locator::bandHeight });
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(left + labelWidth, 0, std::max(0, getWidth() - left - labelWidth), band);
        drawPlayhead(g, static_cast<float>(xOfBeatExact(playheadBeat)), 0, static_cast<float>(band), palette::accent);
    }
    // D45: every marker crosses the rows from top to bottom, the pinned footer included.
    void paintMarkerLines(juce::Graphics& g, float top, float bottom)
    {
        for (const auto& m : markers.shown())
        {
            if (m.id == 0) continue; // the ghost of a marker being created
            const auto colour = MarkerLanes::colourOf(owner.session, m);
            g.setColour(colour.withAlpha(0.85f));
            g.drawVerticalLine(xPixel(m.start), top, bottom);
            if (!m.range) continue;
            g.setColour(colour.withAlpha(0.45f));
            g.drawVerticalLine(xPixel(m.end), top, bottom);
        }
    }
    // The pinned block is an opaque footer: scrolled music never shows through it, and the same
    // beat grid and playhead continue across it so the footer still reads as part of the timeline.
    void paintPinnedBlock(juce::Graphics& g, int left)
    {
        const int count = static_cast<int>(rows.size());
        if (pinnedStart >= count) return;
        const int y = pinnedTop(), band = pinnedHeight();
        const int laneX = left + labelWidth;
        const int laneWidth = std::max(0, getWidth() - laneX);
        // A stronger rule separates the pinned footer from the scrolling music above it.
        g.setColour(palette::divider);
        g.drawHorizontalLine(y - 1, 0, static_cast<float>(getWidth()));
        // The grid, the markers and the playhead stay in the lane: a bar or a playhead scrolled left of it never
        // crosses the pinned headers.
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(laneX, y, laneWidth, band);
        g.setColour(palette::canvas);
        g.fillRect(laneX, y, laneWidth, band);
        // D43: the footer's bar grid is the same meter map the ruler above it draws.
        const auto bars = meter::thinned(owner.session.barsInRange(
            std::max(0.0, beatOfX(owner.viewport.getViewPositionX())) - 1.0,
            beatOfX(owner.viewport.getViewPositionX() + owner.viewport.getMaximumVisibleWidth()) + 1.0), scale, 8);
        g.setColour(palette::grid);
        for (const auto& bar : bars)
            g.drawVerticalLine(xPixel(bar.start), static_cast<float>(y), static_cast<float>(y + band));
        for (int r = pinnedStart; r < count; ++r)
        {
            g.setColour(palette::divider);
            g.drawHorizontalLine(top(r + 1), static_cast<float>(laneX), static_cast<float>(getWidth()));
        }
        paintMarkerLines(g, static_cast<float>(y), static_cast<float>(y + band));
        drawPlayhead(g, static_cast<float>(xOfBeatExact(playheadBeat)), static_cast<float>(y),
                     static_cast<float>(y + band), palette::accent);
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (partNameEditor.isVisible() && !finishPartRename()) return;
        // D66 addition: double-clicking a part on a take lane opens that take in the MIDI editor.
        if (const int takeRow = rowAt(e.position.y); takeRow >= 0 && rows[static_cast<size_t>(takeRow)].takeLane()
            && e.position.x >= owner.viewport.getViewPositionX() + labelWidth && takeEdgeAt(e.position) < 0)
        {
            const auto& row = rows[static_cast<size_t>(takeRow)];
            compRow = -1;
            const double beat = beatAt(e.position.x);
            for (const auto& part : partsOn(row.laneOf))
                if (beat >= part.start && beat < part.start + part.length && owner.session.partTakeCount(part.identity) > row.take)
                {
                    owner.editTake(part.identity, row.take);
                    return;
                }
            return;
        }
        // D77: double-click a gain point to type its level and position.
        if (owner.session.showGainLines())
            if (const auto part = partAt(e.position); part && part->audio && owner.session.canEditGainCurve(part->identity))
                if (const auto point = automationLane::pointAt(owner.session.gainLanePoints(part->identity), gainFrame(*part), e.position))
                {
                    owner.editAutomationPoint(owner.session.trackIdentity(part->track), ProjectSession::gainLaneKey, *point, e.getScreenPosition(), part->identity);
                    return;
                }
        if (const int laneRow = rowAt(e.position.y); laneRow >= 0 && rows[static_cast<size_t>(laneRow)].automationLane()
            && e.position.x >= owner.viewport.getViewPositionX() + labelWidth)
        {
            if (const auto context = laneContext(laneRow, e.position.x))
                if (const auto point = automationEditor.pointUnder(owner.session, *context, e.position))
                    owner.editAutomationPoint(context->track, context->key, *point, e.getScreenPosition(), context->part);
            return;
        }
        if (const auto part = inlineAreaAt(e.position))
        {
            if (const auto dot = velocityDotAt(*part, e.position)) editVelocity(*part, *dot);
            return;
        }
        if (edgeAt(e.position) >= 0) return;
        const auto left = owner.viewport.getViewPositionX();
        const int rowIndex = rowAt(e.position.y);
        const auto* rowData = rowIndex >= 0 ? &rows[static_cast<size_t>(rowIndex)] : nullptr;
        if (e.mods.isLeftButtonDown() && !e.mods.isPopupMenu() && rowData != nullptr && rowData->laneOf < 0
            && e.position.x >= left + 4
            && e.position.x < left + 4 + headerNameWidth(labelWidth - rowData->depth * indentStep, height(rowIndex),
                   rowData->track >= 0 ? owner.session.role(owner.session.trackIdentity(rowData->track))
                                       : ProjectSession::TrackRole::hybrid, rowData->isFolder)
            && e.position.y < top(rowIndex) + (height(rowIndex) >= 70 ? 22 : height(rowIndex)))
        {
            if (rowData->isFolder) owner.renameFolder(rowData->folderID);
            else if (rowData->track >= 0) owner.renameTrack(owner.session.trackIdentity(rowData->track));
            return;
        }
        if (e.mods.isLeftButtonDown() && !e.mods.isPopupMenu()
            && e.position.x >= left + labelWidth)
            for (const auto& part : owner.session.parts())
                if (bounds(part).contains(e.position))
                {
                    dragging = false;
                    // D46: double-clicking a selected part opens the whole selection with it active. Its first click
                    // collapsed the selection on release: the selection it had comes back.
                    const bool recent = collapsedOn == part.identity && juce::Time::getMillisecondCounterHiRes() - collapsedAt < 1000;
                    if (recent && collapsedSelection.size() > 1) owner.session.selectParts(collapsedSelection, part.identity);
                    else if (!owner.session.setActivePart(part.identity)) owner.session.selectPart(part.identity);
                    collapsedSelection.clear();
                    collapsedOn = {};
                    // D87: an ARA part opens its plugin's editor; D73: a plain audio part the audio editor.
                    if (owner.onOpenEditor) owner.onOpenEditor();
                    return;
                }
        // D100: double-click on empty track-column space creates a MIDI track (Cmd+click an audio track).
        if (e.mods.isLeftButtonDown() && !e.mods.isPopupMenu() && !e.mods.isCommandDown() && e.getNumberOfClicks() == 2
            && e.position.x >= left && e.position.x < left + labelWidth
            && e.position.y >= bodyTop() && rowAt(e.position.y) < 0)
            owner.apply(owner.session.addTrack());
    }
    void setPlayhead(double beat)
    {
        if (beat == playheadBeat) return;
        const auto invalidate = [this](double position)
        {
            const auto x = xOfBeatExact(position);
            if (x >= labelWidth - 4 && x <= getWidth() + 4)
                repaint(juce::Rectangle<float>(static_cast<float>(x - 5), 0, 10, static_cast<float>(getHeight())).getSmallestIntegerContainer());
        };
        invalidate(playheadBeat);
        playheadBeat = beat;
        invalidate(playheadBeat);
    }
    void selectHeaderRow(juce::Point<float> position, bool extend)
    {
        const int row = rowAt(position.y);
        if (row < 0) return;
        const auto& rowData = rows[static_cast<size_t>(row)];
        const int left = owner.viewport.getViewPositionX();
        if (rowData.isFolder)
        {
            // The disclosure triangle toggles the folder; the rest of the row selects it.
            const int triangleX = left + 12 + rowData.depth * indentStep;
            if (position.x <= triangleX + 4)
                owner.session.setFolderCollapsed(rowData.folderID, !owner.session.folderCollapsed(rowData.folderID));
            if (rowData.track >= 0) owner.session.selectTrack(rowData.track, extend);
            else owner.session.clearTrackSelection();
            owner.session.selectFolder(rowData.folderID);
            partKeyboardTarget = false;
            if (isShowing()) grabKeyboardFocus();
            if (owner.onChanged) owner.onChanged();
            repaint();
            return;
        }
        // A macro lane's header selects the channel it belongs to.
        if (owner.session.selectTrack(rowData.owner(), extend))
        {
            partKeyboardTarget = false;
            if (isShowing()) grabKeyboardFocus();
            if (owner.onChanged) owner.onChanged();
            repaint();
        }
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (partNameEditor.isVisible() && !finishPartRename()) return;
        if (nameEditor.isVisible() && !finishRename()) return;
        dragging = scrubbingPlayhead = false;
        noteKeyboardTarget = false;
        laneKeyboardTarget = false;
        const bool inHeader = e.position.x < owner.viewport.getViewPositionX() + labelWidth;
        const int popupRow = rowAt(e.position.y);
        // D81: a click on a frozen part selects its track and says why nothing else happens.
        if (!inHeader && e.position.y >= bodyTop())
            if (const auto locked = frozenPartAt(e.position))
            {
                owner.session.selectTrack(locked->track);
                owner.showFrozenCallout(e.getScreenPosition());
                if (owner.onChanged) owner.onChanged();
                return;
            }
        // D61: the lane's own menu, on its band.
        if (e.mods.isPopupMenu() && popupRow >= 0 && rows[static_cast<size_t>(popupRow)].automationLane() && !inHeader)
        {
            const auto& row = rows[static_cast<size_t>(popupRow)];
            const auto track = owner.session.trackIdentity(row.laneOf);
            focusLane(track, row.automation);
            owner.showAutomationLaneMenu(track, row.automation, e.getScreenPosition());
            return;
        }
        // D66 addition: a take lane's bottom seam resizes that lane.
        if (const int takeEdge = takeEdgeAt(e.position); takeEdge >= 0 && e.mods.isLeftButtonDown() && !e.mods.isPopupMenu())
        {
            const auto& edgeRow = rows[static_cast<size_t>(takeEdge)];
            resizingTakeTrack = owner.session.trackIdentity(edgeRow.laneOf);
            resizingTakeIndex = edgeRow.take;
            focusTake(resizingTakeTrack, resizingTakeIndex);
            resizeOriginal = resizePreview = owner.session.takeLaneHeight(resizingTakeTrack, resizingTakeIndex);
            resizeDownY = e.position.y;
            setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
            return;
        }
        // D76: a cut crossfade's edge on an audio part sets that cut's own length (one undo step on release).
        if (e.mods.isLeftButtonDown() && !e.mods.isPopupMenu() && owner.tool == Arrangement::Tool::select)
            if (const auto fade = compFadeAt(e.position))
            {
                focusedCut = std::pair { fade->first.part, fade->first.beat };
                if (fade->second)
                {
                    draggingFade = fade->first;
                    fadePreview = fade->first.seconds;
                    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
                    repaint();
                    return;
                }
            }
        // D66 addition: a comp cut on a take lane is dragged between its neighbours (one undo step on release).
        if (const auto cut = e.mods.isLeftButtonDown() && !e.mods.isPopupMenu() ? compCutAt(e.position) : std::nullopt)
        {
            focusTake(cut->track, cut->take);
            draggingCut = cut;
            cutPreview = cut->beat;
            setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
            repaint();
            return;
        }
        // D66: a take lane's band: its menu, or with Select a drag that comps the range (one undo step on release).
        focusedTakeIndex = -1;
        if (popupRow >= 0 && rows[static_cast<size_t>(popupRow)].takeLane() && !inHeader)
        {
            const auto& row = rows[static_cast<size_t>(popupRow)];
            focusTake(owner.session.trackIdentity(row.laneOf), row.take);
            if (e.mods.isPopupMenu()) { owner.showTakeLaneMenu(e.getScreenPosition()); return; }
            focusedTakePart = {};
            for (const auto& part : partsOn(row.laneOf))
                if (const double beat = beatAt(e.position.x); beat >= part.start && beat < part.start + part.length
                    && owner.session.partTakeCount(part.identity) > row.take)
                    focusedTakePart = part.identity;
            // D76: Cmd-drag slips the take's audio under its part (Cmd-Alt free); the part and the comp stay.
            if (e.mods.isCommandDown() && focusedTakePart.isValid() && owner.session.isAudioTakePart(focusedTakePart))
            {
                takeSlip = TakeSlip { focusedTakePart, popupRow, row.take, beatAt(e.position.x), 0, false };
                setMouseCursor(juce::MouseCursor::DraggingHandCursor);
                repaint();
                return;
            }
            if (owner.tool == Arrangement::Tool::select)
            {
                compRow = popupRow;
                compAnchor = compEnd = e.mods.isAltDown() ? beatAt(e.position.x) : owner.session.snapToGrid(beatAt(e.position.x), scale);
                repaint();
            }
            return;
        }
        // D71: Control on a part's edge band arms a stretch; released without moving, it opens the part menu.
        if (e.mods.isCtrlDown() && !e.mods.isRightButtonDown() && !inHeader && stretchTool())
            if (const auto hit = stretchEdgeAt(e.position)) { armStretch(hit->first, hit->second, e); return; }
        // D104: Cmd + Option on a part's body arms a slip; released without moving, it toggles the part as Cmd does.
        if (slipModifiers(e.mods) && e.mods.isLeftButtonDown() && !inHeader && stretchTool())
            if (const auto part = slipBodyAt(e.position)) { armSlip(*part, e); return; }
        if (e.mods.isPopupMenu())
        {
            const auto row = trackAt(e.position.y);
            // D43: right-clicking the bars row sets the meter of the bar under the pointer; D44: every
            // ruler row also lists the timeline rows.
            // The empty ruler band above the tempo header opens the same rows/markers menu.
            const auto bandY = e.position.y - owner.viewport.getViewPositionY();
            if (inHeader && bandY >= 0 && bandY < rulerHeight())
            {
                partKeyboardTarget = false;
                if (isShowing()) grabKeyboardFocus();
                owner.showMeterMenu(owner.session.positionInBeats(), e.getScreenPosition(), false);
                return;
            }
            if (inRuler(e.position) || inLocatorBand(e.position))
            {
                partKeyboardTarget = false;
                if (isShowing()) grabKeyboardFocus();
                const auto y = juce::roundToInt(e.position.y) - owner.viewport.getViewPositionY();
                bool barsRow = false;
                for (const auto& row : timelineRows::layout(owner.session.rulerRows(), rulerBase))
                    barsRow |= row.format == timecode::Format::bars && y >= row.top && y < row.top + row.height;
                owner.showMeterMenu(std::max(0.0, beatOfX(e.position.x)), e.getScreenPosition(), barsRow);
                return;
            }
            if (popupRow >= 0 && inHeader && rows[static_cast<size_t>(popupRow)].isFolder)
            {
                partKeyboardTarget = false;
                if (isShowing()) grabKeyboardFocus();
                owner.showFolderMenu(rows[static_cast<size_t>(popupRow)].folderID, e.getScreenPosition());
                return;
            }
            if (inHeader && e.position.y >= bodyTop())
            {
                const auto names = owner.session.trackNames();
                if (popupRow < 0)
                {
                    // D100: empty track-column space offers the creation commands at the pointer.
                    partKeyboardTarget = false;
                    if (isShowing()) grabKeyboardFocus();
                    if (owner.onEmptySpaceMenu) owner.onEmptySpaceMenu(e.getScreenPosition());
                }
                else if (row >= 0 && row < names.size())
                {
                    partKeyboardTarget = false;
                    if (isShowing()) grabKeyboardFocus();
                    owner.showTrackMenu(owner.session.trackIdentity(row), e.getScreenPosition());
                }
            }
            else if (!inHeader && e.position.y >= bodyTop())
            {
                const auto parts = owner.session.parts();
                for (auto it = parts.rbegin(); it != parts.rend(); ++it)
                    if (bounds(*it).contains(e.position))
                    {
                        partKeyboardTarget = true;
                        if (isShowing()) grabKeyboardFocus();
                        owner.showPartMenu(it->identity, owner.session.trackIdentity(it->track), it->start, e.getScreenPosition());
                        return;
                    }
                const auto track = owner.session.trackIdentity(row);
                if (track.isValid())
                {
                    partKeyboardTarget = false;
                    owner.session.selectTrack(row);
                    if (isShowing()) grabKeyboardFocus();
                    if (owner.onChanged) owner.onChanged();
                    owner.showPartMenu({}, track, std::max(0.0, std::floor(beatOfX(e.position.x))), e.getScreenPosition());
                }
            }
            return;
        }
        if (!e.mods.isLeftButtonDown()) return;
        if (isShowing()) grabKeyboardFocus();
        // D61: a lane's bottom seam resizes it; its band is edited by the armed tool.
        if (const int laneEdge = laneEdgeAt(e.position); laneEdge >= 0)
        {
            const auto& edgeRow = rows[static_cast<size_t>(laneEdge)];
            resizingLaneTrack = owner.session.trackIdentity(edgeRow.laneOf);
            resizingLaneKey = edgeRow.automation;
            resizeOriginal = resizePreview = edgeRow.automationHeight;
            resizeDownY = e.position.y;
            setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
            return;
        }
        if (const int laneRow = rowAt(e.position.y); laneRow >= 0 && rows[static_cast<size_t>(laneRow)].automationLane() && !inHeader)
        {
            const auto& row = rows[static_cast<size_t>(laneRow)];
            focusLane(owner.session.trackIdentity(row.laneOf), row.automation);
            const auto tool = owner.tool == Arrangement::Tool::draw ? automationLane::Editor::Tool::draw
                            : owner.tool == Arrangement::Tool::paint ? automationLane::Editor::Tool::paint
                            : owner.tool == Arrangement::Tool::erase ? automationLane::Editor::Tool::erase
                            : owner.tool == Arrangement::Tool::cut ? automationLane::Editor::Tool::cut
                            : owner.tool == Arrangement::Tool::shape ? automationLane::Editor::Tool::shape
                                                                    : automationLane::Editor::Tool::select;
            if (const auto context = laneContext(laneRow, e.position.x))
                automationEditor.press(owner.session, *context, tool, e);
            else if (tool == automationLane::Editor::Tool::draw || tool == automationLane::Editor::Tool::paint
                     || tool == automationLane::Editor::Tool::shape)
                owner.apply(juce::Result::fail(noPartMessage(laneRow, e.position.x)));
            else
                automationEditor.clearSelection();
            repaint();
            return;
        }
        if (rowAt(e.position.y) >= 0 && rows[static_cast<size_t>(rowAt(e.position.y))].addLane) return;
        if (const int edge = edgeAt(e.position); edge >= 0)
        {
            partKeyboardTarget = false;
            // A visual folder row resizes its own height; a channel or bus-folder row its channel's.
            const auto& edgeRow = rows[static_cast<size_t>(edge)];
            if (edgeRow.track >= 0)
            {
                resizingTrack = owner.session.trackIdentity(edgeRow.track);
                resizeOriginal = resizePreview = owner.session.trackHeight(resizingTrack);
            }
            else
            {
                resizingFolder = edgeRow.folderID;
                resizeOriginal = resizePreview = owner.session.folderHeight(resizingFolder);
            }
            resizeDownY = e.position.y;
            setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
            return;
        }
        if (inHeader)
        {
            // D100: Cmd+click on empty track-column space creates an audio track.
            if (e.mods.isCommandDown() && e.position.y >= bodyTop() && rowAt(e.position.y) < 0)
            {
                owner.apply(owner.session.addAudioTrack());
                return;
            }
            if (e.position.y >= bodyTop())
            {
                selectHeaderRow(e.position, e.mods.isShiftDown());
                // Selecting ran a refresh, which cancels gestures: arm the drag afterwards.
                const int row = rowAt(e.position.y);
                if (row >= 0 && !rows[static_cast<size_t>(row)].isFolder && rows[static_cast<size_t>(row)].track >= 0
                    && !rows[static_cast<size_t>(row)].pinned)
                {
                    dragArmed = true;
                    dragActive = false;
                    draggedTrack = owner.session.trackIdentity(rows[static_cast<size_t>(row)].track);
                    dragDownPoint = e.position;
                    updateDropTarget(e.position.y);
                }
            }
            return;
        }
        if (inLocatorBand(e.position))
        {
            partKeyboardTarget = false;
            locatorGesture = locatorBand::begin(owner.session, locatorRow(e.position), e.position.x, beatAt(e.position.x),
                                                [this](double beat) { return xOfBeat(beat); });
            return;
        }
        if (inRuler(e.position))
        {
            scrubbingPlayhead = true;
            scrubTo(e.position.x, true);
            return;
        }
        if (beginGainGesture(e)) return; // D77
        if (owner.tool == Arrangement::Tool::cut && e.position.y >= bodyTop())
        {
            beginCut(e);
            return;
        }
        // D79: a press on a part starts a Glue stroke; elsewhere Glue acts as Select.
        if (owner.tool == Arrangement::Tool::glue && e.position.y >= bodyTop() && !e.mods.isPopupMenu() && partAt(e.position))
        {
            beginGlue(e.position);
            return;
        }
        // D49: an inline part's note area edits notes; its label strip keeps part behaviour below.
        if (const auto part = inlineAreaAt(e.position))
        {
            beginNoteGesture(*part, e);
            return;
        }
        if (owner.tool == Arrangement::Tool::erase)
        {
            erasing = true;
            collectErase(e.position, true);
            return;
        }
        if (owner.tool == Arrangement::Tool::paint && e.position.y >= bodyTop())
        {
            beginPaint(e.position);
            repaint();
            return;
        }
        // D70: Option + vertical drag on a fade's curve steps its shape; a corner handle drags a fade.
        if (e.mods.isAltDown())
            if (const auto hit = fadeShapeAt(e.position)) { beginShapeDrag(*hit, e.position.y); return; }
        if (const auto hit = fadeHandleAt(e.position)) { beginFadeDrag(*hit, e.position.x); return; }
        if (const auto start = partStartAt(e.position))
        {
            // D05: an audio part's left edge trims: the start moves and the file offset follows.
            partKeyboardTarget = true;
            owner.session.selectPart(start->identity);
            if (owner.onChanged) owner.onChanged();
            const auto view = audioView(start->identity);
            if (!view) return;
            trimmingPart = start->identity;
            trimOriginal = trimPreview = start->start;
            trimEnd = start->start + start->length;
            trimEarliest = owner.session.beatAtSeconds(std::max(0.0, view->startSeconds - view->offsetSeconds));
            trimDownX = e.position.x;
            setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
            return;
        }
        if (const auto end = partEndAt(e.position))
        {
            partKeyboardTarget = true;
            owner.session.selectPart(end->identity);
            if (owner.onChanged) owner.onChanged();
            // Selecting refreshed the timeline and cancelled gestures; arm the resize afterwards.
            resizingPart = end->identity;
            partResizeStart = end->start;
            partResizeOriginal = partResizePreview = end->length;
            partResizeDownX = e.position.x;
            partResizeLimits.reset();
            // D05: an audio part's end stays inside its file (and cannot grow while the file is missing).
            if (const auto view = audioView(end->identity))
            {
                const auto fileEnd = view->missing ? view->startSeconds + view->lengthSeconds
                                                   : view->startSeconds - view->offsetSeconds + view->sourceSeconds;
                partResizeLimits = std::make_pair(owner.session.beatAtSeconds(view->startSeconds + 0.01) - end->start,
                                                  std::max(end->length, owner.session.beatAtSeconds(fileEnd) - end->start));
            }
            setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
            return;
        }
        const auto parts = owner.session.parts();
        for (auto it = parts.rbegin(); it != parts.rend(); ++it)
            if (bounds(*it).contains(e.position))
            {
                partKeyboardTarget = true;
                // D46: Cmd toggles a part, Shift selects the range from the last clicked part.
                if (e.mods.isCommandDown() || (e.mods.isShiftDown() && rangeAnchor.isValid()))
                {
                    if (e.mods.isCommandDown()) togglePart(it->identity);
                    else selectRange(it->identity);
                    if (owner.onChanged) owner.onChanged();
                    return;
                }
                rangeAnchor = it->identity;
                moving = *it;
                down = e.position;
                previewStart = moving.start;
                previewTrack = moving.track;
                // Pressing a part of a multi-selection keeps it for a group drag; a click without a
                // drag collapses the selection to that part on release.
                const bool group = owner.session.isPartSelected(moving.identity) && owner.session.selectedArrangementParts().size() > 1;
                if (group) owner.session.setActivePart(moving.identity);
                else owner.session.selectPart(moving.identity);
                if (owner.onChanged) owner.onChanged();
                dragging = true;
                groupDrag = group;
                dragMoved = false;
                return;
            }
        if (e.position.y >= bodyTop())
        {
            partKeyboardTarget = false;
            const auto track = trackAt(e.position.y);
            // Drawing stays on hybrid channels; FX returns and buses never host clips.
            if (owner.tool == Arrangement::Tool::draw && track >= 0 && track < owner.session.trackNames().size()
                && owner.session.canAcceptMidiParts(owner.session.trackIdentity(track)))
            {
                partKeyboardTarget = true;
                owner.apply(owner.session.addPart(track, std::max(0.0, std::floor(beatOfX(e.position.x)))));
            }
            else
            {
                if (owner.session.selectTrack(track) && owner.onChanged) owner.onChanged();
                // D46: with Select, a drag from empty track space draws a part marquee.
                if (owner.tool == Arrangement::Tool::select || owner.tool == Arrangement::Tool::shape)
                {
                    marqueeArmed = true;
                    marqueeExtend = e.mods.isCommandDown();
                    marqueeDown = e.position;
                    marqueeRect = {};
                    marqueeHits.clear();
                }
            }
        }
    }
    bool keyPressed(const juce::KeyPress& key) override
    {
        // Native text keys must not become part/track commands.
        if (nameEditor.isVisible() || partNameEditor.isVisible()) return false;
        if (noteGesture != NoteGesture::none)
        {
            if (key == juce::KeyPress(juce::KeyPress::escapeKey)) cancelNoteGesture();
            return true; // Do not let editing shortcuts mutate the project mid-gesture.
        }
        if (resizingPart.isValid() || stretchDrag || slipDrag)
        {
            if (key == juce::KeyPress(juce::KeyPress::escapeKey))
            {
                cancel();
                owner.refresh(); // discard a widened preview and restore the timeline geometry
            }
            return true; // Do not let editing shortcuts mutate the project mid-gesture.
        }
        if (resizingTrack.isValid() || resizingFolder.isNotEmpty() || locatorGesture)
        {
            if (key == juce::KeyPress(juce::KeyPress::escapeKey)) cancel();
            return true; // Do not let editing shortcuts mutate the project mid-gesture.
        }
        if (automationEditor.active() || resizingLaneTrack.isValid() || resizingTakeTrack.isValid() || draggingCut || draggingFade || takeSlip)
        {
            if (key == juce::KeyPress(juce::KeyPress::escapeKey)) { cancel(); repaint(); }
            return true;
        }
        // D61: Delete removes the selected automation points before any track or part command sees it.
        if (automationEditor.hasSelection() && (key == juce::KeyPress(juce::KeyPress::deleteKey) || key == juce::KeyPress(juce::KeyPress::backspaceKey)))
        {
            owner.apply(automationEditor.deleteSelection(owner.session));
            owner.refresh();
            return true;
        }
        if (owner.onCommandKey) return owner.onCommandKey(key, partKeyboardTarget);
        for (int action = 1; action <= 5; ++action)
        {
            const bool alternateDelete = action == 4 && key == juce::KeyPress(juce::KeyPress::deleteKey);
            if (key != partShortcut(action) && !alternateDelete) continue;
            if (action == 4 && !partKeyboardTarget)
            {
                owner.confirmDeleteTracks(owner.session.selectedTrackIdentities());
                return true;
            }
            if (action != 5 && (!partKeyboardTarget || !owner.session.activeArrangementPart().isValid())) return false;
            if (action == 5 && (!owner.session.canPastePart() || !owner.session.selectedTrackIdentity().isValid())) return false;
            cancel();
            owner.performPartAction(action, owner.session.activeArrangementPart(), owner.session.selectedTrackIdentity(),
                                    owner.session.positionInBeats());
            if (action == 3 || action == 5) partKeyboardTarget = true;
            return true;
        }
        return false;
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (stretchDrag) { dragStretch(e); return; } // D71
        if (slipDrag) { dragSlip(e); return; } // D104
        if (gainDrag) { dragGain(e); return; } // D77
        if (automationEditor.active()) { automationEditor.drag(e); repaint(); return; }
        if (compRow >= 0)
        {
            compEnd = e.mods.isAltDown() ? beatAt(e.position.x) : owner.session.snapToGrid(beatAt(e.position.x), scale);
            repaint();
            return;
        }
        if (draggingFade)
        {
            // D76: the crossfade stays centred on its cut, so the dragged edge sets half of it; whole ms, Alt free.
            const double at = owner.session.secondsAtBeat(draggingFade->beat);
            double length = std::clamp(2.0 * std::abs(owner.session.secondsAtBeat(beatAt(e.position.x)) - at), 0.0, audioTakes::maximumFade);
            if (!e.mods.isAltDown()) length = std::round(length * 1000.0) / 1000.0;
            fadePreview = length;
            repaint();
            return;
        }
        if (takeSlip)
        {
            const double beat = beatOfX(e.position.x);
            takeSlip->snapped = !e.mods.isAltDown();
            takeSlip->beats = takeSlip->snapped ? owner.session.snapToGrid(std::max(0.0, beat), scale) - owner.session.snapToGrid(takeSlip->downBeat, scale)
                                                : beat - takeSlip->downBeat;
            repaint();
            return;
        }
        if (draggingCut)
        {
            // Snapped (Alt: free); the narrowed section keeps at least one grid step (Alt: one tick).
            const double beat = beatAt(e.position.x);
            const double step = e.mods.isAltDown() ? 1.0 / 960.0 : std::max(1.0 / 960.0, owner.session.gridStep(beat, scale));
            const double wanted = e.mods.isAltDown() ? beat : owner.session.snapToGrid(beat, scale);
            if (draggingCut->low + step <= draggingCut->high - step)
                cutPreview = std::clamp(wanted, draggingCut->low + step, draggingCut->high - step);
            repaint();
            return;
        }
        if (resizingLaneTrack.isValid())
        {
            resizePreview = std::clamp(resizeOriginal + juce::roundToInt(e.position.y - resizeDownY),
                ProjectSession::automationLaneMinimum, ProjectSession::automationLaneMaximum);
            updateHeight();
            return;
        }
        if (resizingTakeTrack.isValid())
        {
            resizePreview = std::clamp(resizeOriginal + juce::roundToInt(e.position.y - resizeDownY), trackHeight::minimum, trackHeight::maximum);
            updateHeight();
            return;
        }
        if (noteGesture != NoteGesture::none) { dragNoteGesture(e); return; }
        if (erasing) { collectErase(e.position, false); return; }
        if (cutting) { extendCut(e); return; }
        if (gluing) { extendGlue(e.position); return; }
        if (painting) { extendPaint(e.position.x); return; }
        if (locatorGesture)
        {
            // D39 snap at the sequencer scale; Alt bypasses it.
            locatorBand::update(*locatorGesture, beatAt(e.position.x), [this, alt = e.mods.isAltDown()](double beat)
            { return alt ? beat : owner.session.snapToGrid(beat, scale); });
            lane.repaint();
            return;
        }
        if (fadeDrag || shapeDrag) { dragFade(e); return; } // D70
        if (trimmingPart.isValid())
        {
            auto start = snapAudio(trimOriginal + (e.position.x - trimDownX) / scale, e.mods.isAltDown());
            trimPreview = std::clamp(start, std::min(trimEarliest, trimOriginal), std::max(trimEarliest, trimEnd - 1.0 / 960.0));
            // The peacock readout: the new start and the offset into the file.
            if (const auto view = audioView(trimmingPart))
            {
                const auto seconds = owner.session.secondsAtBeat(trimPreview);
                trimReadout = "Start " + clockText(seconds) + juce::String::fromUTF8(" · offset +")
                            + juce::String(std::max(0.0, view->offsetSeconds + seconds - view->startSeconds), 3) + " s";
                if (atSampleDepth(trimPreview)) // D105: the start to a tenth of a millisecond, and its sample
                    trimReadout = "Start " + clockText(seconds, 4) + juce::String::fromUTF8(" · ") + sampleText(trimPreview) + juce::String::fromUTF8(" · offset +")
                                + juce::String(std::max(0.0, view->offsetSeconds + seconds - view->startSeconds), 4) + " s";
            }
            repaint();
            return;
        }
        if (resizingPart.isValid())
        {
            const auto minimumEnd = partResizeStart + (partResizeLimits ? partResizeLimits->first : 1.0);
            const auto maximumEnd = std::max(minimumEnd, partResizeLimits ? partResizeStart + partResizeLimits->second : 1000000.0);
            auto end = partResizeStart + partResizeOriginal + (e.position.x - partResizeDownX) / scale;
            // D39: the project grid at the sequencer scale; Alt bypasses it. D105: whole samples for audio at sample depth.
            if (owner.session.isAudioPart(resizingPart)) end = snapAudio(end, e.mods.isAltDown());
            else if (!e.mods.isAltDown()) end = owner.session.snapToGrid(end, scale);
            end = std::clamp(end, minimumEnd, maximumEnd);
            partResizePreview = end - partResizeStart;
            if (const auto needed = end + 16 / scale; needed > axisEnd) { axisEnd = needed; owner.layoutAxis(owner.horizontalView()); }
            repaint();
            return;
        }
        if (dragArmed)
        {
            if (!dragActive && std::abs(e.position.y - dragDownPoint.y) < 4) return;
            dragActive = true;
            updateDropTarget(e.position.y);
            repaint();
            return;
        }
        if (scrubbingPlayhead)
        {
            scrubTo(e.position.x, false);
            return;
        }
        if (resizingTrack.isValid() || resizingFolder.isNotEmpty())
        {
            resizePreview = std::clamp(resizeOriginal + juce::roundToInt(e.position.y - resizeDownY),
                trackHeight::minimum, trackHeight::maximum);
            updateHeight();
            return;
        }
        if (marqueeArmed)
        {
            marqueeRect = juce::Rectangle<float>(marqueeDown, e.position);
            marqueeHits.clear();
            for (const auto& part : owner.session.parts())
                if (bounds(part).intersects(marqueeRect)) marqueeHits.push_back(part.identity);
            repaint();
            return;
        }
        if (!dragging) return;
        if (e.position.getDistanceFrom(down) > 2.0f) dragMoved = true;
        const auto start = moving.start + (e.position.x - down.x) / scale;
        // A group stops where its earliest part reaches the project start.
        double groupStart = moving.start;
        if (groupDrag)
            for (const auto& part : owner.session.parts())
                if (owner.session.isPartSelected(part.identity)) groupStart = std::min(groupStart, part.start);
        const auto landed = moving.audio ? snapAudio(start, e.mods.isAltDown()) : e.mods.isAltDown() ? start : owner.session.snapToGrid(start, scale);
        previewStart = std::max(moving.start - groupStart, landed);
        previewTrack = e.position.y < bodyTop() ? 0 : trackAt(e.position.y);
        // A part can only land on a musical channel: the pinned block is not a clip lane.
        if (previewTrack < 0) previewTrack = std::max(0, owner.session.musicalTrackCount() - 1);
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (stretchDrag) { finishStretch(); return; } // D71
        if (slipDrag) { finishSlip(); return; } // D104
        if (draggingFade)
        {
            const auto fade = *draggingFade;
            draggingFade.reset();
            if (std::abs(fadePreview - fade.seconds) > 1.0e-9)
            {
                const auto result = owner.session.setCompCrossfade(fade.part, fade.beat, fadePreview);
                owner.apply(result);
                if (result.wasOk() && owner.onReadout) owner.onReadout("Comp crossfade " + juce::String(juce::roundToInt(fadePreview * 1000.0)) + " ms");
                owner.refresh();
            }
            repaint();
            return;
        }
        if (takeSlip)
        {
            const auto slip = *takeSlip;
            takeSlip.reset();
            if (std::abs(slip.beats) > 1.0e-9)
            {
                const double seconds = owner.session.secondsAtBeat(slip.downBeat + slip.beats) - owner.session.secondsAtBeat(slip.downBeat);
                owner.apply(owner.session.slipTake(slip.part, slip.take, seconds));
                owner.refresh();
            }
            repaint();
            return;
        }
        if (draggingCut)
        {
            const auto cut = *draggingCut;
            const double to = cutPreview;
            draggingCut.reset();
            hoverCut.reset();
            if (std::abs(to - cut.beat) > 1.0e-9)
            {
                const auto result = owner.session.moveCompBoundary(cut.part, cut.beat, to);
                owner.apply(result);
                if (result.wasOk() && owner.onReadout) owner.onReadout("Comp cut moved to " + owner.session.formatPosition(timecode::Format::bars, to));
                owner.refresh();
            }
            repaint();
            return;
        }
        if (compRow >= 0)
        {
            const auto row = rows[static_cast<size_t>(std::min(compRow, static_cast<int>(rows.size()) - 1))];
            const double a = std::min(compAnchor, compEnd), b = std::max(compAnchor, compEnd);
            compRow = -1;
            if (row.takeLane() && b > a)
            {
                const auto track = owner.session.trackIdentity(row.laneOf);
                const auto result = owner.session.compTake(track, row.take, a, b);
                owner.apply(result);
                if (result.wasOk() && owner.onReadout)
                    owner.onReadout("Comp take: " + owner.session.takeLaneName(owner.session.trackIdentity(row.laneOf), row.take) + " on "
                                    + owner.session.formatPosition(timecode::Format::bars, a) + juce::String::fromUTF8("\xe2\x80\x93")
                                    + owner.session.formatPosition(timecode::Format::bars, b));
                owner.refresh();
            }
            repaint();
            return;
        }
        if (gainDrag)
        {
            gainDrag.reset();
            setMouseCursor(juce::MouseCursor::NormalCursor);
            owner.refresh();
            return;
        }
        if (automationEditor.active())
        {
            const auto result = automationEditor.release(owner.session);
            owner.apply(result);
            owner.refresh();
            return;
        }
        if (resizingLaneTrack.isValid())
        {
            const auto track = resizingLaneTrack;
            const auto key = resizingLaneKey;
            const int value = resizePreview;
            resizingLaneTrack = {};
            resizingLaneKey.clear();
            owner.apply(owner.session.setAutomationLaneHeight(track, key, value));
            updateHeight();
            setMouseCursor(style::toolCursor(owner.currentToolIcon()));
            return;
        }
        if (resizingTakeTrack.isValid())
        {
            const auto track = resizingTakeTrack;
            const int take = resizingTakeIndex, value = resizePreview;
            resizingTakeTrack = {};
            resizingTakeIndex = -1;
            owner.apply(owner.session.setTakeLaneHeight(track, take, value));
            updateHeight();
            setMouseCursor(style::toolCursor(owner.currentToolIcon()));
            return;
        }
        if (noteGesture != NoteGesture::none) { commitNoteGesture(); return; }
        if (locatorGesture)
        {
            const auto gesture = *locatorGesture;
            locatorGesture.reset();
            lane.repaint();
            if (gesture.moved) owner.apply(locatorBand::commit(owner.session, gesture));
            return;
        }
        if (cutting)
        {
            const auto targets = cutTargets;
            const auto beats = cutBeats;
            cancelCut();
            owner.cutParts(targets, beats);
            return;
        }
        if (gluing)
        {
            const auto targets = glueTargets();
            cancelGlue();
            if (owner.onGlue && owner.session.glueGroups(targets).size() > 0) owner.onGlue(targets);
            return;
        }
        if (erasing || painting)
        {
            const auto erased = eraseTargets;
            const auto painted = paintPreview;
            erasing = painting = false;
            eraseTargets.clear();
            paintPreview.clear();
            repaint();
            if (!erased.empty()) owner.apply(owner.session.deleteParts(erased));
            else if (!painted.empty()) owner.apply(owner.session.addParts(painted));
            return;
        }
        if (fadeDrag || shapeDrag) { endFadeGesture(); return; } // D70
        if (trimmingPart.isValid())
        {
            const auto target = std::exchange(trimmingPart, {});
            const auto start = trimPreview;
            repaint();
            if (std::abs(start - trimOriginal) > 1.0e-9) owner.apply(owner.session.trimPartStart(target, start));
            return;
        }
        if (resizingPart.isValid())
        {
            const auto target = resizingPart;
            const auto length = partResizePreview;
            resizingPart = {};
            repaint();
            const auto result = owner.session.resizePart(target, length);
            owner.apply(result);
            if (result.failed()) owner.refresh(); // restore the preview width after a blocked trim
            return;
        }
        if (dragArmed)
        {
            finishTrackDrag();
            return;
        }
        scrubbingPlayhead = false;
        if (resizingTrack.isValid() || resizingFolder.isNotEmpty())
        {
            const auto target = resizingTrack;
            const auto folder = resizingFolder;
            const int value = resizePreview;
            resizingTrack = {};
            resizingFolder.clear();
            owner.apply(folder.isNotEmpty() ? owner.session.setFolderHeight(folder, value) : owner.session.setTrackHeight(target, value));
            updateHeight();
            setMouseCursor(style::toolCursor(owner.currentToolIcon()));
            return;
        }
        if (marqueeArmed)
        {
            marqueeArmed = false;
            const auto hits = marqueeHits;
            marqueeHits.clear();
            marqueeRect = {};
            repaint();
            if (hits.empty()) return;
            auto selection = marqueeExtend ? owner.session.selectedArrangementParts() : std::vector<juce::ValueTree>{};
            for (const auto& hit : hits)
                if (std::find(selection.begin(), selection.end(), hit) == selection.end()) selection.push_back(hit);
            owner.session.selectParts(selection, marqueeExtend ? owner.session.selectedPart() : hits.front());
            partKeyboardTarget = true;
            if (owner.onChanged) owner.onChanged();
            return;
        }
        if (!dragging) return;
        dragging = false;
        if (groupDrag)
        {
            groupDrag = false;
            if (!dragMoved)
            {
                collapsedSelection = owner.session.selectedArrangementParts();
                collapsedOn = moving.identity;
                collapsedAt = juce::Time::getMillisecondCounterHiRes();
                owner.session.selectPart(moving.identity);
                if (owner.onChanged) owner.onChanged();
            }
            else owner.apply(owner.session.moveParts(owner.session.selectedArrangementParts(), previewTrack - moving.track,
                                                     previewStart - moving.start));
        }
        else owner.apply(owner.session.movePart(moving.identity, previewTrack, previewStart));
        repaint();
    }
    void cancel()
    {
        automationEditor.cancel();
        gainDrag.reset();
        if (compRow >= 0) { compRow = -1; repaint(); }
        if (draggingCut) { draggingCut.reset(); repaint(); }
        if (draggingFade || takeSlip) { draggingFade.reset(); takeSlip.reset(); repaint(); } // D76
        if (resizingLaneTrack.isValid()) { resizingLaneTrack = {}; resizingLaneKey.clear(); updateHeight(); }
        if (resizingTakeTrack.isValid()) { resizingTakeTrack = {}; resizingTakeIndex = -1; updateHeight(); }
        cancelNoteGesture();
        abortStatePaint();
        erasing = painting = false;
        eraseTargets.clear();
        paintPreview.clear();
        cancelCut();
        cancelGlue();
        dragArmed = dragActive = false;
        draggedTrack = {};
        dropRow = -1;
        dragging = scrubbingPlayhead = groupDrag = false;
        if (marqueeArmed) { marqueeArmed = false; marqueeHits.clear(); marqueeRect = {}; repaint(); }
        if (locatorGesture) { locatorGesture.reset(); lane.repaint(); }
        resizingPart = {};
        partResizePreview = 0;
        if (trimmingPart.isValid()) { trimmingPart = {}; repaint(); } // D05
        if (fadeDrag || shapeDrag) { fadeDrag.reset(); shapeDrag.reset(); repaint(); } // D70
        if (stretchDrag || stretchHover) { stretchDrag.reset(); stretchHover.reset(); repaint(); } // D71
        if (slipDrag) { slipDrag.reset(); repaint(); } // D104
        slipHover = false;
        if (resizingTrack.isValid() || resizingFolder.isNotEmpty())
        {
            resizingTrack = {};
            resizingFolder.clear();
            updateHeight();
            setMouseCursor(style::toolCursor(owner.currentToolIcon()));
        }
    }
    juce::ValueTree resizingTrack;
    juce::String resizingFolder;
    int resizeOriginal = trackHeight::normal, resizePreview = trackHeight::normal;
    float resizeDownY = 0;
    // Header drag: reorder channels and move them in or out of folders.
    juce::ValueTree draggedTrack;
    juce::Point<float> dragDownPoint;
    bool dragArmed = false, dragActive = false;
    int dropRow = -1, dropTrackIndex = -1;
    juce::String dropFolder;
    void updateDropTarget(float y)
    {
        const int row = rowAt(y);
        int insertion = row < 0 ? static_cast<int>(rows.size())
            : (y < top(row) + height(row) * 0.5f ? row : row + 1);
        // Pinned channels keep their block order, so a musical channel can never be dropped inside it.
        insertion = std::min(insertion, pinnedStart);
        dropRow = insertion;
        juce::String folder;
        if (insertion > 0)
        {
            const auto& above = rows[static_cast<size_t>(insertion - 1)];
            // Dropping under a folder header joins that folder; dropping under a member
            // inherits its folder, so dragging past the last member leaves the folder.
            folder = above.isFolder ? above.folderID : owner.session.trackFolder(owner.session.trackIdentity(above.owner()));
        }
        int trackIndex = owner.session.trackNames().size();
        for (int i = insertion; i < static_cast<int>(rows.size()); ++i)
            if (rows[static_cast<size_t>(i)].track >= 0) { trackIndex = rows[static_cast<size_t>(i)].track; break; }
        dropFolder = folder;
        dropTrackIndex = trackIndex;
    }
    // D94: a track preset or a plugin dragged from the Browser. A plugin over a channel's header, away
    // from its edges, goes to that channel; anything else lands between rows like a moved track, and an
    // effect over empty space lands nowhere.
    bool browserDrop = false;
    juce::ValueTree browserTarget;
    int browserTargetRow = -1;
    // D06.2: chords dragged out of the chord lane. Over a MIDI track's lane the dashed ghost shows the
    // range they would be written to, held where the pointer grabbed them and snapped to the grid (Alt free);
    // the drop opens Write chords to track.
    std::vector<chord::Event> chordDrop;
    int chordDropRow = -1;
    void updateChordDrop(const std::vector<int>& ids, juce::Point<float> at, double grabOffset)
    {
        chordDrop.clear();
        chordDropRow = -1;
        const int row = rowAt(at.y);
        if (row < 0 || rows[static_cast<size_t>(row)].track < 0 || at.x < owner.viewport.getViewPositionX() + labelWidth) return;
        // D100: chords become notes on MIDI tracks only.
        if (!trackKind::isMidi(owner.session.trackIdentity(rows[static_cast<size_t>(row)].track))) return;
        const bool free = juce::ModifierKeys::currentModifiers.isAltDown();
        // The chords keep the place the pointer holds them at: dragged straight down, the ghost
        // sits exactly under the chord's own segment.
        const auto beat = std::max(0.0, beatAt(at.x) - grabOffset);
        chordDrop = ChordLane::movedTo(owner.session, ids, free ? beat : std::max(0.0, owner.session.snapToGrid(beat, scale)));
        if (!chordDrop.empty()) chordDropRow = row;
    }
    void paintChordDrop(juce::Graphics& g, int left)
    {
        if (chordDropRow < 0 || chordDrop.empty()) return;
        const auto [from, to] = chord::span(chordDrop);
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(left + labelWidth, bodyTop(), std::max(0, getWidth() - left - labelWidth), std::max(0, getHeight() - bodyTop()));
        const juce::Rectangle<float> box(xOfBeat(from), static_cast<float>(top(chordDropRow) + 3),
                                         std::max(4.0f, xOfBeat(to) - xOfBeat(from)), static_cast<float>(std::max(6, height(chordDropRow) - 6)));
        const auto colour = owner.session.trackColour(owner.session.trackIdentity(rows[static_cast<size_t>(chordDropRow)].track));
        g.setColour(colour.withAlpha(0.35f));
        g.fillRoundedRectangle(box, 2);
        juce::Path outline;
        outline.addRoundedRectangle(box.reduced(0.5f), 2);
        const float dashes[] { 4.0f, 3.0f };
        juce::Path dashed;
        juce::PathStrokeType(1.0f).createDashedStroke(dashed, outline, dashes, 2);
        g.setColour(colour);
        g.fillPath(dashed);
        juce::StringArray names;
        for (const auto& c : chordDrop) names.add(chord::name(c.chord, owner.session.scaleAt(c.start)));
        g.setColour(palette::text);
        g.setFont(10.0f);
        g.drawText("Drop: " + names.joinIntoString(juce::String::fromUTF8(" \xc2\xb7 ")), box.reduced(5, 2).withHeight(12), juce::Justification::centredLeft, true);
    }
    bool isInterestedInDragSource(const SourceDetails& details) override
    {
        return PresetList::isTrackPresetDrag(details.description) || PresetList::isPresetDrag(details.description)
            || PluginList::pluginFor(details.description).has_value() || !ChordLane::draggedChords(details.description).empty()
            || !AudioFileList::filesFor(details.description).isEmpty();
    }
    void itemDragMove(const SourceDetails& details) override
    {
        if (const auto files = AudioFileList::filesFor(details.description); !files.isEmpty())
        {
            if (audioDrop.files != files) prepareAudioDrop(files);
            updateAudioDrop(details.localPosition.toFloat(), juce::ModifierKeys::currentModifiers.isAltDown());
            return;
        }
        if (const auto ids = ChordLane::draggedChords(details.description); !ids.empty())
        {
            updateChordDrop(ids, details.localPosition.toFloat(), ChordLane::dragGrabOffset(details.description));
            repaint();
            return;
        }
        const auto plugin = PluginList::pluginFor(details.description);
        const bool rack = PresetList::isPresetDrag(details.description);
        const auto at = details.localPosition.toFloat();
        browserTarget = {};
        browserTargetRow = -1;
        const int row = rowAt(at.y);
        const int left = owner.viewport.getViewPositionX();
        if ((plugin || rack) && row >= 0 && rows[static_cast<size_t>(row)].track >= 0 && at.x >= left && at.x < left + labelWidth
            && at.y > top(row) + 6 && at.y < top(row) + height(row) - 6)
        {
            browserTargetRow = row;
            browserTarget = owner.session.trackIdentity(rows[static_cast<size_t>(row)].track);
            // D100: an instrument over an audio track shows no target; the drop reports why it is refused.
            const bool instrument = plugin ? plugin->isInstrument : PresetList::dragIsInstrument(details.description);
            if (instrument && trackKind::isAudio(browserTarget)) browserTargetRow = -1;
        }
        browserDrop = true;
        if (browserTarget.isValid() || (plugin && !plugin->isInstrument)) dropRow = -1;
        else updateDropTarget(at.y);
        repaint();
    }
    void itemDragExit(const SourceDetails&) override
    {
        clearAudioDrop();
        chordDrop.clear();
        chordDropRow = -1;
        browserDrop = false;
        dropRow = browserTargetRow = -1;
        repaint();
    }
    void itemDropped(const SourceDetails& details) override
    {
        if (const auto files = AudioFileList::filesFor(details.description); !files.isEmpty())
        {
            prepareAudioDrop(files);
            updateAudioDrop(details.localPosition.toFloat(), juce::ModifierKeys::currentModifiers.isAltDown());
            dropAudio();
            return;
        }
        itemDragMove(details);
        if (!ChordLane::draggedChords(details.description).empty())
        {
            const auto dropped = std::exchange(chordDrop, {});
            const int row = std::exchange(chordDropRow, -1);
            repaint();
            if (row >= 0 && !dropped.empty())
                owner.writeChords(owner.session.trackIdentity(rows[static_cast<size_t>(row)].track), dropped, {}, true);
            return;
        }
        const auto target = browserTarget;
        const int row = dropRow, index = dropTrackIndex;
        const auto folder = dropFolder;
        browserDrop = false;
        dropRow = browserTargetRow = -1;
        repaint();
        if (const auto plugin = PluginList::pluginFor(details.description))
        {
            // An effect is a normal insert; an instrument takes the Plugin slot or makes a track.
            if (target.isValid() && plugin->isInstrument) { if (owner.onInstrumentDropped) owner.onInstrumentDropped(target, *plugin); }
            else if (target.isValid()) owner.apply(owner.session.loadEffect(*plugin, target));
            else if (row >= 0) owner.apply(owner.session.addInstrumentTrack(*plugin, index, folder));
            return;
        }
        // A rack template or preset: on a channel it goes into its chain, anywhere else it makes a track.
        if (PresetList::isPresetDrag(details.description))
        {
            juce::String name;
            const auto preset = PresetList::presetFor(details.description, &name);
            if ((target.isValid() || row >= 0) && owner.onRackPresetDropped) owner.onRackPresetDropped(preset, name, target, index, folder);
            return;
        }
        if (row >= 0 && owner.onTrackPresetDropped) owner.onTrackPresetDropped(PresetList::presetFor(details.description), index, folder);
    }
    void paintDragIndicator(juce::Graphics& g, int left)
    {
        if (browserDrop && browserTargetRow >= 0)
        {
            g.setColour(palette::accent.withAlpha(0.8f));
            g.drawRect(juce::Rectangle<int>(left, top(browserTargetRow), labelWidth, height(browserTargetRow)).toFloat().reduced(0.75f), 1.5f);
            return;
        }
        if ((!dragActive && !browserDrop) || dropRow < 0) return;
        const int y = top(dropRow);
        g.setColour(palette::accent);
        g.fillRect(left, y - 1, labelWidth, 2);
        g.fillRect(left, y - 1, 6, 2);
    }
    void finishTrackDrag()
    {
        const bool active = dragActive;
        const auto target = draggedTrack;
        const int index = dropTrackIndex;
        const auto folder = dropFolder;
        dragArmed = dragActive = false;
        draggedTrack = {};
        dropRow = -1;
        if (active && target.isValid() && index >= 0)
            owner.apply(owner.session.placeTrack(target, index, folder));
        repaint();
    }
    // D49: inline note editing, one part at a time. Values are part-local beats; the pitch axis stays
    // frozen while a gesture runs and refits on release. One gesture is one Tracktion transaction.
    enum class NoteGesture { none, move, resize, resizeStart, lasso, paint, erase, velocity, laneResize, draw };
    NoteGesture noteGesture = NoteGesture::none;
    bool noteKeyboardTarget = false;
    PartInfo notePart;
    inlineNotes::Axis noteAxis;
    std::vector<NoteEdit> noteStarting, notePreviewEdits;
    std::vector<juce::ValueTree> noteBase, noteErase;
    NoteValue noteAnchor;
    juce::Point<float> noteDown, noteLast;
    juce::Rectangle<float> noteLasso;
    double paintAnchor = 0;
    int paintPitchRow = 60, laneStart = 0, lanePreview = 0;
    // Wheel scroll of each track's pitch axis, in semitones from the fitted range; session-local view.
    std::vector<std::pair<juce::ValueTree, int>> pitchOffsets;
    float wheelRemainder = 0;
    int pitchOffset(int track) const
    {
        const auto id = owner.session.trackIdentity(track);
        for (const auto& [tree, offset] : pitchOffsets) if (tree == id) return offset;
        return 0;
    }
    int velocityHeightFor(int track) const
    {
        const auto id = owner.session.trackIdentity(track);
        if (!owner.session.inlineVelocityLane(id)) return 0;
        return noteGesture == NoteGesture::laneResize && track == notePart.track ? lanePreview
                                                                                : owner.session.inlineVelocityHeight(id);
    }
    // Plain vertical wheel over an inline part or its header keybed scrolls that track's pitches.
    bool wheelInline(juce::Point<float> position, const juce::MouseWheelDetails& wheel)
    {
        if (std::abs(wheel.deltaY) <= std::abs(wheel.deltaX)) return false;
        int track = -1;
        if (const auto part = inlineAreaAt(position)) track = part->track;
        else if (const int r = rowAt(position.y); r >= 0 && !rows[static_cast<size_t>(r)].isFolder
                 && keybedWidthFor(rows[static_cast<size_t>(r)].track) > 0)
        {
            const auto right = static_cast<float>(owner.viewport.getViewPositionX() + labelWidth);
            if (position.x >= right - inlineKeybedWidth - 1 && position.x < right) track = rows[static_cast<size_t>(r)].track;
        }
        if (track < 0 || noteGesture != NoteGesture::none) return track >= 0;
        wheelRemainder += wheel.deltaY * 8.0f; // the same direction the rows scroll: down shows lower pitches
        const int steps = static_cast<int>(wheelRemainder);
        if (steps == 0) return true;
        wheelRemainder -= static_cast<float>(steps);
        const auto fitted = trackAxis(track);
        const auto moved = inlineNotes::scrolled(fitted, steps);
        const auto id = owner.session.trackIdentity(track);
        const auto offset = pitchOffset(track) + moved.low - fitted.low;
        std::erase_if(pitchOffsets, [&id](const auto& entry) { return entry.first == id; });
        if (offset != 0) pitchOffsets.emplace_back(id, offset);
        repaint();
        return true;
    }
    bool inlinePart(const PartInfo& part) const
    { return !part.audio && owner.session.inlineEditing(owner.session.trackIdentity(part.track)); }
    // One axis per track, fitted to the notes of all its parts, so the header keybed serves them all.
    inlineNotes::Axis trackAxis(int track) const
    {
        if (noteGesture != NoteGesture::none && track == notePart.track) return noteAxis;
        std::vector<NoteEdit> notes;
        for (const auto& part : owner.session.parts())
            if (part.track == track)
                for (const auto& note : owner.session.notes(part.identity))
                    if (note.value.start < part.length) notes.push_back(note);
        return inlineNotes::scrolled(inlineNotes::fit(notes), pitchOffset(track));
    }
    inlineNotes::Layout inlineLayout(const PartInfo& part) const
    {
        return inlineNotes::layout(previewBounds(bounds(part)), part.length, trackAxis(part.track), velocityHeightFor(part.track));
    }
    static constexpr int inlineKeybedWidth = 20;
    int keybedWidthFor(int track) const
    {
        return track >= 0 && owner.session.inlineEditing(trackAt(track)) ? inlineKeybedWidth : 0;
    }
    void paintInlineKeybeds(juce::Graphics& g, int left)
    {
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& row = rows[static_cast<size_t>(r)];
            if (row.isFolder || keybedWidthFor(row.track) == 0 || (paintingTopBlock && r >= topEnd)) continue;
            const auto layout = inlineNotes::layout(previewBounds({ 0.0f, top(r) + 3.0f, 1.0f, height(r) - 6.0f }), 1,
                                                    trackAxis(row.track), velocityHeightFor(row.track));
            const juce::Rectangle<int> area(left + labelWidth - inlineKeybedWidth - 1, juce::roundToInt(layout.notes.getY()),
                                            inlineKeybedWidth, juce::roundToInt(layout.notes.getHeight()));
            style::paintKeybed(g, area, layout.axis.low, layout.axis.high, layout.rowPixels(), {}, palette::accent, -1, true);
            // D49: the velocity lane's range beside it, top to bottom.
            if (layout.velocity.getHeight() >= 22)
            {
                const auto lane = layout.velocity.withX(static_cast<float>(area.getX())).withWidth(static_cast<float>(area.getWidth()));
                g.setColour(palette::secondary);
                g.setFont(9.0f);
                g.drawText("127", lane.withHeight(10), juce::Justification::centredRight, false);
                g.drawText("1", lane.withTrimmedTop(lane.getHeight() - 10), juce::Justification::centredRight, false);
            }
        }
    }
    // The note under the pointer in an inline part, and where on it the pointer is.
    struct NoteHit { NoteEdit note; juce::Rectangle<float> bounds; bool start = false, end = false; };
    std::optional<NoteHit> inlineNoteAt(const PartInfo& part, juce::Point<float> position) const
    {
        const auto layout = inlineLayout(part);
        if (!layout.notes.contains(position)) return {};
        const auto notes = inlineNotesOf(part);
        for (auto it = notes.rbegin(); it != notes.rend(); ++it)
        {
            const auto rect = layout.note(it->value);
            if (!rect.expanded(0, layout.row() < 4 ? 2.0f : 0.0f).contains(position)) continue;
            const auto handle = std::min(7.0f, rect.getWidth() * 0.4f);
            return NoteHit { *it, rect, position.x <= rect.getX() + handle, position.x >= rect.getRight() - handle };
        }
        return {};
    }
    bool inlineLaneEdgeAt(juce::Point<float> position) const
    {
        const auto part = inlineAreaAt(position);
        if (!part) return false;
        const auto lane = inlineLayout(*part).velocity;
        return !lane.isEmpty() && std::abs(position.y - lane.getY()) <= 3.0f;
    }
    bool inlineEdgeAt(juce::Point<float> position) const
    {
        if (owner.tool == Arrangement::Tool::erase || owner.tool == Arrangement::Tool::paint
            || owner.tool == Arrangement::Tool::cut || owner.tool == Arrangement::Tool::glue) return false;
        const auto part = inlineAreaAt(position);
        const auto hit = part ? inlineNoteAt(*part, position) : std::nullopt;
        return hit && (hit->start || hit->end);
    }
    std::optional<PartInfo> inlineAreaAt(juce::Point<float> position) const
    {
        if (position.y < bodyTop() || position.x < owner.viewport.getViewPositionX() + labelWidth) return {};
        if (const auto part = partAt(position); part && inlinePart(*part)
            && previewBounds(bounds(*part)).contains(position))
            return part;
        return {};
    }
    // Notes the part shows: those inside its visible length, with the live gesture preview applied.
    std::vector<NoteEdit> inlineNotesOf(const PartInfo& part) const
    {
        auto notes = owner.session.notes(part.identity);
        if (noteGesture != NoteGesture::none && part.identity == notePart.identity)
            for (const auto& edit : notePreviewEdits)
            {
                const auto at = std::find_if(notes.begin(), notes.end(), [&](const auto& n)
                                             { return edit.identity.isValid() && n.identity == edit.identity; });
                if (at != notes.end()) *at = edit; else notes.push_back(edit);
            }
        std::erase_if(notes, [&](const auto& n) { return n.value.start >= part.length || n.value.start + n.value.duration <= 0; });
        return notes;
    }
    std::vector<juce::ValueTree> noteSelection() const
    { return owner.selectedNotes ? owner.selectedNotes() : std::vector<juce::ValueTree>{}; }
    static bool contains(const std::vector<juce::ValueTree>& list, const juce::ValueTree& id)
    { return std::find(list.begin(), list.end(), id) != list.end(); }
    void selectNotes(std::vector<juce::ValueTree> notes)
    {
        if (owner.onSelectNotes) owner.onSelectNotes(std::move(notes));
        repaint();
    }
    void paintInline(juce::Graphics& g, const PartInfo& part, juce::Colour colour)
    {
        const auto layout = inlineLayout(part);
        const auto ink = foregroundOn(colour);
        const auto selection = noteSelection();
        const auto& area = layout.notes;
        // The piano-roll grid in miniature: black-key rows recessed, octave seams, grid and bar lines.
        for (int pitch = layout.axis.low; pitch <= layout.axis.high; ++pitch)
        {
            const auto y = area.getY() + (layout.axis.high - pitch) * layout.row();
            if (style::isBlackKey(pitch))
            {
                g.setColour(juce::Colours::black.withAlpha(0.12f));
                g.fillRect(area.getX(), y, area.getWidth(), layout.row());
            }
            if (pitch % 12 == 0 && layout.row() >= 3)
            {
                g.setColour(ink.withAlpha(0.18f));
                g.fillRect(area.getX(), y + layout.row() - 1, area.getWidth(), 1.0f);
            }
        }
        const auto end = part.start + part.length;
        if (owner.session.gridStep(part.start, scale) * scale >= 4)
        {
            g.setColour(ink.withAlpha(0.08f));
            for (const auto beat : owner.session.gridLines(part.start, end, scale))
                g.fillRect(layout.xOf(beat - part.start), area.getY(), 1.0f, area.getHeight());
        }
        g.setColour(ink.withAlpha(0.25f));
        for (const auto& bar : meter::thinned(owner.session.barsInRange(part.start, end), scale, 8))
            if (bar.start > part.start)
                g.fillRect(layout.xOf(bar.start - part.start), area.getY(), 1.0f, area.getHeight());
        // Notes as in the editor: the shared selection colour, names when there is room, edge handles.
        // Notes scrolled out of the rows stay out: they never spill into the velocity lane.
        const auto notes = inlineNotesOf(part);
        {
            juce::Graphics::ScopedSaveState rowsOnly(g);
            g.reduceClipRegion(area.getSmallestIntegerContainer());
            for (const auto& note : notes)
            {
                const auto rect = layout.note(note.value);
                if (contains(noteErase, note.identity) && noteGesture == NoteGesture::erase)
                {
                    g.setColour(palette::danger);
                    g.fillRect(rect);
                    continue;
                }
                const bool selected = contains(selection, note.identity) || !note.identity.isValid();
                // Composer, 2026-11-13: white means selected, as the roll's outline; no oxblood on notes.
                // The other notes keep the part's ink a little dimmer so the white reads.
                const auto fill = selected ? style::colours::capLight : ink.withAlpha(0.6f);
                g.setColour(fill);
                g.fillRoundedRectangle(rect, layout.row() >= 6 ? 2.0f : 0.0f);
                const auto text = foregroundOn(selected ? style::colours::capLight : ink);
                if (rect.getWidth() > 28 && layout.row() >= 9)
                {
                    g.setColour(text);
                    g.setFont(std::min(11.0f, layout.row() - 1));
                    g.drawText(style::pitchName(note.value.pitch), rect.reduced(3, 0), juce::Justification::centredLeft, false);
                }
                if (selected && rect.getWidth() > 10 && layout.row() >= 6)
                {
                    g.setColour(text.withAlpha(0.9f));
                    g.fillRect(rect.getX() + 2.0f, rect.getY() + 2, 1.5f, rect.getHeight() - 4);
                    g.fillRect(rect.getRight() - 3.5f, rect.getY() + 2, 1.5f, rect.getHeight() - 4);
                }
            }
        }
        if (!layout.velocity.isEmpty())
        {
            g.setColour(palette::background.withAlpha(0.3f));
            g.fillRect(layout.velocity);
            for (const auto& note : notes)
            {
                const auto x = layout.xOf(note.value.start), y = layout.velocityY(note.value.velocity);
                const bool selected = contains(selection, note.identity);
                g.setColour(selected ? palette::selection : ink.withAlpha(0.7f));
                g.fillRect(x, y, 2.0f, layout.velocity.getBottom() - y);
                g.fillEllipse(x - 2.0f, y - 3.0f, 6.0f, 6.0f);
            }
            for (const auto& note : notes)
                if (note.identity.isValid() && note.identity == shownVelocity && !velocityField.isVisible())
                    velocity::paintBubble(g, { layout.xOf(note.value.start) + 1, layout.velocityY(note.value.velocity) },
                                          note.value.velocity, bounds(part).getIntersection(layout.velocity.withTop(layout.notes.getY())));
        }
        if (noteGesture == NoteGesture::lasso && part.identity == notePart.identity && !noteLasso.isEmpty())
            style::paintRangeOverlay(g, noteLasso, true);
    }
    double snapLocal(double local, bool bypass, grid::Rounding rounding = grid::Rounding::nearest) const
    {
        if (bypass) return local;
        return owner.session.snapToGrid(notePart.start + local, scale, rounding) - notePart.start;
    }
    double cellAt(float x, bool bypass) const
    {
        const auto local = std::max(0.0, inlineLayout(notePart).beatAt(x));
        if (bypass || owner.session.gridSetting().mode == grid::Mode::free) return std::floor(local * 960.0) / 960.0;
        return std::max(0.0, snapLocal(local, false, grid::Rounding::down));
    }
    // Part-local values into the editor frame of ProjectSession's note API.
    std::vector<NoteEdit> toFrame(std::vector<NoteEdit> notes) const
    {
        const auto offset = notePart.start - owner.session.editorOriginInBeats();
        for (auto& note : notes) note.value.start += offset;
        return notes;
    }
    // D49 velocity readout and entry: the dot under the pointer, its bubble and the numeric field.
    juce::ValueTree shownVelocity;
    velocity::Field velocityField;
    std::vector<NoteEdit> velocityEditing;
    PartInfo velocityPart;
    std::optional<NoteEdit> velocityDotAt(const PartInfo& part, juce::Point<float> position) const
    {
        const auto layout = inlineLayout(part);
        if (layout.velocity.isEmpty() || !layout.velocity.expanded(0, 4).contains(position)) return {};
        float best = 8;
        std::optional<NoteEdit> found;
        for (const auto& note : inlineNotesOf(part))
            if (const auto d = position.getDistanceFrom({ layout.xOf(note.value.start), layout.velocityY(note.value.velocity) }); d < best)
            { best = d; found = note; }
        return found;
    }
    void hoverVelocity(juce::Point<float> position)
    {
        if (noteGesture != NoteGesture::none) return;
        const auto part = inlineAreaAt(position);
        const auto dot = part ? velocityDotAt(*part, position) : std::nullopt;
        const auto id = dot ? dot->identity : juce::ValueTree();
        if (id == shownVelocity) return;
        shownVelocity = id;
        if (dot && owner.onReadout) owner.onReadout(velocity::readout({}, { *dot }));
        repaint();
    }
    // Opens the field on a dot: it writes the selection when the note is part of it, else that note.
    void editVelocity(const PartInfo& part, const NoteEdit& note)
    {
        cancelNoteGesture();
        if (!owner.session.setActivePart(part.identity)) owner.session.selectPart(part.identity);
        std::vector<NoteEdit> selected;
        const auto selection = noteSelection();
        for (const auto& n : inlineNotesOf(part)) if (contains(selection, n.identity)) selected.push_back(n);
        velocityEditing = velocity::targets(selected, note);
        velocityPart = part;
        std::vector<juce::ValueTree> ids;
        for (const auto& n : velocityEditing) ids.push_back(n.identity);
        selectNotes(ids);
        shownVelocity = {};
        const auto layout = inlineLayout(part);
        velocityField.open({ layout.xOf(note.value.start) + 1,
                             std::clamp(layout.velocityY(note.value.velocity), layout.velocity.getY() + 10, layout.velocity.getBottom() - 10) },
                           note.value.velocity);
    }
    void applyVelocityEntry(int value)
    {
        notePart = velocityPart;
        const auto edits = toFrame(velocity::withVelocity(velocityEditing, value));
        velocityEditing.clear();
        owner.apply(owner.session.editNotes(edits));
    }
    // The command: the field on the first selected note of an inline part with a visible lane.
    bool editSelectedVelocity()
    {
        const auto selection = noteSelection();
        for (const auto& part : owner.session.parts())
            if (inlinePart(part) && !inlineLayout(part).velocity.isEmpty())
                for (const auto& note : inlineNotesOf(part))
                    if (contains(selection, note.identity)) { editVelocity(part, note); return true; }
        return false;
    }
    void beginNoteGesture(const PartInfo& part, const juce::MouseEvent& e)
    {
        // The edited part becomes the active part, so the MIDI editor shows the same notes.
        if (!owner.session.setActivePart(part.identity)) owner.session.selectPart(part.identity);
        partKeyboardTarget = true;
        if (owner.onChanged) owner.onChanged();
        // Selecting refreshed the window and cancelled gestures; arm the note gesture afterwards.
        noteKeyboardTarget = true;
        notePart = part;
        noteAxis = trackAxis(part.track);
        noteDown = noteLast = e.position;
        noteStarting.clear(); notePreviewEdits.clear(); noteErase.clear(); noteLasso = {};
        const auto layout = inlineLayout(part);
        const auto notes = inlineNotesOf(part);
        auto selection = noteSelection();
        if (!layout.velocity.isEmpty() && std::abs(e.position.y - layout.velocity.getY()) <= 3.0f)
        {
            // The lane's top edge resizes it, like a lane header in the editor: up grows it.
            laneStart = lanePreview = juce::roundToInt(layout.velocity.getHeight());
            noteGesture = NoteGesture::laneResize;
            return;
        }
        if (layout.velocity.contains(e.position))
        {
            // As in the editor: grab the nearest dot; its note joins (or becomes) the selection and
            // the drag moves every selected velocity of the part by the same amount.
            const auto dot = velocityDotAt(part, e.position);
            if (!dot) return;
            const auto found = dot->identity;
            shownVelocity = found;
            if (!contains(selection, found)) { selection = { found }; selectNotes(selection); }
            for (const auto& note : notes) if (contains(selection, note.identity)) noteStarting.push_back(note);
            noteGesture = NoteGesture::velocity;
            return;
        }
        if (owner.tool == Arrangement::Tool::erase)
        {
            noteGesture = NoteGesture::erase;
            collectNoteErase(e.position);
            return;
        }
        if (const auto hit = owner.tool != Arrangement::Tool::paint ? inlineNoteAt(part, e.position) : std::nullopt)
        {
            const auto& id = hit->note.identity;
            if (e.mods.isShiftDown() && contains(selection, id))
            {
                std::erase(selection, id);
                selectNotes(selection);
                return;
            }
            if (!contains(selection, id))
            {
                if (!e.mods.isShiftDown()) selection.clear();
                selection.push_back(id);
                selectNotes(selection);
            }
            noteAnchor = hit->note.value;
            for (const auto& note : notes) if (contains(selection, note.identity)) noteStarting.push_back(note);
            noteGesture = hit->start ? NoteGesture::resizeStart : hit->end ? NoteGesture::resize : NoteGesture::move;
            return;
        }
        const int pitch = std::clamp(layout.pitchAt(e.position.y), layout.axis.low, layout.axis.high);
        if (owner.tool == Arrangement::Tool::paint && !e.mods.isShiftDown())
        {
            noteGesture = NoteGesture::paint;
            paintAnchor = cellAt(e.position.x, e.mods.isAltDown());
            paintPitchRow = pitch;
            extendNotePaint(e.position.x, e.mods.isAltDown());
            return;
        }
        if (owner.tool == Arrangement::Tool::draw && !e.mods.isShiftDown())
        {
            // As in the editor: the press places the note, dragging before release sets its length.
            const auto length = owner.noteLength ? owner.noteLength(false) : 1.0;
            noteAnchor = { std::min(cellAt(e.position.x, e.mods.isAltDown()), part.length - 1.0 / 960.0), length, pitch, 80 };
            notePreviewEdits = { { {}, noteAnchor } };
            selectNotes({});
            noteGesture = NoteGesture::draw;
            return;
        }
        noteBase = e.mods.isShiftDown() ? selection : std::vector<juce::ValueTree>{};
        selectNotes(noteBase);
        noteGesture = NoteGesture::lasso;
    }
    void extendNotePaint(float x, bool bypass)
    {
        const auto length = owner.noteLength ? owner.noteLength(true) : 1.0;
        if (length <= 0) return;
        const auto start = paintStepStart(paintAnchor, cellAt(x, bypass), length);
        if (start < 0 || start >= notePart.length) return;
        for (const auto& note : notePreviewEdits)
            if (std::abs(note.value.start - start) < 1.0e-9) return;
        notePreviewEdits.push_back({ {}, { start, length, paintPitchRow, 80 } });
        repaint();
    }
    void collectNoteErase(juce::Point<float> position)
    {
        const auto layout = inlineLayout(notePart);
        if (!layout.notes.contains(position)) return;
        for (const auto& note : inlineNotesOf(notePart))
            if (layout.note(note.value).expanded(0, layout.row() < 4 ? 2.0f : 0.0f).contains(position)
                && !contains(noteErase, note.identity))
                noteErase.push_back(note.identity);
        repaint();
    }
    void dragVelocity(juce::Point<float> position)
    {
        const auto layout = inlineLayout(notePart);
        int low = 127, high = 1;
        for (const auto& note : noteStarting) { low = std::min(low, note.value.velocity); high = std::max(high, note.value.velocity); }
        const int delta = std::clamp(juce::roundToInt((noteDown.y - position.y) * 127 / std::max(1.0f, layout.velocity.getHeight() - 2)),
                                     1 - low, 127 - high);
        notePreviewEdits = noteStarting;
        for (auto& note : notePreviewEdits) note.value.velocity += delta;
        if (owner.onReadout) owner.onReadout(velocity::readout(noteStarting, notePreviewEdits));
        repaint();
    }
    void dragNoteGesture(const juce::MouseEvent& e)
    {
        const bool alt = e.mods.isAltDown();
        const auto dx = (e.position.x - noteDown.x) / scale;
        switch (noteGesture)
        {
            case NoteGesture::move:
            {
                const auto layout = inlineLayout(notePart);
                const int target = inlineNotes::reach(noteAxis, layout.pitchAt(e.position.y));
                notePreviewEdits = movedNotes(noteStarting, notePart.length, snapLocal(noteAnchor.start + dx, alt) - noteAnchor.start,
                                              target - noteAnchor.pitch, notePart.start);
                break;
            }
            case NoteGesture::resize:
            {
                const auto end = noteAnchor.start + noteAnchor.duration;
                notePreviewEdits = resizedNotes(noteStarting, notePart.length, snapLocal(end + dx, alt) - end);
                break;
            }
            case NoteGesture::resizeStart:
                notePreviewEdits = resizedNotesFromStart(noteStarting, notePart.length,
                                                         snapLocal(noteAnchor.start + dx, alt) - noteAnchor.start, notePart.start);
                break;
            case NoteGesture::lasso:
            {
                const auto layout = inlineLayout(notePart);
                noteLasso = juce::Rectangle<float>(noteDown, e.position).getIntersection(layout.notes);
                auto selection = noteBase;
                for (const auto& note : inlineNotesOf(notePart))
                    if (layout.note(note.value).intersects(noteLasso) && !contains(selection, note.identity))
                        selection.push_back(note.identity);
                selectNotes(selection);
                break;
            }
            case NoteGesture::paint: extendNotePaint(e.position.x, alt); break;
            case NoteGesture::draw:
            {
                // A jitter of a few pixels keeps the proposed length; past it the end follows the grid,
                // never shorter than one grid step (or one tick in Free/Alt).
                if (e.position.getDistanceFrom(noteDown) < 3.0f) break;
                const auto step = alt || owner.session.gridSetting().mode == grid::Mode::free
                    ? 1.0 / 960.0 : owner.session.gridStep(notePart.start + noteAnchor.start, scale);
                notePreviewEdits.front().value.duration = std::max(step,
                    snapLocal(inlineLayout(notePart).beatAt(e.position.x), alt) - noteAnchor.start);
                break;
            }
            case NoteGesture::erase: collectNoteErase(e.position); break;
            case NoteGesture::velocity: dragVelocity(e.position); break;
            case NoteGesture::laneResize:
                lanePreview = std::clamp(laneStart + juce::roundToInt(noteDown.y - e.position.y),
                                         ProjectSession::inlineVelocityMinimum, ProjectSession::inlineVelocityMaximum);
                break;
            case NoteGesture::none: break;
        }
        repaint();
    }
    void commitNoteGesture()
    {
        const auto gesture = noteGesture;
        const auto edits = toFrame(notePreviewEdits);
        const auto erased = noteErase;
        const auto lane = lanePreview;
        cancelNoteGesture();
        switch (gesture)
        {
            case NoteGesture::move: case NoteGesture::resize: case NoteGesture::resizeStart: case NoteGesture::velocity:
                if (!edits.empty()) owner.apply(owner.session.editNotes(edits));
                break;
            case NoteGesture::draw:
            {
                std::vector<juce::ValueTree> added;
                const auto result = owner.session.addNotes({ edits.front().value }, added);
                owner.apply(result);
                if (result.wasOk())
                {
                    if (owner.onDrawLength) owner.onDrawLength(edits.front().value.duration);
                    selectNotes(added);
                }
                break;
            }
            case NoteGesture::paint:
            {
                std::vector<NoteValue> values;
                for (const auto& edit : edits) values.push_back(edit.value);
                std::vector<juce::ValueTree> added;
                const auto result = owner.session.addNotes(values, added);
                owner.apply(result);
                if (result.wasOk()) selectNotes(added);
                break;
            }
            case NoteGesture::erase:
                if (!erased.empty()) owner.apply(owner.session.deleteNotes(erased));
                break;
            case NoteGesture::laneResize:
                owner.session.setInlineVelocityHeight(owner.session.trackIdentity(notePart.track), lane);
                if (owner.onChanged) owner.onChanged();
                break;
            case NoteGesture::lasso: case NoteGesture::none: break;
        }
    }
    void cancelNoteGesture()
    {
        if (noteGesture == NoteGesture::none) return;
        noteGesture = NoteGesture::none;
        shownVelocity = {}; // the next pointer move reads the dot again
        noteStarting.clear(); notePreviewEdits.clear(); noteErase.clear(); noteLasso = {};
        repaint();
    }
    Arrangement& owner;
    PartInfo moving;
    juce::Point<float> down;
    juce::ValueTree resizingPart;
    double partResizeStart = 0, partResizeOriginal = 0, partResizePreview = 0, partResizeDownX = 0;
    double playheadBeat = 0, previewStart = 0;
    int previewTrack = 0;
    bool dragging = false, partKeyboardTarget = true;
    // D46: part multi-selection state: the last plain-clicked part anchors Shift ranges.
    juce::ValueTree rangeAnchor;
    bool groupDrag = false, dragMoved = false, marqueeArmed = false, marqueeExtend = false;
    // D46/D73: the selection a click on one of its parts collapsed, kept for the double-click that may follow, so
    // the double-click opens the whole selection with that part active.
    std::vector<juce::ValueTree> collapsedSelection;
    juce::ValueTree collapsedOn;
    double collapsedAt = 0;
    juce::Point<float> marqueeDown;
    juce::Rectangle<float> marqueeRect;
    std::vector<juce::ValueTree> marqueeHits;
    void togglePart(const juce::ValueTree& identity)
    {
        auto selection = owner.session.selectedArrangementParts();
        rangeAnchor = identity;
        if (const auto at = std::find(selection.begin(), selection.end(), identity); at != selection.end())
        {
            if (selection.size() == 1) return; // the selection never becomes empty
            selection.erase(at);
            const auto active = owner.session.selectedPart();
            owner.session.selectParts(selection, active == identity ? juce::ValueTree() : active);
            return;
        }
        selection.push_back(identity);
        owner.session.selectParts(selection, identity);
    }
    void selectRange(const juce::ValueTree& identity)
    {
        const auto parts = owner.session.parts();
        const auto find = [&parts](const juce::ValueTree& id) { return std::find_if(parts.begin(), parts.end(),
            [&id](const PartInfo& part) { return part.identity == id; }); };
        const auto from = find(rangeAnchor), to = find(identity);
        if (from == parts.end() || to == parts.end()) { owner.session.selectPart(identity); rangeAnchor = identity; return; }
        const auto start = std::min(from->start, to->start), end = std::max(from->start + from->length, to->start + to->length);
        const auto low = std::min(from->track, to->track), high = std::max(from->track, to->track);
        std::vector<juce::ValueTree> selection;
        for (const auto& part : parts)
            if (part.track >= low && part.track <= high && part.start < end && part.start + part.length > start)
                selection.push_back(part.identity);
        owner.session.selectParts(selection, identity);
    }
    bool scrubbingPlayhead = false;
    // Paint and Erase are gesture tools: one Tracktion transaction per stroke, previewed here.
    static constexpr double barLength = 4, paintedLength = 16;
    double beatAt(float x) const { return std::max(0.0, beatOfX(x)); }
    std::optional<PartInfo> partEndAt(juce::Point<float> position) const
    {
        if (position.y < bodyTop()) return {};
        const auto parts = owner.session.parts();
        for (auto it = parts.rbegin(); it != parts.rend(); ++it)
        {
            const auto rect = bounds(*it);
            if (position.y < rect.getY() || position.y > rect.getBottom()) continue;
            if (position.x >= rect.getRight() - 6.0f && position.x <= rect.getRight() + 3.0f)
                return *it;
        }
        return {};
    }
    // D81: the part under the pointer for every gesture. A frozen track's parts are locked, so they are not found
    // here; frozenPartAt finds them for the click that says so.
    std::optional<PartInfo> partAt(juce::Point<float> position) const
    {
        const auto parts = owner.session.parts();
        for (auto it = parts.rbegin(); it != parts.rend(); ++it)
            if (bounds(*it).contains(position)) return owner.session.partFrozen(it->identity) ? std::nullopt : std::optional<PartInfo>(*it);
        return {};
    }
    std::optional<PartInfo> frozenPartAt(juce::Point<float> position) const
    {
        const auto parts = owner.session.parts();
        for (auto it = parts.rbegin(); it != parts.rend(); ++it)
            if (bounds(*it).contains(position) && owner.session.partFrozen(it->identity)) return *it;
        return {};
    }
    bool isEraseTarget(const juce::ValueTree& identity) const
    { return std::find(eraseTargets.begin(), eraseTargets.end(), identity) != eraseTargets.end(); }
    void collectErase(juce::Point<float> position, bool begin)
    {
        if (begin) eraseTargets.clear();
        if (const auto part = partAt(position))
            if (!isEraseTarget(part->identity))
            {
                eraseTargets.push_back(part->identity);
                repaint();
            }
    }
    // D92 scissors: the targets are fixed at the press, the stroke collects project-beat cuts.
    std::vector<juce::ValueTree> cutTargetsAt(juce::Point<float> position) const
    {
        const auto part = position.y >= bodyTop() ? partAt(position) : std::nullopt;
        if (!part) return {};
        const auto selected = owner.session.selectedArrangementParts();
        return contains(selected, part->identity) ? selected : std::vector<juce::ValueTree> { part->identity };
    }
    double cutBeatAt(juce::Point<float> at, bool alt) const
    {
        const auto beat = beatAt(at.x);
        // D105: at sample depth an audio part is cut on a whole sample (Alt: where the pointer is).
        if (atSampleDepth(beat) && cutsAudio(at)) return alt ? beat : toWholeSample(beat);
        return alt ? std::round(beat * 960.0) / 960.0 : owner.session.snapToGrid(beat, scale);
    }
    bool cutsAudio(juce::Point<float> at) const
    {
        const auto targets = cutting ? cutTargets : cutTargetsAt(at);
        for (const auto& target : targets) if (owner.session.isAudioPart(target)) return true;
        return false;
    }
    void beginCut(const juce::MouseEvent& e)
    {
        partKeyboardTarget = true;
        cutTargets = cutTargetsAt(e.position);
        if (cutTargets.empty()) return;
        cutBeats = { cutBeatAt(e.position, e.mods.isAltDown()) };
        cutPointerX = e.position.x;
        cutting = true;
        repaint();
    }
    void extendCut(const juce::MouseEvent& e)
    {
        const bool alt = e.mods.isAltDown();
        const auto beat = cutBeatAt(e.position, alt), last = cutBeats.back();
        cutPointerX = e.position.x;
        const auto add = [this](double value)
        {
            if (cutBeats.size() < 512 && std::none_of(cutBeats.begin(), cutBeats.end(), [&](double b) { return std::abs(b - value) < 1.0e-6; }))
                cutBeats.push_back(value);
        };
        if (alt || owner.session.gridSetting().mode == grid::Mode::free || (atSampleDepth(beat) && cutsAudio(e.position)))
        { if (std::abs(beat - last) * scale >= 4.0) add(beat); }
        else
            for (const auto line : owner.session.gridLines(std::min(last, beat), std::max(last, beat), scale))
                if (line >= std::min(last, beat) - 1.0e-6 && line <= std::max(last, beat) + 1.0e-6) add(line);
        repaint();
    }
    void cancelCut() { cutting = false; cutTargets.clear(); cutBeats.clear(); }
    void paintCuts(juce::Graphics& g)
    {
        if (owner.tool != Arrangement::Tool::cut) return;
        auto targets = cutTargets;
        auto beats = cutBeats;
        if (!cutting)
        {
            const auto point = getMouseXYRelative().toFloat();
            if (!isMouseOver()) return;
            targets = cutTargetsAt(point);
            beats = { cutBeatAt(point, juce::ModifierKeys::currentModifiers.isAltDown()) };
        }
        g.setColour(palette::accent);
        std::optional<std::pair<double, juce::Rectangle<float>>> chip;
        for (const auto& part : owner.session.parts())
        {
            if (!contains(targets, part.identity)) continue;
            const auto rect = bounds(part);
            for (const auto beat : beats)
                if (beat > part.start + 1.0e-6 && beat < part.start + part.length - 1.0e-6)
                {
                    g.drawLine(xOfBeat(beat), rect.getY() - 1, xOfBeat(beat), rect.getBottom() + 1, 1.5f);
                    if (part.audio && !chip && atSampleDepth(beat)) chip = std::pair { beat, rect };
                }
        }
        // D105 (mockup board 2): at sample depth the pointer shows as a dashed line beside the sample the cut lands
        // on, with the split position and its sample number in a chip.
        if (!chip || beats.empty()) return;
        const auto [beat, rect] = *chip;
        const auto pointer = cutting ? cutPointerX : getMouseXYRelative().toFloat().x;
        if (std::abs(pointer - xOfBeat(beat)) >= 1.0f)
        {
            const float dashes[] { 3.0f, 3.0f };
            g.setColour(palette::text.withAlpha(0.35f));
            g.drawDashedLine({ pointer, rect.getY(), pointer, rect.getBottom() }, dashes, 2, 1.0f);
        }
        paintFadeChip(g, xOfBeat(beat) + 8.0f, chipTop(rect, 21.0f),
            juce::String::fromUTF8("Split · ") + clockText(owner.session.secondsAtBeat(beat), 4) + juce::String::fromUTF8(" · ") + sampleText(beat));
    }
    std::vector<juce::ValueTree> cutTargets;
    std::vector<double> cutBeats;
    float cutPointerX = 0;
    bool cutting = false;
    // D79 glue: the parts the stroke crossed, in order, and the stroke itself. A press on a selected part brings the
    // selected parts of every crossed track; a stroke that crossed one part glues it to the next part on its track.
    std::vector<juce::ValueTree> glueCrossed;
    std::vector<juce::Point<float>> glueStroke;
    bool gluing = false, glueWithSelection = false;
    void beginGlue(juce::Point<float> at)
    {
        partKeyboardTarget = true;
        glueCrossed.clear();
        glueStroke = { at };
        const auto part = partAt(at);
        glueWithSelection = part && contains(owner.session.selectedArrangementParts(), part->identity);
        gluing = true;
        collectGlue(at);
        repaint();
    }
    void collectGlue(juce::Point<float> at)
    {
        if (const auto part = partAt(at); part && !contains(glueCrossed, part->identity)) glueCrossed.push_back(part->identity);
    }
    void extendGlue(juce::Point<float> at)
    {
        // Every 4 pixels along the drag, so a fast stroke still crosses the parts between two mouse events.
        const auto from = glueStroke.back();
        const auto steps = std::max(1, juce::roundToInt(from.getDistanceFrom(at) / 4.0f));
        for (int i = 1; i <= steps; ++i) collectGlue(from + (at - from) * (static_cast<float>(i) / static_cast<float>(steps)));
        if (glueStroke.size() < 4096) glueStroke.push_back(at);
        repaint();
    }
    void cancelGlue() { if (gluing) repaint(); gluing = glueWithSelection = false; glueCrossed.clear(); glueStroke.clear(); }
    std::vector<juce::ValueTree> glueTargets() const
    {
        auto targets = glueCrossed;
        const auto parts = owner.session.parts();
        const auto infoOf = [&](const juce::ValueTree& id) { return std::find_if(parts.begin(), parts.end(), [&](const auto& p) { return p.identity == id; }); };
        if (glueWithSelection)
        {
            std::set<int> tracks;
            for (const auto& id : glueCrossed) if (const auto it = infoOf(id); it != parts.end()) tracks.insert(it->track);
            for (const auto& id : owner.session.selectedArrangementParts())
                if (const auto it = infoOf(id); it != parts.end() && tracks.count(it->track) && !contains(targets, id)) targets.push_back(id);
        }
        if (targets.size() == 1)
            if (const auto it = infoOf(targets.front()); it != parts.end())
            {
                // A click: the next part on the track, the one starting soonest at or after this one's start.
                const PartInfo* next = nullptr;
                for (const auto& p : parts)
                    if (p.track == it->track && p.identity != it->identity && p.start > it->start + 1.0e-9 && (!next || p.start < next->start)) next = &p;
                if (next) targets.push_back(next->identity);
            }
        return targets;
    }
    void paintGlue(juce::Graphics& g)
    {
        if (!gluing) return;
        const auto targets = glueTargets();
        const auto parts = owner.session.parts();
        std::map<int, std::pair<juce::Rectangle<float>, int>> perTrack; // union of the crossed parts' bounds, count
        for (const auto& p : parts)
            if (contains(targets, p.identity))
            {
                auto& [box, count] = perTrack[p.track];
                box = count == 0 ? bounds(p) : box.getUnion(bounds(p));
                ++count;
            }
        const auto groups = owner.session.glueGroups(targets);
        const auto kindOf = [&](int track) -> std::optional<ProjectSession::GlueKind>
        {
            for (const auto& group : groups)
                if (group.track == owner.session.trackIdentity(track)) return group.kind;
            return std::nullopt;
        };
        g.setFont(style::font(11.0f));
        for (const auto& [track, entry] : perTrack)
        {
            const auto& [box, count] = entry;
            const auto kind = kindOf(track);
            if (kind)
            {
                // The span: what the glued part will cover, gaps included.
                const auto band = box.expanded(0, 3.0f);
                g.setColour(palette::accent.withAlpha(0.12f));
                g.fillRect(band);
                g.setColour(palette::accent);
                g.fillRect(band.withHeight(1.0f));
                g.fillRect(band.withTop(band.getBottom() - 1.0f));
            }
            const juce::String text = !kind ? juce::String("1 part crossed") + juce::String::fromUTF8(" \xc2\xb7 nothing to glue")
                : *kind == ProjectSession::GlueKind::midi ? juce::String::fromUTF8("\xe2\x86\x92 1 MIDI part")
                : *kind == ProjectSession::GlueKind::audio ? juce::String::fromUTF8("\xe2\x86\x92 1 audio part \xc2\xb7 rendered")
                : juce::String::fromUTF8("\xe2\x86\x92 asks \xc2\xb7 MIDI rendered with the audio");
            const auto width = static_cast<float>(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text)) + 16.0f;
            const auto chip = juce::Rectangle<float>(box.getRight() + 8.0f, box.getBottom() - 23.0f, width, 20.0f);
            g.setColour(palette::surface);
            g.fillRoundedRectangle(chip, 2.0f);
            g.setColour(kind ? palette::accent : palette::divider);
            g.drawRoundedRectangle(chip.reduced(0.5f), 2.0f, 1.0f);
            g.setColour(kind ? palette::text : palette::secondary);
            g.drawText(text, chip.toNearestInt(), juce::Justification::centred, false);
        }
        // The crossed parts, outlined.
        g.setColour(style::colours::capLight);
        for (const auto& p : parts)
            if (contains(targets, p.identity)) g.drawRoundedRectangle(bounds(p).reduced(0.75f), 2.0f, 1.5f);
        // The stroke and its start.
        if (glueStroke.empty()) return;
        juce::Path stroke;
        stroke.startNewSubPath(glueStroke.front());
        for (size_t i = 1; i < glueStroke.size(); ++i) stroke.lineTo(glueStroke[i]);
        g.setColour(palette::accent);
        g.strokePath(stroke, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse(juce::Rectangle<float>(7.0f, 7.0f).withCentre(glueStroke.front()));
    }
    void beginPaint(juce::Point<float> position)
    {
        const int track = trackAt(position.y);
        if (track < 0 || track >= owner.session.trackNames().size()
            || !owner.session.canAcceptMidiParts(owner.session.trackIdentity(track))) return;
        // Parts are painted bar-aligned and contiguous, so a stroke reads as one musical run.
        paintTrack = track;
        paintPreview = { { track, std::floor(beatAt(position.x) / barLength) * barLength, paintedLength } };
        painting = true;
        partKeyboardTarget = true;
    }
    void extendPaint(float x)
    {
        if (!painting || paintPreview.empty()) return;
        const auto beat = beatAt(x);
        bool changed = false;
        while (paintPreview.size() < 512 && paintPreview.back().start + paintPreview.back().length <= beat)
        {
            const auto end = paintPreview.back().start + paintPreview.back().length;
            paintPreview.push_back({ paintTrack, end, paintedLength });
            changed = true;
        }
        if (changed) repaint();
    }
    void paintPendingParts(juce::Graphics& g) const
    {
        for (const auto& spec : paintPreview)
        {
            PartInfo info;
            info.track = spec.track;
            info.start = spec.start;
            info.length = spec.length;
            const auto rect = bounds(info);
            g.setColour(palette::accent.withAlpha(0.20f));
            g.fillRoundedRectangle(rect, 2);
            g.setColour(palette::accent);
            g.drawRoundedRectangle(rect.reduced(0.5f), 2, 1);
        }
    }
    //==============================================================================
    // D05 audio parts: waveform, missing state, left trim, drops from Finder and the Browser, pending import.
    juce::AudioFormatManager thumbnailFormats; // probes dropped files
    // Tracktion's thumbnails, saved on disk, so a reopened project draws its waveforms at once.
    std::map<juce::String, std::unique_ptr<juce::AudioThumbnailBase>> thumbnails;
    std::set<juce::String> thumbnailsOfMissingFiles; // read again once their file is back (a relink)
    juce::AudioThumbnailBase* thumbnailFor(const juce::File& file)
    {
        const auto key = file.getFullPathName();
        if (auto found = thumbnails.find(key); found != thumbnails.end())
        {
            if (!thumbnailsOfMissingFiles.count(key) || !file.existsAsFile()) return found->second.get();
            thumbnails.erase(found);
            thumbnailsOfMissingFiles.erase(key);
        }
        if (!file.existsAsFile()) thumbnailsOfMissingFiles.insert(key);
        return thumbnails.emplace(key, owner.session.createWaveformThumbnail(file, *this)).first->second.get();
    }
    void paintOverChildren(juce::Graphics& g) override
    {
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(0, bodyTop(), getWidth(), std::max(0, getHeight() - bodyTop()));
        paintPendingImport(g);
        paintAudioDrop(g);
        paintTrimReadout(g);
        paintFadeOverlay(g); // D70
        paintStretchOverlay(g); // D71
        paintSlipOverlay(g); // D104
    }
    void paintTrimReadout(juce::Graphics& g)
    {
        if (!trimmingPart.isValid() || trimReadout.isEmpty()) return;
        for (auto part : owner.session.parts())
            if (part.identity == trimmingPart)
            {
                part.length = part.start + part.length - trimPreview;
                part.start = trimPreview;
                const auto rect = bounds(part);
                g.setFont(style::font(10.0f));
                const int w = juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), trimReadout)) + 12;
                const auto chip = juce::Rectangle<float>(rect.getX() + 6, rect.getY() - 21, static_cast<float>(w), 18.0f);
                g.setColour(palette::content);
                g.fillRoundedRectangle(chip, 2.0f);
                g.setColour(foregroundOn(palette::content));
                g.drawText(trimReadout, chip.toNearestInt(), juce::Justification::centred, false);
            }
    }
    // h:mm:ss.fff; D105: four decimals (tenths of a millisecond) where single samples are edited.
    static juce::String clockText(double seconds, int decimals = 3)
    {
        const auto unit = decimals == 4 ? 10000LL : 1000LL;
        const auto ticks = static_cast<long long>(std::llround(seconds * static_cast<double>(unit)));
        const auto whole = ticks / unit;
        return juce::String(whole / 3600) + ":" + juce::String((whole / 60) % 60).paddedLeft('0', 2) + ":"
             + juce::String(whole % 60).paddedLeft('0', 2) + "." + juce::String(ticks % unit).paddedLeft('0', decimals);
    }
    waveform::SampleReaders sampleReaders;
    // D73: `toFile` maps the seconds [from, to) are given in (a warped copy's) to the seconds of `file` (its
    // original), so a warped part draws at once from the original's overview, without waiting for its copy.
    // D77: `curve` scales each column by the part's gain curve at that column's original-file second (relative to
    // the part gain, which `gain` carries); `curveKey` tells one curve from another for the kept outlines.
    void paintWaveform(juce::Graphics& g, juce::Rectangle<float> area, const juce::File& file, double from, double to, juce::Colour ink, bool split,
                       float gain = 1.0f, bool flipped = false, std::function<double(double)> toFile = {}, std::uint64_t map = 0,
                       std::function<float(double)> curve = {}, std::uint64_t curveKey = 0)
    {
        if (curve) map = (map ^ curveKey) * 1099511628211ull | 1ull;
        const auto scaled = [&curve, &toFile](waveform::ColumnPeaks peaks) -> waveform::ColumnPeaks
        {
            if (!curve) return peaks;
            return [peaks, curve = curve, toFile = toFile](double s, double e)
            {
                const auto [least, most] = peaks(s, e);
                const auto middle = (s + e) * 0.5;
                const auto k = curve(toFile ? toFile(middle) : middle);
                return std::pair { least * k, most * k };
            };
        };
        auto* thumb = thumbnailFor(file);
        if (thumb == nullptr || thumb->getTotalLength() <= 0 || to <= from || area.getHeight() < 2) return;
        const auto box = area.toNearestInt();
        const juce::Graphics::ScopedSaveState mirrored(g);
        // D72: a reversed part draws its file region right to left.
        if (flipped) g.addTransform(juce::AffineTransform::scale(-1.0f, 1.0f).translated(static_cast<float>(box.getX() * 2 + box.getWidth()), 0.0f));
        // D05 refinement: the waveform zoom scales the drawing only; peaks past the box are flattened at its edge.
        // D72: the part's gain scales it too, so the drawing shows the level it plays at.
        const auto zoom = static_cast<float>(owner.session.waveformZoom()) * gain;
        // Only the columns inside the clip are read and drawn.
        const auto visible = box.getIntersection(g.getClipBounds());
        if (visible.isEmpty()) return;
        const auto channels = thumb->getNumChannels();
        const bool halves = split && channels >= 2;
        auto upper = box, lower = box;
        if (halves) lower = upper.removeFromBottom(box.getHeight() / 2);
        g.setColour(ink);
        auto* reader = toFile ? nullptr : sampleReaders.readerFor(file);
        const auto samplesPerPixel = reader != nullptr ? (to - from) / area.getWidth() * reader->sampleRate : waveform::overviewSamplesPerPixel;
        if (reader != nullptr && samplesPerPixel < 1.0)
        {
            const auto zoomAt = curve ? zoom * curve((from + to) * 0.5) : zoom; // D77: one sample's width: the curve is level
            // D105: single samples, a line through them; a dot on each once they are 6 px apart.
            if (halves)
            {
                paintSampleLine(g, *reader, area.withTop(static_cast<float>(upper.getY())).withHeight(static_cast<float>(upper.getHeight())), visible, from, to, 0, 1, zoomAt, ink);
                paintSampleLine(g, *reader, area.withTop(static_cast<float>(lower.getY())).withHeight(static_cast<float>(lower.getHeight())), visible, from, to, 1, 2, zoomAt, ink);
            }
            else paintSampleLine(g, *reader, area, visible, from, to, 0, static_cast<int>(reader->numChannels), zoomAt, ink);
        }
        else
        {
            // From 1 to 256 samples per pixel the column peaks come from the file, so transients stay exact.
            const bool raw = reader != nullptr && samplesPerPixel < waveform::overviewSamplesPerPixel;
            const auto paint = [&](juce::Rectangle<int> into, int first, int last)
            {
                WaveformOutline of;
                of.file = file.getFullPathName();
                of.thumbnail = thumb->getHashCode(); of.loaded = thumb->getNumSamplesFinished();
                of.map = map; of.first = first; of.last = last; of.from = from; of.to = to; of.zoom = zoom;
                if (raw) waveform::fillSmooth(g, into, visible, from, to, zoom, scaled(rawPeaks(*reader, into, visible, from, to, first, last)), 2);
                else if (toFile)
                {
                    auto peaks = waveform::thumbnailPeaks(*thumb, first, last);
                    fillKeptWaveform(g, into, visible, of, scaled([peaks, toFile](double s, double e)
                    {
                        const auto a = toFile(s), b = toFile(e);
                        return peaks(std::min(a, b), std::max(a, b) + 1.0e-5);
                    }));
                }
                else fillKeptWaveform(g, into, visible, of, scaled(waveform::thumbnailPeaks(*thumb, first, last)));
            };
            if (halves) { paint(upper, 0, 1); paint(lower, 1, 2); }
            else paint(box, 0, channels);
        }
        if (halves)
        {
            // From the Big height upward each channel takes its own half, a faint seam between them.
            g.setColour(ink.withMultipliedAlpha(0.25f));
            g.fillRect(box.getX(), lower.getY(), box.getWidth(), 1);
        }
    }
    // D105: the file's own samples for the visible columns (plus the smoothing margin), read once per paint.
    static waveform::ColumnPeaks rawPeaks(juce::AudioFormatReader& reader, juce::Rectangle<int> into, juce::Rectangle<int> visible,
                                          double from, double to, int first, int last)
    {
        const auto secondsPerPixel = (to - from) / into.getWidth();
        const auto left = std::max(into.getX(), visible.getX() - 4), right = std::min(into.getRight(), visible.getRight() + 4);
        return waveform::filePeaks(reader, from + (left - into.getX()) * secondsPerPixel, from + (right - into.getX()) * secondsPerPixel, first, last);
    }
    // D105: below one sample per pixel, one line through the samples of channels [first, last) (their mean, when
    // several share the area), a hairline at zero, and a dot on each sample once samples are 6 px apart. Values are
    // scaled by zoom and flattened at the area's edge, like the filled shape.
    static void paintSampleLine(juce::Graphics& g, juce::AudioFormatReader& reader, juce::Rectangle<float> into, juce::Rectangle<int> visible,
                                double from, double to, int first, int last, float zoom, juce::Colour ink)
    {
        if (into.getHeight() < 2 || into.getWidth() <= 0) return;
        const auto rate = reader.sampleRate;
        const auto pixelsPerSecond = into.getWidth() / (to - from);
        const auto pixelsPerSample = pixelsPerSecond / rate;
        const auto xOf = [&](juce::int64 sample) { return static_cast<float>(into.getX() + (sample / rate - from) * pixelsPerSecond); };
        // One sample past each visible edge, so the line runs off the clip instead of stopping short of it.
        const auto left = std::max(static_cast<double>(visible.getX()), static_cast<double>(into.getX()));
        const auto right = std::min(static_cast<double>(visible.getRight()), static_cast<double>(into.getRight()));
        const auto firstSample = std::max<juce::int64>(0, static_cast<juce::int64>(std::floor((from + (left - into.getX()) / pixelsPerSecond) * rate)) - 1);
        const auto lastSample = std::min<juce::int64>(reader.lengthInSamples - 1, static_cast<juce::int64>(std::ceil((from + (right - into.getX()) / pixelsPerSecond) * rate)) + 1);
        const auto mid = into.getCentreY(), half = into.getHeight() * 0.5f - 1.0f;
        g.setColour(ink.withMultipliedAlpha(0.37f));
        g.fillRect(juce::Rectangle<float>(static_cast<float>(left), mid - 0.25f, static_cast<float>(right - left), 0.5f));
        if (lastSample < firstSample) return;
        const auto count = static_cast<int>(lastSample - firstSample + 1);
        juce::AudioBuffer<float> buffer(static_cast<int>(reader.numChannels), count);
        buffer.clear();
        reader.read(&buffer, 0, count, firstSample, true, true);
        const auto channels = std::min(last, buffer.getNumChannels());
        const auto yOf = [&](int i)
        {
            float sum = 0.0f;
            for (int channel = first; channel < channels; ++channel) sum += buffer.getSample(channel, i);
            const auto value = juce::jlimit(-1.0f, 1.0f, sum / static_cast<float>(std::max(1, channels - first)) * zoom);
            return mid - value * half;
        };
        juce::Path line;
        for (int i = 0; i < count; ++i)
        {
            const juce::Point<float> point { xOf(firstSample + i), yOf(i) };
            if (i == 0) line.startNewSubPath(point); else line.lineTo(point);
        }
        g.setColour(ink);
        g.strokePath(line, juce::PathStrokeType(1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (pixelsPerSample < 6.0) return;
        constexpr float radius = 2.25f;
        g.setColour(ink.withAlpha(std::min(1.0f, ink.getFloatAlpha() * 1.2f)));
        for (int i = 0; i < count; ++i)
            g.fillEllipse(xOf(firstSample + i) - radius, yOf(i) - radius, radius * 2, radius * 2);
    }
    // The outline of a waveform drawn from the overview, kept between paints: reading the peaks and tracing the
    // curve is most of a repaint, and a scroll only moves the drawing. It is drawn again for another region, size,
    // zoom or file (or a file still being read), in runs of 512 columns so a long part keeps what a scroll reveals.
    struct WaveformOutline
    {
        juce::String file;
        juce::int64 thumbnail = 0, loaded = 0;
        std::uint64_t map = 0; // the warp map the peaks were read through, 0 without one
        int first = 0, last = 0, width = 0, height = 0, columnsFrom = 0, columnsTo = 0;
        double from = 0, to = 0;
        float zoom = 1.0f;
        bool operator==(const WaveformOutline&) const = default;
        std::uint64_t hash() const
        {
            auto key = static_cast<std::uint64_t>(file.hashCode64());
            const auto mix = [&key](std::uint64_t value) { key = (key ^ value) * 1099511628211ull; };
            for (const auto value : { thumbnail, loaded, static_cast<juce::int64>(map), static_cast<juce::int64>(first), static_cast<juce::int64>(last),
                                      static_cast<juce::int64>(width), static_cast<juce::int64>(height), static_cast<juce::int64>(columnsFrom),
                                      static_cast<juce::int64>(columnsTo) })
                mix(static_cast<std::uint64_t>(value));
            mix(std::hash<double> {}(from)); mix(std::hash<double> {}(to)); mix(std::hash<float> {}(zoom));
            return key;
        }
    };
    struct KeptOutline { WaveformOutline of; juce::Path path; std::uint64_t used = 0; };
    std::unordered_map<std::uint64_t, KeptOutline> waveformOutlines;
    std::uint64_t outlinePaint = 0; // counts paints: an outline not drawn in the last two can go
    void fillKeptWaveform(juce::Graphics& g, juce::Rectangle<int> into, juce::Rectangle<int> visible, WaveformOutline of, const waveform::ColumnPeaks& peaksOf)
    {
        auto columns = into.getHorizontalRange().getIntersectionWith(visible.getHorizontalRange());
        columns = columns.getIntersectionWith(g.getClipBounds().getHorizontalRange()); // a playhead strip fills only its own runs
        if (columns.isEmpty() || into.getHeight() < 2) return;
        // Each run of 128 columns is its own kept outline, filled inside its own columns: a 10-pixel repaint converts
        // and fills one short outline instead of the whole visible width, and a scroll traces only the runs it reveals.
        // An outline reaches two columns into its neighbours, so the curve between them is whole at the seam.
        constexpr int run = 128, overlap = 2;
        of.width = into.getWidth(); of.height = into.getHeight();
        const auto place = juce::AffineTransform::translation(static_cast<float>(into.getX()), static_cast<float>(into.getY()));
        for (int r = (columns.getStart() - into.getX()) / run, last = (columns.getEnd() - 1 - into.getX()) / run; r <= last; ++r)
        {
            of.columnsFrom = r * run;
            of.columnsTo = std::min(of.width, of.columnsFrom + run);
            auto& kept = waveformOutlines[of.hash()];
            kept.used = outlinePaint;
            if (!(kept.of == of) || kept.path.isEmpty())
            {
                kept.of = of;
                kept.path = waveform::smoothOutline({ 0, 0, of.width, of.height }, { std::max(0, of.columnsFrom - overlap), std::min(of.width, of.columnsTo + overlap) },
                                                  of.from, of.to, of.zoom, peaksOf, 1);
            }
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(into.getX() + of.columnsFrom, into.getY() - 1, of.columnsTo - of.columnsFrom, into.getHeight() + 2);
            g.fillPath(kept.path, place);
        }
    }
    void paintAudioPart(juce::Graphics& g, const PartInfo& part, juce::Rectangle<float> rect, juce::Colour colour)
    {
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(rect.toNearestInt());
        // D70: the name starts 12 px in, clear of the corner handle, or just past a fade in or crossfade.
        const auto layout = fadeLayout(part, rect);
        const float lead = layout ? std::max(12.0f, (layout->overlapIn > 0 ? layout->overlapEnd : layout->fadeIn > 0 ? layout->inEnd : rect.getX()) - rect.getX() + 6.0f) : 12.0f;
        const auto caption = juce::Rectangle<float>(rect.getX() + lead, rect.getY() + 2, std::max(0.0f, rect.getWidth() - lead - 7), 13);
        g.setFont(11.0f);
        if (part.missing)
        {
            // D05: no waveform; the warning glyph and "Not found" in danger, and what it does now.
            auto line = caption;
            style::drawIcon(g, style::Icon::warning, line.removeFromLeft(11).withSizeKeepingCentre(11, 11), palette::danger);
            line.removeFromLeft(4);
            g.setColour(palette::text);
            const int nameWidth = std::min(juce::roundToInt(line.getWidth()), juce::roundToInt(textWidth(g.getCurrentFont(), part.name)) + 2);
            g.drawText(part.name, line.removeFromLeft(static_cast<float>(nameWidth)).toNearestInt(), juce::Justification::centredLeft, true);
            g.setColour(palette::danger);
            g.drawText(juce::String::fromUTF8(" · Not found"), line.toNearestInt(), juce::Justification::centredLeft, true);
            if (rect.getHeight() >= 34)
            {
                g.setColour(palette::secondary);
                g.setFont(10.0f);
                g.drawText(juce::String::fromUTF8("Plays silence · Relink Missing Audio…"),
                           juce::Rectangle<float>(rect.getX() + 7, rect.getBottom() - 15, rect.getWidth() - 14, 12).toNearestInt(),
                           juce::Justification::centredLeft, true);
            }
            paintFades(g, part, rect, colour);
            if (owner.session.showGainLines() && !owner.session.gainCurvePoints(part.identity).empty()) paintGainLine(g, part, rect); // D77: greyed
            return;
        }
        const auto ink = part.muted ? palette::text : foregroundOn(colour);
        const auto view = slippedView(part.identity, stretchedView(part.identity, audioView(part.identity)));
        const bool takes = owner.session.isAudioTakePart(part.identity); // D76
        // A repaint that misses the caption row (a playhead strip lower down) skips its text.
        if (!g.getClipBounds().toFloat().intersects(caption)) {}
        else if (part.muted) paintMutedCaption(g, part.name, caption);
        else paintAudioCaption(g, part.name + (takes ? takesSuffix(part.identity) : modeSuffix(view)), caption, ink, view);
        if (!view) return;
        if (takes)
        {
            paintAudioComp(g, part, rect, colour, ink);
            if (owner.session.showGainLines()) paintGainLine(g, part, rect); // D77
            return;
        }
        // D71: offsets and lengths are in the part's (stretched) time; the file's own seconds divide by the stretch.
        double from = view->offsetSeconds;
        if (trimmingPart.isValid() && part.identity == trimmingPart)
            from += owner.session.secondsAtBeat(part.start) - view->startSeconds;
        auto to = from + owner.session.secondsAtBeat(part.start + part.length) - owner.session.secondsAtBeat(part.start);
        // D105: a rect clipped to the axis window draws only its own share of the part's seconds.
        if (const auto left = xOfBeatExact(part.start), right = left + part.length * scale; right > left)
        {
            const auto perPixel = (to - from) / (right - left);
            from += std::max(0.0, rect.getX() - left) * perPixel;
            to -= std::max(0.0, right - rect.getRight()) * perPixel;
        }
        const int row = rowOfTrack(part.track);
        const bool split = row >= 0 && height(row) >= trackHeight::presets[3];
        paintPartWaveform(g, previewBounds(rect), *view, from, to, ink.withAlpha(part.muted ? 0.4f : view->preparing ? 0.41f : 0.75f), split, gainScale(part));
        paintStripPreview(g, part, rect, *view, split);
        paintFades(g, part, rect, colour);
        if (owner.session.showGainLines()) paintGainLine(g, part, rect); // D77
    }
    // D76: " · 3 takes · linked 2" after an audio part's name.
    juce::String takesSuffix(const juce::ValueTree& identity) const
    {
        auto text = juce::String::fromUTF8(" \xc2\xb7 ") + juce::String(owner.session.partTakeCount(identity)) + " takes";
        if (const int linked = owner.session.takeGroupSize(identity); linked > 0) text << juce::String::fromUTF8(" \xc2\xb7 linked ") << linked;
        return text;
    }
    // D76 board 1: an audio part with takes draws its comp as it plays (each section's waveform from its take),
    // D66's dashed cuts and captions, and each cut's crossfade: a small X while it is narrower than 8 px, else
    // D70's drawing (the shaded overlap, both curves and its edges) with an accent edge while hovered or dragged.
    // A solo shows "Solo Take n" in accent.
    void paintAudioComp(juce::Graphics& g, const PartInfo& part, juce::Rectangle<float> rect, juce::Colour colour, juce::Colour ink)
    {
        const int row = rowOfTrack(part.track);
        const bool split = row >= 0 && height(row) >= trackHeight::presets[3];
        const auto area = previewBounds(rect);
        for (const auto& piece : owner.session.compAudio(part.identity))
        {
            const float x0 = xOfBeat(piece.start), x1 = xOfBeat(piece.end);
            if (x1 <= x0) continue;
            const double seconds = owner.session.secondsAtBeat(piece.end) - owner.session.secondsAtBeat(piece.start);
            paintWaveform(g, area.withLeft(x0).withRight(x1), piece.file, piece.fileOffset, piece.fileOffset + seconds,
                          ink.withAlpha(part.muted ? 0.4f : 0.75f), split, static_cast<float>(audioAnalysis::dbToGain(piece.gainDb)));
        }
        paintCompMarks(g, part.identity, part.start, rect, ink);
        const auto solo = owner.session.soloTake(owner.session.trackIdentity(part.track));
        for (const auto& cut : solo ? std::vector<ProjectSession::CompCrossfade>() : owner.session.compCrossfades(part.identity))
        {
            const bool dragged = draggingFade && draggingFade->part == part.identity && std::abs(draggingFade->beat - cut.beat) < 1.0e-6;
            const bool hovered = dragged || (hoverFade && hoverFade->part == part.identity && std::abs(hoverFade->beat - cut.beat) < 1.0e-6);
            const double seconds = dragged ? fadePreview : cut.seconds;
            const auto [left, right] = fadeEdges(cut.beat, seconds);
            const float cx = xOfBeat(cut.beat);
            if (right - left < 8.0f)
            {
                // Narrower than the glyph: the X marks it (10 x 8, text ink) under the name row.
                const float top = rect.getHeight() >= 34 ? rect.getY() + 16.0f : rect.getY() + 2.0f;
                g.setColour(hovered ? palette::accent : ink.withAlpha(0.9f));
                g.drawLine(cx - 5, top, cx + 5, top + 8, 1.2f);
                g.drawLine(cx - 5, top + 8, cx + 5, top, 1.2f);
                continue;
            }
            const auto box = juce::Rectangle<float>::leftTopRightBottom(left, rect.getY() + 1, right, rect.getBottom() - 1);
            g.setColour(palette::background.withAlpha(0.25f));
            g.fillRect(box);
            juce::Path out, in;
            const int steps = 24;
            for (int i = 0; i <= steps; ++i)
            {
                const float alpha = static_cast<float>(i) / steps;
                const float gOut = cut.equalGain ? 1.0f - alpha : tracktion::AudioFadeCurve::alphaToGainForType(tracktion::AudioFadeCurve::convex, 1.0f - alpha);
                const float gIn = cut.equalGain ? alpha : tracktion::AudioFadeCurve::alphaToGainForType(tracktion::AudioFadeCurve::convex, alpha);
                const float px = box.getX() + alpha * box.getWidth();
                const float yOut = box.getBottom() - gOut * box.getHeight(), yIn = box.getBottom() - gIn * box.getHeight();
                if (i == 0) { out.startNewSubPath(px, yOut); in.startNewSubPath(px, yIn); }
                else { out.lineTo(px, yOut); in.lineTo(px, yIn); }
            }
            g.setColour(ink);
            g.strokePath(out, juce::PathStrokeType(1.5f));
            g.strokePath(in, juce::PathStrokeType(1.5f));
            if (hovered)
            {
                g.setColour(palette::accent);
                g.fillRect(box.getX() - 1, box.getY(), 2.0f, box.getHeight());
                g.fillRect(box.getRight() - 1, box.getY(), 2.0f, box.getHeight());
            }
            if (dragged)
            {
                g.setFont(style::font(10.0f));
                // Inside the part: its painting is clipped to it.
                paintFadeChip(g, box.getRight() + 4, rect.getY() + 2.0f, "Crossfade " + juce::String(juce::roundToInt(seconds * 1000.0)) + " ms"
                              + juce::String::fromUTF8(" \xc2\xb7 ") + (cut.equalGain ? "Equal gain" : "Equal power"));
            }
        }
        if (solo && rect.getHeight() >= 34)
        {
            g.setFont(10.0f);
            g.setColour(palette::accent);
            g.drawText("Solo " + owner.session.takeLaneName(owner.session.trackIdentity(part.track), *solo),
                       juce::Rectangle<float>(rect.getX() + 7, rect.getBottom() - 14, rect.getWidth() - 14, 12).toNearestInt(), juce::Justification::centredRight, true);
        }
        paintFades(g, part, rect, colour);
    }
    // A cut's crossfade on screen: it reaches half its length to each side of the cut.
    std::pair<float, float> fadeEdges(double beat, double seconds) const
    {
        const double at = owner.session.secondsAtBeat(beat);
        return { xOfBeat(owner.session.beatAtSeconds(at - seconds / 2)), xOfBeat(owner.session.beatAtSeconds(at + seconds / 2)) };
    }
    // The cut crossfade under the pointer on an audio part with takes: its edges (wide enough to drag) or its X.
    std::optional<std::pair<CompFade, bool>> compFadeAt(juce::Point<float> point) const
    {
        if (point.x < owner.viewport.getViewPositionX() + labelWidth) return std::nullopt;
        const int r = rowAt(point.y);
        if (r < 0 || rows[static_cast<size_t>(r)].track < 0) return std::nullopt;
        for (const auto& part : partsOn(rows[static_cast<size_t>(r)].track))
        {
            if (!owner.session.isAudioTakePart(part.identity)) continue;
            const auto rect = bounds(part);
            if (!rect.contains(point)) continue;
            for (const auto& cut : owner.session.compCrossfades(part.identity))
            {
                const auto [left, right] = fadeEdges(cut.beat, cut.seconds);
                const CompFade fade { part.identity, cut.beat, cut.seconds, cut.equalGain };
                if (right - left >= 8.0f && (std::abs(point.x - left) <= 4.0f || std::abs(point.x - right) <= 4.0f)) return std::pair { fade, true };
                if (std::abs(point.x - xOfBeat(cut.beat)) <= 6.0f) return std::pair { fade, false };
            }
        }
        return std::nullopt;
    }
    // Tells one warp map from another for the kept outlines; never 0, which means no map.
    static std::uint64_t warpMapKey(const std::vector<audioQuantise::Marker>& markers, double length)
    {
        std::uint64_t key = 1469598103934665603ull;
        const auto mix = [&key](double value) { key = (key ^ std::hash<double> {}(value)) * 1099511628211ull; };
        mix(length);
        for (const auto& marker : markers) { mix(marker.source); mix(marker.warp); }
        return key | 1ull;
    }
    // The part's own region of its file, from..to in the part's (stretched) time: D71 divides by the stretch, D72
    // mirrors a reversed part into its original file and draws it flipped, and scales the drawing by its gain.
    void paintPartWaveform(juce::Graphics& g, juce::Rectangle<float> area, const ProjectSession::AudioPartView& view, double from, double to,
                           juce::Colour ink, bool split, const std::pair<std::function<float(double)>, std::uint64_t>& curve = {})
    {
        auto fileFrom = from / view.stretch, fileTo = to / view.stretch;
        if (view.reversed)
        {
            const auto whole = view.sourceSeconds / view.stretch;
            std::tie(fileFrom, fileTo) = std::pair { whole - fileTo, whole - fileFrom };
        }
        if (view.originalSeconds > 0)
        {
            // D73: from the original through the warp map (D75: and the stretch), at once, whichever copy is playing
            // meanwhile.
            const auto markers = view.warpMarkers;
            const auto length = view.originalSeconds;
            paintWaveform(g, area, view.originalFile, fileFrom, fileTo, ink, split, static_cast<float>(audioAnalysis::dbToGain(view.gainDb)), view.reversed,
                          [markers, length](double w) { return audioQuantise::sourceOf(markers, length, w); }, warpMapKey(markers, length),
                          curve.first, curve.second);
            return;
        }
        paintWaveform(g, area, view.file, fileFrom, fileTo, ink, split, static_cast<float>(audioAnalysis::dbToGain(view.gainDb)), view.reversed,
                      {}, 0, curve.first, curve.second);
    }
    // D72 board 3: while the Strip silence call-out is open, every previewed part dims what would go with the canvas
    // at 60 %, marks each new piece edge with a 1-px capLight line and draws the threshold as a dashed accent pair.
    void paintStripPreview(juce::Graphics& g, const PartInfo& part, juce::Rectangle<float> rect, const ProjectSession::AudioPartView& view, bool split)
    {
        if (!owner.stripPreview) return;
        const auto found = std::find_if(owner.stripPreview->parts.begin(), owner.stripPreview->parts.end(),
                                        [&](const auto& entry) { return entry.first == part.identity; });
        if (found == owner.stripPreview->parts.end()) return;
        const auto xAt = [&](double partSeconds)
        {
            return static_cast<float>(xOfBeatExact(owner.session.beatAtSeconds(view.startSeconds + partSeconds)));
        };
        const auto& kept = found->second;
        std::vector<juce::Range<double>> gone;
        double from = 0;
        for (const auto& piece : kept)
        {
            if (piece.getStart() > from) gone.push_back({ from, piece.getStart() });
            from = piece.getEnd();
        }
        if (from < view.lengthSeconds) gone.push_back({ from, view.lengthSeconds });
        if (kept.size() == 1 && audioAnalysis::keepsWhole(kept, view.lengthSeconds)) gone.clear();
        g.setColour(palette::canvas.withAlpha(0.6f));
        for (const auto& r : gone) g.fillRect(juce::Rectangle<float>::leftTopRightBottom(xAt(r.getStart()), rect.getY(), xAt(r.getEnd()), rect.getBottom()));
        g.setColour(style::colours::capLight);
        for (const auto& piece : kept)
            for (const auto t : { piece.getStart(), piece.getEnd() })
                if (t > 1.0e-6 && t < view.lengthSeconds - 1.0e-6) g.fillRect(xAt(t) - 0.5f, rect.getY(), 1.0f, rect.getHeight());
        // The threshold as the waveform draws it: the same zoom and gain, around each channel's centre.
        const auto area = previewBounds(rect);
        const auto level = static_cast<float>(audioAnalysis::dbToGain(owner.stripPreview->thresholdDb + view.gainDb) * owner.session.waveformZoom());
        auto* thumb = thumbnailFor(view.file);
        const bool halves = split && thumb != nullptr && thumb->getNumChannels() >= 2;
        g.setColour(palette::accent);
        for (int channel = 0; channel < (halves ? 2 : 1); ++channel)
        {
            const auto box = halves ? (channel == 0 ? area.withHeight(area.getHeight() / 2) : area.withTrimmedTop(area.getHeight() / 2)) : area;
            const auto half = std::min(box.getHeight() / 2, box.getHeight() / 2 * level);
            for (const auto y : { box.getCentreY() - half, box.getCentreY() + half })
                for (float x = rect.getX(); x < rect.getRight(); x += 7.0f)
                    g.fillRect(x, y - 0.5f, std::min(4.0f, rect.getRight() - x), 1.0f);
        }
    }
    void paintTrimmedAway(juce::Graphics& g, const PartInfo& part, juce::Colour colour)
    {
        auto away = part;
        away.length = trimPreview - part.start;
        const auto rect = bounds(away);
        g.setColour(colour.withAlpha(0.22f));
        g.fillRoundedRectangle(rect, 2);
        if (const auto view = audioView(part.identity))
        {
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(rect.toNearestInt());
            const auto from = view->offsetSeconds;
            paintPartWaveform(g, previewBounds(rect), *view, from,
                              from + owner.session.secondsAtBeat(trimPreview) - owner.session.secondsAtBeat(part.start), colour.withAlpha(0.55f), false);
        }
    }
    juce::ValueTree trimmingPart;
    double trimOriginal = 0, trimPreview = 0, trimEnd = 0, trimEarliest = 0;
    float trimDownX = 0;
    juce::String trimReadout;
    std::optional<std::pair<double, double>> partResizeLimits; // D05: an audio end's (minimum, maximum) length

    // D70 fades and crossfades (board 1 of the D70 mockup). A fade's curve runs from the edge to its length
    // across the part's height in the part's ink; the audio outside it is dimmed with the canvas. Handles sit
    // in the top corners (the top 10 px of the edge; the rest still trims); Option + vertical drag on a curve
    // steps its shape. The curves are Tracktion's own, so the drawing is what plays.
    using FadeShape = tracktion::AudioFadeCurve::Type;
    static constexpr float fadeHandleSize = 7.0f, fadeHandleZone = 10.0f, fadeMinimumWidth = 24.0f;
    struct FadeDrag
    {
        juce::ValueTree part;
        bool fadeIn = true;
        double original = 0, preview = 0, limit = 0, start = 0, end = 0;
        float downX = 0, originX = 0;   // the press and the fade's end then: the end follows the pointer's travel
        std::optional<double> snapBeat; // Cmd: the grid line the fade's end snapped to
    };
    std::optional<FadeDrag> fadeDrag;
    struct ShapeDrag
    {
        juce::ValueTree part;
        ProjectSession::FadeEdge edge = ProjectSession::FadeEdge::in;
        std::vector<FadeShape> choices;
        int original = 0, preview = 0;
        float downY = 0;
    };
    std::optional<ShapeDrag> shapeDrag;

    // D71 part-edge time stretch (board 1 of the D71 mockup). Control over a part's edge band (below the D70 fade
    // handles) shows the stretch cursor and lifts the band; Control + drag stretches every selected part by the
    // grabbed part's ratio, each anchored at its opposite edge. MIDI snaps to the grid (Alt frees it), audio moves
    // freely (Cmd snaps). Control-click without moving opens the part menu on release. One undo step.
    struct StretchDrag
    {
        juce::ValueTree grabbed, track;
        bool fromLeft = false, audio = false, started = false, snapped = false, limited = false;
        std::vector<juce::ValueTree> parts;
        ProjectSession::StretchLimits limits;
        double start = 0, end = 0, ratio = 1, snapBeat = 0;
        float downX = 0;
        juce::Point<int> screen;
    };
    std::optional<StretchDrag> stretchDrag;
    struct StretchHover
    {
        juce::ValueTree part;
        bool fromLeft = false;
        bool operator==(const StretchHover&) const = default;
    };
    std::optional<StretchHover> stretchHover;
    bool audioPreparing = false; // a painted audio part is still preparing its stretched audio
    static constexpr float stretchThreshold = 3.0f;
    bool stretchTool() const
    {
        return owner.tool != Arrangement::Tool::paint && owner.tool != Arrangement::Tool::erase && owner.tool != Arrangement::Tool::cut
            && owner.tool != Arrangement::Tool::glue;
    }
    // The part whose edge band is under the pointer and whether it is the left edge.
    std::optional<std::pair<PartInfo, bool>> stretchEdgeAt(juce::Point<float> position) const
    {
        // A D70 fade handle keeps its place in the band.
        if (position.y < bodyTop() || position.x < owner.viewport.getViewPositionX() + labelWidth || inlineAreaAt(position) || fadeHandleAt(position)) return {};
        const auto parts = owner.session.parts();
        for (auto it = parts.rbegin(); it != parts.rend(); ++it)
        {
            const auto rect = bounds(*it);
            if (position.y < rect.getY() || position.y > rect.getBottom()) continue;
            if (position.x >= rect.getRight() - 6.0f && position.x <= rect.getRight() + 3.0f) return std::make_pair(*it, false);
            if (position.x >= rect.getX() - 3.0f && position.x <= rect.getX() + 6.0f) return std::make_pair(*it, true);
        }
        return {};
    }
    // True while Control is held over an edge band (the stretch cursor is set) or a stretch is armed.
    bool updateStretchHover(juce::Point<float> position, juce::ModifierKeys mods)
    {
        std::optional<StretchHover> next;
        if (mods.isCtrlDown() && !mods.isAnyMouseButtonDown() && stretchTool())
            if (const auto hit = stretchEdgeAt(position)) next = StretchHover { hit->first.identity, hit->second };
        if (next != stretchHover) { stretchHover = next; repaint(); }
        if (stretchHover) setMouseCursor(style::stretchCursor());
        return stretchHover.has_value() || stretchDrag.has_value();
    }
    void modifierKeysChanged(const juce::ModifierKeys& mods) override
    {
        // D104: Shift pressed or released mid-slip snaps or frees the grabbed point at once.
        if (slipDrag) { slipDrag->shift = mods.isShiftDown(); updateSlip(); return; }
        if (stretchDrag || !isMouseOver(true)) return;
        const auto position = getMouseXYRelative().toFloat();
        if (updateStretchHover(position, mods)) return;
        // Control released: the pointer takes the cursor it has without it.
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        mouseMove(juce::MouseEvent(source, position, mods, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, this, this,
                                   now, position, now, 0, false));
    }
    void armStretch(const PartInfo& part, bool fromLeft, const juce::MouseEvent& e)
    {
        partKeyboardTarget = true;
        // Selecting refreshes the timeline and cancels gestures, so it comes first.
        if (!owner.session.isPartSelected(part.identity))
        {
            owner.session.selectPart(part.identity);
            if (owner.onChanged) owner.onChanged();
        }
        StretchDrag s;
        s.grabbed = part.identity;
        s.track = owner.session.trackIdentity(part.track);
        s.fromLeft = fromLeft;
        s.audio = part.audio;
        s.parts = owner.session.selectedArrangementParts();
        if (!contains(s.parts, part.identity)) s.parts = { part.identity };
        s.limits = owner.session.stretchLimits(s.parts, fromLeft);
        s.start = part.start;
        s.end = part.start + part.length;
        s.downX = e.position.x;
        s.screen = e.getScreenPosition();
        stretchDrag = s;
        stretchHover.reset();
        setMouseCursor(style::stretchCursor());
    }
    void dragStretch(const juce::MouseEvent& e)
    {
        auto& s = *stretchDrag;
        if (!s.started)
        {
            if (std::abs(e.position.x - s.downX) < stretchThreshold) return;
            s.started = true;
            if (s.limits.refusal.isNotEmpty() && owner.onError) owner.onError(s.limits.refusal);
        }
        if (s.limits.refusal.isNotEmpty()) return;
        auto& session = owner.session;
        auto edge = std::max(0.0, (s.fromLeft ? s.start : s.end) + (e.position.x - s.downX) / scale);
        const bool snap = s.audio ? e.mods.isCommandDown() : !e.mods.isAltDown();
        if (snap) edge = session.snapToGrid(edge, scale);
        else if (s.audio && atSampleDepth(edge)) edge = toWholeSample(edge); // D105
        s.snapped = snap && session.gridStep(edge, scale) > 0;
        s.snapBeat = edge;
        // The grabbed part's ratio, in seconds for audio (locked to real time), in beats for MIDI.
        double raw = 1;
        if (s.audio)
        {
            const auto from = session.secondsAtBeat(s.start), to = session.secondsAtBeat(s.end), at = session.secondsAtBeat(edge);
            raw = (s.fromLeft ? to - at : at - from) / (to - from);
        }
        else raw = (s.fromLeft ? s.end - edge : edge - s.start) / (s.end - s.start);
        s.ratio = std::clamp(raw, s.limits.low, s.limits.high);
        s.limited = raw < s.limits.low - 1.0e-9 || raw > s.limits.high + 1.0e-9;
        if (s.limited) s.snapped = false;
        double furthest = 0;
        for (const auto& identity : s.parts)
            if (const auto info = findPartInfo(identity))
            {
                const auto stretched = stretchedPart(*info);
                furthest = std::max(furthest, stretched.start + stretched.length);
            }
        if (const auto needed = furthest + 16 / scale; needed > axisEnd) { axisEnd = needed; owner.layoutAxis(owner.horizontalView()); }
        repaint();
    }
    void finishStretch()
    {
        const auto s = *stretchDrag;
        stretchDrag.reset();
        repaint();
        if (!s.started) { owner.showPartMenu(s.grabbed, s.track, s.start, s.screen); return; }
        if (s.limits.refusal.isNotEmpty() || std::abs(s.ratio - 1.0) < 1.0e-6) return;
        const auto result = owner.session.stretchParts(s.parts, s.ratio, s.fromLeft);
        owner.apply(result);
        if (result.failed()) owner.refresh();
    }
    bool stretching(const juce::ValueTree& identity) const
    {
        return stretchDrag && stretchDrag->started && stretchDrag->limits.refusal.isEmpty() && contains(stretchDrag->parts, identity);
    }
    // An audio part's view as the stretch would leave it: its time, offset, file length, stretch and fades scaled.
    std::optional<ProjectSession::AudioPartView> stretchedView(const juce::ValueTree& identity, std::optional<ProjectSession::AudioPartView> view) const
    {
        if (!view || !stretching(identity)) return view;
        const auto r = stretchDrag->ratio;
        const auto end = view->startSeconds + view->lengthSeconds;
        view->lengthSeconds *= r;
        if (stretchDrag->fromLeft) view->startSeconds = end - view->lengthSeconds;
        view->offsetSeconds *= r;
        view->sourceSeconds *= r;
        view->stretch *= r;
        view->fadeInSeconds *= r;
        view->fadeOutSeconds *= r;
        view->preparing = false;
        return view;
    }
    // The part as the stretch would leave it: MIDI in beats, audio in seconds.
    PartInfo stretchedPart(PartInfo part) const
    {
        if (!stretching(part.identity)) return part;
        if (part.audio)
        {
            if (const auto view = stretchedView(part.identity, audioView(part.identity)))
            {
                part.start = owner.session.beatAtSeconds(view->startSeconds);
                part.length = owner.session.beatAtSeconds(view->startSeconds + view->lengthSeconds) - part.start;
            }
            return part;
        }
        const auto end = part.start + part.length;
        part.length *= stretchDrag->ratio;
        if (stretchDrag->fromLeft) part.start = end - part.length;
        return part;
    }
    // Where the dragged edge was before the stretch: a dashed 1-px line in the part's ink at 50 %.
    void paintStretchOrigin(juce::Graphics& g, const PartInfo& original, juce::Rectangle<float> rect, juce::Colour ink)
    {
        const auto before = bounds(original);
        const auto x = stretchDrag->fromLeft ? before.getX() : before.getRight();
        if (x <= rect.getX() + 1.0f || x >= rect.getRight() - 1.0f) return;
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(rect.toNearestInt());
        g.setColour(ink.withAlpha(0.5f));
        for (float y = rect.getY(); y < rect.getBottom(); y += 6.0f)
            g.fillRect(x - 0.5f, y, 1.0f, std::min(3.0f, rect.getBottom() - y));
    }
    // D104 slip editing. Cmd + Option over a part's body (not its edge bands or D70 fade handles) shows the slip
    // cursor; Cmd + Option + drag slides the content of the part, or of every selected part when it is selected,
    // under fixed edges. Free; Shift puts the grabbed content point on the nearest grid line. Audio stops at its
    // file. Only the content inside the edges shows (no ghost beyond them, by the composer's choice), with a readout chip.
    // Released without moving it is the Cmd-click it was before (toggle the part). One undo step.
    struct SlipDrag
    {
        juce::ValueTree grabbed;
        bool audio = false, started = false, snapped = false, limited = false, shift = false;
        std::vector<juce::ValueTree> parts;
        ProjectSession::SlipLimits limits;
        double grabBeat = 0, beats = 0, snapBeat = 0;
        float downX = 0, lastX = 0;
    };
    std::optional<SlipDrag> slipDrag;
    bool slipHover = false;
    static bool slipModifiers(juce::ModifierKeys mods) { return mods.isCommandDown() && mods.isAltDown() && !mods.isCtrlDown(); }
    // The part whose body is under the pointer: inside it, clear of the edge bands and the fade handles.
    std::optional<PartInfo> slipBodyAt(juce::Point<float> position) const
    {
        if (position.y < bodyTop() || position.x < owner.viewport.getViewPositionX() + labelWidth || inlineAreaAt(position) || fadeHandleAt(position)) return {};
        const auto parts = owner.session.parts();
        for (auto it = parts.rbegin(); it != parts.rend(); ++it)
        {
            const auto rect = bounds(*it);
            if (!rect.expanded(3.0f, 0.0f).contains(position)) continue;
            if (position.x <= rect.getX() + 6.0f || position.x >= rect.getRight() - 6.0f) return {};
            return *it;
        }
        return {};
    }
    // True while Cmd + Option is held over a part's body (the slip cursor is set) or a slip is armed.
    bool updateSlipHover(juce::Point<float> position, juce::ModifierKeys mods)
    {
        slipHover = slipModifiers(mods) && !mods.isAnyMouseButtonDown() && stretchTool() && slipBodyAt(position).has_value();
        if (slipHover || slipDrag) setMouseCursor(juce::MouseCursor::DraggingHandCursor);
        return slipHover || slipDrag.has_value();
    }
    void armSlip(const PartInfo& part, const juce::MouseEvent& e)
    {
        partKeyboardTarget = true;
        SlipDrag s;
        s.grabbed = part.identity;
        s.audio = part.audio;
        // A selected part slips the whole selection; an unselected one slips alone and leaves the selection.
        s.parts = owner.session.isPartSelected(part.identity) ? owner.session.selectedArrangementParts() : std::vector<juce::ValueTree>();
        if (!contains(s.parts, part.identity)) s.parts = { part.identity };
        s.limits = owner.session.slipLimits(s.parts);
        s.grabBeat = beatAt(e.position.x);
        s.downX = s.lastX = e.position.x;
        slipDrag = s;
        slipHover = false;
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }
    void dragSlip(const juce::MouseEvent& e)
    {
        auto& s = *slipDrag;
        if (!s.started)
        {
            if (std::abs(e.position.x - s.downX) < stretchThreshold) return;
            s.started = true;
            if (s.limits.refusal.isNotEmpty() && owner.onError) owner.onError(s.limits.refusal);
        }
        s.lastX = e.position.x;
        s.shift = e.mods.isShiftDown();
        updateSlip();
    }
    void updateSlip()
    {
        auto& s = *slipDrag;
        if (!s.started || s.limits.refusal.isNotEmpty()) return;
        auto raw = (s.lastX - s.downX) / scale;
        s.snapped = false;
        if (s.shift)
        {
            const auto target = owner.session.snapToGrid(s.grabBeat + raw, scale);
            if (owner.session.gridStep(target, scale) > 0) { raw = target - s.grabBeat; s.snapped = true; s.snapBeat = target; }
        }
        else if (s.audio && atSampleDepth(s.grabBeat + raw)) raw = wholeSampleDelta(s.grabBeat, raw); // D105: whole samples
        s.beats = std::clamp(raw, s.limits.low, s.limits.high);
        s.limited = raw < s.limits.low - 1.0e-9 || raw > s.limits.high + 1.0e-9;
        if (s.limited) s.snapped = false;
        repaint();
    }
    void finishSlip()
    {
        const auto s = *slipDrag;
        slipDrag.reset();
        repaint();
        if (!s.started)
        {
            togglePart(s.grabbed);
            if (owner.onChanged) owner.onChanged();
            return;
        }
        if (s.limits.refusal.isNotEmpty() || std::abs(s.beats) < 1.0e-9) return;
        const auto result = owner.session.slipParts(s.parts, s.beats);
        owner.apply(result);
        if (result.failed()) owner.refresh();
    }
    bool slipping(const juce::ValueTree& identity) const
    {
        return slipDrag && slipDrag->started && slipDrag->limits.refusal.isEmpty() && contains(slipDrag->parts, identity);
    }
    // An audio part's view with its offset as the slip would leave it.
    std::optional<ProjectSession::AudioPartView> slippedView(const juce::ValueTree& identity, std::optional<ProjectSession::AudioPartView> view) const
    {
        if (!view || !slipping(identity)) return view;
        const auto seconds = slipDrag->beats * owner.session.secondsPerBeatAt(view->startSeconds);
        view->offsetSeconds = std::clamp(view->offsetSeconds - seconds, 0.0, std::max(0.0, view->sourceSeconds - view->lengthSeconds));
        return view;
    }
    // A MIDI part's notes in its own beats, moved as the slip would move them.
    std::vector<NoteEdit> slippedNotes(const juce::ValueTree& identity) const
    {
        auto notes = owner.session.notes(identity);
        if (slipping(identity))
            for (auto& note : notes) note.value.start += slipDrag->beats;
        return notes;
    }
    // "Slip +0.1.240 · grid" (MIDI: bars.beats.ticks) or "Slip −0.512 s · −0.1.024 · limit" (audio).
    juce::String slipReadout() const
    {
        if (!slipDrag || !slipping(slipDrag->grabbed)) return {};
        const auto& s = *slipDrag;
        const auto info = findPartInfo(s.grabbed);
        if (!info) return {};
        const auto sign = s.beats > 1.0e-9 ? juce::String("+") : s.beats < -1.0e-9 ? juce::String::fromUTF8("−") : juce::String();
        auto text = "Slip " + sign;
        if (s.audio)
        {
            const auto seconds = std::abs(s.beats) * owner.session.secondsPerBeatAt(owner.session.secondsAtBeat(info->start));
            text << juce::String(seconds, 3) << " s" << juce::String::fromUTF8(" · ") << sign;
        }
        text << barsLength(info->start, std::abs(s.beats));
        if (s.limited) text << juce::String::fromUTF8(" · limit");
        if (s.snapped) text << juce::String::fromUTF8(" · grid");
        return text;
    }
    // The grid line the grabbed point snapped to and the readout above the grabbed part.
    void paintSlipOverlay(juce::Graphics& g)
    {
        if (!slipDrag || !slipping(slipDrag->grabbed)) return;
        const auto info = findPartInfo(slipDrag->grabbed);
        if (!info) return;
        const auto rect = bounds(*info);
        if (slipDrag->snapped)
        {
            g.setColour(palette::accent);
            g.fillRect(xOfBeat(slipDrag->snapBeat) - 0.5f, rect.getY() - 3.0f, 1.0f, rect.getHeight() + 6.0f);
        }
        g.setFont(style::font(10.0f));
        paintFadeChip(g, rect.getX(), chipTop(rect, 21.0f), slipReadout());
    }
    // An audio part's name row: its name, the ratio badge when it is stretched, and the preparing bar.
    // D106: an audio take's region as D15's (selection at 35 %, danger outline and label) with the incoming
    // waveform in the danger ink, the latest stretch of the file (a loop take shows its current pass).
    void paintAudioRecording(juce::Graphics& g, const ProjectSession::AudioRecordingPreview& recording)
    {
        const auto rect = bounds(recording.part);
        if (rect.isEmpty() || recording.thumbnail == nullptr) return;
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(rect.toNearestInt());
        g.setColour(palette::selection.withAlpha(0.35f));
        g.fillRoundedRectangle(rect, 2);
        g.setColour(palette::danger);
        g.drawRoundedRectangle(rect.reduced(0.5f), 2, 1);
        g.setFont(11.0f);
        g.drawText(juce::String::fromUTF8("Recording · ") + recording.part.name + ".wav", rect.reduced(5, 0).removeFromTop(16).toNearestInt(),
                   juce::Justification::centredLeft);
        auto& thumb = *recording.thumbnail->thumb;
        const auto seconds = owner.session.secondsAtBeat(recording.part.start + recording.part.length) - owner.session.secondsAtBeat(recording.part.start);
        const auto area = previewBounds(rect);
        if (seconds <= 0 || area.getWidth() <= 0) return;
        // Each column reads a fixed stretch of the file from the part's start, so the waveform never shifts as
        // the file grows; columns past what has been written stay empty until their audio arrives.
        const auto perPixel = seconds / area.getWidth();
        const int row = rowOfTrack(recording.part.track);
        const bool split = recording.channels > 1 && row >= 0 && height(row) >= trackHeight::presets[3];
        const auto lanes = split ? recording.channels : 1;
        const auto columns = std::min(static_cast<int>(area.getWidth()),
            static_cast<int>(std::floor((thumb.getTotalLength() - recording.fileStart) / perPixel)));
        if (columns <= 0) return;
        for (int lane = 0; lane < lanes; ++lane)
        {
            const auto band = area.withHeight(area.getHeight() / static_cast<float>(lanes)).withY(area.getY() + area.getHeight() * static_cast<float>(lane) / static_cast<float>(lanes));
            const auto mid = band.getCentreY(), half = band.getHeight() * 0.5f - 1.0f;
            juce::Path shape;
            std::vector<float> lows(static_cast<size_t>(columns));
            for (int x = 0; x < columns; ++x)
            {
                const auto t0 = recording.fileStart + perPixel * x, t1 = t0 + perPixel;
                float lo = 0, hi = 0;
                for (int channel = split ? lane : 0; channel < (split ? lane + 1 : recording.channels); ++channel)
                {
                    float clo = 0, chi = 0;
                    thumb.getApproximateMinMax(t0, t1, channel, clo, chi);
                    lo = std::min(lo, clo); hi = std::max(hi, chi);
                }
                const auto px = area.getX() + static_cast<float>(x) + 0.5f;
                const auto top = mid - std::max(0.25f, std::min(1.0f, hi) * half);
                if (x == 0) shape.startNewSubPath(px, top); else shape.lineTo(px, top);
                lows[static_cast<size_t>(x)] = mid + std::max(0.25f, std::min(1.0f, -lo) * half);
            }
            for (int x = columns - 1; x >= 0; --x) shape.lineTo(area.getX() + static_cast<float>(x) + 0.5f, lows[static_cast<size_t>(x)]);
            shape.closeSubPath();
            g.setColour(palette::danger.withAlpha(0.75f));
            g.fillPath(shape);
            if (split && lane > 0)
            {
                g.setColour(palette::danger.withAlpha(0.25f));
                g.fillRect(band.getX(), band.getY(), band.getWidth(), 1.0f);
            }
        }
    }
    // D106: " · Muted" and the crossed speaker after a muted part's name, in `text`.
    void paintMutedCaption(juce::Graphics& g, const juce::String& name, juce::Rectangle<float> caption)
    {
        g.setFont(11.0f);
        const auto text = name + juce::String::fromUTF8(" · Muted");
        const auto width = std::min(std::max(0.0f, caption.getWidth() - 14.0f), textWidth(g.getCurrentFont(), text) + 2.0f);
        g.setColour(palette::text);
        drawCaption(g, text, caption.withWidth(width).toNearestInt());
        if (caption.getWidth() >= width + 14.0f)
            style::drawIcon(g, style::Icon::muted, { caption.getX() + width + 2.0f, caption.getCentreY() - 5.5f, 11.0f, 11.0f }, palette::text);
    }
    // D106: "N muted below" in a part's lower-left corner when it covers muted pieces; drops on a narrow or short part.
    void paintMutedBelow(juce::Graphics& g, juce::Rectangle<float> rect, int count, juce::Colour ink)
    {
        const auto text = juce::String(count) + " muted below";
        const auto font = style::font(10.0f);
        const auto box = juce::Rectangle<float>(rect.getX() + 4.0f, rect.getBottom() - 19.0f,
                                                textWidth(font, text) + 26.0f, 15.0f);
        if (rect.getHeight() < 34.0f || box.getRight() > rect.getRight() - 4.0f) return;
        g.setColour(palette::background.withAlpha(0.55f));
        g.fillRoundedRectangle(box, 2.0f);
        style::drawIcon(g, style::Icon::layers, box.withWidth(12.0f).withX(box.getX() + 4.0f).withSizeKeepingCentre(11.0f, 11.0f), ink.withAlpha(0.75f));
        g.setColour(ink.withAlpha(0.75f));
        g.setFont(font);
        drawCaption(g, text, box.withTrimmedLeft(19.0f).toNearestInt(), false);
    }
    void paintAudioCaption(juce::Graphics& g, const juce::String& name, juce::Rectangle<float> caption, juce::Colour ink,
                           const std::optional<ProjectSession::AudioPartView>& view)
    {
        g.setColour(ink);
        // After the name, in this order: D72's reversed glyph, D71's stretch ratio, D72's gain. Badges drop from the
        // right once fewer than 24 px of row would remain for the name, which ellipsises first.
        struct Badge { juce::String text; float width; bool problem = false; float alpha = 0.75f; };
        std::vector<Badge> badges;
        const auto font = g.getCurrentFont();
        // D87: an ARA part whose plugin is unavailable leads with it (dropped last): a `field` pill with the
        // D88 danger outline, the warning glyph and the plugin's name.
        const auto smallFont = style::font(10.0f);
        if (view && view->araProblem.isNotEmpty())
            badges.push_back({ view->araPlugin, textWidth(smallFont, view->araPlugin) + 10.0f + 4.0f + 12.0f, true });
        if (view && view->reversed) badges.push_back({ {}, 11.0f });
        if (view && std::abs(view->stretch - 1.0) > 1.0e-6)
        {
            auto text = juce::String::fromUTF8("↔ ") + juce::String(juce::roundToInt(view->stretch * 100.0)) + " %";
            if (view->stretchMode == stretch::Mode::tape) text << juce::String::fromUTF8(" · ") << semitonesText(view->stretch); // D75
            badges.push_back({ text, textWidth(font, text) + 2.0f });
        }
        if (view && std::abs(view->gainDb) >= 0.05)
        {
            const auto text = gainText(view->gainDb);
            badges.push_back({ text, textWidth(font, text) + 2.0f });
        }
        // D87: the ARA plugin's name closes the row, as plain as the other badges.
        if (view && view->araPlugin.isNotEmpty() && view->araProblem.isEmpty())
            badges.push_back({ view->araPlugin, textWidth(font, view->araPlugin) + 2.0f });
        // A rendered part that can still return to the plugin's edits keeps the name, fainter.
        if (view && view->araRenderedFrom.isNotEmpty())
            badges.push_back({ view->araRenderedFrom, textWidth(font, view->araRenderedFrom) + 2.0f, false, 0.45f });
        const auto badgesWidth = [&badges] { float w = 0; for (const auto& b : badges) w += b.width + 6.0f; return w; };
        while (!badges.empty() && caption.getWidth() < badgesWidth() + 24.0f) badges.pop_back();
        if (badges.empty())
            drawCaption(g, name, caption.toNearestInt());
        else
        {
            const auto nameWidth = std::min(caption.getWidth() - badgesWidth(), textWidth(font, name) + 2.0f);
            drawCaption(g, name, caption.withWidth(nameWidth).toNearestInt());
            auto x = caption.getX() + nameWidth + 6.0f;
            for (const auto& b : badges)
            {
                const auto box = juce::Rectangle<float>(x, caption.getY(), b.width, caption.getHeight());
                if (b.problem)
                {
                    auto pill = box.withSizeKeepingCentre(b.width, 14.0f);
                    g.setColour(palette::field);
                    g.fillRoundedRectangle(pill, 2.0f);
                    g.setColour(palette::danger);
                    g.drawRoundedRectangle(pill.reduced(0.75f), 2.0f, 1.5f);
                    pill = pill.reduced(6.0f, 0.0f);
                    style::drawIcon(g, style::Icon::warning, pill.removeFromLeft(10.0f).withSizeKeepingCentre(10, 10), palette::danger);
                    pill.removeFromLeft(4.0f);
                    g.setFont(smallFont);
                    g.drawText(b.text, pill.toNearestInt(), juce::Justification::centredLeft, false);
                    g.setFont(font);
                    g.setColour(ink);
                }
                else if (b.text.isEmpty()) style::drawIcon(g, style::Icon::reverse, box.withSizeKeepingCentre(11, 11), ink.withAlpha(0.75f));
                else
                {
                    g.setColour(ink.withAlpha(b.alpha));
                    drawCaption(g, b.text, box.toNearestInt(), false);
                }
                x += b.width + 6.0f;
            }
        }
        if (view && (view->preparing || view->warpPending))
        {
            // The stretched (or warped) copy is being prepared: the previous copy plays meanwhile (D75), or the part
            // is silent when there is none.
            audioPreparing = true;
            const auto bar = juce::Rectangle<float>(caption.getX(), caption.getBottom() + 2.0f, std::max(0.0f, caption.getWidth() - 5.0f), 2.0f);
            g.setColour(ink.withAlpha(0.22f));
            g.fillRoundedRectangle(bar, 1.0f);
            g.setColour(ink);
            g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * view->prepared), 1.0f);
        }
    }
    // D75: " · Tape" after the name of a part that plays a copy (stretched or warped) in a mode other than Polyphonic.
    static juce::String modeSuffix(const std::optional<ProjectSession::AudioPartView>& view)
    {
        if (!view || view->stretchMode == stretch::Mode::polyphonic || view->originalSeconds <= 0 || view->araPlugin.isNotEmpty()) return {};
        return juce::String::fromUTF8(" · ") + stretch::nameOf(view->stretchMode);
    }
    // D75: Tape's pitch change at a ratio: "−12 st", "+7.0 st" (one decimal when not whole), a true minus sign.
    static juce::String semitonesText(double ratio)
    {
        const auto st = stretch::tapeSemitones(ratio);
        const auto tenth = std::round(st * 10.0) / 10.0;
        const auto whole = std::abs(tenth - std::round(tenth)) < 1.0e-9;
        const auto sign = tenth < -1.0e-9 ? juce::String::fromUTF8("−") : tenth > 1.0e-9 ? juce::String("+") : juce::String();
        return sign + (whole ? juce::String(juce::roundToInt(std::abs(tenth))) : juce::String(std::abs(tenth), 1)) + " st";
    }
    // "+4.2 dB", "−3.0 dB": one decimal, a true minus sign.
    static juce::String gainText(double db)
    {
        const auto tenth = std::round(db * 10.0) / 10.0;
        return (tenth < 0 ? juce::String::fromUTF8("−") : juce::String("+")) + juce::String(std::abs(tenth), 1) + " dB";
    }
    // D72: an audio part's tooltip spells out its badges.
    juce::String getTooltip() override
    {
        const auto part = partAt(getMouseXYRelative().toFloat());
        return part && part->audio ? owner.audioPartTooltip(part->identity) : juce::String();
    }
    juce::String barsLength(double startBeat, double beats) const
    {
        const auto meter = owner.session.timeSignatureAt(startBeat);
        const auto barTicks = std::max(1, juce::roundToInt(meter.numerator * 4.0 / meter.denominator * 960.0));
        const auto ticks = juce::roundToInt(beats * 960.0);
        const auto rest = ticks % barTicks;
        return juce::String(ticks / barTicks) + "." + juce::String(rest / 960) + "." + juce::String(rest % 960).paddedLeft('0', 3);
    }
    // "Stretch 125 % · 2.2.000 · grid" (MIDI: bars.beats.ticks) or "Stretch 400 % · limit · 6.000 s" (audio: the total).
    juce::String stretchReadout() const
    {
        if (!stretchDrag || !stretching(stretchDrag->grabbed)) return {};
        const auto& s = *stretchDrag;
        const auto info = findPartInfo(s.grabbed);
        if (!info) return {};
        const auto part = stretchedPart(*info);
        const auto view = part.audio ? stretchedView(s.grabbed, audioView(s.grabbed)) : std::nullopt;
        auto text = "Stretch " + juce::String(juce::roundToInt((view ? view->stretch : s.ratio) * 100.0)) + " %";
        if (s.limited) text << juce::String::fromUTF8(" · limit");
        text << juce::String::fromUTF8(" · ") << (view ? juce::String(view->lengthSeconds, 3) + " s" : barsLength(part.start, part.length));
        if (s.snapped) text << juce::String::fromUTF8(" · grid");
        return text;
    }
    // The grabbed part's readout above its dragged edge and, when snapped, the grid line it snapped to.
    void paintStretchOverlay(juce::Graphics& g)
    {
        if (!stretchDrag || !stretching(stretchDrag->grabbed)) return;
        const auto& s = *stretchDrag;
        const auto info = findPartInfo(s.grabbed);
        if (!info) return;
        const auto part = stretchedPart(*info);
        const auto rect = bounds(part);
        if (s.snapped)
        {
            g.setColour(palette::accent);
            g.fillRect(xOfBeat(s.snapBeat) - 0.5f, rect.getY() - 3.0f, 1.0f, rect.getHeight() + 6.0f);
        }
        const auto text = stretchReadout();
        g.setFont(style::font(10.0f));
        const auto width = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text) + 12.0f;
        paintFadeChip(g, s.fromLeft ? rect.getX() : rect.getRight() - width, chipTop(rect, 21.0f), text);
    }
    juce::ValueTree hoverAudio, hoverCrossfade;
    struct FadeLayout
    {
        juce::Rectangle<float> rect;
        double fadeIn = 0, fadeOut = 0, overlapIn = 0, overlapOut = 0;
        FadeShape inShape = FadeShape::convex, outShape = FadeShape::convex;
        float inEnd = 0, outStart = 0, overlapEnd = 0;
        bool crossfadeOn() const { return overlapIn > 0 && fadeIn > 0; }
        float handleInX() const { return fadeIn > 0 ? inEnd : rect.getX() + fadeHandleSize / 2 + 0.5f; }
        float handleOutX() const { return fadeOut > 0 ? outStart : rect.getRight() - fadeHandleSize / 2 - 0.5f; }
    };
    static juce::String shapeName(ProjectSession::FadeEdge edge, FadeShape shape)
    {
        if (edge == ProjectSession::FadeEdge::crossfade) return shape == FadeShape::linear ? "Equal gain" : "Equal power";
        return shape == FadeShape::linear ? "Linear" : shape == FadeShape::concave ? "Concave" : shape == FadeShape::sCurve ? "S-curve" : "Convex";
    }
    // While parts are dragged, every audio part shows the fades the move would leave: a crossfade forms as two
    // parts meet, follows the overlap and goes once they part, before the mouse is released.
    // What fadeLayout reads of a part's view: a paint asks it three times per part (its body, fades and overlap),
    // and copying the whole view (a warped slice's markers among it) each time costs more than the layout.
    std::optional<FadeTimes> fadeView(const juce::ValueTree& identity) const
    {
        const auto read = [this, &identity]() -> std::optional<FadeTimes>
        {
            const auto view = readFadeView(identity);
            if (!view) return std::nullopt;
            return FadeTimes { view->startSeconds, view->lengthSeconds, view->fadeInSeconds, view->fadeOutSeconds,
                               view->overlapInSeconds, view->overlapOutSeconds, view->fadeInShape, view->fadeOutShape };
        };
        if (!paintModel) return read();
        const auto id = identity[tracktion::IDs::id].toString();
        if (id.isEmpty()) return read();
        if (const auto found = paintModel->fades.find(id); found != paintModel->fades.end()) return found->second;
        return paintModel->fades.emplace(id, read()).first->second;
    }
    std::optional<ProjectSession::AudioPartView> readFadeView(const juce::ValueTree& identity) const
    {
        if (!dragging || (previewStart == moving.start && previewTrack == moving.track)) return stretchedView(identity, audioView(identity));
        const auto moved = groupDrag ? owner.session.selectedArrangementParts() : std::vector<juce::ValueTree> { moving.identity };
        return owner.session.audioPartMoved(identity, moved, previewTrack - moving.track, previewStart - moving.start);
    }
    std::optional<FadeLayout> fadeLayout(const PartInfo& part, juce::Rectangle<float> rect) const
    {
        const auto view = fadeView(part.identity);
        if (!view) return {};
        FadeLayout l;
        l.rect = rect;
        l.fadeIn = view->fadeInSeconds; l.fadeOut = view->fadeOutSeconds;
        l.overlapIn = view->overlapInSeconds; l.overlapOut = view->overlapOutSeconds;
        l.inShape = view->fadeInShape; l.outShape = view->fadeOutShape;
        if (fadeDrag && fadeDrag->part == part.identity) (fadeDrag->fadeIn ? l.fadeIn : l.fadeOut) = fadeDrag->preview;
        if (shapeDrag && shapeDrag->part == part.identity)
            (shapeDrag->edge == ProjectSession::FadeEdge::out ? l.outShape : l.inShape) = shapeDrag->choices[(size_t) shapeDrag->preview];
        // Seconds to pixels from the part's own start (its fade in) and end (its fade out), so a trim or resize
        // preview keeps each fade on its edge.
        const auto width = [&](double from, double seconds)
        {
            return (owner.session.beatAtSeconds(from + seconds) - owner.session.beatAtSeconds(from)) * scale;
        };
        const auto end = view->startSeconds + view->lengthSeconds;
        // D105: a clipped edge (far outside the window) is measured from the part's real start or end.
        const auto left = rect.getX() <= -farEdge + 0.5 ? xOfBeatExact(owner.session.beatAtSeconds(view->startSeconds)) : static_cast<double>(rect.getX());
        const auto right = rect.getRight() >= getWidth() + farEdge - 0.5 ? xOfBeatExact(owner.session.beatAtSeconds(end)) : static_cast<double>(rect.getRight());
        const auto safe = [this](double x) { return static_cast<float>(std::clamp(x, -farEdge, getWidth() + farEdge)); };
        l.inEnd = safe(left + width(view->startSeconds, l.fadeIn));
        l.overlapEnd = safe(left + width(view->startSeconds, l.overlapIn));
        l.outStart = safe(right - width(end - l.fadeOut, l.fadeOut));
        return l;
    }
    // A fade's curve from x0 to x1 (rising: a fade in); closed over the top it is the dimmed area outside it.
    static juce::Path fadePath(juce::Rectangle<float> rect, float x0, float x1, FadeShape shape, bool rising, bool area)
    {
        juce::Path path;
        // About one point every 2 px, at most 32: a slice's crossfade a few pixels wide needs no 33-point curve.
        const int steps = std::clamp(static_cast<int>(std::ceil(std::abs(x1 - x0) / 2.0f)), 2, 32);
        if (area) path.startNewSubPath(x0, rect.getY());
        for (int i = 0; i <= steps; ++i)
        {
            const auto a = static_cast<float>(i) / steps;
            const auto gain = tracktion::AudioFadeCurve::alphaToGainForType(shape, rising ? a : 1.0f - a);
            const juce::Point<float> point { x0 + a * (x1 - x0), rect.getBottom() - gain * rect.getHeight() };
            if (i == 0 && !area) path.startNewSubPath(point); else path.lineTo(point);
        }
        if (area) { path.lineTo(x1, rect.getY()); path.closeSubPath(); }
        return path;
    }
    void paintFades(juce::Graphics& g, const PartInfo& part, juce::Rectangle<float> rect, juce::Colour colour)
    {
        const auto layout = fadeLayout(part, rect);
        if (!layout) return;
        const auto& l = *layout;
        // A missing part keeps its fades, drawn in the track colour on its outline look.
        const auto ink = part.missing ? colour : foregroundOn(colour);
        const auto curve = [&](float x0, float x1, FadeShape shape, bool rising)
        {
            if (!part.missing)
            {
                g.setColour(palette::canvas.withAlpha(0.45f));
                g.fillPath(fadePath(rect, x0, x1, shape, rising, true));
            }
            g.setColour(ink);
            g.strokePath(fadePath(rect, x0, x1, shape, rising, false), juce::PathStrokeType(1.5f));
        };
        // An overlap at the start (a crossfade or a summed overlap) is drawn by paintOverlap, over both parts.
        if (l.overlapIn <= 0 && l.fadeIn > 0) curve(rect.getX(), l.inEnd, l.inShape, true);
        if (l.overlapOut <= 0 && l.fadeOut > 0) curve(l.outStart, rect.getRight(), l.outShape, false);
        const bool dragging = fadeDrag && fadeDrag->part == part.identity;
        if (rect.getWidth() < fadeMinimumWidth || !(dragging || hoverAudio == part.identity || owner.session.isPartSelected(part.identity))) return;
        const auto handle = [&](float centre, bool active)
        {
            auto box = juce::Rectangle<float>(fadeHandleSize, fadeHandleSize).withCentre({ centre, rect.getY() + 0.5f + fadeHandleSize / 2 });
            box.setX(std::clamp(box.getX(), rect.getX() + 0.5f, rect.getRight() - 0.5f - fadeHandleSize));
            g.setColour(active ? style::colours::capLight : ink);
            g.fillRect(box);
            g.setColour(active ? ink : style::colours::capLight);
            g.drawRect(box, 1.0f);
        };
        if (l.overlapIn <= 0) handle(l.handleInX(), dragging && fadeDrag->fadeIn);
        if (l.overlapOut <= 0) handle(l.handleOutX(), dragging && !fadeDrag->fadeIn);
    }
    // The overlap at an audio part's start, painted after every part so the earlier part (or a lifted one being
    // dragged over it) never hides it: the X of the two curves across exactly the overlap with the earlier part's
    // end a 1-px line, or, with the crossfade removed, that hidden end dashed (the overlap sums).
    void paintOverlap(juce::Graphics& g, const PartInfo& part, juce::Rectangle<float> rect, juce::Colour colour)
    {
        const auto layout = fadeLayout(part, rect);
        if (!layout || layout->overlapIn <= 0) return;
        const auto& l = *layout;
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(rect.toNearestInt());
        const auto ink = part.missing ? colour : foregroundOn(colour);
        if (l.crossfadeOn())
        {
            g.setColour(palette::canvas.withAlpha(0.18f));
            g.fillRect(rect.withRight(l.overlapEnd));
            // Both curves in one stroke; an X narrower than 2 px would only blur into the line that ends it.
            if (l.overlapEnd - rect.getX() >= 2.0f)
            {
                auto cross = fadePath(rect, rect.getX(), l.overlapEnd, l.inShape, false, false);
                cross.addPath(fadePath(rect, rect.getX(), l.overlapEnd, l.inShape, true, false));
                g.setColour(ink);
                g.strokePath(cross, juce::PathStrokeType(1.5f));
            }
            g.setColour(ink.withAlpha(0.5f));
            g.fillRect(l.overlapEnd - 0.5f, rect.getY(), 1.0f, rect.getHeight());
            return;
        }
        g.setColour(ink.withAlpha(0.5f));
        for (float y = rect.getY(); y < rect.getBottom(); y += 6.0f)
            g.fillRect(l.overlapEnd - 0.5f, y, 1.0f, std::min(3.0f, rect.getBottom() - y));
    }
    struct FadeHit { PartInfo part; bool fadeIn = true; };
    std::optional<FadeHit> fadeHandleAt(juce::Point<float> position) const
    {
        if (position.y < bodyTop()) return {};
        const auto parts = owner.session.parts();
        for (auto it = parts.rbegin(); it != parts.rend(); ++it)
        {
            if (!it->audio) continue;
            const auto rect = bounds(*it);
            if (rect.getWidth() < fadeMinimumWidth || position.y < rect.getY() - 2.0f || position.y > rect.getY() + fadeHandleZone
                || position.x < rect.getX() - 3.0f || position.x > rect.getRight() + 3.0f) continue;
            const auto l = fadeLayout(*it, rect);
            if (!l) continue;
            const auto in = l->overlapIn <= 0 ? std::abs(position.x - l->handleInX()) : 1.0e9f;
            const auto out = l->overlapOut <= 0 ? std::abs(position.x - l->handleOutX()) : 1.0e9f;
            if (std::min(in, out) <= 5.0f) return FadeHit { *it, in <= out };
        }
        return {};
    }
    struct ShapeHit { PartInfo part; ProjectSession::FadeEdge edge = ProjectSession::FadeEdge::in; };
    std::optional<ShapeHit> fadeShapeAt(juce::Point<float> position) const
    {
        // In an overlap both parts are under the pointer, in either order: the crossfade (on the later part) wins.
        std::optional<ShapeHit> fade;
        for (const auto& part : owner.session.parts())
        {
            if (!part.audio || !bounds(part).expanded(0, 2).contains(position)) continue;
            if (auto hit = fadeShapeOn(part, position))
            {
                if (hit->edge == ProjectSession::FadeEdge::crossfade) return hit;
                fade = hit;
            }
        }
        return fade;
    }
    // The fade curve of one audio part under the pointer (8 px either side of it, or the top 10 px over it).
    std::optional<ShapeHit> fadeShapeOn(const PartInfo& part, juce::Point<float> position) const
    {
        if (position.y < bodyTop()) return {};
        const auto rect = bounds(part);
        const auto l = fadeLayout(part, rect);
        if (!l) return {};
        const auto near = [&](float x0, float x1, FadeShape shape, bool rising)
        {
            if (x1 - x0 < 1.0f || position.x < x0 || position.x > x1) return false;
            const auto a = juce::jlimit(0.0f, 1.0f, (position.x - x0) / (x1 - x0));
            const auto gain = tracktion::AudioFadeCurve::alphaToGainForType(shape, rising ? a : 1.0f - a);
            return std::abs(position.y - (rect.getBottom() - gain * rect.getHeight())) <= 8.0f || position.y <= rect.getY() + fadeHandleZone;
        };
        using Edge = ProjectSession::FadeEdge;
        if (l->crossfadeOn() && (near(rect.getX(), l->overlapEnd, l->inShape, true) || near(rect.getX(), l->overlapEnd, l->inShape, false)))
            return ShapeHit { part, Edge::crossfade };
        if (l->overlapIn <= 0 && l->fadeIn > 0 && near(rect.getX(), l->inEnd, l->inShape, true)) return ShapeHit { part, Edge::in };
        if (l->overlapOut <= 0 && l->fadeOut > 0 && near(l->outStart, rect.getRight(), l->outShape, false)) return ShapeHit { part, Edge::out };
        return {};
    }
    void beginFadeDrag(const FadeHit& hit, float x)
    {
        partKeyboardTarget = true;
        owner.session.selectPart(hit.part.identity);
        if (owner.onChanged) owner.onChanged();
        const auto view = audioView(hit.part.identity);
        if (!view) return;
        // Armed after the selection's refresh, which cancels gestures.
        FadeDrag drag;
        drag.part = hit.part.identity;
        drag.fadeIn = hit.fadeIn;
        drag.original = drag.preview = hit.fadeIn ? view->fadeInSeconds : view->fadeOutSeconds;
        drag.limit = std::max(0.0, view->lengthSeconds - (hit.fadeIn ? view->fadeOutSeconds : view->fadeInSeconds));
        drag.start = view->startSeconds;
        drag.end = view->startSeconds + view->lengthSeconds;
        drag.downX = x;
        if (const auto layout = fadeLayout(hit.part, bounds(hit.part))) drag.originX = hit.fadeIn ? layout->inEnd : layout->outStart;
        fadeDrag = drag;
        setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
        repaint();
    }
    void beginShapeDrag(const ShapeHit& hit, float y)
    {
        partKeyboardTarget = true;
        owner.session.selectPart(hit.part.identity);
        if (owner.onChanged) owner.onChanged();
        const auto view = audioView(hit.part.identity);
        if (!view) return;
        using Edge = ProjectSession::FadeEdge;
        ShapeDrag drag;
        drag.part = hit.part.identity;
        drag.edge = hit.edge;
        drag.choices = hit.edge == Edge::crossfade ? std::vector<FadeShape> { FadeShape::convex, FadeShape::linear }
                                                   : std::vector<FadeShape> { FadeShape::linear, FadeShape::convex, FadeShape::concave, FadeShape::sCurve };
        auto current = hit.edge == Edge::out ? view->fadeOutShape : view->fadeInShape;
        if (hit.edge == Edge::crossfade && current != FadeShape::linear) current = FadeShape::convex;
        const auto found = std::find(drag.choices.begin(), drag.choices.end(), current);
        drag.original = drag.preview = found == drag.choices.end() ? 0 : static_cast<int>(found - drag.choices.begin());
        drag.downY = y;
        shapeDrag = drag;
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
        repaint();
    }
    void dragFade(const juce::MouseEvent& e)
    {
        if (fadeDrag)
        {
            // Free by default (audio parts are in real time); Cmd snaps the fade's end to the grid.
            auto beat = beatAt(fadeDrag->originX + e.position.x - fadeDrag->downX);
            fadeDrag->snapBeat.reset();
            if (e.mods.isCommandDown()) fadeDrag->snapBeat = beat = owner.session.snapToGrid(beat, scale);
            else if (atSampleDepth(beat)) beat = toWholeSample(beat); // D105
            const auto at = owner.session.secondsAtBeat(beat);
            fadeDrag->preview = std::clamp(fadeDrag->fadeIn ? at - fadeDrag->start : fadeDrag->end - at, 0.0, fadeDrag->limit);
        }
        if (shapeDrag)
        {
            // Each 12 px up is the next shape, down the previous, around the list.
            const int count = static_cast<int>(shapeDrag->choices.size());
            const int steps = juce::roundToInt((shapeDrag->downY - e.position.y) / 12.0f);
            shapeDrag->preview = ((shapeDrag->original + steps) % count + count) % count;
        }
        repaint();
    }
    void endFadeGesture()
    {
        using Edge = ProjectSession::FadeEdge;
        if (fadeDrag)
        {
            const auto drag = *std::exchange(fadeDrag, std::nullopt);
            repaint();
            if (std::abs(drag.preview - drag.original) > 1.0e-9) owner.apply(owner.session.setAudioFade(drag.part, drag.fadeIn, drag.preview));
        }
        if (shapeDrag)
        {
            const auto drag = *std::exchange(shapeDrag, std::nullopt);
            repaint();
            if (drag.preview == drag.original) return;
            const auto shape = drag.choices[(size_t) drag.preview];
            owner.apply(drag.edge == Edge::crossfade ? owner.session.setCrossfadeShape(drag.part, shape)
                                                     : owner.session.setAudioFadeShape({ drag.part }, drag.edge, shape));
        }
    }
    void updateFadeHover(juce::Point<float> position)
    {
        juce::ValueTree audio, crossfade;
        if (position.y >= bodyTop())
        {
            if (const auto part = partAt(position); part && part->audio) audio = part->identity;
            for (const auto& part : owner.session.parts())
                if (part.audio && bounds(part).contains(position))
                    if (const auto l = fadeLayout(part, bounds(part)); l && l->crossfadeOn() && position.x <= l->overlapEnd) crossfade = part.identity;
        }
        if (audio != hoverAudio || crossfade != hoverCrossfade)
        {
            hoverAudio = audio;
            hoverCrossfade = crossfade;
            repaint();
        }
    }
    // A chip's top: `above` px over the part, or just inside its top edge when that would be under the band.
    float chipTop(const juce::Rectangle<float>& part, float above) const
    {
        const auto y = part.getY() - above;
        return y >= static_cast<float>(bodyTop()) + 1.0f ? y : part.getY() + 3.0f;
    }
    void paintFadeChip(juce::Graphics& g, float x, float y, const juce::String& text)
    {
        g.setFont(style::font(10.0f));
        const int w = juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text)) + 12;
        const auto chip = juce::Rectangle<float>(std::max(x, static_cast<float>(owner.viewport.getViewPositionX() + labelWidth)), y, static_cast<float>(w), 18.0f);
        g.setColour(palette::content);
        g.fillRoundedRectangle(chip, 2.0f);
        g.setColour(foregroundOn(palette::content));
        g.drawText(text, chip.toNearestInt(), juce::Justification::centred, false);
    }
    // The Option-drag chip: the edge's shapes, the previewed one lit, and its name; above the part (inside its
    // top on the first visible row). Fades and crossfades alike.
    struct ShapeChip { juce::Rectangle<float> box; FadeShape shape; juce::String label; };
    std::optional<ShapeChip> shapeChip() const
    {
        if (!shapeDrag) return {};
        const auto part = findPartInfo(shapeDrag->part);
        const auto layout = part ? fadeLayout(*part, bounds(*part)) : std::nullopt;
        if (!layout) return {};
        using Edge = ProjectSession::FadeEdge;
        const auto shape = shapeDrag->choices[(size_t) shapeDrag->preview];
        const auto label = (shapeDrag->edge == Edge::crossfade ? juce::String("Crossfade") : shapeDrag->edge == Edge::in ? juce::String("Fade in") : juce::String("Fade out"))
                         + juce::String::fromUTF8(" · ") + shapeName(shapeDrag->edge, shape);
        const auto slots = static_cast<float>(shapeDrag->choices.size()) * 18.0f;
        const auto width = 3.0f + slots + 4.0f + juce::GlyphArrangement::getStringWidth(style::font(10.0f), label) + 6.0f;
        const auto x = shapeDrag->edge == Edge::out ? layout->outStart : layout->rect.getX() + 6.0f;
        return ShapeChip { { std::max(x, static_cast<float>(owner.viewport.getViewPositionX() + labelWidth)), chipTop(layout->rect, 24.0f), width, 22.0f },
                           shape, label };
    }
    void paintFadeOverlay(juce::Graphics& g)
    {
        const auto find = [&](const juce::ValueTree& identity) { return findPartInfo(identity); };
        if (fadeDrag)
        {
            const auto part = find(fadeDrag->part);
            const auto layout = part ? fadeLayout(*part, bounds(*part)) : std::nullopt;
            if (!layout) return;
            if (fadeDrag->snapBeat)
            {
                g.setColour(palette::accent);
                g.fillRect(xOfBeat(*fadeDrag->snapBeat) - 0.5f, layout->rect.getY() - 3.0f, 1.0f, layout->rect.getHeight() + 6.0f);
            }
            const auto text = juce::String(fadeDrag->fadeIn ? "Fade in " : "Fade out ") + juce::String(fadeDrag->preview, 3) + " s"
                            + (fadeDrag->snapBeat ? juce::String::fromUTF8(" · grid") : juce::String());
            paintFadeChip(g, (fadeDrag->fadeIn ? layout->inEnd : layout->outStart) - 22.0f, chipTop(layout->rect, 21.0f), text);
            return;
        }
        if (const auto chip = shapeChip())
        {
            const auto box = chip->box;
            style::paintLiftShadow(g, [&] { juce::Path p; p.addRoundedRectangle(box, 2.0f); return p; }());
            g.setColour(palette::field);
            g.fillRoundedRectangle(box, 2.0f);
            g.setColour(palette::divider);
            g.drawRoundedRectangle(box.reduced(0.5f), 2.0f, 1.0f);
            auto slot = juce::Rectangle<float>(box.getX() + 3.0f, box.getY() + 3.0f, 16.0f, 16.0f);
            for (const auto choice : shapeDrag->choices)
            {
                if (choice == chip->shape) { g.setColour(palette::content); g.fillRoundedRectangle(slot, 2.0f); }
                g.setColour(palette::text);
                g.strokePath(fadePath(slot.reduced(2.0f), slot.getX() + 2.0f, slot.getRight() - 2.0f, choice, true, false), juce::PathStrokeType(1.2f));
                slot.translate(18.0f, 0.0f);
            }
            g.setFont(style::font(10.0f));
            g.setColour(palette::text);
            g.drawText(chip->label, juce::Rectangle<float>(slot.getX() + 2.0f, box.getY(), box.getRight() - slot.getX() - 2.0f, box.getHeight()).toNearestInt(),
                       juce::Justification::centredLeft, false);
            return;
        }
        if (hoverCrossfade.isValid() && !trimmingPart.isValid() && !resizingPart.isValid())
            if (const auto part = find(hoverCrossfade))
                if (const auto layout = fadeLayout(*part, bounds(*part)); layout && layout->crossfadeOn())
                    paintFadeChip(g, layout->rect.getX() - 24.0f, chipTop(layout->rect, 21.0f),
                                  juce::String::fromUTF8("Crossfade · ") + shapeName(ProjectSession::FadeEdge::crossfade, layout->inShape)
                                  + juce::String::fromUTF8(" · ") + juce::String(layout->overlapIn, 3) + " s");
    }
    std::optional<PartInfo> partStartAt(juce::Point<float> position) const
    {
        if (position.y < bodyTop()) return {};
        const auto parts = owner.session.parts();
        for (auto it = parts.rbegin(); it != parts.rend(); ++it)
        {
            if (!it->audio) continue;
            const auto rect = bounds(*it);
            if (position.y < rect.getY() || position.y > rect.getBottom()) continue;
            if (position.x >= rect.getX() - 3.0f && position.x <= rect.getX() + 6.0f && rect.getWidth() > 14.0f) return *it;
        }
        return {};
    }

    // Drops: the files and their lengths, the target row (or empty space), the start and any refusal.
    struct AudioDrop
    {
        juce::Array<juce::File> files;
        std::vector<std::pair<juce::String, double>> items; // name, seconds (importable files only)
        int row = -1;            // the target track's row; -1 over empty space
        juce::ValueTree track;
        double beat = 0;
        juce::String refusal;
        juce::Point<float> at;
        bool active = false;
    } audioDrop;
    void prepareAudioDrop(const juce::Array<juce::File>& files)
    {
        audioDrop = {};
        audioDrop.files = files;
        if (thumbnailFormats.getNumKnownFormats() == 0) thumbnailFormats.registerBasicFormats();
        for (const auto& file : files)
            if (const auto probe = audioMedia::probe(thumbnailFormats, file); probe.ok()) audioDrop.items.emplace_back(file.getFileName(), probe.seconds);
    }
    void updateAudioDrop(juce::Point<float> at, bool free)
    {
        audioDrop.active = true;
        audioDrop.at = at;
        audioDrop.refusal.clear();
        audioDrop.row = -1;
        audioDrop.track = {};
        const int row = rowAt(at.y);
        if (audioDrop.items.empty()) audioDrop.refusal = audioDrop.files.size() == 1 ? juce::String("Not an audio file that can be imported") : juce::String("None of these files can be imported");
        else if (row >= 0)
        {
            const auto& data = rows[static_cast<size_t>(row)];
            if (data.track < 0 || data.automationLane() || data.takeLane() || data.laneOf >= 0 || data.addLane)
                audioDrop.refusal = data.isFolder ? "Folders don't hold audio parts." : "Drop audio on a track.";
            else
            {
                const auto track = owner.session.trackIdentity(data.track);
                const auto role = owner.session.role(track);
                if (role == ProjectSession::TrackRole::hybrid) { audioDrop.row = row; audioDrop.track = track; }
                else audioDrop.refusal = role == ProjectSession::TrackRole::fx ? "FX tracks don't hold audio parts."
                                       : role == ProjectSession::TrackRole::bus ? "Bus tracks don't hold audio parts."
                                       : "The master doesn't hold audio parts.";
            }
        }
        else if (at.y < bodyTop()) audioDrop.refusal = "Drop audio on a track or below the tracks.";
        const auto beat = beatAt(at.x);
        audioDrop.beat = std::max(0.0, free ? beat : owner.session.snapToGrid(beat, scale));
        repaint();
    }
    void clearAudioDrop()
    {
        if (!audioDrop.active && audioDrop.files.isEmpty()) return;
        audioDrop = {};
        repaint();
    }
    void dropAudio()
    {
        const auto drop = audioDrop;
        clearAudioDrop();
        if (drop.refusal.isNotEmpty()) { if (owner.onError) owner.onError(drop.refusal); return; }
        if (owner.onAudioDropped) owner.onAudioDropped(drop.files, drop.track, drop.beat);
    }
    bool isInterestedInFileDrag(const juce::StringArray& files) override { return !files.isEmpty(); }
    juce::Array<juce::File> filesOf(const juce::StringArray& paths) const
    {
        juce::Array<juce::File> files;
        for (const auto& path : paths) if (juce::File::isAbsolutePath(path)) files.add(juce::File(path));
        return files;
    }
    void fileDragEnter(const juce::StringArray& files, int x, int y) override
    {
        prepareAudioDrop(filesOf(files));
        updateAudioDrop({ static_cast<float>(x), static_cast<float>(y) }, juce::ModifierKeys::currentModifiers.isAltDown());
    }
    void fileDragMove(const juce::StringArray& files, int x, int y) override
    {
        if (audioDrop.files != filesOf(files)) prepareAudioDrop(filesOf(files));
        updateAudioDrop({ static_cast<float>(x), static_cast<float>(y) }, juce::ModifierKeys::currentModifiers.isAltDown());
    }
    void fileDragExit(const juce::StringArray&) override { clearAudioDrop(); }
    void filesDropped(const juce::StringArray& files, int x, int y) override
    {
        prepareAudioDrop(filesOf(files));
        updateAudioDrop({ static_cast<float>(x), static_cast<float>(y) }, juce::ModifierKeys::currentModifiers.isAltDown());
        dropAudio();
    }

    // Ghosts, shared by a drop and a pending import: row 0 is the target track, k > 0 the k-th new track below
    // it (or below the last track when there is no target).
    int ghostRowHeight() const { return trackHeight::normal; }
    juce::Rectangle<float> ghostRow(int targetRow, int k) const
    {
        const int left = owner.viewport.getViewPositionX();
        if (targetRow >= 0 && k == 0) return juce::Rectangle<int>(left, top(targetRow), getWidth() - left, height(targetRow)).toFloat();
        const int base = targetRow >= 0 ? top(targetRow) + height(targetRow) : std::max(bodyTop(), normalContentBottom());
        const int index = targetRow >= 0 ? k - 1 : k;
        return juce::Rectangle<int>(left, base + index * ghostRowHeight(), getWidth() - left, ghostRowHeight()).toFloat();
    }
    juce::Rectangle<float> ghostPart(juce::Rectangle<float> row, double beat, double seconds) const
    {
        const auto end = owner.session.beatAtSeconds(owner.session.secondsAtBeat(beat) + seconds);
        return { xOfBeat(beat), row.getY() + 3, static_cast<float>(std::max(6.0, (end - beat) * scale)), row.getHeight() - 6 };
    }
    void paintGhostHeader(juce::Graphics& g, juce::Rectangle<float> row)
    {
        const auto header = row.withWidth(static_cast<float>(labelWidth)).reduced(12, 6);
        g.setColour(palette::background);
        g.fillRect(row);
        juce::Path outline;
        outline.addRoundedRectangle(header, 2.0f);
        juce::Path dashed;
        const float dashes[] { 4.0f, 3.0f };
        juce::PathStrokeType(1.0f).createDashedStroke(dashed, outline, dashes, 2);
        g.setColour(palette::barLine);
        g.fillPath(dashed);
        auto line = header.reduced(8, 0);
        style::drawIcon(g, style::Icon::trackAudio, line.removeFromLeft(14).withSizeKeepingCentre(14, 14), palette::secondary);
        line.removeFromLeft(6);
        g.setColour(palette::secondary);
        g.setFont(style::font(style::metrics::small));
        g.drawText("New audio track", line.toNearestInt(), juce::Justification::centredLeft, true);
    }
    void paintGhostPart(juce::Graphics& g, juce::Rectangle<float> rect, const juce::String& name, const juce::String& detail,
                        juce::Colour edge, std::optional<float> progress = {})
    {
        g.setColour(edge.withAlpha(progress ? 0.30f : 0.10f));
        g.fillRoundedRectangle(rect, 2.0f);
        if (progress)
        {
            g.setColour(edge.withAlpha(0.55f));
            g.fillRoundedRectangle(rect.withWidth(rect.getWidth() * juce::jlimit(0.0f, 1.0f, *progress)), 2.0f);
            g.setColour(edge);
            g.drawRoundedRectangle(rect.reduced(0.5f), 2.0f, 1.0f);
        }
        else
        {
            juce::Path outline, dashed;
            outline.addRoundedRectangle(rect.reduced(0.5f), 2.0f);
            const float dashes[] { 4.0f, 3.0f };
            juce::PathStrokeType(1.0f).createDashedStroke(dashed, outline, dashes, 2);
            g.setColour(edge);
            g.fillPath(dashed);
        }
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(rect.toNearestInt());
        g.setFont(11.0f);
        g.setColour(palette::text);
        auto caption = juce::Rectangle<float>(rect.getX() + 7, rect.getY() + 2, std::max(0.0f, rect.getWidth() - 14), 13);
        const int nameWidth = std::min(juce::roundToInt(caption.getWidth()), juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), name)) + 2);
        g.drawText(name, caption.removeFromLeft(static_cast<float>(nameWidth)).toNearestInt(), juce::Justification::centredLeft, true);
        g.setColour(palette::secondary);
        g.drawText(juce::String::fromUTF8(" · ") + detail, caption.toNearestInt(), juce::Justification::centredLeft, true);
    }
    static juce::String lengthText(double seconds)
    {
        const auto tenths = juce::roundToInt(seconds * 10.0);
        return juce::String(tenths / 36000) + ":" + juce::String((tenths / 600) % 60).paddedLeft('0', 2) + ":"
             + juce::String((tenths / 10) % 60).paddedLeft('0', 2) + "." + juce::String(tenths % 10);
    }
    void paintAudioDrop(juce::Graphics& g)
    {
        if (!audioDrop.active) return;
        if (audioDrop.refusal.isNotEmpty())
        {
            // No ghost: the reason sits beside the pointer, in danger, as the status line will say it.
            g.setFont(style::font(style::metrics::small));
            const int w = juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), audioDrop.refusal)) + 16;
            const auto chip = juce::Rectangle<float>(audioDrop.at.x + 14, audioDrop.at.y + 8, static_cast<float>(w), 20.0f);
            g.setColour(palette::field);
            g.fillRoundedRectangle(chip, 2.0f);
            g.setColour(palette::danger);
            g.drawText(audioDrop.refusal, chip.toNearestInt(), juce::Justification::centred, false);
            return;
        }
        const int count = static_cast<int>(audioDrop.items.size());
        for (int k = 0; k < count; ++k)
        {
            const auto row = ghostRow(audioDrop.row, k);
            if (audioDrop.row < 0 || k > 0) paintGhostHeader(g, row);
            else
            {
                g.setColour(palette::accent);
                g.drawRect(row.withTrimmedLeft(static_cast<float>(labelWidth)).reduced(0.75f), 1.5f);
            }
            const auto& [name, seconds] = audioDrop.items[static_cast<size_t>(k)];
            paintGhostPart(g, ghostPart(row, audioDrop.beat, seconds), name, lengthText(seconds), palette::accent);
        }
        const auto first = ghostRow(audioDrop.row, 0), last = ghostRow(audioDrop.row, count - 1);
        g.setColour(palette::accent);
        g.fillRect(juce::Rectangle<float>(xOfBeat(audioDrop.beat) - 1, first.getY(), 2.0f, last.getBottom() - first.getY()));
        if (count > 1)
        {
            // The drag badge: how many files, where they start.
            const auto bars = owner.session.barsInRange(audioDrop.beat, audioDrop.beat + 1.0e-6);
            const auto label = juce::String(count) + juce::String::fromUTF8(" files · bar ") + juce::String(bars.empty() ? 1 : bars.front().number);
            g.setFont(style::font(10.0f));
            const int w = juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), label)) + 16;
            const auto chip = juce::Rectangle<float>(audioDrop.at.x + 14, audioDrop.at.y + 8, static_cast<float>(w), 20.0f);
            g.setColour(palette::field);
            g.fillRoundedRectangle(chip, 2.0f);
            g.setColour(palette::text);
            g.drawText(label, chip.toNearestInt(), juce::Justification::centred, false);
        }
    }
    // The pending import: each file waits at its place with a progress fill; the call-out hangs from the first.
    juce::Rectangle<float> pendingAnchor;
    void paintPendingImport(juce::Graphics& g)
    {
        const auto pending = owner.session.pendingImport();
        if (!pending || pending->relink) return;
        const int targetTrack = pending->track.isValid() ? [&] { for (int i = 0; i < owner.session.trackNames().size(); ++i)
                                                                   if (owner.session.trackIdentity(i) == pending->track) return i;
                                                               return -1; }() : -1;
        const int targetRow = targetTrack >= 0 ? rowOfTrack(targetTrack) : -1;
        for (const auto& item : pending->items)
        {
            const auto row = ghostRow(targetRow, targetRow >= 0 ? item.row : item.row - 1);
            if (!(targetRow >= 0 && item.row == 0)) paintGhostHeader(g, row);
            const auto colour = targetRow >= 0 && item.row == 0 ? owner.session.trackColour(pending->track) : defaultTrackColour;
            paintGhostPart(g, ghostPart(row, pending->startBeat, item.seconds), item.name, ImportProgressView::stageText(item), colour, item.progress);
        }
    }
    void layoutPendingImport()
    {
        const auto pending = owner.session.pendingImport();
        auto& importProgress = owner.importProgress;
        const bool show = pending && juce::Time::getMillisecondCounterHiRes() - pending->startedMs >= ImportProgressView::showAfterMs;
        if (!pending) { importProgress.setVisible(false); pendingAnchor = {}; return; }
        const int targetTrack = [&] { for (int i = 0; i < owner.session.trackNames().size(); ++i)
                                          if (owner.session.trackIdentity(i) == pending->track) return i;
                                      return -1; }();
        const int targetRow = pending->track.isValid() && targetTrack >= 0 ? rowOfTrack(targetTrack) : -1;
        const auto first = pending->items.empty() ? 0.0 : pending->items.front().seconds;
        pendingAnchor = pending->relink ? juce::Rectangle<float>(static_cast<float>(owner.viewport.getViewPositionX() + labelWidth + 40),
                                                                  static_cast<float>(bodyTop() + 8), 200, 1)
                                        : ghostPart(ghostRow(targetRow, 0), pending->startBeat, first);
        importProgress.show(*pending);
        // In the arrangement's coordinates, kept inside the visible timeline; the arrow follows the part.
        const auto anchor = owner.getLocalArea(this, pendingAnchor.toNearestInt());
        const auto visible = owner.getLocalArea(&owner.viewport, owner.viewport.getLocalBounds()).withTrimmedLeft(labelWidth);
        const int x = juce::jlimit(visible.getX() + 4, std::max(visible.getX() + 4, visible.getRight() - ImportProgressView::width - 8), anchor.getX() - 32);
        const int y = juce::jlimit(visible.getY(), std::max(visible.getY(), visible.getBottom() - importProgress.getHeight()), anchor.getBottom() + 2);
        importProgress.setTopLeftPosition(x, y);
        importProgress.arrowX = static_cast<float>(juce::jlimit(anchor.getX(), anchor.getRight(), anchor.getX() + 8) - x);
        if (show && !importProgress.isVisible()) { importProgress.setVisible(true); importProgress.toFront(false); }
    }
    std::vector<ProjectSession::PartSpec> paintPreview;
    std::vector<juce::ValueTree> eraseTargets;
    int paintTrack = 0;
    bool painting = false, erasing = false;
};

void Arrangement::paint(juce::Graphics& g) { g.fillAll(palette::background); }

Arrangement::Arrangement(ProjectSession& s) : session(s), timeline(std::make_unique<Timeline>(*this))
{
    chordWrites = std::make_unique<ChordWriter>(session, *this);
    chordWrites->onDone = [this](const juce::Result& result) { apply(result); };
    for (auto* button : { &selectButton, &drawButton, &paintButton, &eraseButton, &cutButton, &glueButton, &shapeButton })
    {
        // Icon-only tools: the active tool is a glyph colour, never a filled tile or underline.
        addAndMakeVisible(button);
        button->setClickingTogglesState(true);
        button->setRadioGroupId(2);
    }
    selectButton.setToggleState(true, juce::dontSendNotification);
    // D49: the Durata seed for inline Draw and Paint, the same values as the editor's.
    addChildComponent(noteLengthBox);
    noteLengthBox.setTitle("Inline note length");
    noteLengthBox.setTooltip("Length of new inline notes (shared with the MIDI editor)");
    noteLengthBox.addItemList({ "1/16", "1/8", "1/4", "1/2", "1 bar" }, 1);
    noteLengthBox.setSelectedId(3, juce::dontSendNotification);
    noteLengthBox.onChange = [this]
    {
        const double values[] { 0.25, 0.5, 1, 2, 4 };
        if (onNoteLength && noteLengthBox.getSelectedItemIndex() >= 0) onNoteLength(values[noteLengthBox.getSelectedItemIndex()]);
    };
    selectButton.onClick = [this] { setTool(Tool::select); };
    drawButton.onClick = [this] { setTool(Tool::draw); };
    paintButton.onClick = [this] { setTool(Tool::paint); };
    eraseButton.onClick = [this] { setTool(Tool::erase); };
    cutButton.onClick = [this] { setTool(Tool::cut); };
    glueButton.onClick = [this] { setTool(Tool::glue); };
    shapeButton.onClick = [this] { setTool(Tool::shape); };
    addAndMakeVisible(shapeMenu);
    shapeMenu.onCommand = [this](int id)
    {
        if (onCommand) onCommand(id);
        setTool(Tool::shape);
    };
    shapeMenu.shortcut = [this](int id) { return commandShortcut ? commandShortcut(id) : juce::String(); };
    // D61.3 review: the project grid, as the MIDI editor's tool row shows it (the owner wires the two boxes).
    addAndMakeVisible(gridBox);
    addAndMakeVisible(gridFeelBox);
    // As in the MIDI editor: the boxes are the snap grid, not the Shape period.
    addAndMakeVisible(snapLabel);
    snapLabel.setColour(juce::Label::textColourId, palette::secondary);
    snapLabel.setFont(style::font(12.0f));
    for (auto* button : { &fitWidthButton, &fitHeightButton })
    {
        addAndMakeVisible(button);
        button->setMouseClickGrabsKeyboardFocus(false);
    }
    fitWidthButton.onClick = [this] { fitWidth(); };
    fitHeightButton.onClick = [this] { fitHeight(); };
    addAndMakeVisible(gainLinesButton);
    gainLinesButton.setMouseClickGrabsKeyboardFocus(false);
    gainLinesButton.onClick = [this] { if (onCommand) onCommand(command::showGainLines); else setShowGainLines(!session.showGainLines()); };
    // D05 refinement: the waveform zoom glyph fills the scroll bars' corner; secondary at ×1, accent above.
    waveformZoomButton.setRestColour(palette::secondary);
    waveformZoomButton.setMouseClickGrabsKeyboardFocus(false);
    waveformZoomButton.setWantsKeyboardFocus(false);
    waveformZoomButton.onClick = [this] { showWaveformZoom(); };
    addAndMakeVisible(waveformZoomButton);
    scrollBars.setCorner(&waveformZoomButton);
    addAndMakeVisible(viewport);
    addChildComponent(importProgress); // D05: over the viewport, so the timeline's ghost rows never cover it
    importProgress.onCancel = [this] { if (onCancelImport) onCancelImport(); };
    viewport.onScroll = [this]
    {
        // D105: a scroll near the axis window's edge moves the window (layoutAxis does nothing otherwise).
        if (!layingAxis && timeline->getWidth() >= Timeline::axisWindow) layoutAxis(horizontalView());
        timeline->updateControls(false);
        timeline->repaint();
        updateFitButtons();
    };
    scrollBars.horizontalAxis = [this]
    { return std::pair<double, double>(std::max<double>(timeline->getWidth(), std::round(timeline->labelWidth + timeline->axisEnd * timeline->scale)), horizontalView()); };
    scrollBars.onHorizontalScroll = [this](double x) { layoutAxis(x); };
    viewport.onWheel = [this](const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
    {
        // D49: a plain wheel over an inline part scrolls its track's pitches instead of the rows.
        if (!e.mods.isAnyModifierKeyDown() && timeline->wheelInline(e.getEventRelativeTo(timeline.get()).position, wheel)) return true;
        return scrollBars.wheel(e, wheel);
    };
    viewport.setViewedComponent(timeline.get(), false);
    scrollBars.onZoom = [this](bool vertical, double steps, std::optional<juce::Point<int>> anchor)
    {
        if (vertical) zoomTracks(steps > 0, anchor ? std::optional<int>(anchor->y) : std::nullopt);
        else zoom(std::pow(1.25, steps), anchor ? std::optional<int>(anchor->x) : std::nullopt);
    };
    refresh();
}
Arrangement::~Arrangement() { viewport.setViewedComponent(nullptr, false); }
style::Icon Arrangement::currentToolIcon() const
{
    switch (tool)
    {
        case Tool::draw: return style::Icon::draw;
        case Tool::paint: return style::Icon::paint;
        case Tool::erase: return style::Icon::erase;
        case Tool::cut: return style::Icon::scissors;
        case Tool::glue: return style::Icon::glue;
        case Tool::shape: return style::Icon::shape;
        case Tool::select: break;
    }
    return style::Icon::select;
}
void Arrangement::setTool(Tool value)
{
    timeline->cancel();
    tool = value;
    // The pointer follows the tool immediately, even before the mouse moves again.
    timeline->setMouseCursor(style::toolCursor(currentToolIcon()));
    const bool selects = tool == Tool::select || tool == Tool::cut || tool == Tool::glue || tool == Tool::shape;
    timeline->lane.setTool(tool == Tool::erase ? TempoLane::Tool::erase : selects ? TempoLane::Tool::select : TempoLane::Tool::draw);
    timeline->markers.setTool(tool == Tool::erase ? MarkerLanes::Tool::erase : selects ? MarkerLanes::Tool::select : MarkerLanes::Tool::draw);
    timeline->lane.setToolCursor(style::toolCursor(currentToolIcon()));
    timeline->markers.setToolCursor(style::toolCursor(currentToolIcon()));
    timeline->chords.setTool(tool == Tool::erase ? ChordLane::Tool::erase : selects ? ChordLane::Tool::select : ChordLane::Tool::draw);
    timeline->chords.setToolCursor(style::toolCursor(currentToolIcon()));
    timeline->transposition.setTool(tool == Tool::erase ? TransposeLane::Tool::erase : selects ? TransposeLane::Tool::select : TransposeLane::Tool::draw);
    timeline->transposition.setToolCursor(style::toolCursor(currentToolIcon()));
    timeline->blocks.setToolCursor(style::toolCursor(currentToolIcon()));
    selectButton.setToggleState(tool == Tool::select, juce::dontSendNotification);
    drawButton.setToggleState(tool == Tool::draw, juce::dontSendNotification);
    paintButton.setToggleState(tool == Tool::paint, juce::dontSendNotification);
    eraseButton.setToggleState(tool == Tool::erase, juce::dontSendNotification);
    cutButton.setToggleState(tool == Tool::cut, juce::dontSendNotification);
    glueButton.setToggleState(tool == Tool::glue, juce::dontSendNotification);
    shapeButton.setToggleState(tool == Tool::shape, juce::dontSendNotification);
    if (tool == Tool::select || tool == Tool::draw) timeline->partKeyboardTarget = true;
    timeline->repaint();
}
void Arrangement::cutParts(std::vector<juce::ValueTree> parts, std::vector<double> beats)
{
    if (parts.empty() || beats.empty()) return;
    if (!session.splitCrossesNotes(parts, beats))
    {
        apply(session.splitParts(parts, beats, true));
        return;
    }
    juce::Component::SafePointer<Arrangement> safe(this);
    cutConfirmation = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Notes cross the cut")
        .withMessage("Cut the crossing notes at the line, or keep each one whole in the part where it starts?")
        .withAssociatedComponent(this).withButton("Split notes", 1).withButton("Keep notes whole", 2).withButton("Cancel", 0),
        [safe, parts = std::move(parts), beats = std::move(beats)](int result)
        { if (safe && result != 0) safe->apply(safe->session.splitParts(parts, beats, result == 1)); });
}
void Arrangement::splitAtPlayhead()
{
    auto targets = session.selectedArrangementParts();
    if (targets.empty())
        for (const auto& part : session.parts())
            if (part.track == session.selectedTrackIndex()) targets.push_back(part.identity);
    cutParts(targets, { session.positionInBeats() });
}
void Arrangement::addTrackNow() { apply(session.addTrack()); }
void Arrangement::addPartNow()
{
    const auto track = session.selectedTrackIndex();
    double end = 0;
    for (const auto& part : session.parts()) if (part.track == track) end = std::max(end, part.start + part.length);
    timeline->partKeyboardTarget = true;
    apply(session.addPart(track, end));
}
int Arrangement::trackColumnWidth() const { return timeline->labelWidth; }
void Arrangement::setTrackColumnWidth(int width)
{
    // The column stops growing so that at least the documented minimum header width stays as
    // musical canvas. D25's inspector column is outside this viewport, so the remainder is the
    // design's minimum canvas, not a copy of the old window geometry.
    const int canvasFloor = style::metrics::minimumHeaderWidth;
    const int value = std::clamp(width, 130, std::max(130, std::min(600, viewport.getMaximumVisibleWidth() - canvasFloor)));
    const int delta = value - timeline->labelWidth;
    timeline->labelWidth = value;
    timeline->setSize(std::max(viewport.getMaximumVisibleWidth(), timeline->getWidth() + delta), timeline->getHeight());
    timeline->updateControls();
    timeline->repaint();
}
void Arrangement::updateTrackControls() { timeline->updateControls(); }
void Arrangement::focusTrackSearch() { timeline->search.grabKeyboardFocus(); }
bool Arrangement::trackSearchFocused() const { return timeline->search.hasKeyboardFocus(true); }
juce::String Arrangement::trackSearchText() const { return timeline->search.getText(); }
void Arrangement::setTrackSearchText(const juce::String& text)
{
    // JUCE posts the field's change message; the filter follows at once.
    timeline->search.setSearchText(text);
    timeline->applySearch();
}
void Arrangement::showAddTrackMenu()
{
    // D101: the Tracks menu's creation commands, in its order, with their live bindings.
    auto menu = trackCreationMenu::build(commandShortcut, false);
    auto& anchor = timeline->addButton;
    menu.showMenuAsync(menuAnchor::options(menuAnchor::onScreen(anchor) ? &anchor : nullptr),
        [safe = juce::Component::SafePointer<Arrangement>(this)](int id)
        {
            if (safe == nullptr || id == 0) return;
            // A new track always shows: an active search would hide it. The timeline takes focus so the
            // creation command (unavailable while a text field has focus) runs.
            safe->setTrackSearchText({});
            safe->focusTimeline();
            if (safe->onCommand) safe->onCommand(id);
        });
}
void Arrangement::updateCommandHints()
{
    timeline->updateControls();
    {
        const auto find = commandShortcut ? commandShortcut(command::findTrack) : juce::String();
        timeline->search.setTextToShowWhenEmpty("Find track", palette::secondary);
        timeline->search.setShortcutHint(find);
        timeline->addButton.setTooltip(withShortcut("Add track", commandShortcut ? commandShortcut(command::showAddTrackMenu) : juce::String(), "  ("));
    }
    if (!commandShortcut) return;
    const auto hint = [this](juce::Button& button, int id)
    { button.setTooltip(withShortcut(button.getTitle(), commandShortcut(id), "  (")); };
    hint(selectButton, command::arrangementSelect); hint(drawButton, command::arrangementDraw);
    hint(paintButton, command::arrangementPaint); hint(eraseButton, command::arrangementErase); hint(cutButton, command::arrangementCut);
    hint(glueButton, command::arrangementGlue);
    hint(shapeButton, command::arrangementShape);
    hint(fitWidthButton, command::fitArrangementWidth); hint(fitHeightButton, command::fitArrangementHeight);
    hint(gainLinesButton, command::showGainLines);
    updateWaveformZoomButton();
}
void Arrangement::updateWaveformZoomButton()
{
    const auto factor = session.waveformZoom();
    waveformZoomButton.setToggleState(factor > ProjectSession::minWaveformZoom, juce::dontSendNotification);
    waveformZoomButton.setTooltip(withShortcut("Waveform zoom " + WaveformZoomView::text(factor),
                                               commandShortcut ? commandShortcut(command::waveformZoom) : juce::String(), "  ("));
}
void Arrangement::setWaveformZoom(double factor)
{
    session.setWaveformZoom(factor);
    updateWaveformZoomButton();
    if (auto* view = waveformZoomView(); view != nullptr && std::abs(view->factor() - session.waveformZoom()) > 1.0e-9)
        view->setFactor(session.waveformZoom());
    timeline->repaint();
}
WaveformZoomView* Arrangement::waveformZoomView() const
{
    return waveformZoomBox != nullptr ? dynamic_cast<WaveformZoomView*>(waveformZoomBox->getChildComponent(0)) : nullptr;
}
void Arrangement::showWaveformZoom()
{
    if (waveformZoomBox != nullptr) { waveformZoomBox->dismiss(); return; }
    auto view = std::make_unique<WaveformZoomView>(session.waveformZoom());
    juce::Component::SafePointer<Arrangement> safe(this);
    view->onChange = [safe](double factor) { if (safe) safe->setWaveformZoom(factor); };
    auto& box = juce::CallOutBox::launchAsynchronously(std::move(view), waveformZoomButton.getScreenBounds(), nullptr);
    box.setLookAndFeel(&getLookAndFeel());
    waveformZoomBox = &box;
}
juce::String Arrangement::audioPartTooltip(const juce::ValueTree& identity) const
{
    const auto view = session.audioPart(identity);
    if (!view || view->missing) return {};
    const auto name = session.partName(identity);
    auto text = name;
    if (view->reversed) text << juce::String::fromUTF8(" · Reversed");
    if (std::abs(view->stretch - 1.0) > 1.0e-6) text << juce::String::fromUTF8(" · Stretch ") << juce::roundToInt(view->stretch * 100.0) << " %";
    // D75: a mode other than Polyphonic, as the name row shows it, and what it does.
    if (view->originalSeconds > 0 && view->araPlugin.isEmpty() && view->stretchMode != stretch::Mode::polyphonic)
        text << juce::String::fromUTF8(" · ") << stretch::nameOf(view->stretchMode) << (view->stretchModeOwn ? "" : " (Auto)")
             << juce::String::fromUTF8(" — ") << stretch::engineOf(view->stretchMode);
    if (std::abs(view->gainDb) >= 0.05) text << juce::String::fromUTF8(" · Gain ") << Timeline::gainText(view->gainDb);
    // D87: "… · ARA: Melodyne", or "… · ARA: VocAlign Ultra is not installed · Plays the original audio".
    if (view->araPlugin.isNotEmpty())
    {
        text << juce::String::fromUTF8(" · ARA: ") << view->araPlugin;
        if (view->araProblem.isNotEmpty()) text << " " << view->araProblem << juce::String::fromUTF8(" · Plays the original audio");
    }
    if (view->araRenderedFrom.isNotEmpty()) text << juce::String::fromUTF8(" · ARA: ") << view->araRenderedFrom << ", rendered";
    return text == name ? juce::String() : text;
}
AudioProcessView* Arrangement::audioProcessView() const
{
    return processBox != nullptr ? dynamic_cast<AudioProcessView*>(processBox->getChildComponent(0)) : nullptr;
}
void Arrangement::launchAudioProcess(std::unique_ptr<juce::Component> view, const std::vector<std::pair<juce::ValueTree, audioAnalysis::Region>>& regions)
{
    // Hung from the part that starts first; one scrolled out of view leaves the call-out over the timeline.
    std::optional<PartInfo> anchor;
    for (const auto& part : session.parts())
        for (const auto& entry : regions)
            if (part.identity == entry.first && (!anchor || part.start < anchor->start)) anchor = part;
    auto area = timeline->getScreenBounds().withSizeKeepingCentre(1, 1);
    if (anchor)
    {
        const auto local = timeline->bounds(*anchor).toNearestInt().getIntersection(timeline->getLocalBounds());
        if (!local.isEmpty()) area = timeline->localAreaToGlobal(local.withWidth(std::min(local.getWidth(), 120)));
    }
    auto& box = juce::CallOutBox::launchAsynchronously(std::move(view), area, nullptr);
    box.setLookAndFeel(&getLookAndFeel());
    processBox = &box;
}
void Arrangement::setShowGainLines(bool shown)
{
    session.setShowGainLines(shown);
    gainLinesButton.setToggleState(shown, juce::dontSendNotification);
    timeline->repaint();
}
void Arrangement::showPartGain()
{
    if (processBox != nullptr) return;
    std::vector<PartGainView::Part> parts;
    std::optional<PartInfo> anchor;
    const auto selection = session.selectedArrangementParts();
    for (const auto& part : session.parts())
    {
        if (std::find(selection.begin(), selection.end(), part.identity) == selection.end()) continue;
        if (!part.audio || !session.canEditGainCurve(part.identity) || session.isAudioTakePart(part.identity)) continue;
        parts.push_back({ part.identity, part.name, session.partGainDb(part.identity) });
        if (!anchor || part.start < anchor->start) anchor = part;
    }
    if (parts.empty()) return;
    // The anchor part's gain is the one the slider shows.
    std::stable_partition(parts.begin(), parts.end(), [&anchor](const auto& p) { return p.identity == anchor->identity; });
    auto view = std::make_unique<PartGainView>(std::move(parts));
    juce::Component::SafePointer<Arrangement> safe(this);
    view->onChange = [safe](std::vector<std::pair<juce::ValueTree, double>> gains, bool continuing)
    {
        if (!safe) return;
        const auto result = safe->session.changeAudioPartGains(gains, continuing);
        if (result.failed() && safe->onError) safe->onError(result.getErrorMessage());
        safe->timeline->repaint();
        if (safe->onChanged) safe->onChanged();
    };
    auto area = timeline->getScreenBounds().withSizeKeepingCentre(1, 1);
    const auto local = timeline->bounds(*anchor).toNearestInt().getIntersection(timeline->getLocalBounds());
    if (!local.isEmpty()) area = timeline->localAreaToGlobal(local.withWidth(std::min(local.getWidth(), 120)));
    auto& box = juce::CallOutBox::launchAsynchronously(std::move(view), area, nullptr);
    box.setLookAndFeel(&getLookAndFeel());
    processBox = &box;
}
void Arrangement::showNormalise()
{
    if (processBox != nullptr) return;
    const auto regions = session.audioAnalysisRegions(session.selectedArrangementParts());
    if (regions.empty()) return;
    std::vector<juce::String> names;
    for (const auto& entry : regions) names.push_back(session.partName(entry.first));
    auto view = std::make_unique<NormaliseView>(regions, names, audioAnalysis::loadNormalise(session.applicationSettings()));
    juce::Component::SafePointer<Arrangement> safe(this);
    view->onSettings = [safe](const audioAnalysis::NormaliseSettings& s) { if (safe) audioAnalysis::save(safe->session.applicationSettings(), s); };
    view->onApply = [safe](std::vector<std::pair<juce::ValueTree, double>> gains)
    {
        if (!safe) return;
        const auto result = safe->session.setAudioPartGains(gains);
        if (result.failed() && safe->onError) safe->onError(result.getErrorMessage());
        safe->refresh();
        if (safe->onChanged) safe->onChanged();
    };
    launchAudioProcess(std::move(view), regions);
}
void Arrangement::showStripSilence()
{
    if (processBox != nullptr) return;
    const auto regions = session.audioAnalysisRegions(session.selectedArrangementParts());
    if (regions.empty()) return;
    std::vector<juce::String> names;
    for (const auto& entry : regions) names.push_back(session.partName(entry.first));
    auto view = std::make_unique<StripSilenceView>(regions, names, audioAnalysis::loadStrip(session.applicationSettings()));
    juce::Component::SafePointer<Arrangement> safe(this);
    view->onSettings = [safe](const audioAnalysis::StripSettings& s) { if (safe) audioAnalysis::save(safe->session.applicationSettings(), s); };
    view->onPreview = [safe](std::optional<std::pair<std::vector<ProjectSession::StripPlan>, double>> preview)
    {
        if (!safe) return;
        if (!preview) safe->stripPreview.reset();
        else
        {
            StripPreview next;
            next.thresholdDb = preview->second;
            for (auto& plan : preview->first) next.parts.emplace_back(plan.part, plan.kept);
            safe->stripPreview = std::move(next);
        }
        safe->timeline->repaint();
    };
    view->onApply = [safe](std::vector<ProjectSession::StripPlan> plans, double fadeIn, double fadeOut)
    {
        if (!safe) return;
        safe->stripPreview.reset();
        const auto result = safe->session.stripSilence(plans, fadeIn, fadeOut);
        if (result.failed() && safe->onError) safe->onError(result.getErrorMessage());
        safe->refresh();
        if (safe->onChanged) safe->onChanged();
    };
    launchAudioProcess(std::move(view), regions);
}
bool Arrangement::fitActive(int id) const
{
    const auto width = id == command::fitArrangementWidth;
    const auto& fits = session.arrangementFits();
    const auto& after = width ? fits.afterWidth : fits.afterHeight;
    if (!after.active) return false;
    std::vector<juce::String> tracks;
    for (const auto& entry : after.heights) tracks.push_back(entry.first);
    auto now = fitState(width, tracks);
    now.active = true;
    return now == after;
}
void Arrangement::updateFitButtons()
{
    fitWidthButton.setToggleState(fitActive(command::fitArrangementWidth), juce::dontSendNotification);
    fitHeightButton.setToggleState(fitActive(command::fitArrangementHeight), juce::dontSendNotification);
}
bool Arrangement::editVelocity() { return timeline->editSelectedVelocity(); }
bool Arrangement::noteKeysTarget() const { return timeline->partKeyboardTarget && timeline->noteKeyboardTarget; }
void Arrangement::toggleInlineEditing(bool velocityLane)
{
    auto targets = session.selectedTrackIdentities();
    std::erase_if(targets, [this, velocityLane](const auto& track)
                  { return velocityLane ? !session.inlineEditing(track) : !session.canAcceptMidiParts(track); });
    if (targets.empty()) return;
    const auto on = [this, velocityLane](const auto& track)
    { return velocityLane ? session.inlineVelocityLane(track) : session.inlineEditing(track); };
    const bool enable = !std::all_of(targets.begin(), targets.end(), on);
    if (velocityLane) session.setInlineVelocityLane(targets, enable);
    else session.setInlineEditing(targets, enable);
    timeline->cancel();
    if (onChanged) onChanged();
}
bool Arrangement::partKeysTarget() const { return timeline->partKeyboardTarget; }
void Arrangement::focusTimeline() { if (timeline->isShowing()) timeline->grabKeyboardFocus(); }
bool Arrangement::tempoKeysTarget() const { return timeline->lane.hasKeyboardFocus(false); }
bool Arrangement::tempoHasSelection() const { return timeline->lane.hasSelection(); }
void Arrangement::focusTempo() { if (timeline->lane.isShowing()) timeline->lane.grabKeyboardFocus(); }
bool Arrangement::markerKeysTarget() const { return timeline->markers.hasKeyboardFocus(false); }
bool Arrangement::markerHasSelection() const { return !timeline->markers.selectedMarkers().empty(); }
std::vector<int> Arrangement::selectedMarkers() const { return timeline->markers.selectedMarkers(); }
void Arrangement::selectMarkers(std::vector<int> ids) { timeline->markers.select(std::move(ids)); }
bool Arrangement::chordKeysTarget() const { return timeline->chords.hasKeyboardFocus(false); }
bool Arrangement::chordHasSelection() const { return !timeline->chords.selectedChords().empty(); }
bool Arrangement::chordCanPaste() const { return timeline->chords.canPaste(); }
ChordLane& Arrangement::chordLane() const { return timeline->chords; }
bool Arrangement::transposeKeysTarget() const { return timeline->transposition.hasKeyboardFocus(false); }
bool Arrangement::transposeHasSelection() const { return !timeline->transposition.selectedEvents().empty(); }
TransposeLane& Arrangement::transposeLane() const { return timeline->transposition; }
void Arrangement::writeChords(const juce::ValueTree& track, std::vector<chord::Event> events, const juce::ValueTree& part, bool dialog)
{
    if (dialog) chordWrites->open(track, std::move(events));
    else chordWrites->write(track, std::move(events), part);
}
std::vector<int> Arrangement::takeLaneRows() const
{
    std::vector<int> result;
    for (int r = 0; r < static_cast<int>(timeline->rows.size()); ++r)
        if (timeline->rows[static_cast<size_t>(r)].takeLane()) result.push_back(r);
    return result;
}
juce::Button* Arrangement::takesChip(const juce::ValueTree& track) const
{
    for (auto& c : timeline->controls) if (c->target == track) return &c->takesToggle;
    return nullptr;
}
juce::Button* Arrangement::takeLaneHeader(const juce::ValueTree& track, int take) const
{
    const auto it = timeline->takeHeaders.find(Timeline::laneID(track, "take:" + juce::String(take)));
    return it == timeline->takeHeaders.end() ? nullptr : it->second.get();
}
juce::Point<float> Arrangement::takeLanePoint(int row, double beat) const
{
    return { static_cast<float>(timeline->xOfBeatExact(beat)), static_cast<float>(timeline->top(row) + 20) };
}
juce::Point<float> Arrangement::takeLaneSeam(int row, double beat) const
{
    return { static_cast<float>(timeline->xOfBeatExact(beat)), static_cast<float>(timeline->top(row) + timeline->height(row)) };
}
void Arrangement::takeLaneHeaderAction(const juce::ValueTree& track, int take, bool rename) const
{
    const auto found = timeline->takeHeaders.find(timeline->laneID(track, "take:" + juce::String(take)));
    if (found == timeline->takeHeaders.end()) return;
    if (auto& header = *found->second; rename) { if (header.onRename) header.onRename(); }
    else if (header.onUse) header.onUse();
}
juce::TextEditor* Arrangement::nameField() const { return timeline->nameEditor.isVisible() ? &timeline->nameEditor : nullptr; }
std::optional<std::pair<juce::ValueTree, int>> Arrangement::focusedTakeLane() const
{
    if (timeline == nullptr || timeline->focusedTakeIndex < 0 || !timeline->focusedTakeTrack.isValid()) return std::nullopt;
    if (session.trackTakeCount(timeline->focusedTakeTrack) <= timeline->focusedTakeIndex) return std::nullopt;
    return std::pair { timeline->focusedTakeTrack, timeline->focusedTakeIndex };
}
std::optional<std::pair<juce::ValueTree, double>> Arrangement::focusedCompCut() const
{
    if (timeline == nullptr || !timeline->focusedCut) return std::nullopt;
    const auto& [part, beat] = *timeline->focusedCut;
    for (const auto& cut : session.compCrossfades(part))
        if (std::abs(cut.beat - beat) < 1.0e-6) return timeline->focusedCut;
    return std::nullopt;
}
void Arrangement::editTake(const juce::ValueTree& part, int take)
{
    const auto result = session.editTake(part, take);
    apply(result);
    if (result.failed()) return;
    refresh();
    if (onOpenEditor) onOpenEditor();
}
void Arrangement::showTakeLaneMenu(juce::Point<int> position)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&getLookAndFeel());
    const auto add = [&](int id, const juce::String& label, bool danger = false)
    {
        juce::PopupMenu::Item item(label);
        item.itemID = id;
        item.isEnabled = !session.isRecording();
        if (danger) item.colour = palette::danger;
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
        menu.addItem(std::move(item));
    };
    // D76 board "Gestures, menus and states" D: an audio lane adds Solo take and Reset take gain, and has no editor.
    bool audio = false;
    if (const auto lane = focusedTakeLane())
        for (const auto& part : session.partsWithTake(lane->first, lane->second)) audio |= session.isAudioTakePart(part);
    add(command::takeUseWhole, "Use whole take");
    if (audio)
    {
        juce::PopupMenu::Item solo("Solo take");
        solo.itemID = command::takeSolo;
        if (const auto lane = focusedTakeLane()) solo.isTicked = session.soloTake(lane->first) == lane->second;
        if (commandShortcut) solo.shortcutKeyDescription = commandShortcut(command::takeSolo);
        menu.addItem(std::move(solo));
        const auto lane = focusedTakeLane();
        juce::PopupMenu::Item reset("Reset take gain");
        reset.itemID = command::takeResetGain;
        reset.isEnabled = lane && std::abs(session.takeGain(lane->first, lane->second)) > 1.0e-9 && !session.isRecording();
        if (commandShortcut) reset.shortcutKeyDescription = commandShortcut(command::takeResetGain);
        menu.addItem(std::move(reset));
        menu.addSeparator();
    }
    add(command::takeRename, juce::String::fromUTF8("Rename\xe2\x80\xa6"));
    if (!audio) add(command::takeEdit, "Edit in editor");
    add(command::takeToNewTrack, "Take to new track");
    menu.addSeparator();
    add(command::takeDelete, "Delete take", true);
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ position.x, position.y, 1, 1 }),
                       [safe](int id) { if (safe && id != 0) safe->performCommand(id); });
}
void Arrangement::performCommand(int id)
{
    timeline->endStatePaint();
    // D61: a lane pressed last takes the track height presets and steps, exactly like a track.
    if (id >= command::trackMicro && id <= command::trackHeightDecrease && timeline->laneKeyboardTarget)
        if (const auto lane = focusedAutomationLane())
        {
            int height = session.automationLaneDefault;
            for (const auto& open : session.automationLanes(lane->first)) if (open.key == lane->second) height = open.height;
            const int value = id >= command::trackMicro && id <= command::trackJumbo
                ? trackHeight::presets[static_cast<size_t>(id - command::trackMicro)]
                : std::clamp(height + (id == command::trackHeightIncrease ? trackHeight::step : -trackHeight::step),
                             trackHeight::minimum, trackHeight::maximum);
            apply(session.setAutomationLaneHeight(lane->first, lane->second, value));
            refresh();
            return;
        }
    // D66 addition: and so does a take lane pressed last.
    if (id >= command::trackMicro && id <= command::trackHeightDecrease)
        if (const auto lane = focusedTakeLane())
        {
            const int height = session.takeLaneHeight(lane->first, lane->second);
            const int value = id >= command::trackMicro && id <= command::trackJumbo
                ? trackHeight::presets[static_cast<size_t>(id - command::trackMicro)]
                : std::clamp(height + (id == command::trackHeightIncrease ? trackHeight::step : -trackHeight::step),
                             trackHeight::minimum, trackHeight::maximum);
            timeline->cancel();
            apply(session.setTakeLaneHeight(lane->first, lane->second, value));
            refresh();
            return;
        }
    if (id >= command::trackMicro && id <= command::trackHeightDecrease)
    {
        timeline->cancel();
        applyHeightCommand(id, session.selectedTrackIdentity());
        return;
    }
    if (id == command::takeRename || id == command::takeEdit)
    {
        const auto lane = focusedTakeLane();
        if (!lane) { if (onError) onError("Press a take lane first."); return; }
        if (id == command::takeRename) { timeline->beginTakeRename(lane->first, lane->second); return; }
        // The part pressed on the lane, else the selected part holding the take, else the first one.
        const auto holders = session.partsWithTake(lane->first, lane->second);
        auto target = holders.empty() ? juce::ValueTree() : holders.front();
        if (std::find(holders.begin(), holders.end(), session.selectedPart()) != holders.end()) target = session.selectedPart();
        if (std::find(holders.begin(), holders.end(), timeline->focusedTakePart) != holders.end()) target = timeline->focusedTakePart;
        if (target.isValid()) editTake(target, lane->second);
        return;
    }
    // D66: the take commands act on the take lane pressed last (Flatten on the selected parts with takes, else
    // on that lane's track); Show take lanes on the selected track.
    if (id == command::takeLanes)
    {
        const auto track = session.selectedTrackIdentity();
        session.setTakeLanesShown(track, !session.takeLanesShown(track));
        refresh();
        if (onChanged) onChanged();
        return;
    }
    // D76: Solo take and Reset take gain on the take lane pressed last.
    if (id == command::takeSolo || id == command::takeResetGain)
    {
        const auto lane = focusedTakeLane();
        if (!lane) { if (onError) onError("Press a take lane first."); return; }
        if (id == command::takeSolo)
            apply(session.setSoloTake(lane->first, session.soloTake(lane->first) == lane->second ? std::nullopt : std::optional<int>(lane->second)));
        else apply(session.setTakeGain(lane->first, lane->second, 0));
        refresh();
        if (onChanged) onChanged();
        return;
    }
    if (id == command::takeUseWhole || id == command::takeDelete || id == command::takeToNewTrack || id == command::takeFlatten)
    {
        const auto lane = focusedTakeLane();
        if (id == command::takeFlatten)
        {
            std::vector<juce::ValueTree> targets;
            for (const auto& part : session.selectedParts()) if (session.partTakeCount(part) >= 2) targets.push_back(part);
            if (targets.empty() && lane) for (const auto& part : session.partsWithTake(lane->first, 1)) targets.push_back(part);
            apply(session.flattenComp(targets));
        }
        else if (!lane) { if (onError) onError("Press a take lane first."); return; }
        else
        {
            const auto parts = session.partsWithTake(lane->first, lane->second);
            apply(id == command::takeUseWhole ? session.useWholeTake(parts, lane->second)
                  : id == command::takeDelete ? session.deleteTake(parts, lane->second)
                                              : session.takeToNewTrack(parts, lane->second));
            if (id == command::takeDelete) timeline->focusedTakeIndex = -1;
        }
        refresh();
        if (onChanged) onChanged();
        return;
    }
    switch (id)
    {
        case command::trackMute: timeline->toggleState(session.selectedTrackIdentity(), false); break;
        case command::trackSolo: timeline->toggleState(session.selectedTrackIdentity(), true); break;
        case command::chooseTrackColour: chooseTrackColour(session.selectedTrackIdentity()); break;
        case command::resetTrackColour: apply(session.resetTrackColour(session.selectedTrackIdentity())); break;
        case command::addTrack: addTrackNow(); break;
        case command::addAudioTrack: apply(session.addAudioTrack()); break;
        case command::addPart: addPartNow(); break;
        case command::renameTrack: renameTrack(session.selectedTrackIdentity()); break;
        case command::renamePart: renamePart(session.activeArrangementPart()); break;
        case command::arrangementSelect: setTool(Tool::select); break;
        case command::arrangementDraw: setTool(Tool::draw); break;
        case command::arrangementPaint: setTool(Tool::paint); break;
        case command::arrangementErase: setTool(Tool::erase); break;
        case command::arrangementCut: setTool(Tool::cut); break;
        case command::arrangementGlue: setTool(Tool::glue); break;
        case command::arrangementShape: setTool(Tool::shape); break;
        case command::insertTempoPoint: timeline->lane.insertAtPlayhead(); break;
        case command::editTempoPoint: timeline->lane.editSelected(); break;
        case command::tempoPointRamp: timeline->lane.toggleRamp(); break;
        case command::collapseTempoTrack: timeline->lane.toggleCollapsed(); break;
        case command::addMarkerAtPlayhead: timeline->markers.addAtPlayhead(); break;
        case command::addMarkerTrack: timeline->markers.addLane(); break;
        case command::renameMarker: timeline->markers.renameSelected(); break;
        case command::toggleMarkerLock: timeline->markers.toggleLockSelected(); break;
        case command::setLoopToMarkerRange: timeline->markers.loopSelected(); break;
        case command::chooseMarkerTrackColour: timeline->markers.chooseLaneColour(); break;
        case command::resetMarkerTrackColour: timeline->markers.resetLaneColour(); break;
        case command::moveMarkerTrackUp: timeline->markers.moveLane(-1); break;
        case command::moveMarkerTrackDown: timeline->markers.moveLane(1); break;
        case command::chooseMarkerColour: timeline->markers.chooseMarkerColour(); break;
        case command::resetMarkerColour: timeline->markers.resetMarkerColour(); break;
        case command::addChordAtPlayhead: timeline->chords.addAtPlayhead(); break;
        case command::editChord: timeline->chords.editSelected(); break;
        case command::deleteChord: timeline->chords.deleteSelection(); break;
        case command::addScaleChangeAtPlayhead: timeline->chords.addScaleChangeAtPlayhead(); break;
        case command::toggleChordLaneArm: timeline->chords.toggleArm(); break;
        case command::collapseChordLane: timeline->chords.toggleCollapsed(); break;
        case command::showChordTrack: timeline->chords.toggleShown(); break;
        case command::writeChordsToTrack: writeChords(session.selectedTrackIdentity(), timeline->chords.chordsToWrite(), {}, true); break;
        case command::lockChordInversion: timeline->chords.toggleLockSelected(); break;
        case command::playChordsViaSelectedTrack:
            if (const auto track = session.selectedTrackIdentity(); track.isValid()) timeline->chords.setPlayVia(track);
            else if (onError) onError("Select an instrument track first.");
            break;
        case command::stopChordPlayback: timeline->chords.setPlayVia({}); break;
        case command::showTransposeTrack: timeline->transposition.toggleShown(); break;
        case command::collapseTransposeLane: timeline->transposition.toggleCollapsed(); break;
        case command::addTranspositionAtPlayhead: timeline->transposition.addAtPlayhead(); break;
        case command::editTransposition: timeline->transposition.editSelected(); break;
        case command::transpositionUp: timeline->transposition.nudge(1); break;
        case command::transpositionDown: timeline->transposition.nudge(-1); break;
        case command::deleteTransposition: timeline->transposition.deleteSelection(); break;
        case command::deleteSelection:
            // D77: selected gain points go before the parts that hold them.
            if (timeline->gainPointsSelected())
            {
                apply(timeline->automationEditor.deleteSelection(session, "Delete gain points"));
                refresh();
                break;
            }
            if (tempoKeysTarget()) { timeline->lane.deleteSelection(); break; }
            if (markerKeysTarget()) { timeline->markers.deleteSelection(); break; }
            if (chordKeysTarget()) { timeline->chords.deleteSelection(); break; }
            if (transposeKeysTarget()) { timeline->transposition.deleteSelection(); break; }
            if (!timeline->partKeyboardTarget) { confirmDeleteTracks(session.selectedTrackIdentities()); break; }
            performPartAction(4, session.activeArrangementPart(), {}, 0); break;
        case command::copy:
            if (chordKeysTarget()) { timeline->chords.copySelection(false); break; }
            if (transposeKeysTarget()) { timeline->transposition.copySelection(false); break; }
            if (hasAutomationSelection()) { automationClipboard(id); break; }
            performPartAction(1, session.activeArrangementPart(), {}, 0); break;
        case command::cutSelection:
            if (chordKeysTarget()) { timeline->chords.copySelection(true); break; }
            if (transposeKeysTarget()) { timeline->transposition.copySelection(true); break; }
            automationClipboard(id); break;
        case command::openPart: performPartAction(2, session.selectedPart(), {}, 0); break;
        case command::duplicate:
            if (chordKeysTarget()) { timeline->chords.duplicateSelection(); break; }
            if (transposeKeysTarget()) { timeline->transposition.duplicateSelection(); break; }
            if (hasAutomationSelection()) { automationClipboard(id); break; }
            performPartAction(3, session.activeArrangementPart(), {}, 0); break;
        case command::paste:
            if (chordKeysTarget()) { timeline->chords.pasteAtPlayhead(); break; }
            if (transposeKeysTarget() && timeline->transposition.canPaste()) { timeline->transposition.pasteAtPlayhead(); break; }
            if (canPasteAutomation()) { automationClipboard(id); break; }
            performPartAction(5, {}, session.selectedTrackIdentity(), session.positionInBeats());
            timeline->partKeyboardTarget = true;
            break;
        case command::pinToTop: togglePinTop(); break;
        case command::hideSelectedTracks: apply(session.setTracksHidden(session.selectedTrackIdentities(), true)); break;
        case command::showAllTracks:
        {
            std::vector<juce::ValueTree> all;
            for (int i = 0; i < session.trackNames().size(); ++i) all.push_back(session.trackIdentity(i));
            apply(session.setTracksHidden(all, false));
            break;
        }
        case command::trackVisibility: showVisibilityMenu(); break;
        case command::showArrangementTrack:
            session.setArrangementTrackShown(!session.arrangementTrackShown());
            if (onChanged) onChanged();
            break;
        case command::addArrangementBlock:
        {
            // A new block follows the last one (bar 1 on an empty lane), four bars long.
            const auto blocks = session.arrangementBlocks();
            const auto at = blocks.empty() ? 0.0 : blocks.back().end;
            int created = 0;
            const auto result = session.addArrangementBlock(at, at + arrangementBlockLength(session, at),
                                                            "Block " + juce::String(session.arrangementBlocks().size() + 1), &created);
            if (result.wasOk()) timeline->blocks.select(created);
            apply(result);
            break;
        }
        case command::toggleArrangementWeld: apply(session.setArrangementWelded(!session.arrangementWelded())); break;
        case command::renameArrangementBlock: timeline->blocks.renameSelected(); break;
        case command::duplicateArrangementBlock: apply(session.duplicateArrangementBlock(selectedArrangementBlock())); break;
        case command::deleteArrangementBlock: apply(session.deleteArrangementBlock(selectedArrangementBlock())); break;
        case command::insertArrangementBlock:
        {
            const auto at = session.positionInBeats();
            apply(session.insertArrangementBlock(at, arrangementBlockLength(session, at),
                                                 "Block " + juce::String(session.arrangementBlocks().size() + 1)));
            break;
        }
        case command::appendBlockToPlaylist:
        {
            auto list = session.playlist();
            list.push_back(selectedArrangementBlock());
            apply(session.setPlaylist(list));
            break;
        }
        case command::clearPlaylist: apply(session.setPlaylist({})); break;
        case command::togglePlaylistPlayback:
            if (session.playlistPlayback()) session.stopPlaylist();
            else apply(session.startPlaylist());
            if (onChanged) onChanged();
            break;
        case command::flattenPlaylist:
        {
            juce::Component::SafePointer<Arrangement> safe(this);
            folderConfirmation = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Flatten playlist?")
                .withMessage("The song is rewritten in playlist order, with each block's parts repeated as listed, and the "
                             "arrangement blocks are removed. Parts between blocks inside the arranged region are removed and "
                             "later parts follow the new end. Tempo, meter and markers stay. One undo restores everything.")
                .withAssociatedComponent(this).withButton("Cancel", 0).withButton("Flatten", 1),
                [safe](int result)
                {
                    if (!safe || result != 1) return;
                    const auto entries = safe->session.playlist().size();
                    const auto flattened = safe->session.flattenPlaylist();
                    safe->apply(flattened);
                    if (flattened.wasOk() && safe->onReadout)
                        safe->onReadout("Flattened " + juce::String(entries) + " playlist entries into the timeline; the blocks were removed.");
                });
            break;
        }
        case command::recallViewPreset1: case command::recallViewPreset2: case command::recallViewPreset3:
        case command::recallViewPreset4: case command::recallViewPreset5: case command::recallViewPreset6:
        case command::recallViewPreset7: case command::recallViewPreset8: case command::recallViewPreset9:
        case command::recallViewPreset10:
            apply(session.recallViewPreset(id - command::recallViewPreset1 + 1)); break;
        case command::saveViewPreset: showSavePresetMenu(); break;
        case command::newFolder: case command::moveFolderMembership: case command::toggleFolder:
        case command::folderToBus: case command::folderToVisual: case command::unfoldFolder:
        case command::deleteFolder:
            performFolderCommand(id);
            break;
        default: break;
    }
}
std::vector<Arrangement::RowInfo> Arrangement::rowInfo() const
{
    std::vector<RowInfo> result;
    if (timeline == nullptr) return result;
    for (const auto& row : timeline->rows)
        result.push_back({ row.isFolder, row.folderID, row.track, row.depth });
    return result;
}
int Arrangement::rowOfTrackIndex(int track) const
{
    return timeline == nullptr ? -1 : timeline->rowOfTrack(track);
}
int Arrangement::rowTop(int row) const { return timeline == nullptr ? 0 : timeline->top(row); }
int Arrangement::rowHeight(int row) const { return timeline == nullptr ? 0 : timeline->height(row); }
void Arrangement::setPlaylistShown(bool shown) { if (timeline) timeline->blocks.setPlaylistShown(shown); }
juce::Component& Arrangement::timelineView() const { return *timeline; }
int Arrangement::automationRow(const juce::ValueTree& track, const juce::String& key) const
{
    for (int r = 0; r < static_cast<int>(timeline->rows.size()); ++r)
    {
        const auto& row = timeline->rows[static_cast<size_t>(r)];
        if (row.automationLane() && row.automation == key && session.trackIdentity(row.laneOf) == track) return r;
    }
    return -1;
}
bool Arrangement::addLaneRow(int row) const
{
    return juce::isPositiveAndBelow(row, static_cast<int>(timeline->rows.size())) && timeline->rows[static_cast<size_t>(row)].addLane;
}
automationLane::Frame Arrangement::automationFrame(int row) const { return timeline->frameFor(row); }
int Arrangement::automationEdgeAt(juce::Point<float> point) const { return timeline->laneEdgeAt(point); }
AutomationLaneHeader* Arrangement::automationHeader(const juce::ValueTree& track, const juce::String& key) const
{
    const auto it = timeline->automationHeaders.find(Timeline::laneID(track, key));
    return it == timeline->automationHeaders.end() ? nullptr : it->second.get();
}
juce::Button* Arrangement::automationModeChip(const juce::ValueTree& track) const
{
    for (auto& c : timeline->controls) if (c->target == track && c->modeChip.isVisible()) return &c->modeChip;
    return nullptr;
}
juce::Button* Arrangement::automationChip(const juce::ValueTree& track) const
{
    for (auto& c : timeline->controls) if (c->target == track) return &c->automationToggle;
    return nullptr;
}
std::set<size_t> Arrangement::automationSelection(const juce::ValueTree& track, const juce::String& key) const
{
    return timeline->automationEditor.selectionFor(track, key);
}
void Arrangement::showAutomationPicker(const juce::ValueTree& track, juce::Component* anchor, bool region)
{
    if (!track.isValid() || !session.automationTarget(track, "channel/volume")) return;
    if (anchor == nullptr)
        for (auto& c : timeline->controls)
            if (c->target == track && c->isVisible()) anchor = c->automationToggle.isVisible() ? static_cast<juce::Component*>(&c->automationToggle) : c.get();
    const auto touched = session.lastTouchedParameter();
    auto picker = std::make_unique<AutomationPicker>(session.automationTargets(track),
                                                     touched && touched->first == track ? touched->second : juce::String());
    juce::Component::SafePointer<Arrangement> safe(this);
    auto* raw = picker.get();
    raw->onChoose = [safe, track, raw, region](const juce::String& key)
    {
        if (!safe) return;
        if (auto* box = raw->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        safe->openAutomationLane(track, key, region);
    };
    const auto area = anchor != nullptr ? anchor->getScreenBounds() : getScreenBounds().withSizeKeepingCentre(1, 1);
    auto& box = juce::CallOutBox::launchAsynchronously(std::move(picker), area, nullptr);
    box.setLookAndFeel(&getLookAndFeel());
}
void Arrangement::chooseAutomationLaneColour(const juce::ValueTree& track, const juce::String& key)
{
    const auto custom = session.automationLaneColour(track, key);
    chooseColour("Automation", custom.isTransparent() ? session.trackColour(track) : custom, [this, track, key](juce::Colour colour)
    {
        apply(session.setAutomationLaneColour(track, key, colour));
        refresh();
    });
}
void Arrangement::showAutomationLaneMenu(const juce::ValueTree& track, const juce::String& key, juce::Point<int> screen)
{
    timeline->focusLane(track, key);
    const bool hasCurve = session.hasAutomation(track, key);
    juce::PopupMenu menu;
    const auto add = [&](int id, const juce::String& text, bool enabled, bool ticked = false)
    {
        juce::PopupMenu::Item item(text);
        item.itemID = id; item.isEnabled = enabled; item.isTicked = ticked;
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
        menu.addItem(std::move(item));
    };
    add(command::automationSimplify, "Simplify curve", hasCurve);
    add(command::automationResetLane, "Reset lane", true);
    add(command::automationDelete, "Delete automation", hasCurve);
    add(command::automationLaneRead, "Lane read", hasCurve, hasCurve && session.automationLaneRead(track, key));
    add(command::automationLaneRegion, "Region points", true, session.automationLaneRegion(track, key));
    menu.addSeparator();
    int height = session.automationLaneDefault;
    for (const auto& open : session.automationLanes(track)) if (open.key == key) height = open.height;
    juce::PopupMenu heights;
    for (int i = 0; i < static_cast<int>(trackHeight::presets.size()); ++i)
    {
        juce::PopupMenu::Item item(trackHeight::names[static_cast<size_t>(i)]);
        item.itemID = command::trackMicro + i;
        item.isTicked = height == trackHeight::presets[static_cast<size_t>(i)];
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(item.itemID);
        heights.addItem(std::move(item));
    }
    menu.addSubMenu("Height", heights);
    add(command::automationLaneColour, juce::String::fromUTF8("Colour\xe2\x80\xa6"), true);
    add(command::automationResetLaneColour, "Reset colour", !session.automationLaneColour(track, key).isTransparent());
    add(command::automationRandomLaneColours, "Random colours", true);
    menu.addSeparator();
    add(command::automationHideLane, "Hide lane", true);
    menu.setLookAndFeel(&getLookAndFeel());
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screen.x, screen.y, 1, 1 }),
        [safe, track, key](int id)
        {
            if (!safe || id == 0) return;
            safe->timeline->focusLane(track, key);
            if (safe->onCommand) safe->onCommand(id);
        });
}
bool Arrangement::automationKeysTarget() const { return timeline != nullptr && timeline->laneKeyboardTarget; }
bool Arrangement::hasAutomationSelection() const { return automationKeysTarget() && timeline->automationEditor.hasSelection(); }
bool Arrangement::canPasteAutomation() const
{
    return automationKeysTarget() && automationLane::Editor::canPaste() && focusedAutomationLane().has_value();
}
void Arrangement::automationClipboard(int id)
{
    auto& editor = timeline->automationEditor;
    const auto playhead = session.positionInBeats();
    if (id == command::copy) editor.copySelection(session);
    else if (id == command::cutSelection) apply(editor.cutSelection(session));
    else if (id == command::paste) apply(editor.paste(session, focusedAutomationLane(), playhead));
    else if (id == command::duplicate) apply(editor.duplicateSelection(session, session.gridStep(playhead, timeline->scale)));
    refresh();
}
void Arrangement::updateShape() { shapeMenu.update(); }
int Arrangement::gridValue() const { return session.gridValue(std::max(0.0, timeline->beatOfX(viewport.getViewPositionX() + timeline->labelWidth)), timeline->scale); }
void Arrangement::syncGrid()
{
    gridControls::sync(gridBox, gridFeelBox, session.gridSetting(), gridValue());
    timeline->repaint();
}
void Arrangement::openAutomationLane(const juce::ValueTree& track, const juce::String& key, bool region)
{
    auto result = session.addAutomationLane(track, key);
    if (result.wasOk() && region) result = session.setAutomationLaneRegion(track, key, true);
    apply(result);
    timeline->focusLane(track, key);
    refresh();
    if (onChanged) onChanged();
}
std::optional<std::pair<juce::ValueTree, juce::String>> Arrangement::focusedAutomationLane() const
{
    if (timeline == nullptr || !timeline->focusedLaneTrack.isValid()) return {};
    for (const auto& lane : session.automationLanes(timeline->focusedLaneTrack))
        // A Region lane also lives in the roll, shown there while the arrangement hides the track's lanes.
        if (lane.key == timeline->focusedLaneKey && (session.automationLanesShown(timeline->focusedLaneTrack) || lane.region))
            return std::pair { timeline->focusedLaneTrack, timeline->focusedLaneKey };
    return {};
}
void Arrangement::editAutomationPoint(const juce::ValueTree& track, const juce::String& key, size_t index, juce::Point<int> screen,
                                      const juce::ValueTree& part)
{
    const auto points = automationLane::Editor::load(session, track, key, part);
    if (index >= points.size()) return;
    // A Region point's position is typed in project bars, like a Track point's.
    double origin = 0.0;
    for (const auto& p : session.parts()) if (p.identity == part) origin = p.start;
    auto editor = std::make_unique<AutomationPointEditor>(session.automationValueText(track, key, points[index].value),
                                                          session.formatPosition(timecode::Format::bars, points[index].beat + origin));
    juce::Component::SafePointer<Arrangement> safe(this);
    editor->onCommit = [safe, track, key, index, part, origin](const juce::String& valueText, const juce::String& positionText)
    {
        if (!safe) return false;
        const auto value = safe->session.automationValueFromText(track, key, valueText);
        const auto beat = safe->session.parsePosition(timecode::Format::bars, positionText);
        if (!value || !beat)
        {
            if (safe->onError) safe->onError(!value ? "Type a value in the parameter's units, such as " + safe->session.automationValueText(track, key, 0.5) + "."
                                                    : juce::String("Type a position as bar.beat.sixteenth.tick, such as 9.1.1.000."));
            return false;
        }
        safe->apply(safe->timeline->automationEditor.setPoint(safe->session, track, key, index, *beat - origin, *value, part));
        safe->refresh();
        return true;
    };
    auto& box = juce::CallOutBox::launchAsynchronously(std::move(editor), juce::Rectangle<int>(screen.x, screen.y, 1, 1), nullptr);
    box.setLookAndFeel(&getLookAndFeel());
}
int Arrangement::selectedArrangementBlock() const { return timeline == nullptr ? 0 : timeline->blocks.selectedBlock(); }
int Arrangement::rowAt(int y) const { return timeline == nullptr ? -1 : timeline->rowAt(static_cast<float>(y)); }
// D81: the call-out a locked gesture shows, at the pointer.
void Arrangement::showFrozenCallout(juce::Point<int> screen) { showRefusal(screen, ProjectSession::frozenMessage); }
// D81, D82: why a gesture or a command did nothing, at the pointer; the status row repeats it.
void Arrangement::showRefusal(juce::Point<int> screen, const juce::String& message)
{
    auto label = std::make_unique<juce::Label>(juce::String(), message);
    label->setFont(style::font());
    label->setColour(juce::Label::textColourId, palette::text);
    label->setJustificationType(juce::Justification::centred);
    label->setSize(juce::GlyphArrangement::getStringWidthInt(style::font(), message) + 24, 28);
    juce::CallOutBox::launchAsynchronously(std::move(label), juce::Rectangle<int>(screen.x, screen.y, 1, 1), nullptr);
    apply(juce::Result::fail(message));
}
void Arrangement::apply(const juce::Result& result)
{
    if (result.failed()) { if (onError) onError(result.getErrorMessage()); }
    else if (onChanged) onChanged();
}
namespace
{
// D43: the meters offered by the ruler menu. The list stays short on purpose; the map itself accepts
// any numerator 1-64 over 1, 2, 4, 8, 16 or 32, which is what a MIDI import may deliver.
struct MeterChoice { int numerator, denominator; };
constexpr MeterChoice meterChoices[] { {4, 4}, {3, 4}, {2, 4}, {6, 8}, {9, 8}, {12, 8}, {5, 4}, {7, 8}, {5, 8} };
constexpr int meterRemoveID = 100;
}
// D43: the meter menu is the contextual entry to the same session calls the command registry uses.
// The common meters cover what a composer reaches for; any other pair is a MIDI import or, later, the
// dedicated meter lane.
juce::PopupMenu Arrangement::meterMenu(double beat) const
{
    juce::PopupMenu menu;
    const auto bars = session.barsInRange(beat, beat + 1.0e-6);
    const auto barStart = bars.empty() ? 0.0 : bars.front().start;
    const auto barNumber = bars.empty() ? 1 : bars.front().number;
    const auto changes = session.timeSignatures();
    const bool hasChange = std::any_of(changes.begin(), changes.end(), [barStart](const meter::Change& change)
    { return std::abs(change.startBeat - barStart) < 1.0e-6; });
    menu.addSectionHeader("Time signature at bar " + juce::String(barNumber));
    for (size_t i = 0; i < std::size(meterChoices); ++i)
        menu.addItem(static_cast<int>(i) + 1,
                     juce::String(meterChoices[i].numerator) + "/" + juce::String(meterChoices[i].denominator));
    if (hasChange && barStart > 1.0e-9)
    {
        menu.addSeparator();
        menu.addItem(meterRemoveID, "Remove time signature change");
    }
    return menu;
}
void Arrangement::showMeterMenu(double beat, juce::Point<int> screenPosition, bool withMeter)
{
    const auto bars = session.barsInRange(beat, beat + 1.0e-6);
    const auto barStart = bars.empty() ? 0.0 : bars.front().start;
    auto menu = withMeter ? meterMenu(beat) : juce::PopupMenu();
    if (rulerRowsMenu)
    {
        if (withMeter) menu.addSeparator();
        const auto rows = rulerRowsMenu(); // the iterator only references the menu
        for (juce::PopupMenu::MenuItemIterator it(rows); it.next();) menu.addItem(it.getItem());
    }
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetScreenArea({ screenPosition.x, screenPosition.y, 1, 1 }),
        [safe, barStart](int result)
        {
            if (safe == nullptr || result == 0) return;
            // Registry rows carry their command ID, far above the meter choices.
            if (result >= command::palette) { if (safe->onCommand) safe->onCommand(result); return; }
            if (result == meterRemoveID)
            {
                safe->apply(safe->session.removeTimeSignature(barStart));
                return;
            }
            const auto index = static_cast<size_t>(result - 1);
            if (index >= std::size(meterChoices)) return;
            safe->apply(safe->session.setTimeSignature(barStart, meterChoices[index].numerator,
                                                       meterChoices[index].denominator));
        });
}
void Arrangement::showMeterMenuAtPlayhead()
{
    showMeterMenu(session.positionInBeats(), getScreenPosition() + juce::Point<int>(0, 0));
}
juce::Rectangle<float> Arrangement::partBounds(const PartInfo& part) const { return timeline->bounds(part); }
bool Arrangement::audioTrimBandAt(juce::Point<float> at) const { return timeline->partStartAt(at).has_value(); }
bool Arrangement::fadeHandleAt(juce::Point<float> point) const { return timeline->fadeHandleAt(point).has_value(); }
bool Arrangement::fadeShapeAt(juce::Point<float> point) const { return timeline->fadeShapeAt(point).has_value(); }
std::optional<bool> Arrangement::stretchEdgeAt(juce::Point<float> point) const
{
    const auto hit = timeline->stretchEdgeAt(point);
    return hit ? std::optional<bool>(hit->second) : std::nullopt;
}
bool Arrangement::stretchHoverShown() const { return timeline->stretchHover.has_value(); }
std::optional<double> Arrangement::stretchPreview() const
{
    return timeline->stretchDrag && timeline->stretching(timeline->stretchDrag->grabbed) ? std::optional<double>(timeline->stretchDrag->ratio) : std::nullopt;
}
juce::String Arrangement::stretchReadout() const { return timeline->stretchReadout(); }
juce::Rectangle<float> Arrangement::stretchedBounds(const PartInfo& part) const { return timeline->bounds(timeline->stretchedPart(part)); }
bool Arrangement::slipBodyAt(juce::Point<float> point) const { return timeline->slipBodyAt(point).has_value(); }
bool Arrangement::slipHoverShown() const { return timeline->slipHover; }
std::optional<double> Arrangement::slipPreview() const
{
    return timeline->slipDrag && timeline->slipping(timeline->slipDrag->grabbed) ? std::optional<double>(timeline->slipDrag->beats) : std::nullopt;
}
juce::String Arrangement::slipReadout() const { return timeline->slipReadout(); }
std::optional<double> Arrangement::fadeDragPreview() const
{
    return timeline->fadeDrag ? std::optional<double>(timeline->fadeDrag->preview) : std::nullopt;
}
std::optional<juce::Rectangle<float>> Arrangement::fadeShapeChip() const
{
    const auto chip = timeline->shapeChip();
    return chip ? std::optional<juce::Rectangle<float>>(chip->box) : std::nullopt;
}
double Arrangement::crossfadeShown(const juce::ValueTree& identity) const
{
    const auto part = timeline->findPartInfo(identity);
    const auto layout = part ? timeline->fadeLayout(*part, timeline->bounds(*part)) : std::nullopt;
    return layout && layout->crossfadeOn() ? layout->overlapIn : 0.0;
}
juce::ValueTree Arrangement::trimmingAudioPart() const { return timeline->trimmingPart; }
double Arrangement::audioTrimPreview() const { return timeline->trimPreview; }
juce::String Arrangement::audioTrimReadout() const { return timeline->trimReadout; }
Arrangement::AudioDropState Arrangement::audioDropState() const
{
    const auto& d = timeline->audioDrop;
    return { d.active, d.track, d.items.size(), d.beat, d.refusal };
}
juce::FileDragAndDropTarget& Arrangement::fileDropTarget() { return *timeline; }
double Arrangement::timelineScale() const { return timeline->scale; }
float Arrangement::timelineX(double beat) const { return timeline->xOfBeat(beat); }
bool Arrangement::audioThumbnailsReady() const
{
    // An empty thumbnail counts as loaded until Tracktion has opened its file, so that has to have happened too.
    for (const auto& [path, thumb] : timeline->thumbnails)
        if (auto* smart = dynamic_cast<const tracktion::SmartThumbnail*>(thumb.get());
            !thumb->isFullyLoaded() || (smart != nullptr && smart->isOutOfDate() && juce::File(path).existsAsFile())) return false;
    return true;
}
void Arrangement::updatePendingImport()
{
    timeline->layoutPendingImport();
    timeline->repaint();
}
juce::Rectangle<int> Arrangement::importAnchor() const
{
    if (timeline->pendingAnchor.isEmpty()) return {};
    return timeline->localAreaToGlobal(timeline->pendingAnchor.toNearestInt());
}
// D66: Takes (board "D66 · Comp gesture, menus and states"); the take's index is in the action. D76: an audio part's
// takes have no Edit take (they are edited on their lanes) and a linked part adds Unlink takes.
void Arrangement::addTakesMenu(juce::PopupMenu& menu, const juce::ValueTree& identity) const
{
    const int takes = session.partTakeCount(identity);
    if (takes < 2) return;
    const bool audio = session.isAudioTakePart(identity);
    menu.addSeparator();
    juce::PopupMenu sub;
    const auto withKey = [&](juce::PopupMenu& into, int action, const juce::String& label, int command, bool ticked = false, bool danger = false)
    {
        juce::PopupMenu::Item item(label);
        item.itemID = action;
        item.isTicked = ticked;
        item.isEnabled = !session.isRecording();
        if (danger) item.colour = palette::danger;
        if (commandShortcut && command != 0) item.shortcutKeyDescription = commandShortcut(command);
        into.addItem(std::move(item));
    };
    int trackIndex = 0;
    for (const auto& p : session.parts()) if (p.identity == identity) trackIndex = p.track;
    const auto track = session.trackIdentity(trackIndex);
    withKey(sub, takeActionLanes, "Show take lanes", command::takeLanes, session.takeLanesShown(track));
    sub.addSeparator();
    juce::PopupMenu whole, edit, copy, remove;
    for (int take = 0; take < takes; ++take)
    {
        const auto name = session.takeLaneName(track, take);
        withKey(whole, takeActionWhole + take, name, 0);
        withKey(edit, takeActionEdit + take, name, 0);
        withKey(copy, takeActionCopy + take, name, 0);
        withKey(remove, takeActionDelete + take, name, 0, false, true);
    }
    sub.addSubMenu("Use whole take", whole, !session.isRecording());
    if (!audio) sub.addSubMenu("Edit take", edit, !session.isRecording());
    sub.addSubMenu("Take to new track", copy, !session.isRecording());
    sub.addSubMenu("Delete take", remove, !session.isRecording());
    sub.addSeparator();
    withKey(sub, takeActionFlatten, "Flatten comp", command::takeFlatten);
    if (session.takeGroupSize(identity) > 0) withKey(sub, takeActionUnlink, "Unlink takes", command::takeUnlink);
    menu.addSubMenu("Takes", sub);
}
juce::PopupMenu Arrangement::partMenu(const juce::ValueTree& identity) const
{
    juce::PopupMenu menu;
    const auto addAction = [&](int action, const juce::String& label, bool enabled = true)
    {
        juce::PopupMenu::Item item(label);
        item.itemID = action;
        item.isEnabled = enabled;
        const int ids[] { 0, command::copy, command::openPart, command::duplicate, command::deleteSelection,
                          command::paste, command::renamePart, command::splitChordIntoTracks,
                          command::quantisePitchToScale, command::midiQuantize, command::midiHumanize,
                          command::midiTranspose, command::midiNoteOperator, command::midiStrum };
        item.shortcutKeyDescription = commandShortcut ? commandShortcut(ids[action]) : partShortcut(action).getTextDescriptionWithIcons();
        if (action == 4 && !commandShortcut)
            item.shortcutKeyDescription += " / " + juce::KeyPress(juce::KeyPress::deleteKey).getTextDescriptionWithIcons();
        menu.addItem(std::move(item));
    };
    // D106: Mute Part, ticked while the part is muted, under its registry id with its live binding.
    const auto addMuteItem = [&]
    {
        juce::PopupMenu::Item item("Mute Part");
        item.itemID = command::mutePart;
        item.isTicked = session.partMuted(identity);
        item.isEnabled = !commandEnabled || commandEnabled(command::mutePart);
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(command::mutePart);
        menu.addItem(std::move(item));
    };
    // D79: Split at Playhead and Glue Parts under their registry ids, with live bindings and availability.
    const auto addSplitGlue = [&]
    {
        menu.addSeparator();
        for (const auto& [id, label] : { std::pair { int(command::splitAtPlayhead), "Split at Playhead" }, std::pair { int(command::glueParts), "Glue Parts" } })
        {
            juce::PopupMenu::Item item(label);
            item.itemID = id;
            item.isEnabled = !commandEnabled || commandEnabled(id);
            // Without the registry (a bare arrangement), the default keys: Cmd+T and Cmd+J.
            item.shortcutKeyDescription = commandShortcut ? commandShortcut(id)
                : juce::KeyPress(id == command::glueParts ? 'J' : 'T', juce::ModifierKeys::commandModifier, 0).getTextDescriptionWithIcons();
            menu.addItem(std::move(item));
        }
        menu.addSeparator();
        // D82: Bounce in Place… and Bounce in Place Again, a group of their own.
        for (const auto& [id, label] : { std::pair { int(command::bounceInPlace), juce::String::fromUTF8("Bounce in Place\xe2\x80\xa6") },
                                         std::pair { int(command::bounceAgain), juce::String("Bounce in Place Again") } })
        {
            juce::PopupMenu::Item item(label);
            item.itemID = id;
            item.isEnabled = !commandEnabled || commandEnabled(id);
            // Without the registry (a bare arrangement), the default key: Ctrl+B.
            if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
            else if (id == command::bounceInPlace) item.shortcutKeyDescription = juce::KeyPress('B', juce::ModifierKeys::ctrlModifier, 0).getTextDescriptionWithIcons();
            menu.addItem(std::move(item));
        }
        menu.addSeparator();
    };
    if (identity.isValid() && session.isAudioPart(identity))
    {
        // D05: an audio part has the arrangement's part actions only; no editor and no MIDI functions.
        addAction(1, "Copy");
        addAction(6, "Rename Part...");
        addAction(3, "Duplicate");
        addTakesMenu(menu, identity); // D76
        menu.addSeparator();
        addMuteItem();
        addSplitGlue();
        addAction(4, "Delete");
        menu.addSeparator();
        // D70: the fade commands under their registry ids, with their live bindings and availability.
        const auto addCommand = [&](juce::PopupMenu& into, int id, const juce::String& label, bool ticked = false)
        {
            juce::PopupMenu::Item item(label);
            item.itemID = id;
            item.isTicked = ticked;
            item.isEnabled = !commandEnabled || commandEnabled(id);
            if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
            into.addItem(std::move(item));
        };
        // D87 board 4: one scanned ARA plugin names the row; several open a submenu, the part's own ticked.
        {
            const auto plugins = session.araPlugins();
            const auto parts = session.selectedArrangementParts();
            if (plugins.size() <= 1)
                addCommand(menu, command::araEdit, plugins.empty() ? juce::String("Edit with ARA Plugin") : "Edit with " + plugins.front().name);
            else
            {
                juce::PopupMenu sub;
                const auto own = session.audioPart(identity);
                for (size_t i = 0; i < plugins.size(); ++i)
                {
                    juce::PopupMenu::Item item(plugins[i].name);
                    item.itemID = araPluginAction + static_cast<int>(i);
                    item.isTicked = own && own->araPlugin == plugins[i].name && own->araProblem.isEmpty();
                    item.isEnabled = session.canEditWithAra(parts, plugins[i].id);
                    sub.addItem(std::move(item));
                }
                menu.addSubMenu("Edit with ARA Plugin", sub, !commandEnabled || commandEnabled(command::araEdit));
            }
            addCommand(menu, command::araRender, "Render ARA to Audio");
            addCommand(menu, command::araRemove, "Remove ARA");
            // D88 for an ARA plugin, which lives in no slot: the part stands for it.
            if (const auto own = session.audioPart(identity); own && own->araPlugin.isNotEmpty())
            {
                if (own->araProblem == "is quarantined") addCommand(menu, command::pluginReleaseQuarantined, "Release plugin from quarantine");
                else if (own->araProblem.isEmpty()) addCommand(menu, command::pluginQuarantine, "Quarantine plugin");
            }
            menu.addSeparator();
        }
        addCommand(menu, command::fadeInToPlayhead, "Fade In to Playhead");
        addCommand(menu, command::fadeOutFromPlayhead, "Fade Out from Playhead");
        addCommand(menu, command::crossfadeSelectedParts, "Crossfade Selected Parts");
        addCommand(menu, command::removeFades, "Remove Fades");
        menu.addSeparator();
        using Edge = ProjectSession::FadeEdge;
        using Shape = tracktion::AudioFadeCurve::Type;
        const auto selection = session.selectedArrangementParts();
        const auto shapes = [&](Edge edge, std::initializer_list<std::tuple<int, Shape, const char*>> rows)
        {
            juce::PopupMenu sub;
            const auto shared = session.audioFadeShape(selection, edge);
            for (const auto& [id, shape, name] : rows) addCommand(sub, id, name, shared == shape);
            return sub;
        };
        menu.addSubMenu("Fade In Shape", shapes(Edge::in, { { command::fadeInLinear, Shape::linear, "Linear" }, { command::fadeInConvex, Shape::convex, "Convex" },
                                                             { command::fadeInConcave, Shape::concave, "Concave" }, { command::fadeInSCurve, Shape::sCurve, "S-curve" } }),
                        session.hasAudioFade(selection, Edge::in));
        menu.addSubMenu("Fade Out Shape", shapes(Edge::out, { { command::fadeOutLinear, Shape::linear, "Linear" }, { command::fadeOutConvex, Shape::convex, "Convex" },
                                                               { command::fadeOutConcave, Shape::concave, "Concave" }, { command::fadeOutSCurve, Shape::sCurve, "S-curve" } }),
                        session.hasAudioFade(selection, Edge::out));
        menu.addSubMenu("Crossfade Shape", shapes(Edge::crossfade, { { command::crossfadeEqualPower, Shape::convex, "Equal Power" },
                                                                     { command::crossfadeEqualGain, Shape::linear, "Equal Gain" } }),
                        session.hasAudioFade(selection, Edge::crossfade));
        menu.addSeparator();
        addCommand(menu, command::resetStretch, "Reset Stretch"); // D71
        menu.addSubMenu("Stretch Mode", stretchModeMenu(), !commandEnabled || commandEnabled(command::stretchModeAuto)); // D75
        // D73 board 4: quantise in the audio editor.
        addCommand(menu, command::quantizeAudio, juce::String::fromUTF8("Quantize Audio…"));
        addCommand(menu, command::resetWarp, "Reset Warp");
        addCommand(menu, command::setGuidePart, "Guide Part", selectionIsGuide && selectionIsGuide()); // D73: ticked while every selected part guides
        menu.addSeparator();
        // D72 board 4: reverse, normalise, part gain and strip silence in their own group.
        addCommand(menu, command::reverseAudio, "Reverse");
        addCommand(menu, command::normaliseAudio, juce::String::fromUTF8("Normalise…"));
        addCommand(menu, command::resetPartGain, "Reset Part Gain");
        addCommand(menu, command::partGain, juce::String::fromUTF8("Part Gain…")); // D77
        addCommand(menu, command::resetGainCurve, "Reset Gain Curve");
        addCommand(menu, command::stripSilence, juce::String::fromUTF8("Strip Silence…"));
        menu.addSeparator();
    }
    else if (identity.isValid())
    {
        addAction(1, "Copy");
        addAction(2, "Open in Piano Roll");
        addAction(6, "Rename Part...");
        addAction(3, "Duplicate");
        addMuteItem();
        addSplitGlue();
        addAction(7, juce::String::fromUTF8("Split chord into tracks…"),
                  !session.isRecording() && (!commandEnabled || commandEnabled(command::splitChordIntoTracks))); // D68
        addAction(8, "Quantise pitch to scale", !session.isRecording()); // D69
        // D102: the drawer's functions with its current values, on the part selection.
        menu.addSeparator();
        addAction(9, "Quantize", !session.isRecording());
        addAction(10, "Humanize", !session.isRecording());
        addAction(11, "Transpose", !session.isRecording());
        addAction(12, "Note operator", !session.isRecording());
        addAction(13, "Strum", !session.isRecording());
        addTakesMenu(menu, identity);
        menu.addSeparator();
        addAction(4, "Delete");
        menu.addSeparator();
    }
    addAction(5, "Paste", session.canPastePart());
    return menu;
}
juce::PopupMenu Arrangement::stretchModeMenu() const
{
    // D75 board 1: the selected plain parts' own mode is ticked (Auto when they have none); Auto names what it
    // resolves to; a selection whose parts differ ticks nothing.
    std::set<juce::String> own, follows;
    for (const auto& part : session.selectedArrangementParts())
        if (session.isAudioPart(part) && !session.isAraPart(part))
        {
            const auto mode = session.partStretchMode(part);
            own.insert(mode ? stretch::idOf(*mode) : juce::String());
            follows.insert(stretch::nameOf(session.effectiveTrackStretchMode(part.getParent())));
        }
    const auto shared = own.size() == 1 ? std::optional(*own.begin()) : std::nullopt;
    juce::PopupMenu modes;
    const auto row = [&](int id, const juce::String& label, bool ticked)
    {
        juce::PopupMenu::Item item(label);
        item.itemID = id;
        item.isTicked = ticked;
        item.isEnabled = !commandEnabled || commandEnabled(id);
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
        modes.addItem(std::move(item));
    };
    row(command::stretchModeAuto, follows.size() == 1 ? "Auto (Track: " + *follows.begin() + ")" : juce::String("Auto (each track)"), shared && shared->isEmpty());
    modes.addSeparator();
    for (const auto mode : stretch::modes)
        row(command::stretchModePolyphonic + static_cast<int>(mode), stretch::nameOf(mode), shared && *shared == stretch::idOf(mode));
    return modes;
}
void Arrangement::showPartMenu(const juce::ValueTree& identity, const juce::ValueTree& track,
                               double start, juce::Point<int> position)
{
    timeline->cancel();
    if (identity.isValid())
    {
        if (!session.setActivePart(identity) && !session.selectPart(identity)) return;
        if (onChanged) onChanged();
    }
    auto menu = partMenu(identity);
    menu.setLookAndFeel(&getLookAndFeel());
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({position.x, position.y, 1, 1}),
        [safe, identity, track, start](int result)
        {
            if (safe && result != 0) safe->performPartAction(result, identity, track, start);
        });
}
void Arrangement::performPartAction(int action, const juce::ValueTree& identity, const juce::ValueTree& track, double start)
{
    // Use captured identities, not a selection which may have changed while the menu was open.
    if (action == 1) apply(session.copyPart(identity));
    if (action == 2)
    {
        if (!session.setActivePart(identity) && !session.selectPart(identity)) { if (onError) onError("Part no longer exists."); return; }
        if (onChanged) onChanged();
        if (onOpenEditor) onOpenEditor();
    }
    if (action == 3) apply(session.duplicatePart(identity));
    // D46: deleting a part of a multi-selection deletes the whole selection in one undo step.
    if (action == 4)
        apply(session.isPartSelected(identity) && session.selectedArrangementParts().size() > 1 ? session.deleteParts(session.selectedArrangementParts())
                                                                                   : session.deletePart(identity));
    if (action == 6) renamePart(identity);
    if (action == 7 && onCommand) onCommand(command::splitChordIntoTracks); // D68: the selection showPartMenu made
    if (action == 8 && onCommand) onCommand(command::quantisePitchToScale); // D69
    // The audio part menu's registry rows: D70 fades, D71 Reset Stretch, D72 Reverse … Strip Silence (contiguous ids).
    if (action >= command::fadeInToPlayhead && action <= command::setGuidePart && onCommand) { onCommand(action); return; }
    if (action >= command::stretchModeAuto && action <= command::stretchModeTape && onCommand) { onCommand(action); return; } // D75
    if (action >= command::partGain && action <= command::resetGainCurve && onCommand) { onCommand(action); return; } // D77
    if ((action == command::pluginQuarantine || action == command::pluginReleaseQuarantined) && onCommand) { onCommand(action); return; }
    if ((action == command::splitAtPlayhead || action == command::glueParts) && onCommand) { onCommand(action); return; } // D79
    if ((action == command::bounceInPlace || action == command::bounceAgain) && onCommand) { onCommand(action); return; } // D82
    if (action >= araPluginAction && action < araPluginAction + 256) // D87: the submenu's plugin rows
    {
        const auto plugins = session.araPlugins();
        if (const auto index = static_cast<size_t>(action - araPluginAction); index < plugins.size() && onEditWithAra) onEditWithAra(plugins[index].id);
        return;
    }
    if (action >= 9 && action <= 13 && onCommand) // D102
        onCommand(action == 9 ? command::midiQuantize : action == 10 ? command::midiHumanize
                  : action == 11 ? command::midiTranspose : action == 12 ? command::midiNoteOperator : command::midiStrum);
    // D66: the part menu's Takes entries act on that part alone.
    if (action == takeActionLanes) { session.setTakeLanesShown(track, !session.takeLanesShown(track)); refresh(); }
    if (action == takeActionFlatten) apply(session.flattenComp({ identity }));
    if (action == takeActionUnlink) apply(session.unlinkTakes({ identity })); // D76
    if (action >= takeActionWhole && action < takeActionWhole + 100) apply(session.useWholeTake({ identity }, action - takeActionWhole));
    if (action >= takeActionCopy && action < takeActionCopy + 100) apply(session.takeToNewTrack({ identity }, action - takeActionCopy));
    if (action >= takeActionDelete && action < takeActionDelete + 100) apply(session.deleteTake({ identity }, action - takeActionDelete));
    if (action >= takeActionEdit && action < takeActionEdit + 100) { editTake(identity, action - takeActionEdit); return; }
    if (action >= takeActionLanes) { refresh(); if (onChanged) onChanged(); }
    if (action == 5)
    {
        int index = 0;
        while (index < session.trackNames().size() && session.trackIdentity(index) != track) ++index;
        apply(session.pastePart(index, start));
    }
}
juce::PopupMenu Arrangement::heightMenu(const juce::ValueTree& identity) const
{
    juce::PopupMenu menu;
    const int height = session.trackHeight(identity);
    for (int i = 0; i < static_cast<int>(trackHeight::presets.size()); ++i)
    {
        juce::PopupMenu::Item item(trackHeight::names[i]);
        item.itemID = command::trackMicro + i;
        item.isEnabled = identity.isValid();
        item.isTicked = height == trackHeight::presets[i];
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(item.itemID);
        menu.addItem(std::move(item));
    }
    return menu;
}
void Arrangement::applyHeightCommand(int id, const juce::ValueTree& target)
{
    const int height = session.trackHeight(target);
    const int value = id >= command::trackMicro && id <= command::trackJumbo
        ? trackHeight::presets[id - command::trackMicro]
        : std::clamp(height + (id == command::trackHeightIncrease ? trackHeight::step : -trackHeight::step),
                     trackHeight::minimum, trackHeight::maximum);
    apply(session.setTrackHeight(target, value));
}
juce::PopupMenu Arrangement::trackMenu(const juce::ValueTree& identity) const
{
    // UI10 Fix 6: the one menu for a track (header or mixer strip), in sections; the header has no
    // overflow button. Every entry is a registry command with its live shortcut; on/off entries tick.
    juce::PopupMenu menu;
    const bool single = session.selectedTrackIdentities().size() == 1 && identity.isValid();
    const bool several = session.selectedTrackIdentities().size() > 1;
    const auto role = session.role(identity);
    const bool master = role == ProjectSession::TrackRole::master;
    const bool hybrid = role == ProjectSession::TrackRole::hybrid;
    // D100: MIDI-only and audio-only entries appear on their own kind only.
    const bool midiTrack = trackKind::isMidi(identity), audioTrack = trackKind::isAudio(identity);
    const bool recording = session.isRecording();
    const auto add = [&](int id, const juce::String& label, bool enabled, bool ticked = false, juce::Colour colour = {})
    {
        juce::PopupMenu::Item item(label);
        item.itemID = id;
        item.isEnabled = enabled;
        item.isTicked = ticked;
        if (!colour.isTransparent()) item.colour = colour;
        // Rename and Delete carry the registry's shortcuts under their local menu ids.
        const int bound = id == 1 ? command::renameTrack : id == 2 ? command::deleteSelection : id;
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(bound);
        menu.addItem(std::move(item));
    };

    menu.addSectionHeader(identity.isValid() ? session.trackName(identity) : juce::String("Track"));
    add(1, "Rename Track", single && !master);
    menu.addSubMenu("Track Height", heightMenu(identity));
    add(command::chooseTrackColour, "Track Colour...", single);
    add(command::resetTrackColour, "Reset Track Colour", single);
    add(command::randomTrackColours, several ? "Random Track Colours" : "Random Track Colour", identity.isValid());
    if (!identity.isValid()) return menu;

    menu.addSectionHeader("Play and Record");
    add(command::trackMute, "Mute", true, session.trackMuted(identity));
    // D81: on tracks that hold parts.
    if (hybrid)
    {
        const bool frozen = session.trackFrozen(identity);
        add(command::toggleFreeze, frozen ? (several ? "Unfreeze Tracks" : "Unfreeze Track") : (several ? "Freeze Tracks" : "Freeze Track"),
            !recording && (frozen || session.freezeRefusal(identity).isEmpty()), frozen);
        // D82: the selected tracks' parts, whole.
        const bool bounceable = !recording && session.trackHasParts(identity);
        add(command::bounceInPlace, juce::String::fromUTF8("Bounce in Place\xe2\x80\xa6"), bounceable);
        add(command::bounceAgain, "Bounce in Place Again", bounceable && (!commandEnabled || commandEnabled(command::bounceAgain)));
    }
    // D83: on every channel but the master; the clicked track, or every selected one when it is among them.
    if (!master)
    {
        const bool off = session.disabledOwn(identity);
        add(command::toggleTrackEnabled, off ? (several ? "Enable Tracks" : "Enable Track") : (several ? "Disable Tracks" : "Disable Track"),
            session.disableRefusal(identity).isEmpty(), false);
    }
    if (master) add(command::masterMono, "MONO Listening", true, session.masterMono());
    else add(command::trackSolo, "Solo", true, session.trackSoloed(identity));
    if (hybrid)
    {
        add(command::trackArm, "Record Enable", !recording, session.recordArmed(identity));
        if (midiTrack) add(command::monitor, "MIDI Monitoring", !recording, session.monitoring(identity));
        else add(command::trackAudioMonitor, "Audio Monitoring", !recording, session.audioMonitoring(identity));
    }
    if (midiTrack || trackKind::isAudio(identity))
    {
        // D66: the track's record mode (Global follows the transport's) and its take lanes (D76: audio tracks too).
        juce::PopupMenu modes;
        const auto own = session.trackRecordMode(identity);
        for (const auto& [id, mode, label] : { std::tuple { command::trackRecordModeGlobal, std::optional<takes::Mode>(), "Global (" + takes::name(session.recordMode()) + ")" },
                                               std::tuple { command::trackRecordModeMerge, std::optional(takes::Mode::merge), juce::String("Merge") },
                                               std::tuple { command::trackRecordModeReplace, std::optional(takes::Mode::replace), juce::String("Replace") },
                                               std::tuple { command::trackRecordModeNewTake, std::optional(takes::Mode::newTake), juce::String("New take") } })
        {
            juce::PopupMenu::Item item(label);
            item.itemID = id;
            item.isTicked = own == mode;
            item.isEnabled = single && !recording;
            if (mode == takes::Mode::replace) item.colour = palette::danger;
            if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
            modes.addItem(std::move(item));
            if (id == command::trackRecordModeGlobal) modes.addSeparator();
        }
        menu.addSubMenu("Record Mode: " + (own ? takes::name(*own) : juce::String("Global")), modes, !recording);
        // D78 board 4: ticked = follows the Transpose lane; unticked plays as written.
        add(command::toggleFollowTransposition, "Follow Global Transposition", !recording, session.ownFollowsTransposition(identity));
        // Always listed, so the take lanes are found before a track has two takes.
        const int takes = session.trackTakeCount(identity);
        add(command::takeLanes, takes >= 2 ? "Show Take Lanes (" + juce::String(takes) + ")" : juce::String("Show Take Lanes"),
            takes >= 2, session.takeLanesShown(identity));
        add(command::takeNew, "New Take", single && !recording && !session.partsWithTake(identity, -1).empty());
    }

    // D05: audio files onto this track at the playhead (the command imports onto the selected track).
    if (hybrid) add(command::importAudio, juce::String::fromUTF8("Import Audio…"), single && !recording);
    if (hybrid)
    {
        // D75 board 2: the stretch mode the track's audio parts in Auto play with; Auto names the project's.
        juce::PopupMenu modes;
        const auto own = session.trackStretchMode(identity);
        const auto row = [&](int id, const juce::String& label, bool ticked)
        {
            juce::PopupMenu::Item item(label);
            item.itemID = id;
            item.isTicked = ticked;
            item.isEnabled = !recording;
            if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
            modes.addItem(std::move(item));
        };
        row(command::trackStretchModeAuto, "Auto (Project: " + stretch::nameOf(session.projectStretchMode()) + ")", !own);
        modes.addSeparator();
        for (const auto mode : stretch::modes) row(command::trackStretchModePolyphonic + static_cast<int>(mode), stretch::nameOf(mode), own == mode);
        menu.addSubMenu("Default Stretch Mode", modes, !recording);
    }
    if (midiTrack)
    {
        menu.addSectionHeader("Input");
        add(command::trackInput, "MIDI Input...", !recording);
    }
    else if (audioTrack)
    {
        menu.addSectionHeader("Input");
        add(command::trackAudioInput, "Audio Input: " + session.audioInputName(identity) + "...", !recording);
        add(command::audioInputGroups, "Configure Audio Input Groups...", !recording);
    }

    menu.addSectionHeader("Routing");
    // The master ends the mix: no sends, no instrument and no folders, only inserts and output.
    if (master)
    {
        add(command::trackEffect, "Master Audio Effects...", true);
        add(command::trackOutput, "Audio Output: " + session.audioOutputName(identity) + "...", true);
    }
    else
    {
        if (midiTrack) add(command::instruments, "Plugin: " + session.instrumentName(identity) + "...", true);
        add(command::trackEffect, "Audio Effects...", true);
        add(command::trackSends, "Sends...", trackRole::acceptsSends(role) && !recording);
        add(command::trackBusOutput, "Output: " + session.audioOutputName(identity) + "...", true);
        if (hybrid) add(command::trackOutput, "Audio Interface Output...", true);
        // D93: the Tracks-menu actions on the clicked selection, one undo step each.
        add(command::routeSelectionToNewBus, several ? "Route Selected to New Bus" : "Route to New Bus", !recording);
        add(command::sendSelectionToNewFx, several ? "Send Selected to New FX Track" : "Send to New FX Track",
            trackRole::acceptsSends(role) && !recording);
    }

    if (midiTrack)
    {
        menu.addSectionHeader("Editing");
        add(command::inlineEditing, "Inline Note Editing", true, session.inlineEditing(identity));
        add(command::inlineVelocityLane, "Inline Velocity Lane", session.inlineEditing(identity), session.inlineVelocityLane(identity));
    }

    // Deleting the master is never offered: it is the document's fixed output stage.
    if (master) return menu;
    menu.addSectionHeader("Organise");
    add(command::saveTrackPreset, juce::String::fromUTF8("Save Track as Preset…"), single);
    add(command::hideSelectedTracks, several ? "Hide Selected Tracks" : "Hide Track", true);
    add(command::pinToTop, session.pinnedTop(identity) ? "Unpin from Top" : "Pin to Top",
        !trackRole::isPinned(role) && session.trackFolder(identity).isEmpty());
    add(command::newFolder, "Group in New Folder", !trackRole::isPinned(role));
    add(command::moveFolderMembership, "Move to Folder...", !trackRole::isPinned(role));
    menu.addSeparator();
    add(2, several ? "Delete Selected Tracks" : "Delete Track", true, false, palette::danger);
    return menu;
}
void Arrangement::showTrackMenu(const juce::ValueTree& identity, juce::Point<int> position)
{
    timeline->cancel();
    auto targets = session.selectedTrackIdentities();
    if (std::find(targets.begin(), targets.end(), identity) == targets.end())
    {
        for (int i = 0; i < session.trackNames().size(); ++i)
            if (session.trackIdentity(i) == identity) { session.selectTrack(i); break; }
        targets = {identity};
        if (onChanged) onChanged();
    }
    auto menu = trackMenu(identity);
    menu.setLookAndFeel(&getLookAndFeel());
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({position.x, position.y, 1, 1}),
        [safe, identity, targets](int result)
        {
            if (!safe) return;
            if (result == 1 && targets.size() == 1) safe->renameTrack(identity);
            if (result == 2) safe->confirmDeleteTracks(targets);
            if (result == command::chooseTrackColour && targets.size() == 1) safe->chooseTrackColour(identity);
            if (result == command::resetTrackColour && targets.size() == 1)
                safe->apply(safe->session.resetTrackColour(identity));
            if (result == command::randomTrackColours) safe->apply(safe->session.randomiseTrackColours(targets));
            if (result >= command::trackMicro && result <= command::trackJumbo)
                safe->applyHeightCommand(result, identity);
            // Every other entry is a registry command on the clicked track.
            const bool local = result <= 2 || result == command::chooseTrackColour || result == command::resetTrackColour
                            || result == command::randomTrackColours || (result >= command::trackMicro && result <= command::trackJumbo);
            if (!local && safe->onTrackCommand) safe->onTrackCommand(result, identity);
        });
}
void Arrangement::confirmDeleteTracks(const std::vector<juce::ValueTree>& targets)
{
    if (targets.empty()) return;
    // The master is never a delete target: selection, Delete and the context menu all skip it.
    std::vector<juce::ValueTree> deletable;
    for (const auto& identity : targets)
        if (session.role(identity) != ProjectSession::TrackRole::master) deletable.push_back(identity);
    if (deletable.empty()) return;
    // Ignore repeated Delete while the captured batch is awaiting confirmation.
    if (awaitingTrackDeletion) return;
    const bool populated = std::any_of(deletable.begin(), deletable.end(),
        [this](const auto& identity) { return session.trackHasParts(identity); });
    if (!populated)
    {
        const auto result = session.deleteTracks(deletable);
        if (result.wasOk()) { if (onChanged) onChanged(); }
        else confirmDisconnectAndDelete(deletable, result.getErrorMessage());
        return;
    }
    juce::StringArray names;
    for (const auto& identity : deletable) names.add(session.trackName(identity));
    const bool multiple = deletable.size() > 1;
    juce::Component::SafePointer<Arrangement> safe(this);
    awaitingTrackDeletion = true;
    deleteConfirmation = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(multiple ? "Delete tracks?" : "Delete track?")
        .withMessage("Delete " + names.joinIntoString(", ") + " and all their parts? This can be undone.")
        .withAssociatedComponent(this).withButton("Cancel", 0).withButton(multiple ? "Delete tracks" : "Delete track", 1),
        [safe, deletable](int result)
        {
            if (!safe) return;
            safe->awaitingTrackDeletion = false;
            if (result != 1) return;
            const auto deleted = safe->session.deleteTracks(deletable);
            if (deleted.wasOk()) { if (safe->onChanged) safe->onChanged(); }
            else safe->confirmDisconnectAndDelete(deletable, deleted.getErrorMessage());
        });
}
void Arrangement::confirmDisconnectAndDelete(const std::vector<juce::ValueTree>& targets, juce::String message)
{
    // Incoming routes are never cut silently: the user confirms the explicit disconnect.
    if (awaitingTrackDeletion) return;
    awaitingTrackDeletion = true;
    juce::Component::SafePointer<Arrangement> safe(this);
    deleteConfirmation = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::WarningIcon).withTitle("Disconnect and delete?")
        .withMessage(message + "\n\nDisconnect those routes and delete the channel? This can be undone.")
        .withAssociatedComponent(this).withButton("Cancel", 0).withButton("Disconnect and delete", 1),
        [safe, targets](int result)
        {
            if (!safe) return;
            safe->awaitingTrackDeletion = false;
            if (result == 1) safe->apply(safe->session.deleteTracks(targets, true));
        });
}
void Arrangement::renameFolder(const juce::String& id)
{
    if (session.folder(id).id.isEmpty()) return;
    session.selectFolder(id);
    timeline->beginFolderRename(id);
}
juce::PopupMenu Arrangement::folderMenu(const juce::String& id) const
{
    juce::PopupMenu menu;
    const auto info = session.folder(id);
    if (info.id.isEmpty()) return menu;
    const auto add = [&](int commandID, juce::String label, bool enabled = true, bool ticked = false)
    {
        juce::PopupMenu::Item item(label);
        item.itemID = commandID;
        item.isEnabled = enabled;
        item.isTicked = ticked;
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(commandID);
        menu.addItem(std::move(item));
    };
    menu.addSectionHeader(info.name + (info.hasBus() ? " — bus folder" : " — visual folder"));
    menu.addItem(1, "Rename Folder...");
    menu.addItem(2, "Move Selected Tracks Into This Folder", !session.selectedTrackIdentities().empty());
    // Colours are chosen with the shared picker, never from a fixed list.
    menu.addItem(3, "Folder Colour...");
    menu.addItem(4, "Reset Folder Colour", info.colour.getAlpha() > 0);
    menu.addSeparator();
    add(command::toggleFolder, session.folderCollapsed(id) ? "Expand Folder" : "Collapse Folder");
    add(command::pinToTop, session.folderPinnedTop(id) ? "Unpin Folder from Top" : "Pin Folder to Top", info.parent.isEmpty());
    add(command::moveFolderMembership, "Move Selected Tracks Into This Folder");
    add(command::folderToBus, "Convert to Bus Folder", !info.hasBus());
    add(command::folderToVisual, "Convert to Visual Folder", info.hasBus());
    add(command::saveTrackPreset, juce::String::fromUTF8("Save Folder as Preset…"));
    // D78: its members follow the global transposition unless the folder (or one around it) plays as written.
    {
        juce::PopupMenu::Item item("Follow Global Transposition");
        item.itemID = 5;
        item.isTicked = session.ownFolderFollowsTransposition(id);
        item.isEnabled = !session.isRecording();
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(command::toggleFollowTransposition);
        menu.addItem(std::move(item));
    }
    // D83: the folder and every track in it.
    {
        const bool off = session.folderDisabled(id);
        juce::PopupMenu::Item item(off ? "Enable Folder" : "Disable Folder");
        item.itemID = 6;
        item.isEnabled = !session.isRecording() && session.folderDisablingParent(id).isEmpty();
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(command::toggleTrackEnabled);
        menu.addItem(std::move(item));
    }
    menu.addSeparator();
    add(command::unfoldFolder, "Remove Folder (Keep Tracks)");
    add(command::deleteFolder, "Delete Folder and Tracks...");
    return menu;
}
void Arrangement::showFolderMenu(const juce::String& id, juce::Point<int> position)
{
    timeline->cancel();
    session.selectFolder(id);
    if (const auto info = session.folder(id); info.hasBus())
        for (int i = 0; i < session.trackNames().size(); ++i)
            if (session.trackIdentity(i) == info.bus) session.selectTrack(i);
    session.selectFolder(id);
    if (onChanged) onChanged();
    auto menu = folderMenu(id);
    menu.setLookAndFeel(&getLookAndFeel());
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({position.x, position.y, 1, 1}),
        [safe, id](int result)
        {
            if (!safe || result == 0) return;
            if (result == 1) { safe->renameFolder(id); return; }
            if (result == 2)
            {
                safe->apply(safe->session.moveTracksToFolder(safe->session.selectedTrackIdentities(), id));
                safe->session.selectFolder(id);
                return;
            }
            if (result == 3)
            {
                const auto initial = safe->session.folder(id).colour;
                safe->chooseColour("Folder", initial.getAlpha() > 0 ? initial : safe->session.trackColour({}),
                    [safe, id](juce::Colour colour) { if (safe) safe->apply(safe->session.setFolderColour(id, colour)); });
                return;
            }
            if (result == 4) { safe->apply(safe->session.setFolderColour(id, juce::Colours::transparentBlack)); return; }
            if (result == 5) { safe->apply(safe->session.setFollowsTransposition({}, { id }, !safe->session.ownFolderFollowsTransposition(id))); return; }
            if (result == 6) { safe->apply(safe->session.setTracksDisabled({}, { id }, !safe->session.folderDisabled(id))); return; }
            safe->performFolderCommand(result);
        });
}
void Arrangement::confirmFolderDecision(const juce::String& id, const juce::String& title, const juce::String& message,
                                        const juce::String& action, std::function<void(const juce::String&)> run)
{
    if (awaitingFolderDecision) return;
    awaitingFolderDecision = true;
    juce::Component::SafePointer<Arrangement> safe(this);
    folderConfirmation = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(title).withMessage(message)
        .withAssociatedComponent(this).withButton("Cancel", 0).withButton(action, 1),
        [safe, id, run](int result)
        {
            if (!safe) return;
            safe->awaitingFolderDecision = false;
            if (result == 1 && run) run(id);
        });
}
// D54: every channel with a tick when shown, then the presets. A click toggles one channel.
void Arrangement::showVisibilityMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&getLookAndFeel());
    const auto shortcut = [this](int id) { return commandShortcut ? commandShortcut(id) : juce::String(); };
    menu.addSectionHeader("Shown tracks");
    for (int i = 0; i < session.trackNames().size(); ++i)
    {
        const auto identity = session.trackIdentity(i);
        menu.addItem(1000 + i, session.trackName(identity), true, !session.trackHidden(identity));
    }
    menu.addSeparator();
    juce::PopupMenu::Item all("Show All Tracks");
    all.itemID = command::showAllTracks;
    all.shortcutKeyDescription = shortcut(command::showAllTracks);
    menu.addItem(std::move(all));
    juce::PopupMenu recall;
    const auto presets = session.viewPresets();
    for (int slot = 1; slot <= ProjectSession::viewPresetCount; ++slot)
    {
        const auto found = std::find_if(presets.begin(), presets.end(), [slot](const auto& p) { return p.slot == slot; });
        juce::PopupMenu::Item item(juce::String(slot) + ": " + (found != presets.end() ? found->name : juce::String("(empty)")));
        item.itemID = command::recallViewPreset1 + slot - 1;
        item.isEnabled = found != presets.end();
        item.shortcutKeyDescription = shortcut(item.itemID);
        recall.addItem(std::move(item));
    }
    menu.addSubMenu("Recall View Preset", recall);
    juce::PopupMenu::Item save("Save View Preset...");
    save.itemID = command::saveViewPreset;
    save.shortcutKeyDescription = shortcut(command::saveViewPreset);
    menu.addItem(std::move(save));
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(),
        [safe](int result)
        {
            if (!safe || result == 0) return;
            if (result >= 1000)
            {
                const auto identity = safe->session.trackIdentity(result - 1000);
                if (identity.isValid()) safe->apply(safe->session.setTracksHidden({ identity }, !safe->session.trackHidden(identity)));
                return;
            }
            if (safe->onCommand) safe->onCommand(result);
        });
}
void Arrangement::showSavePresetMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&getLookAndFeel());
    menu.addSectionHeader("Save the shown tracks and folder states to");
    const auto presets = session.viewPresets();
    for (int slot = 1; slot <= ProjectSession::viewPresetCount; ++slot)
    {
        const auto found = std::find_if(presets.begin(), presets.end(), [slot](const auto& p) { return p.slot == slot; });
        menu.addItem(slot, juce::String(slot) + ": " + (found != presets.end() ? found->name + " (replace)" : juce::String("(empty)")));
    }
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(), [safe, presets](int slot)
    {
        if (!safe || slot == 0) return;
        const auto found = std::find_if(presets.begin(), presets.end(), [slot](const auto& p) { return p.slot == slot; });
        auto* window = new juce::AlertWindow("Save view preset " + juce::String(slot), "Name this view.", juce::MessageBoxIconType::NoIcon, safe);
        window->addTextEditor("name", found != presets.end() ? found->name : "View " + juce::String(slot));
        window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        window->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
        window->enterModalState(true, juce::ModalCallbackFunction::create([safe, window, slot](int result)
        {
            if (safe && result == 1) safe->apply(safe->session.saveViewPreset(slot, window->getTextEditorContents("name")));
        }), true);
    });
}
void Arrangement::togglePinTop()
{
    // A selected folder row pins the folder; otherwise the selected root channels.
    if (const auto folder = session.selectedFolder(); folder.isNotEmpty())
    {
        apply(session.setPinnedTop({}, { folder }, !session.folderPinnedTop(folder)));
        return;
    }
    const auto tracks = session.selectedTrackIdentities();
    if (!tracks.empty()) apply(session.setPinnedTop(tracks, {}, !session.pinnedTop(tracks.front())));
}
void Arrangement::performFolderCommand(int id)
{
    const auto target = session.folderTarget();
    switch (id)
    {
        case command::pinToTop: togglePinTop(); return;
        // D94: the folder stays selected, so the command saves it with its tracks.
        case command::saveTrackPreset: if (onCommand) onCommand(id); return;
        case command::newFolder:
        {
            const auto members = session.selectedTrackIdentities();
            if (members.empty()) { if (onError) onError("Select one or more channels to group in a folder."); return; }
            apply(session.createFolder("Folder " + juce::String(session.folders().size() + 1), members));
            return;
        }
        case command::moveFolderMembership:
        {
            // The membership menu lists "no folder" plus every folder; a bus folder also
            // re-routes the moved channels, which the session performs in one transaction.
            juce::PopupMenu menu;
            menu.setLookAndFeel(&getLookAndFeel());
            menu.addSectionHeader("Move " + juce::String(session.selectedTrackIdentities().size()) + " selected channel(s)");
            menu.addItem(1, "No Folder (keep routing)", !session.folderTarget().isEmpty());
            const auto folders = session.folders();
            for (size_t i = 0; i < folders.size(); ++i)
                menu.addItem(static_cast<int>(i) + 10,
                    folders[i].name + (folders[i].hasBus() ? " (bus folder)" : " (visual folder)"),
                    !session.selectedTrackIdentities().empty());
            juce::Component::SafePointer<Arrangement> safe(this);
            const auto members = session.selectedTrackIdentities();
            menu.showMenuAsync(menuAnchor::options(nullptr),
                [safe, members, folders](int result)
                {
                    if (!safe || result == 0) return;
                    const juce::String target = result == 1 ? juce::String()
                        : juce::isPositiveAndBelow(result - 10, static_cast<int>(folders.size()))
                            ? folders[static_cast<size_t>(result - 10)].id : juce::String();
                    safe->apply(safe->session.moveTracksToFolder(members, target));
                });
            return;
        }
        case command::toggleFolder:
        {
            if (target.isEmpty()) { if (onError) onError("Select a folder or a channel inside one."); return; }
            session.setFolderCollapsed(target, !session.folderCollapsed(target));
            session.selectFolder(target);
            if (onChanged) onChanged();
            return;
        }
        case command::folderToBus:
        {
            if (target.isEmpty()) { if (onError) onError("Select a folder to convert."); return; }
            const auto info = session.folder(target);
            if (info.id.isEmpty()) { if (onError) onError("Folder no longer exists."); return; }
            if (info.hasBus()) { if (onError) onError("This folder is already a bus folder."); return; }
            confirmFolderDecision(target, "Convert folder to bus?",
                session.folderOutputPreview(target) + "\n\nSends and effect state are preserved; the conversion is undoable.",
                "Convert to bus", [safe = juce::Component::SafePointer<Arrangement>(this)](const juce::String& id)
                {
                    if (!safe) return;
                    safe->apply(safe->session.convertFolderToBus(id));
                    safe->session.selectFolder(id);
                });
            return;
        }
        case command::folderToVisual:
        {
            if (target.isEmpty()) { if (onError) onError("Select a bus folder to convert."); return; }
            const auto info = session.folder(target);
            if (!info.hasBus()) { if (onError) onError("This folder is already visual-only."); return; }
            const auto conflicts = session.folderConversionConflicts(target);
            if (conflicts.isNotEmpty())
            {
                if (onError) onError("Conversion back needs explicit handling:\n" + conflicts);
                return;
            }
            confirmFolderDecision(target, "Convert bus folder to visual?",
                "Member outputs return to the routing they had before the conversion and the folder bus channel is removed.\n\n"
                + session.folderOutputPreview(target).replace("Bus \"", "the previous output of \""),
                "Convert to visual", [safe = juce::Component::SafePointer<Arrangement>(this)](const juce::String& id)
                {
                    if (!safe) return;
                    safe->apply(safe->session.convertFolderToVisual(id));
                    safe->session.selectFolder(id);
                });
            return;
        }
        case command::unfoldFolder:
        {
            if (target.isEmpty()) { if (onError) onError("Select a folder to remove."); return; }
            confirmFolderDecision(target, "Remove folder?",
                "The folder is removed and its channels are kept, in their current order and routing.",
                "Remove folder", [safe = juce::Component::SafePointer<Arrangement>(this)](const juce::String& id)
                { if (safe) safe->apply(safe->session.removeFolder(id)); });
            return;
        }
        case command::deleteFolder:
        {
            if (target.isEmpty()) { if (onError) onError("Select a folder to delete."); return; }
            const auto info = session.folder(target);
            juce::StringArray names;
            for (const auto& identity : session.folderTracks(target)) names.add(session.trackName(identity));
            confirmFolderDecision(target, "Delete folder and its channels?",
                "This deletes the folder and " + juce::String(names.size()) + " channel(s)"
                + (names.isEmpty() ? juce::String() : ": " + names.joinIntoString(", "))
                + ". Incoming routes are disconnected. This can be undone.",
                "Delete folder and channels", [safe = juce::Component::SafePointer<Arrangement>(this)](const juce::String& id)
                { if (safe) safe->apply(safe->session.deleteFolderWithContents(id)); });
            return;
        }
        default: break;
    }
}
void Arrangement::renameTrack(const juce::ValueTree& identity)
{
    timeline->beginRename(identity);
}
void Arrangement::renamePart(const juce::ValueTree& identity)
{
    timeline->beginPartRename(identity);
}
struct Arrangement::ColourDialogWindow : juce::DialogWindow
{
    // Any close gesture (X, Escape) cancels the preview without touching the model.
    ColourDialogWindow(Arrangement& a, juce::String title, juce::Colour background)
        : DialogWindow(title, background, true, true), owner(a) {}
    void closeButtonPressed() override { owner.cancelColour(); }
    Arrangement& owner;
};
void Arrangement::chooseColour(const juce::String& what, juce::Colour initial, std::function<void(juce::Colour)> applyColour)
{
    if (colourDialog) return;
    timeline->cancel();
    auto* chooser = new ColourPicker(what, initial);
    chooser->onApply = [this](juce::Colour colour) { confirmColour(colour); };
    chooser->onCancel = [this] { cancelColour(); };
    auto* window = new ColourDialogWindow(*this, what + " Colour", palette::background);
    window->setUsingNativeTitleBar(true);
    window->setResizable(true, false);
    window->setContentOwned(chooser, true);
    window->setAssociatedComponent(this);
    window->centreAroundComponent(this, 470, 370);
    window->setVisible(true);
    colourDialog.reset(window);
    colourApply = std::move(applyColour);
}
void Arrangement::chooseTrackColour(const juce::ValueTree& identity)
{
    if (!identity.isValid()) return;
    // The track header and all its parts use the chosen colour.
    chooseColour("Track", session.trackColour(identity), [this, identity](juce::Colour colour)
    { apply(session.setTrackColour(identity, colour)); });
}
void Arrangement::confirmColour(const juce::Colour& colour)
{
    const auto applyColour = std::exchange(colourApply, {});
    cancelColour();
    if (applyColour) applyColour(colour);
}
void Arrangement::cancelColour()
{
    colourApply = {};
    if (colourDialog)
    {
        colourDialog->setVisible(false);
        colourDialog.reset();
    }
}
void Arrangement::setPlayhead(double projectBeat)
{
    timeline->setPlayhead(projectBeat);
    timeline->lane.setPlayhead(projectBeat);
    timeline->markers.setPlayhead(projectBeat);
    timeline->chords.setPlayhead(projectBeat);
    timeline->transposition.setPlayhead(projectBeat);
    timeline->blocks.setPlayhead(projectBeat);
    juce::Rectangle<int> area;
    if (const auto recording = session.recordingPreview())
    {
        if (const auto end = recording->part.start + recording->part.length + 4; end > timeline->axisEnd)
        {
            timeline->axisEnd = end;
            layoutAxis(horizontalView());
        }
        if (const auto rect = timeline->bounds(recording->part); !rect.isEmpty()) area = rect.getSmallestIntegerContainer().expanded(2);
    }
    // D106: each recording audio track's region grows the same way.
    for (const auto& recording : session.audioRecordingPreviews())
    {
        if (const auto end = recording.part.start + recording.part.length + 4; end > timeline->axisEnd)
        {
            timeline->axisEnd = end;
            layoutAxis(horizontalView());
        }
        if (const auto rect = timeline->bounds(recording.part); !rect.isEmpty())
            area = area.isEmpty() ? rect.getSmallestIntegerContainer().expanded(2) : area.getUnion(rect.getSmallestIntegerContainer().expanded(2));
    }
    // Only the growing take changes; its previous area also clears a shrink (a loop pass) and the end of recording.
    if (!area.isEmpty() || !recordingArea.isEmpty()) timeline->repaint(area.getUnion(recordingArea));
    recordingArea = area;
}
void Arrangement::revealPlayhead(double projectBeat)
{
    const auto x = timeline->xOfBeatExact(projectBeat);
    const int viewX = viewport.getViewPositionX();
    if (x >= viewX + timeline->labelWidth && x < viewX + viewport.getMaximumVisibleWidth() - 8) return;
    // Past the content the timeline grows by a page, as it does for a recording, so the view can follow.
    timeline->axisEnd = std::max(timeline->axisEnd, projectBeat + viewport.getMaximumVisibleWidth() / timeline->scale);
    layoutAxis(x + timeline->axisOffset - timeline->labelWidth - 24);
}
void Arrangement::showNoteLength(double beats)
{
    const double values[] { 0.25, 0.5, 1, 2, 4 };
    for (int i = 0; i < 5; ++i)
        if (std::abs(values[i] - beats) < 1.0e-9) noteLengthBox.setSelectedId(i + 1, juce::dontSendNotification);
}
void Arrangement::refresh()
{
    bool inlineTrack = false;
    for (int i = 0; i < session.trackNames().size(); ++i) inlineTrack |= session.inlineEditing(session.trackIdentity(i));
    noteLengthBox.setVisible(inlineTrack);
    timeline->setScale(session.viewZoom().arrangementPixelsPerBeat);
    updateWaveformZoomButton();
    gainLinesButton.setToggleState(session.showGainLines(), juce::dontSendNotification);
    syncGrid();
    setPlayhead(session.positionInBeats());
    timeline->cancel();
    timeline->lane.refresh();
    timeline->markers.refresh();
    timeline->chords.refresh();
    timeline->transposition.refresh();
    timeline->blocks.refresh();
    displayed = session.parts();
    const auto names = session.trackNames();
    timeline->setTitle(names.isEmpty() ? "No tracks yet. Add a track or import MIDI." : "MIDI arrangement");
    double end = 32;
    for (const auto& part : displayed)
        end = std::max(end, part.start + part.length + 16);
    timeline->rebuildRows();
    timeline->axisEnd = end;
    timeline->setSize(timeline->getWidth(), std::max(viewport.getMaximumVisibleHeight(), timeline->contentHeight()));
    layoutAxis(horizontalView());
    timeline->updateControls();
    timeline->repaint();
    updateFitButtons();
}
void Arrangement::setScale(double pixelsPerBeat, double view)
{
    auto zoom = session.viewZoom();
    zoom.arrangementPixelsPerBeat = pixelsPerBeat;
    session.setViewZoom(zoom);
    refresh();
    layoutAxis(view);
}
double Arrangement::horizontalView() const { return viewport.getViewPositionX() + timeline->axisOffset; }
void Arrangement::scrollHorizontally(double view) { layoutAxis(view); }
void Arrangement::layoutAxis(double wanted)
{
    auto& t = *timeline;
    const double visible = viewport.getMaximumVisibleWidth();
    const double total = std::max(visible, std::round(t.labelWidth + t.axisEnd * t.scale));
    const double view = std::clamp(std::round(wanted), 0.0, std::max(0.0, total - visible));
    // While the arrangement fits in the window, the window is the arrangement (offset 0), as before D105.
    double width = total, offset = 0;
    if (total > Timeline::axisWindow)
    {
        // The window stays put while the view is at least a page inside it (or at the arrangement's end), so drags
        // and scrolling keep their coordinates; past that it re-centres on the view by whole pixels. During a drag it
        // moves only when the view would leave it.
        width = Timeline::axisWindow;
        offset = std::clamp(t.axisOffset, 0.0, total - width);
        const auto at = view - offset;
        const bool dragging = juce::Desktop::getInstance().getMainMouseSource().isDragging();
        const auto margin = dragging ? 0.0 : visible;
        const bool keep = (at >= margin || offset <= 0) && (at + visible + margin <= width || offset >= total - width)
                       && at >= 0 && at + visible <= width;
        if (!keep) offset = std::clamp(std::round(view - (width - visible) / 2), 0.0, total - width);
    }
    const bool moved = offset != t.axisOffset;
    t.axisOffset = offset;
    const juce::ScopedValueSetter<bool> laying(layingAxis, true);
    if (t.getWidth() != static_cast<int>(width)) t.setSize(static_cast<int>(width), t.getHeight());
    viewport.setViewPosition(static_cast<int>(view - offset), viewport.getViewPositionY());
    if (moved)
    {
        t.updateControls();
        t.repaint();
    }
    scrollBars.update();
}
void Arrangement::zoom(double factor, std::optional<int> anchorX)
{
    // The track column is sticky, so viewport x maps to content x + scroll.
    const auto anchor = anchorX.value_or(timeline->labelWidth);
    const auto beat = timeline->beatOfX(viewport.getViewPositionX() + anchor);
    const auto scale = std::clamp(timeline->scale * factor, ProjectSession::ViewZoom::minArrangement,
                                  ProjectSession::ViewZoom::maxArrangement);
    setScale(scale, timeline->labelWidth + beat * scale - anchor);
}
void Arrangement::zoomTracks(bool in, std::optional<int> anchorY)
{
    std::vector<std::pair<juce::ValueTree, int>> heights;
    double ratio = 0;
    for (int i = 0; i < session.trackNames().size(); ++i)
    {
        const auto track = session.trackIdentity(i);
        const auto height = session.trackHeight(track);
        // Every step moves at least one pixel, so small tracks still grow and shrink.
        const auto next = std::clamp(in ? std::max(height + 1, juce::roundToInt(height * 1.25))
                                        : std::min(height - 1, juce::roundToInt(height / 1.25)),
                                     trackHeight::minimum, trackHeight::maximum);
        heights.emplace_back(track, next);
        if (next != height && ratio == 0) ratio = static_cast<double>(next) / height;
    }
    if (ratio == 0) return; // Every track is already at the limit: no undo step.
    const auto header = timeline->headerHeight();
    const auto anchor = anchorY.value_or(header);
    const auto content = viewport.getViewPositionY() + anchor - header;
    const auto result = session.setTrackHeights(heights);
    apply(result);
    if (result.failed()) return;
    refresh();
    viewport.setViewPosition(viewport.getViewPositionX(), std::max(0, juce::roundToInt(content * ratio) + header - anchor));
}
std::map<juce::String, juce::ValueTree> Arrangement::tracksById() const
{
    std::map<juce::String, juce::ValueTree> tracks;
    for (int i = 0, count = session.trackNames().size(); i < count; ++i)
    {
        const auto track = session.trackIdentity(i);
        tracks.emplace(track[tracktion::IDs::id].toString(), track);
    }
    return tracks;
}
Arrangement::Fit Arrangement::fitState(bool width, const std::vector<juce::String>& tracks) const
{
    if (width) return { timeline->scale, horizontalView(), viewport.getMaximumVisibleWidth(), {} };
    Fit fit { 0, static_cast<double>(viewport.getViewPositionY()), viewport.getMaximumVisibleHeight(), {} };
    if (tracks.empty()) return fit;
    const auto byId = tracksById();
    for (const auto& id : tracks)
        if (const auto found = byId.find(id); found != byId.end()) fit.heights.emplace_back(id, session.trackHeight(found->second));
    return fit;
}
bool Arrangement::restoreFit(int id)
{
    if (!fitActive(id)) return false;
    auto& fits = session.arrangementFits();
    if (id == command::fitArrangementWidth)
    {
        fits.afterWidth.active = false;
        setScale(fits.beforeWidth.scale, fits.beforeWidth.view);
    }
    else
    {
        fits.afterHeight.active = false;
        std::vector<std::pair<juce::ValueTree, int>> heights;
        const auto byId = tracksById();
        for (const auto& [track, height] : fits.beforeHeight.heights)
            if (const auto found = byId.find(track); found != byId.end()) heights.emplace_back(found->second, height);
        apply(session.setTrackHeights(heights));
        refresh();
        viewport.setViewPosition(viewport.getViewPositionX(), static_cast<int>(fits.beforeHeight.view));
    }
    updateFitButtons();
    return true;
}
void Arrangement::forgetEndedFits()
{
    auto& fits = session.arrangementFits();
    fits.afterWidth.active = fitActive(command::fitArrangementWidth);
    fits.afterHeight.active = fitActive(command::fitArrangementHeight);
}
void Arrangement::restoreFitView()
{
    const auto& fits = session.arrangementFits();
    if (fits.afterWidth.active) layoutAxis(fits.afterWidth.view);
    if (fits.afterHeight.active) viewport.setViewPosition(viewport.getViewPositionX(), static_cast<int>(fits.afterHeight.view));
    updateFitButtons();
}
void Arrangement::fitWidth()
{
    if (restoreFit(command::fitArrangementWidth)) return;
    const auto parts = session.parts();
    auto end = session.projectRange().end;
    for (const auto& part : parts) end = std::max(end, part.start + part.length);
    // An empty project still shows its first 16 bars.
    if (parts.empty())
        if (const auto bars = session.barsInRange(0, 16 * 256.0); bars.size() >= 16) end = std::max(end, bars[15].start + bars[15].length);
    const auto width = viewport.getMaximumVisibleWidth() - timeline->labelWidth;
    if (!(end > 0) || width <= 0) return;
    auto& fits = session.arrangementFits();
    fits.beforeWidth = fitState(true);
    setScale(width / end, 0);
    fits.afterWidth = fitState(true);
    fits.afterWidth.active = true;
    updateFitButtons();
}
std::vector<int> Arrangement::fitHeightRows() const
{
    // Every visible channel row, whatever the selection; folder headers never count.
    std::vector<int> all;
    for (int r = 0; r < static_cast<int>(timeline->rows.size()); ++r)
    {
        const auto& row = timeline->rows[static_cast<size_t>(r)];
        if (!row.isFolder && row.track >= 0) all.push_back(r);
    }
    return all;
}
void Arrangement::fitHeight()
{
    if (restoreFit(command::fitArrangementHeight)) return;
    const auto targets = fitHeightRows();
    if (targets.empty()) return;
    auto& t = *timeline;
    const auto isTarget = [&targets](int r) { return std::find(targets.begin(), targets.end(), r) != targets.end(); };
    // The span from the first to the last scrolling target fills the area under the sticky header;
    // the rows in between that are not targets, and the sticky pinned block, keep their height.
    int first = -1, last = -1, others = 0;
    for (const auto r : targets) if (r < t.pinnedStart) { if (first < 0) first = r; last = r; }
    for (int r = 0; r < static_cast<int>(t.rows.size()); ++r)
        if (!isTarget(r) && ((first >= 0 && r > first && r < last) || r >= t.pinnedStart)) others += t.height(r);
    const auto available = viewport.getMaximumVisibleHeight() - t.headerHeight() - others;
    const auto height = std::clamp(available / static_cast<int>(targets.size()), trackHeight::minimum, trackHeight::maximum);
    std::vector<juce::String> tracks;
    std::vector<std::pair<juce::ValueTree, int>> fitted;
    for (const auto r : targets)
    {
        const auto track = session.trackIdentity(t.rows[static_cast<size_t>(r)].track);
        tracks.push_back(track[tracktion::IDs::id].toString());
        fitted.emplace_back(track, height);
    }
    const auto before = fitState(false, tracks);
    const auto result = session.setTrackHeights(fitted);
    apply(result);
    if (result.failed()) return;
    refresh();
    if (first >= 0) viewport.setViewPosition(viewport.getViewPositionX(), t.top(first) - t.headerHeight());
    auto& fits = session.arrangementFits();
    fits.beforeHeight = before;
    fits.afterHeight = fitState(false, tracks);
    fits.afterHeight.active = true;
    updateFitButtons();
}
void Arrangement::resized()
{
    // One tool row above the timeline and nothing else: parts and tracks are chosen on the surface
    // itself (click, context menu, inline rename), so no selector row duplicates the model.
    auto row = getLocalBounds().removeFromTop(28);
    int x = 0;
    // D77: the Show Gain Lines toggle right after Paint (composer, 2026-11-19).
    for (auto* button : std::initializer_list<juce::Button*> { &selectButton, &drawButton, &paintButton, &gainLinesButton, &eraseButton, &cutButton, &glueButton, &shapeButton })
    { button->setBounds(row.getX() + x, row.getY(), 28, 28); x += 32; }
    // The board: the shape menu right beside the Shape tool, then the project grid.
    shapeMenu.setBounds(row.getX() + x + 2, row.getY() + 2, 150, 24);
    x += 162;
    snapLabel.setBounds(row.getX() + x, row.getY() + 2, 40, 24);
    x += 40;
    gridBox.setBounds(row.getX() + x, row.getY() + 2, 112, 24);
    gridFeelBox.setBounds(row.getX() + x + 118, row.getY() + 2, 92, 24);
    x += 216;
    noteLengthBox.setBounds(row.getX() + x + 8, row.getY() + 2, 96, style::metrics::controlHeight);
    fitHeightButton.setBounds(row.removeFromRight(28));
    row.removeFromRight(4);
    fitWidthButton.setBounds(row.removeFromRight(28));
    scrollBars.layout({ 0, 36, getWidth(), getHeight() - 36 });
    setTrackColumnWidth(trackColumnWidth());
    refresh();
}
}
