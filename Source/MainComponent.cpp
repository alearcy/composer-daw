#include "MainComponent.h"
#include "TrackDisable.h"
#include "ProjectPackage.h"
#include "AudioImportViews.h"
#include "GridControls.h"
#include "AudioInputPermission.h"
#include "TrackCreationMenu.h"
#include "AudioSettingsPanel.h"
#include "SettingsPanel.h"
#include "MarkerList.h"
#include "MenuAnchor.h"
#include "PluginPicker.h"
#include "SidechainHeader.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>
#include <optional>

namespace composer
{
namespace
{
// D93: Add Multiple Tracks. A view of one ProjectSession::NewTracks request; the session creates.
struct AddTracksPanel final : juce::Component
{
    AddTracksPanel(ProjectSession& s, Arrangement& a) : session(s), arrangement(a)
    {
        for (auto* label : { &typeLabel, &countLabel, &nameLabel, &colourLabel, &outputLabel, &instrumentLabel })
            addAndMakeVisible(*label);
        // D100: four kinds in one segmented row; the instrument row stays in place for MIDI only.
        type.setSelected(0);
        type.setTitle("Track type");
        type.onSelect = [this](int) { update(); };
        count.setRange(1, 64, 1);
        count.setValue(1, juce::dontSendNotification);
        count.setSliderStyle(juce::Slider::IncDecButtons);
        count.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 48, 24);
        count.setTitle("Number of tracks");
        name.setTitle("Base name");
        colour.setTitle("Track colour");
        colour.onClick = [this]
        {
            juce::Component::SafePointer<AddTracksPanel> safe(this);
            arrangement.chooseColour("New tracks", chosen.getAlpha() > 0 ? chosen : juce::Colours::grey,
                [safe](juce::Colour picked) { if (safe) { safe->chosen = picked; safe->update(); } });
        };
        clearColour.onClick = [this] { chosen = {}; update(); };
        output.setTitle("Output");
        output.addItem("Master", 1);
        for (const auto& bus : session.busTracks())
        {
            buses.push_back(bus);
            output.addItem(session.trackName(bus), 100 + static_cast<int>(buses.size()) - 1);
        }
        output.addItem("New bus", 2);
        output.setSelectedId(1, juce::dontSendNotification);
        folder.setTitle("Put in a new folder");
        instrument.setTitle("Instrument");
        instrument.addItem("None", 1);
        for (const auto& description : session.instruments())
        {
            instruments.add(description);
            instrument.addItem(description.name, 100 + instruments.size() - 1);
        }
        instrument.setSelectedId(1, juce::dontSendNotification);
        for (juce::Component* control : { static_cast<juce::Component*>(&type), static_cast<juce::Component*>(&count),
                                         static_cast<juce::Component*>(&name), static_cast<juce::Component*>(&colour),
                                         static_cast<juce::Component*>(&clearColour), static_cast<juce::Component*>(&output),
                                         static_cast<juce::Component*>(&folder), static_cast<juce::Component*>(&instrument),
                                         static_cast<juce::Component*>(&cancel), static_cast<juce::Component*>(&create) })
            addAndMakeVisible(*control);
        create.addShortcut(juce::KeyPress(juce::KeyPress::returnKey));
        cancel.addShortcut(juce::KeyPress(juce::KeyPress::escapeKey));
        create.onClick = [this] { if (onCreate) onCreate(); };
        cancel.onClick = [this] { if (onClose) onClose(); };
        setSize(440, 330);
        update();
    }
    ProjectSession::TrackRole role() const
    {
        return type.getSelected() == 2 ? ProjectSession::TrackRole::fx
             : type.getSelected() == 3 ? ProjectSession::TrackRole::bus : ProjectSession::TrackRole::hybrid;
    }
    bool midiKind() const { return type.getSelected() == 0; }
    ProjectSession::NewTracks request() const
    {
        ProjectSession::NewTracks result;
        result.role = role();
        result.kind = type.getSelected() == 1 ? ProjectSession::TrackKind::audio : ProjectSession::TrackKind::midi;
        result.count = static_cast<int>(count.getValue());
        result.baseName = name.getText();
        result.colour = chosen;
        result.newBus = output.getSelectedId() == 2;
        if (const int index = output.getSelectedId() - 100; juce::isPositiveAndBelow(index, static_cast<int>(buses.size())))
            result.output = buses[static_cast<size_t>(index)];
        result.folder = folder.getToggleState();
        return result;
    }
    std::optional<juce::PluginDescription> chosenInstrument() const
    {
        const int index = instrument.getSelectedId() - 100;
        if (!midiKind() || !juce::isPositiveAndBelow(index, instruments.size())) return {};
        return instruments[index];
    }
    void update()
    {
        const bool musical = role() == ProjectSession::TrackRole::hybrid;
        // Pinned FX/bus channels live outside folders and host no instrument.
        folder.setEnabled(musical);
        if (!musical) folder.setToggleState(false, juce::dontSendNotification);
        instrument.setEnabled(midiKind());
        instrument.setTooltip(midiKind() ? juce::String() : juce::String("MIDI tracks only"));
        instrumentLabel.setEnabled(midiKind());
        name.setTextToShowWhenEmpty(musical ? "Track" : role() == ProjectSession::TrackRole::fx ? "FX" : "Bus",
                                    juce::Colours::grey);
        colour.setButtonText(chosen.getAlpha() > 0 ? "Choose..." : "Default");
        colour.setColour(juce::TextButton::buttonColourId, chosen.getAlpha() > 0 ? chosen
            : getLookAndFeel().findColour(juce::TextButton::buttonColourId));
        clearColour.setEnabled(chosen.getAlpha() > 0);
    }
    void resized() override
    {
        auto area = getLocalBounds().reduced(16);
        const auto row = [&](juce::Label& label, juce::Component& field)
        {
            auto line = area.removeFromTop(28);
            area.removeFromTop(8);
            label.setBounds(line.removeFromLeft(100));
            field.setBounds(line);
            return line;
        };
        row(typeLabel, type);
        row(countLabel, count);
        row(nameLabel, name);
        auto colourLine = area.removeFromTop(28);
        area.removeFromTop(8);
        colourLabel.setBounds(colourLine.removeFromLeft(100));
        clearColour.setBounds(colourLine.removeFromRight(70));
        colourLine.removeFromRight(8);
        colour.setBounds(colourLine);
        row(outputLabel, output);
        auto folderLine = area.removeFromTop(28);
        area.removeFromTop(8);
        folder.setBounds(folderLine.withTrimmedLeft(100));
        row(instrumentLabel, instrument);
        auto buttons = area.removeFromBottom(30);
        create.setBounds(buttons.removeFromRight(100));
        buttons.removeFromRight(8);
        cancel.setBounds(buttons.removeFromRight(100));
    }
    ProjectSession& session;
    Arrangement& arrangement;
    juce::Label typeLabel { {}, "Type" }, countLabel { {}, "Count" }, nameLabel { {}, "Name" },
                colourLabel { {}, "Colour" }, outputLabel { {}, "Output" }, instrumentLabel { {}, "Instrument" };
    style::SegmentedControl type { { "MIDI", "Audio", "FX", "Bus" } };
    juce::ComboBox output, instrument;
    juce::Slider count;
    juce::TextEditor name;
    juce::TextButton colour, clearColour { "Clear" }, cancel { "Cancel" }, create { "Create" };
    juce::ToggleButton folder { "Put in a new folder" };
    juce::Colour chosen;
    std::vector<juce::ValueTree> buses;
    juce::Array<juce::PluginDescription> instruments;
    std::function<void()> onCreate, onClose;
};
}
MainComponent::MainComponent(const juce::File& settingsDirectory)
    : commands(settingsDirectory.getChildFile("keybindings.xml")), session(settingsDirectory), roll(session), arrangement(session), strip(session)
{
    setLookAndFeel(&look);
    // JUCE resolves every font's typeface through the default look and feel (installed by defaultLook):
    // the kit's makes it the system UI font (SF Pro) everywhere, menus and dialogs included. Drop any
    // typeface resolved before.
    juce::Typeface::clearTypefaceCache();

    // F05: the macOS system bar (installed once the registry exists), the drawn bar elsewhere.
    menuModel = std::make_unique<AppMenuModel>(*this);
   #if ! JUCE_MAC
    menuBar.setModel(menuModel.get());
    menuBar.setTitle("Application menu");
    addAndMakeVisible(menuBar);
   #endif
    addAndMakeVisible(commandsButton);
    for (auto* button : { &duplicateButton, &deleteButton })
    {
        addAndMakeVisible(button);
        button->setTitle(button->getButtonText());
        button->setMouseClickGrabsKeyboardFocus(false);
    }
    for (auto* button : { &rewindButton, &playButton, &playModeButton, &stopButton, &recordButton, &captureButton, &punchButton, &loopButton, &metronomeButton })
    {
        addAndMakeVisible(button);
        button->setClickingTogglesState(false);
    }
    for (auto* button : { &rollSelectButton, &rollDrawButton, &rollPaintButton, &rollEraseButton, &rollCutButton, &rollShapeButton })
    {
        addAndMakeVisible(button);
        button->setClickingTogglesState(true);
        button->setRadioGroupId(3);
    }
    rollSelectButton.onClick = [this] { roll.setTool(PianoRoll::Tool::select); roll.focusEditor(); updateToolStates(); };
    rollDrawButton.onClick = [this] { roll.setTool(PianoRoll::Tool::draw); roll.focusEditor(); updateToolStates(); };
    rollPaintButton.onClick = [this] { roll.setTool(PianoRoll::Tool::paint); roll.focusEditor(); updateToolStates(); };
    rollEraseButton.onClick = [this] { roll.setTool(PianoRoll::Tool::erase); roll.focusEditor(); updateToolStates(); };
    rollCutButton.onClick = [this] { roll.setTool(PianoRoll::Tool::cut); roll.focusEditor(); updateToolStates(); };
    rollShapeButton.onClick = [this] { roll.setTool(PianoRoll::Tool::shape); roll.focusEditor(); updateToolStates(); };
    addAndMakeVisible(rollShapeMenu);
    rollShapeMenu.onCommand = [this](int id)
    {
        commands.invoke(id);
        roll.setTool(PianoRoll::Tool::shape);
        updateToolStates();
    };
    rollShapeMenu.shortcut = [this](int id) { return commands.shortcut(id); };
    for (auto* label : { &subtitle, &selectedCount, &inspectorTitle, &status, &help, &snapLabel, &lengthLabel })
        addAndMakeVisible(label);
   #if JUCE_MAC
    subtitle.setVisible(false); // F05: the window title carries the project name.
   #endif
    addAndMakeVisible(roll);
    addAndMakeVisible(arrangement);
    // The strip scrolls inside its own column so every section stays reachable at the minimum size.
    inspectorViewport.setScrollBarsShown(true, false);
    inspectorViewport.setScrollBarThickness(8);
    inspectorViewport.setViewedComponent(&strip, false);
    inspectorViewport.setTitle("Channel strip inspector");
    addAndMakeVisible(inspectorViewport);
    addChildComponent(playlistPanel);
    playlistPanel.onChanged = [this] { refresh(); };
    playlistPanel.onError = [this](juce::String text) { showResult(juce::Result::fail(text)); };
    playlistPanel.onCommand = [this](int id) { commands.invoke(id); };
    playlistPanel.commandShortcut = [this](int id) { return commands.shortcut(id); };
    addChildComponent(monitorFxPanel);
    monitorFxPanel.onError = [this](juce::String text) { showResult(juce::Result::fail(text)); };
    monitorFxPanel.onCommand = [this](int id) { commands.invoke(id); };
    monitorFxPanel.commandShortcut = [this](int id) { return commands.shortcut(id); };
    // D94: the Browser shares the right dock.
    addChildComponent(browser);
    addAndMakeVisible(browserButton);
    browserButton.setTitle("Show browser");
    browserButton.setClickingTogglesState(false);
    browserButton.setMouseClickGrabsKeyboardFocus(false);
    browserButton.onClick = [this] { commands.invoke(command::showBrowser); };
    browser.onCommand = [this](int id) { commands.invoke(id); };
    browser.commandShortcut = [this](int id) { return commands.shortcut(id); };
    browser.onLayoutChanged = [this] { resized(); };
    const auto selectedName = [this] { const auto t = session.selectedTrackIdentity(); return t.isValid() ? session.trackName(t) : juce::String(); };
    for (auto* list : { &browser.trackPresets(), &browser.rackPresets() })
    {
        list->trackName = selectedName;
        list->onResult = [this](const juce::Result& result) { if (result.failed()) showResult(result); };
    }
    browser.trackPresets().onInsert = [this](const juce::ValueTree& preset, const juce::String&)
    {
        const auto [index, folder] = belowSelection();
        insertTrackPreset(preset, index, folder);
    };
    browser.rackPresets().onInsert = [this](const juce::ValueTree& preset, const juce::String& name) { rackEditor.insertPreset(preset, name); refresh(); };
    browser.pluginList().onInsert = [this](const juce::PluginDescription& plugin) { insertPlugin(plugin); };
    browser.pluginList().onRescan = [this] { commands.invoke(command::discoverPlugins); };
    // D05: Return or a double-click in the Audio segment imports onto the selected track at the playhead.
    browser.audioFiles().onImport = [this](const juce::Array<juce::File>& files)
    {
        const auto track = session.selectedTrackIdentity();
        const bool holds = track.isValid() && session.role(track) == ProjectSession::TrackRole::hybrid;
        importAudioFiles(files, holds ? track : juce::ValueTree(), session.positionInBeats());
    };
    browser.audioFiles().onCommand = [this](int id) { commands.invoke(id); };
    browser.audioFiles().commandShortcut = [this](int id) { return commands.shortcut(id); };
    trackSaver.onResult = [this](const juce::Result& result) { showResult(result); };
    trackSaver.onSaved = [this] { browser.trackPresets().rescan(); };
    session.monitorFx().onChanged = [this] { updateMonitorFx(); };
    strip.onInputMenu = [this] { showTrackRouting(true, menuAnchor::clicked()); };
    strip.onInstrumentMenu = [this] { showInstrumentMenu(menuAnchor::clicked()); };
    strip.onOutputMenu = [this] { showBusOutputMenu(menuAnchor::clicked()); };
    strip.onSendsMenu = [this] { showSendsMenu(menuAnchor::clicked()); };
    strip.onNewSend = [this] { showNewFxSendMenu(menuAnchor::clicked()); };
    strip.onEffectMenu = [this](int slot)
    {
        // UI10.7: "Add audio effect…" and the mixer's "+" open the picker at once; a slot keeps its menu.
        if (slot < 0) showEffectPicker(-1, menuAnchor::clicked());
        else showEffectMenu(slot, menuAnchor::clicked());
    };
    strip.onInstrumentPick = [this] { showInstrumentPicker(menuAnchor::clicked()); };
    strip.onEffectBypass = [this](int slot) { toggleEffectBypass(slot); };
    strip.onEffectOpen = [this](int slot) { openEffectEditor(slot); };
    strip.onInstrumentBypass = [this] { toggleInstrumentBypass(); };
    strip.onEffectMove = [this](int slot, int delta) { moveEffect(slot, delta); };
    strip.onResult = [this](const juce::Result& result) { showResult(result); };
    strip.onChanged = [this] { refresh(); };
    strip.onLayoutChanged = [this] { resized(); };
    // D56: the mixer's strips ask the same host menus as the inspector, on their own channel.
    addChildComponent(mixer);
    mixer.onInputMenu = strip.onInputMenu;
    mixer.onInstrumentMenu = strip.onInstrumentMenu;
    mixer.onInstrumentPick = strip.onInstrumentPick;
    mixer.onOutputMenu = strip.onOutputMenu;
    mixer.onSendsMenu = strip.onSendsMenu;
    mixer.onEffectMenu = strip.onEffectMenu;
    mixer.onEffectBypass = strip.onEffectBypass;
    mixer.onEffectOpen = strip.onEffectOpen;
    mixer.onInstrumentBypass = strip.onInstrumentBypass;
    mixer.onResult = strip.onResult;
    mixer.onChanged = [this] { refresh(); };
    mixer.onTrackMenu = [this](const juce::ValueTree& track, juce::Point<int> screen) { arrangement.showTrackMenu(track, screen); };
    mixer.onEmptySpaceMenu = [this](juce::Point<int> screen) { showTrackCreationMenu(screen); };
    // D62: every mode chip (header, strip, inspector) opens the same menu of registry commands.
    const auto modeMenu = [this](const juce::ValueTree& track, juce::Component& chip) { showAutomationModeMenu(track, chip); };
    arrangement.onAutomationModeMenu = mixer.onAutomationModeMenu = strip.onAutomationModeMenu = modeMenu;
    strip.onRecordModeMenu = [this](const juce::ValueTree& track, juce::Component& anchor) { showTrackRecordModeMenu(track, anchor); };
    session.onAutomationStatus = [this](const juce::String& text) { showStatus(text); };
    // D56: Editor and Mixer sit side by side in the status row; each toggles its own view.
    addAndMakeVisible(inspectorButton);
    inspectorButton.setTitle("Channel strip");
    inspectorButton.setClickingTogglesState(false);
    inspectorButton.onClick = [this] { commands.invoke(command::trackInspector); };
    addAndMakeVisible(mixerButton);
    mixerButton.setTitle("Mixer");
    mixerButton.setClickingTogglesState(false);
    mixerButton.onClick = [this] { commands.invoke(command::showMixer); };
    // D59: FX Racks is the third tab, beside the mixer.
    addAndMakeVisible(racksButton);
    racksButton.setTitle("FX Racks");
    racksButton.setClickingTogglesState(false);
    racksButton.onClick = [this] { commands.invoke(command::showFxRacks); };
    addChildComponent(rackEditor);
    // D87: the ARA editor in the editor panel. The plugin's editor is the window Tracktion creates for it.
    addChildComponent(araPanel);
    session.embeddedPluginEditor = [this](tracktion::Plugin& plugin) { return araPanel.createEmbedded(plugin); };
    araPanel.onRemoveAra = [this] { commands.invoke(command::araRemove); };
    araPanel.removeShortcut = [this] { return commands.shortcut(command::araRemove); };
    araPanel.onMinimumChanged = [this] { resized(); repaint(); };
    addChildComponent(audioPanel);
    audioPanel.onStatus = [this](const juce::String& text) { showStatus(text); };
    audioPanel.onDeleteKey = [this] { commands.invoke(command::deleteAudioMarkers); };
    audioPanel.onToggleGainLines = [this] { commands.invoke(command::showEditorGainLines); }; // D77: the editor's own
    audioPanel.stretchModeMenu = [this] { auto menu = arrangement.stretchModeMenu(); bindToRegistry(menu); return menu; }; // D75
    rackEditor.onResult = [this](const juce::Result& result) { showResult(result); };
    rackEditor.onChanged = [this] { refresh(); };
    rackEditor.onChooseColour = [this](const juce::String& what, juce::Colour initial, std::function<void(juce::Colour)> apply)
    { arrangement.chooseColour(what, initial, std::move(apply)); };
    // D59.2: a learned controller, a touch in map mode or a learn landed outside a UI gesture.
    session.onMacrosChanged = [this] { refresh(); };
    arrangement.onMacrosChanged = [this] { refresh(); };
    rackEditor.onDiscoverPlugins = [this] { commands.invoke(command::discoverPlugins); };
    rackEditor.onPresetSaved = [this] { browser.rackPresets().rescan(); };
    rackEditor.onInstrumentDropped = [this](const juce::ValueTree& track, const juce::PluginDescription& plugin) { dropInstrument(track, plugin); };
    rackEditor.invokeCommand = [this](int id) { return commands.invoke(id); };
    rackEditor.onPluginFocused = [this](const juce::String& plugin) { focusPlugin(plugin); };
    session.onRecoveryWarning = [this](const juce::String& text) { showStatus(text, true); };
    session.onLowLatencyFailed = [this](const juce::String& text) { showStatus(text, true); refresh(); };
    // D88: a failed load quarantined a plugin while the project was open: the status row says so.
    session.onPluginQuarantined = [this](const juce::String& text)
    {
        showStatus(text, true);
        refresh();
        if (quarantineList) quarantineList->refresh();
    };
    rackEditor.shortcutFor = [this](int id) { return commands.shortcut(id); };
    // A detached rack window owns its keys (Delete, Duplicate in the racks context) and passes the rest on.
    rackEditor.onWindowKey = [this](const juce::KeyPress& key) { return dispatchCommandKey(key, commandContext()); };
    addChildComponent(mixerSectionsButton);
    mixerSectionsButton.setTitle("Mixer sections");
    mixerSectionsButton.onClick = [this]
    {
        mixerSectionsMenu().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&mixerSectionsButton),
            [safe = juce::Component::SafePointer<MainComponent>(this)](int id) { if (safe && id != 0) safe->commands.invoke(id); });
    };
    arrangement.onChanged = [this] { roll.cancelGesture(); refresh(); };
    // D44: both rulers open the same registry menu of timeline rows.
    arrangement.rulerRowsMenu = [this] { return rulerRowsMenu(); };
    arrangement.onCommand = [this](int id) { commands.invoke(id); };
    arrangement.onEmptySpaceMenu = [this](juce::Point<int> screen) { showTrackCreationMenu(screen); };
    arrangement.onTrackPresetDropped = [this](const juce::ValueTree& preset, int index, const juce::String& folder) { insertTrackPreset(preset, index, folder); };
    arrangement.onInstrumentDropped = [this](const juce::ValueTree& track, const juce::PluginDescription& plugin) { dropInstrument(track, plugin); };
    // D05: Finder and Browser drops of audio files; the progress call-out's Cancel.
    arrangement.onAudioDropped = [this](const juce::Array<juce::File>& files, const juce::ValueTree& track, double beat)
    { importAudioFiles(files, track, beat); };
    arrangement.onCancelImport = [this] { commands.invoke(command::cancelAudioImport); };
    arrangement.onRackPresetDropped = [this](const juce::ValueTree& preset, const juce::String& name, const juce::ValueTree& track, int index, const juce::String& folder)
    { dropRackPreset(preset, name, track, index, folder); };
    mixer.onRackPresetDropped = arrangement.onRackPresetDropped;
    mixer.onTrackPresetDropped = arrangement.onTrackPresetDropped;
    mixer.onInstrumentDropped = arrangement.onInstrumentDropped;
    roll.onRulerMenu = [this](juce::Point<int> screen) { showRulerRowsMenu(screen); };
    roll.onNoteMenu = [this](juce::Point<int> screen) { showNoteContextMenu(screen); };
    addAndMakeVisible(editorButton);
    addChildComponent(closeEditorButton);
    closeEditorButton.onClick = [this] { setEditorOpen(false); };
    addChildComponent(editorDivider);
    editorButton.setTitle("Editor");
    editorButton.setClickingTogglesState(false);
    editorButton.onClick = [this] { commands.invoke(command::toggleEditor); };
    editorDivider.setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    editorDivider.setTitle("Resize MIDI editor");
    editorDivider.onDrag = [this](int delta)
    {
        if (delta == 0) dragStartHeight = lowerPanelHeight();
        const int height = std::clamp(dragStartHeight - delta, editorMinimum(), std::max(editorMinimum(), getHeight() - 394));
        (session.racksShown() ? racksHeight : araShown() ? araHeight : editorHeight) = height;
        resized();
        repaint();
    };
    arrangement.onOpenEditor = [this] { session.setMixerShown(false); session.setRacksShown(false); setEditorOpen(true); };
    arrangement.onEditWithAra = [this](const juce::String& plugin) { editWithAra(plugin); };
    arrangement.onError = [this](auto text) { showStatus(text, true); };
    roll.onLocatorsChanged = [this] { refresh(); };
    roll.onSeek = arrangement.onSeek = [this]
    {
        const auto beat = session.positionInBeats();
        roll.setPlayhead(beat);
        arrangement.setPlayhead(beat);
        followPlayhead(beat);
        updateTransport();
        showStatus("Playhead moved | Playback stopped");
    };
    addAndMakeVisible(snapBox);
    addAndMakeVisible(feelBox);
    addAndMakeVisible(lengthBox);
    subtitle.setFont(juce::Font(juce::FontOptions(13.0f)));
    subtitle.setJustificationType(juce::Justification::centredRight);
    inspectorTitle.setFont(juce::Font(juce::FontOptions(17.0f).withStyle("Bold")));
    status.setFont(juce::Font(juce::FontOptions(13.0f)));
    status.setJustificationType(juce::Justification::centredRight);
    help.setFont(juce::Font(juce::FontOptions(13.0f)));
    help.setJustificationType(juce::Justification::topLeft);
    inspectorTitle.setText("Selected notes", juce::dontSendNotification);
    snapLabel.setText("Snap", juce::dontSendNotification);
    lengthLabel.setText("Length", juce::dontSendNotification);
    const auto changeSetting = [this](std::function<void(grid::Setting&)> change) { changeGrid(change); };
    gridControls::setup(snapBox, feelBox, changeSetting);
    // D61.3: the arrangement's tool row shows the same project grid.
    gridControls::setup(arrangement.gridBox, arrangement.gridFeelBox, changeSetting);
    roll.onGridChanged = [this] { syncGridControls(); };
    syncGridControls();
    lengthBox.setTitle("Length of new notes");
    lengthBox.addItemList({ "1/16", "1/8", "1/4", "1/2", "1 bar" }, 1);
    lengthBox.setSelectedId(3);
    lengthBox.onChange = [this] { const double values[] { 0.25, 0.5, 1, 2, 4 }; roll.setNoteLength(values[lengthBox.getSelectedItemIndex()]); };
    // Snap and a committed insertion both move the proposal; keep the named readout honest when
    // the value is one of its options. A dragged 3/8 stays unnamed and the ghost carries it instead.
    roll.onProposedLengthChanged = [this](double beats)
    {
        arrangement.showNoteLength(beats);
        const double values[] { 0.25, 0.5, 1, 2, 4 };
        for (int i = 0; i < 5; ++i)
            if (std::abs(values[i] - beats) < 1.0e-9)
            {
                lengthBox.setSelectedId(i + 1, juce::dontSendNotification);
                break;
            }
    };
    arrangement.onNoteLength = [this](double beats) { roll.setNoteLength(beats); };
    arrangement.onReadout = [this](juce::String text) { showStatus(text); };
    arrangement.onGlue = [this](std::vector<juce::ValueTree> parts) { glueParts(parts); }; // D79
    roll.onReadout = [this](juce::String text) { showStatus(text); };
    arrangement.onDrawLength = [this](double beats) { roll.rememberDrawLength(beats); };
    duplicateButton.onClick = [this] { roll.duplicateSelection(); };
    for (auto* c : std::initializer_list<juce::Component*> { &rollHarmonyCaption, &rollHarmony, &rollScaleButton })
        addAndMakeVisible(*c);
    // D06.3: the harmony controls; the chips and the menu only invoke registry commands.
    rollHarmonyCaption.setText("Selection", juce::dontSendNotification);
    rollHarmonyCaption.setFont(style::font(10.0f));
    rollHarmonyCaption.setColour(juce::Label::textColourId, palette::secondary);
    rollHarmonyCaption.setJustificationType(juce::Justification::centredRight);
    rollHarmony.setTitle("Chord of the selected notes");
    rollHarmony.setFont(style::font(12.0f).boldened());
    rollHarmony.setColour(juce::Label::textColourId, palette::accent);
    rollHarmony.setColour(juce::Label::backgroundColourId, palette::canvas);
    rollHarmony.setJustificationType(juce::Justification::centred);
    roll.onHarmonyChanged = [this] { if (const auto text = roll.harmonyReadout(); text != rollHarmony.getText()) rollHarmony.setText(text, juce::dontSendNotification); };
    rollScaleButton.setClickingTogglesState(false);
    rollScaleButton.setColour(juce::TextButton::buttonOnColourId, palette::content);
    rollScaleButton.onClick = [this] { commands.invoke(command::toggleScaleRows); };
    roll.onFoldMenu = [this](juce::Component& button)
    {
        juce::PopupMenu menu;
        const auto fold = session.chordRollView().fold;
        const auto item = [this, &menu](int id, const juce::String& text, bool ticked)
        { menu.addItem(juce::PopupMenu::Item(withShortcut(text, commands.shortcut(id))).setID(id).setTicked(ticked)); };
        item(command::foldOff, "Off", fold == chord::Fold::off);
        item(command::foldToScale, "Scale", fold == chord::Fold::scale);
        item(command::foldToUsedNotes, "Used notes", fold == chord::Fold::used);
        juce::Component::SafePointer<MainComponent> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&button),
                           [safe](int id) { if (safe && id != 0) safe->commands.invoke(id); });
    };
    syncHarmonyControls();
    deleteButton.onClick = [this] { roll.deleteSelection(); };
    for (auto* button : { &rollFitWidthButton, &rollFitHeightButton })
    {
        addChildComponent(button);
        button->setMouseClickGrabsKeyboardFocus(false);
    }
    rollFitWidthButton.onClick = [this] { roll.fitWidth(); };
    rollFitHeightButton.onClick = [this] { roll.fitHeight(); };
    roll.onViewChanged = [this]
    {
        rollFitWidthButton.setToggleState(roll.fitActive(true), juce::dontSendNotification);
        rollFitHeightButton.setToggleState(roll.fitActive(false), juce::dontSendNotification);
    };
    roll.onSelectionChanged = [this] { updateInspector(); arrangement.repaint(); syncFunctionsDrawer(); };
    // D102: the MIDI functions drawer.
    functionsDrawer.setSettings(MidiFunctionsDrawer::fromJson(session.midiFunctionSettings()));
    functionsDrawer.setLegatoOverlap(session.legatoOverlapTicks());
    functionsDrawer.onLegatoOverlap = [this](int ticks) { showResult(session.setLegatoOverlapTicks(ticks)); };
    addChildComponent(functionsDrawer);
    functionsDrawer.onSettingsChanged = [this] { session.setMidiFunctionSettings(MidiFunctionsDrawer::toJson(functionsDrawer.settings())); };
    functionsDrawer.onChanged = [this](ProjectSession::MidiFunction f) { previewFunction(f); };
    functionsDrawer.onApply = [this](ProjectSession::MidiFunction f) { commands.invoke(functionCommand(f)); };
    functionsDrawer.onCancel = [this] { cancelFunctionPreview(); };
    functionsDrawer.onToggleCollapsed = [this] { commands.invoke(command::midiFunctions); };
    commands.onBeforePerform = [this](int id) { if (!keepsFunctionPreview(id)) cancelFunctionPreview(); };
    roll.onUserKey = [this] { cancelFunctionPreview(); };
    pressWatcher.onDown = [this](const juce::MouseEvent& e)
    {
        // Clicks inside the drawer and on the transport bar keep the preview (play it, change it).
        if (!session.midiPreview()) return;
        auto* c = e.originalComponent;
        if (c == &functionsDrawer || functionsDrawer.isParentOf(c)) return;
        if (transportBounds.contains(e.getEventRelativeTo(this).getPosition())) return;
        cancelFunctionPreview();
    };
    addMouseListener(&pressWatcher, true);
    // D103: step input controls in the piano roll tool row.
    stepInput.settings = StepInput::fromJson(session.stepInputSettings());
    stepButton.setClickingTogglesState(false);
    stepButton.setColour(juce::TextButton::buttonOnColourId, palette::content);
    stepButton.setTitle("Step input");
    stepButton.onClick = [this] { commands.invoke(command::stepInput); };
    for (int i = 0, v = 1; v <= 64; ++i, v *= 2) stepLengthBox.addItem("1/" + juce::String(v), i + 1);
    stepLengthBox.setTitle("Step length");
    stepLengthBox.onChange = [this]
    {
        auto s = stepInput.settings;
        s.value = 1 << std::max(0, stepLengthBox.getSelectedItemIndex());
        setStepSettings(s);
    };
    stepTriplet.onClick = [this] { commands.invoke(command::stepTriplet); };
    stepDotted.onClick = [this] { commands.invoke(command::stepDotted); };
    stepVelocityButton.setTitle("Step input velocity");
    stepVelocityButton.onClick = [this] { showStepVelocityMenu(); };
    for (auto* c : std::initializer_list<juce::Component*> { &stepButton, &stepLengthBox, &stepTriplet, &stepDotted, &stepVelocityButton })
        addChildComponent(c);
    // D49: the inline parts share the editor's note selection and its Draw/Paint lengths.
    arrangement.selectedNotes = [this]
    {
        std::vector<juce::ValueTree> ids;
        for (const auto& note : roll.selectedNotes()) ids.push_back(note.identity);
        return ids;
    };
    arrangement.onSelectNotes = [this](std::vector<juce::ValueTree> ids) { roll.setSelectedNotes(std::move(ids)); };
    arrangement.noteLength = [this](bool paint) { return roll.noteLengthFor(paint); };
    roll.onEdited = [this] { refresh(); showStatus(withShortcut("Edit applied", commands.shortcut(command::undo), " | Undo: ", {})); };
    roll.onStatus = [this](auto text) { showStatus(text, true); };
    roll.onPartsChanged = [this] { refresh(); };
    // D06.2: chords dropped from the chord lane onto the open part are written at once, no dialog.
    roll.onChordsDropped = [this](std::vector<chord::Event> events) { writeChordsIntoOpenPart(std::move(events)); };
    roll.onFocusInspector = [this] { if (fields[0].isEnabled()) fields[0].grabKeyboardFocus(); else arrangement.focusTimeline(); };
    roll.onAddControllerLane = [this] { showControllerLaneMenu(); };
    roll.onControllerLaneMenu = [this](int) { showControllerLaneContextMenu(); };
    roll.onRegionLaneMenu = [this](const juce::ValueTree& track, const juce::String& key, juce::Point<int> screen)
    { arrangement.showAutomationLaneMenu(track, key, screen); };
    roll.onRegionPointEdit = [this](const juce::ValueTree& track, const juce::String& key, size_t index, juce::Point<int> screen,
                                    const juce::ValueTree& part)
    { arrangement.editAutomationPoint(track, key, index, screen, part); };
    const juce::String names[] { "MIDI pitch", "Start (beats, from 1)", "Length (beats)", "Velocity" };
    for (size_t i = 0; i < fields.size(); ++i)
    {
        addAndMakeVisible(fieldLabels[i]);
        addAndMakeVisible(fields[i]);
        fieldLabels[i].setText(names[i], juce::dontSendNotification);
        fieldLabels[i].setFont(juce::Font(juce::FontOptions(13.0f)));
        fields[i].setTitle(names[i]);
        fields[i].setInputRestrictions(14, "0123456789.-");
        fields[i].setFont(juce::Font(juce::FontOptions(15.0f)));
        fields[i].setDescription("Return applies the value to the selection. Escape restores it.");
        fields[i].addKeyListener(this);
    }
    for (auto* component : std::initializer_list<juce::Component*> { &positionFormatButton, &positionField,
            &secondaryPosition, &tempoLabel, &tempoField, &recordButton }) addAndMakeVisible(component);
    tempoLabel.setText("BPM", juce::dontSendNotification);
    for (auto* button : { &positionFormatButton, &secondaryPosition })
        button->setMouseClickGrabsKeyboardFocus(false);
    positionFormatButton.setTitle("Primary position format");
    positionFormatButton.onClick = [this] { showTransportFormatMenu(0); };
    secondaryPosition.setTitle("Secondary position");
    secondaryPosition.onClick = [this] { showTransportFormatMenu(1); };
    tempoField.setTitle("Tempo at current position, BPM");
    addAndMakeVisible(tapButton);
    tapButton.setTitle("Tap tempo");
    tapButton.setMouseClickGrabsKeyboardFocus(false);
    // A tap is timed at the press, not the release.
    tapButton.setTriggeredOnMouseDown(true);
    tapButton.onClick = [this] { commands.invoke(command::tapTempo); };
    tapButton.onMenu = [this] { showTapMenu(); };
    session.onTap = [this] { tapFlashTicks = 4; tapButton.setToggleState(true, juce::dontSendNotification); };
    session.onTapTriggerLearned = [this]
    { showStatus("MIDI tap trigger: " + session.tapTrigger()->describe()); refresh(); };
    tapButton.setColour(juce::TextButton::buttonOnColourId, palette::content);
    addAndMakeVisible(conductorButton);
    conductorButton.setTitle("Conductor");
    conductorButton.setMouseClickGrabsKeyboardFocus(false);
    conductorButton.setClickingTogglesState(false);
    conductorButton.onClick = [this] { commands.invoke(command::conductor); };
    // D60: the always-visible Monitor FX state; a click toggles its panel.
    addAndMakeVisible(monitorFxButton);
    monitorFxButton.setTitle("Monitor FX");
    monitorFxButton.setMouseClickGrabsKeyboardFocus(false);
    monitorFxButton.onClick = [this] { commands.invoke(command::toggleMonitorFxPanel); };
    monitorFxButton.setColour(juce::TextButton::buttonOnColourId, palette::content);
    // The on/off glyph lives inside MONITOR so the bypass reads as Monitor's own.
    monitorFxButton.addAndMakeVisible(monitorBypassButton);
    monitorBypassButton.onAccentFill = true;
    monitorBypassButton.setMouseClickGrabsKeyboardFocus(false);
    monitorBypassButton.onClick = [this] { commands.invoke(command::bypassMonitorFx); };
    for (auto* field : { &positionField, &tempoField })
    {
        field->setInputRestrictions(14, "0123456789.-");
        field->addKeyListener(this);
    }
    // D44: the primary field accepts its own format: bar.beat.tick, timecode, clock or samples.
    positionField.setInputRestrictions(16, "0123456789.:;");
    playButton.onClick = [this]
    {
        if (showResult(session.play()))
        {
            const auto latency = session.playbackLatencySeconds();
            showStatus(latency > 0 ? "Playing | PDC startup delay: " + juce::String(latency * 1000, 1)
                + " ms | The playhead follows audible audio" : "Playing MIDI");
        }
        refresh();
    };
    // Transport lamps: play is the accent green, record is the readable red, so the running
    // transport is legible from a glance even while the button itself is unavailable.
    playButton.setActiveColour(palette::accent);
    recordButton.setActiveColour(palette::danger);
    // F03: the caret is the only surface for the play-start modes, and each row is a registry action.
    playModeButton.onClick = [this] { showPlayModeMenu(); };
    // F03: the first Stop press stops in place, a further press returns to the project start.
    stopButton.onClick = [this]
    {
        if (!session.isPlaying() && !session.isRecording())
        {
            if (showResult(session.seek(session.projectRange().start))) showStatus("Back to project start");
            refresh();
            return;
        }
        session.stop();
        refresh();
        showStatus("Stopped | Notes released");
    };
    rewindButton.onClick = [this] { showResult(session.seek(session.projectRange().start)); updateTransport(); };
    recordButton.setDescription("Record the armed MIDI track and armed audio tracks (selected track if none armed)");
    recordButton.onClick = [this] { showResult(session.record()); wasRecording = session.isRecording(); refresh(); };
    captureButton.setDescription("Capture the last phrase played on the armed track (selected track if none armed)");
    captureButton.onClick = [this] { if (showResult(session.captureMidi())) showStatus("Captured MIDI"); refresh(); };
    addAndMakeVisible(recordModeButton);
    recordModeButton.setMouseClickGrabsKeyboardFocus(false);
    recordModeButton.onClick = [this] { showRecordModeMenu(); };
    loopButton.onClick = [this]
    {
        if (showResult(session.setLooping(!session.isLooping()))) refresh();
        showStatus(!session.isLooping() ? "Loop off"
                   : session.loopLocators() ? "Loop on: the loop locators repeat" : "Loop on: the selected part repeats");
    };
    // D90: punch sits between record and loop; like the loop it is accent, not a second record lamp.
    punchButton.onClick = [this]
    {
        session.setPunchEnabled(!session.punchEnabled());
        refresh();
        showStatus(!session.punchEnabled() ? "Punch off"
                   : session.punchRange() ? "Punch on: recording keeps only the punch range"
                                          : "Punch on: set punch in and out before recording");
    };
    // D61: global automation read follows Loop, Punch and Click; off, every control stays where it is put.
    addAndMakeVisible(automationReadButton);
    automationReadButton.setTitle("Automation read");
    automationReadButton.setClickingTogglesState(false);
    automationReadButton.setMouseClickGrabsKeyboardFocus(false);
    automationReadButton.setColour(juce::TextButton::buttonOnColourId, style::colours::peacock);
    automationReadButton.onClick = [this]
    {
        commands.invoke(command::automationRead);
        showStatus(session.automationRead() ? "Automation read on: every lane plays its curve"
                                            : "Automation read off: curves are ignored and controls stay where they are put");
    };
    addAndMakeVisible(countInButton);
    countInButton.setTitle("Count-in");
    countInButton.setMouseClickGrabsKeyboardFocus(false);
    countInButton.setColour(juce::TextButton::buttonOnColourId, palette::content);
    countInButton.onClick = [this] { showCountInMenu(); };
    // The metronome sits beside the loop glyph: both are transport states, both lit in the accent.
    metronomeButton.onClick = [this]
    {
        if (showResult(session.setMetronomeEnabled(!session.metronomeEnabled()))) refresh();
        showStatus(session.metronomeEnabled()
            ? "Metronome on: the click follows the tempo; its level lives in Audio settings"
            : "Metronome off");
    };
    showStatus("Select a track, then load an Instrument or choose Track MIDI | Commands... searches actions; Keyboard... edits shortcuts");
    // F03: an open plugin window never takes the transport away: its unhandled keys land here.
    session.onPluginWindowKey = [this](const juce::KeyPress& key) { return handlePluginKey(key); };
    session.pluginWindowHeader = [this](const juce::ValueTree& plugin) -> std::unique_ptr<juce::Component>
    { return std::make_unique<SidechainHeader>(session, plugin, [this] { refresh(); }); };
    initialiseCommands();
    setSize(1240, 864);
    refresh();
    showResult(session.initialisePlayback());
    updateTransport();
    startTimerHz(30);
}
MainComponent::~MainComponent()
{
    loadHandle.reset(); // cancels an open in flight and joins its thread while the session still exists
    removeMouseListener(&pressWatcher);
    // Nothing may hold keyboard focus while members are destroyed: JUCE would hand it to a surviving child
    // (the articulation band), whose focus callback reaches the inspector after its fields are gone.
    if (hasKeyboardFocus(true)) juce::Component::unfocusAllComponents();
    if (&juce::LookAndFeel::getDefaultLookAndFeel() == &look) juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu(nullptr);
   #endif
    stopTimer();
    commandPalette.reset();
    settingsWindow.reset();
    session.stop();
    setLookAndFeel(nullptr);
}
void MainComponent::updateToolStates()
{
    const auto tool = roll.currentTool();
    rollSelectButton.setToggleState(tool == PianoRoll::Tool::select, juce::dontSendNotification);
    rollDrawButton.setToggleState(tool == PianoRoll::Tool::draw, juce::dontSendNotification);
    rollPaintButton.setToggleState(tool == PianoRoll::Tool::paint, juce::dontSendNotification);
    rollEraseButton.setToggleState(tool == PianoRoll::Tool::erase, juce::dontSendNotification);
    rollCutButton.setToggleState(tool == PianoRoll::Tool::cut, juce::dontSendNotification);
    rollShapeButton.setToggleState(tool == PianoRoll::Tool::shape, juce::dontSendNotification);
}
juce::PopupMenu MainComponent::settingsMenu(bool header) const
{
    // System-level surfaces stay behind one glyph; every entry is a registry command.
    const auto add = [this](juce::PopupMenu& menu, int id)
    {
        const auto* entry = commands.find(id);
        if (entry == nullptr) return; // A menu row never invents an action.
        juce::PopupMenu::Item item(entry->name);
        item.itemID = id;
        item.shortcutKeyDescription = commands.shortcut(id);
        menu.addItem(std::move(item));
    };
    juce::PopupMenu menu;
    if (header) menu.addSectionHeader("Settings");
    add(menu, command::settings); // D96: every application setting lives in one window
    return menu;
}
juce::PopupMenu::Options MainComponent::menuOptions(juce::Component* clicked, std::initializer_list<juce::String> kinds)
{
    if (clicked != nullptr) return menuAnchor::options(clicked);
    if (auto* requested = menuAnchor::requested().getComponent(); requested != nullptr && menuAnchor::onScreen(*requested))
        return menuAnchor::options(requested);
    const auto shown = mixer.stripFor(session.selectedTrackIdentity());
    for (const auto& kind : kinds)
        for (auto* root : { static_cast<juce::Component*>(&strip), shown })
            if (root != nullptr)
                if (auto* control = menuAnchor::find(*root, kind)) return menuAnchor::options(control);
    return menuAnchor::options(nullptr);
}
void MainComponent::bindToRegistry(juce::PopupMenu& menu)
{
    for (juce::PopupMenu::MenuItemIterator it(menu, true); it.next();)
        if (auto& item = it.getItem(); item.itemID != 0 && commands.find(item.itemID) != nullptr)
            item.commandManager = &commands.manager;
}
void MainComponent::installMacMenu()
{
   #if JUCE_MAC
    // The app menu carries the settings entries, after About and before Services.
    auto settings = settingsMenu(false);
    bindToRegistry(settings);
    juce::MenuBarModel::setMacMainMenu(menuModel.get(), &settings);
    menuModel->menuItemsChanged();
   #endif
}
void MainComponent::zoomWindow()
{
    auto* window = getTopLevelComponent();
    auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(window->getScreenBounds());
    if (display == nullptr) return;
    const auto area = display->userArea;
    if (window->getBounds() == area && !unzoomedBounds.isEmpty()) window->setBounds(unzoomedBounds);
    else { unzoomedBounds = window->getBounds(); window->setBounds(area); }
}
juce::PopupMenu MainComponent::AppMenuModel::getMenuForIndex(int index, const juce::String&)
{
    juce::PopupMenu menu;
    const auto add = [this, &menu](int id, bool separatorBefore = false)
    {
        const auto* entry = owner.commands.find(id);
        if (entry == nullptr) return; // A menu row never invents an action.
        if (separatorBefore) menu.addSeparator();
        juce::PopupMenu::Item item(entry->name);
        item.itemID = id;
        item.shortcutKeyDescription = owner.commands.shortcut(id);
        item.isEnabled = owner.commands.enabled(id);
        menu.addItem(std::move(item));
    };
    if (index == 0)
    {
        add(command::newDocument); add(command::openDocument);
        // D98: the recent sessions, newest first; a missing file is listed but cannot be opened.
        menu.addSubMenu("Open Recent", owner.recentMenu());
        add(command::save); add(command::saveAs);
        add(command::closeDocument, true);
        add(command::importAudio, true); add(command::relinkMissingAudio); // D05
        add(command::renderDialog, true); add(command::renderAgain); add(command::cancelRender); // D80
        add(command::importMidi, true); add(command::exportMidi);
        {
            // D75 board 2: the project's stretch mode, ticked (no Auto: the project always has one).
            juce::PopupMenu modes;
            for (const auto mode : stretch::modes)
            {
                const auto id = command::projectStretchModePolyphonic + static_cast<int>(mode);
                juce::PopupMenu::Item item(stretch::nameOf(mode));
                item.itemID = id;
                item.shortcutKeyDescription = owner.commands.shortcut(id);
                item.isEnabled = owner.commands.enabled(id);
                item.isTicked = owner.session.projectStretchMode() == mode;
                modes.addItem(std::move(item));
            }
            menu.addSeparator();
            menu.addSubMenu("Project Stretch Mode", modes, owner.commands.enabled(command::projectStretchModePolyphonic));
        }
       #if !JUCE_MAC
        // macOS keeps the settings in the app menu; elsewhere File is their menu-bar home.
        add(command::settings, true);
       #endif
    }
    else if (index == 2)
    {
        // D93: track creation lives in the menu bar, not behind a "+" glyph.
        add(command::addTrack); add(command::addAudioTrack); add(command::addFxTrack); add(command::addBusTrack);
        add(command::addMultipleTracks, true);
        add(command::routeSelectionToNewBus, true); add(command::sendSelectionToNewFx);
        add(command::saveTrackPreset, true);
    }
    else if (index == 3)
    {
        // D48: each command is enabled only while its surface has focus.
        add(command::fitArrangementWidth); add(command::fitArrangementHeight);
        add(command::arrangementZoomIn); add(command::arrangementZoomOut);
        add(command::arrangementZoomInVertically); add(command::arrangementZoomOutVertically);
        add(command::fitRollWidth, true); add(command::fitRollHeight);
        add(command::zoomIn); add(command::zoomOut);
        add(command::rollZoomInVertically); add(command::rollZoomOutVertically);
        {
            // D77: ticked while the arrangement shows its gain lines.
            if (const auto* entry = owner.commands.find(command::showGainLines))
            {
                menu.addSeparator();
                juce::PopupMenu::Item item(entry->name);
                item.itemID = command::showGainLines;
                item.shortcutKeyDescription = owner.commands.shortcut(command::showGainLines);
                item.isEnabled = owner.commands.enabled(command::showGainLines);
                item.isTicked = owner.session.showGainLines();
                menu.addItem(std::move(item));
            }
        }
        // D54: track visibility and view presets.
        add(command::trackVisibility, true); add(command::hideSelectedTracks); add(command::showAllTracks);
        add(command::saveViewPreset);
        add(command::togglePlaylistPanel, true);
        add(command::toggleMonitorFxPanel); add(command::bypassMonitorFx);
        add(command::showBrowser); add(command::browserTracks); add(command::browserRacks); add(command::browserPlugins);
        add(command::showPianoRoll, true); add(command::showMixer); add(command::showFxRacks);
    }
    else if (index == 4)
    {
        add(command::minimiseWindow); add(command::zoomWindow);
    }
    else
    {
        add(command::undo); add(command::redo, true);
        add(command::copy, true); add(command::paste);
        add(command::duplicate); add(command::deleteSelection);
        add(command::splitAtPlayhead, true); add(command::glueParts); // D79
        add(command::bounceInPlace, true); add(command::bounceAgain); // D82
        add(command::legato, true);
        // D87: ARA on the selected audio parts.
        add(command::araEdit, true); add(command::araRender); add(command::araRemove);
        // D45: marker tracks are reachable from the menu bar, not only from Commands search.
        add(command::addMarkerTrack, true); add(command::addMarkerAtPlayhead); add(command::showMarkerList);
        // D06.1: the chord track.
        add(command::showChordTrack, true); add(command::addChordAtPlayhead); add(command::addScaleChangeAtPlayhead); add(command::toggleChordLaneArm);
        // D06.2: from chords to notes.
        add(command::writeChordsToTrack); add(command::stampChord);
        // D78: the transposition track.
        add(command::showTransposeTrack, true); add(command::addTranspositionAtPlayhead);
        add(command::transpositionUp); add(command::transpositionDown); add(command::resetTransposition);
        // D53: the arrangement track.
        add(command::showArrangementTrack, true); add(command::addArrangementBlock); add(command::insertArrangementBlock);
        add(command::toggleArrangementWeld); add(command::togglePlaylistPlayback); add(command::flattenPlaylist);
        menu.addSubMenu("Locators", owner.locatorMenu());
        // D46: the part selection and the multi-part editor.
        juce::PopupMenu parts;
        for (const auto id : { command::selectAllPartsOfTrack, command::nextActivePart, command::previousActivePart,
                               command::cyclePartVisibility, command::showAllParts, command::showOnlyActivePart,
                               command::togglePartColumn })
            if (const auto* entry = owner.commands.find(id))
            {
                juce::PopupMenu::Item item(entry->name);
                item.itemID = id;
                item.shortcutKeyDescription = owner.commands.shortcut(id);
                item.isEnabled = owner.commands.enabled(id);
                item.isTicked = id == command::togglePartColumn && !owner.roll.isPartColumnHidden();
                parts.addItem(std::move(item));
            }
        menu.addSubMenu("Parts", parts);
        juce::PopupMenu articulations;
        for (int id = command::articulationShow; id <= command::articulationMoveDown; ++id)
            if (const auto* entry = owner.commands.find(id))
            {
                juce::PopupMenu::Item item(entry->name);
                item.itemID = id;
                item.shortcutKeyDescription = owner.commands.shortcut(id);
                item.isEnabled = owner.commands.enabled(id);
                item.isTicked = (id == command::articulationShow && owner.roll.articulationsShown())
                    || (id == command::articulationFold && owner.roll.articulationsFolded());
                articulations.addItem(std::move(item));
            }
        articulations.addSeparator();
        for (int row = 0; row < 16; ++row)
        {
            juce::PopupMenu colours;
            for (const int id : { command::articulationColour1 + row, command::articulationResetColour1 + row })
                if (const auto* entry = owner.commands.find(id))
                {
                    juce::PopupMenu::Item item(entry->name);
                    item.itemID = id; item.isEnabled = owner.commands.enabled(id);
                    item.shortcutKeyDescription = owner.commands.shortcut(id);
                    colours.addItem(std::move(item));
                }
            articulations.addSubMenu("Row " + juce::String(row + 1) + " colour", colours);
        }
        if (const auto* entry = owner.commands.find(command::articulationRandomColours))
        {
            juce::PopupMenu::Item item(entry->name);
            item.itemID = command::articulationRandomColours;
            item.isEnabled = owner.commands.enabled(command::articulationRandomColours);
            item.shortcutKeyDescription = owner.commands.shortcut(command::articulationRandomColours);
            articulations.addItem(std::move(item));
        }
        menu.addSubMenu("Articulations", articulations);
        // D31: settings that change transport behaviour stay visible with their live state ticked.
        if (const auto* entry = owner.commands.find(command::chaseMidiState))
        {
            menu.addSeparator();
            juce::PopupMenu::Item item(entry->name);
            item.itemID = command::chaseMidiState;
            item.shortcutKeyDescription = owner.commands.shortcut(command::chaseMidiState);
            item.isEnabled = owner.commands.enabled(command::chaseMidiState);
            item.isTicked = owner.session.midiChaseEnabled();
            menu.addItem(std::move(item));
        }
    }
    owner.bindToRegistry(menu);
    return menu;
}
void MainComponent::showAudioSettings() { showSettings(settingsAudio); }
std::unique_ptr<AudioSettingsPanel> MainComponent::makeAudioSettingsPanel()
{
    auto panel = std::make_unique<AudioSettingsPanel>(session.createAudioSettings());
    panel->setMetronomeLevel(session.metronomeVolumeDb());
    panel->setMetronomeResetValue(ProjectSession::metronomeDefaultDb);
    juce::Component::SafePointer<MainComponent> safe(this);
    // D30: the click level is an application setting, applied to the open document without
    // dirtying a clean one and never entering the undo history.
    panel->onMetronomeLevel = [safe](double db)
    {
        if (safe) safe->showResult(safe->session.setMetronomeVolumeDb(db));
    };
    panel->onLatencyMode = [safe](bool automatic)
    {
        if (safe) safe->commands.invoke(automatic ? command::lowLatencyAutomatic : command::lowLatencyManual);
    };
    panel->onLatencyToggle = [safe] { if (safe) safe->commands.invoke(command::lowLatencyToggle); };
    panel->onLatencyBuffer = [safe](int samples)
    {
        if (safe) { safe->showResult(safe->session.setLowLatencyBufferSize(samples)); safe->refreshAudioSettingsHints(); }
    };
    panel->setLatencyState(session.lowLatencyAutomatic(), session.lowLatencyEnabled(), session.isRecording(),
        session.availableBufferSizes(), session.lowLatencyBufferSize(), session.lowLatencyStatus());
    panel->onSelectAll = [safe](bool inputs)
    {
        if (safe) safe->commands.invoke(inputs ? command::selectAllAudioInputs : command::selectAllAudioOutputs);
    };
    panel->onCommandKey = [safe](const juce::KeyPress& key)
    {
        if (!safe) return false;
        const auto id = safe->commands.manager.getKeyMappings()->findCommandForKeyPress(key);
        return (id == command::selectAllAudioInputs || id == command::selectAllAudioOutputs
            || id == command::lowLatencyToggle || id == command::lowLatencyManual
            || id == command::lowLatencyAutomatic || id == command::lowLatencyBuffer)
            && safe->dispatchCommandKey(key, safe->commandContext());
    };
    panel->setHints(commands.shortcut(command::selectAllAudioInputs), commands.shortcut(command::selectAllAudioOutputs));
    panel->setLatencyHints(commands.shortcut(command::lowLatencyManual), commands.shortcut(command::lowLatencyAutomatic),
        commands.shortcut(command::lowLatencyToggle), commands.shortcut(command::lowLatencyBuffer));
    return panel;
}
AudioSettingsPanel* MainComponent::audioSettingsPanel() const
{
    if (settingsWindow == nullptr) return nullptr;
    if (auto* settings = dynamic_cast<SettingsPanel*>(settingsWindow->getContentComponent()))
        return dynamic_cast<AudioSettingsPanel*>(settings->page());
    return nullptr;
}
void MainComponent::showSettings(int category)
{
    if (category < 0) category = lastSettingsCategory;
    if (settingsWindow)
    {
        if (auto* settings = dynamic_cast<SettingsPanel*>(settingsWindow->getContentComponent()))
            if (settings->category() != category) settings->showCategory(category);
        settingsWindow->toFront(true);
        return;
    }
    roll.cancelGesture();
    juce::Component::SafePointer<MainComponent> safe(this);
    using Setting = SettingsPanel::Setting;
    std::vector<SettingsPanel::Category> categories;
    categories.push_back({ "Audio", {
        Setting { "Output device", "Audio interface for playback", "device interface coreaudio asio driver" },
        Setting { "Input device", "Audio interface for recording", "device interface microphone" },
        Setting { "Sample rate", "Hz", "rate khz" },
        Setting { "Buffer size", "samples and ms", "buffer latency block" },
        Setting { "Input and output channels", "Enable channels, Select all", "channels inputs outputs" },
        Setting { "Audio input groups", "Mono or stereo inputs", "groups mono stereo pair" },
        Setting { "Metronome click level", "dB", "click metronome level volume" },
        Setting { "Low latency", "Manual or while recording", "latency low monitoring recording" },
        Setting { "Low-latency buffer", "samples", "latency buffer" } },
        [safe]() -> std::unique_ptr<juce::Component> { return safe ? safe->makeAudioSettingsPanel() : nullptr; } });
    categories.push_back({ "MIDI", {
        Setting { "Chase MIDI state on locate", "Controllers, pitch bend and pressure before the play position", "chase controllers locate" },
        Setting { "Tap tempo MIDI trigger", "Learn or clear the note or CC that taps", "tap tempo learn trigger" },
        Setting { "Automatic MIDI monitoring", "Manual, on arm, on selection, on arm or selection", "monitor monitoring auto automatic arm selection speaker" } },
        [safe]() -> std::unique_ptr<juce::Component>
        {
            if (!safe) return nullptr;
            auto rows = std::make_unique<SettingsRows>();
            auto chase = std::make_unique<juce::ToggleButton>("On");
            chase->setTitle("Chase MIDI state on locate");
            chase->setToggleState(safe->session.midiChaseEnabled(), juce::dontSendNotification);
            auto* toggle = chase.get();
            chase->onClick = [safe, toggle] { if (safe) safe->commands.invoke(command::chaseMidiState); if (safe) toggle->setToggleState(safe->session.midiChaseEnabled(), juce::dontSendNotification); };
            rows->add("Chase MIDI state", std::move(chase), "Restore controllers, pitch bend and pressure from the parts before the play position");
            auto trigger = std::make_unique<juce::TextButton>(safe->session.tapTrigger() ? safe->session.tapTrigger()->describe() : juce::String("Learn..."));
            trigger->setTooltip(withShortcut("Learn the MIDI note or CC that taps the tempo", safe->commands.shortcut(command::tapTempoLearn), "  ("));
            trigger->onClick = [safe] { if (safe) safe->commands.invoke(command::tapTempoLearn); };
            rows->add("Tap tempo trigger", std::move(trigger), "The next note or CC from a MIDI input becomes the trigger; Escape cancels");
            auto clear = std::make_unique<juce::TextButton>("Clear trigger");
            clear->setEnabled(safe->session.tapTrigger().has_value());
            clear->onClick = [safe] { if (safe) safe->commands.invoke(command::tapTempoClear); };
            rows->add("", std::move(clear));
            // D67: up to four exclusive choices are a segmented control (UI library).
            auto automatic = std::make_unique<style::SegmentedControl>(juce::StringArray { "Manual", "Arm", "Selection", "Arm or selection" });
            auto* modes = automatic.get();
            modes->setTitle("Automatic MIDI monitoring");
            modes->setSelected(static_cast<int>(safe->session.autoMonitoring()));
            modes->onSelect = [safe](int i)
            {
                if (safe) safe->session.setAutoMonitoring(static_cast<ProjectSession::AutoMonitoring>(juce::jlimit(0, 3, i)));
                if (safe) safe->refresh();
            };
            rows->add("Automatic MIDI monitoring", std::move(automatic),
                      "Tracks set to Auto monitor when this holds. Audio input monitoring is never automatic.");
            return rows;
        } });
    categories.push_back({ "Plugins", {
        Setting { "Preferred format", "AU or VST3 for plugins installed in both", "preferred format au vst3 audio unit plugin picker" },
        Setting { "Quarantined plugins", "Retry or release", "quarantine quarantined crash failed broken sandbox retry release" },
        Setting { "Scanned plugins", "VST3 and Audio Unit", "plugins scan rescan discover vst3 au audio unit" },
        Setting { "Declared latency", "Shown per plugin", "latency plugin" } },
        [safe]() -> std::unique_ptr<juce::Component>
        {
            if (!safe) return nullptr;
            // UI10.7: the preferred format row above the scanned list.
            struct PluginsPage final : juce::Component
            {
                SettingsRows rows;
                std::unique_ptr<QuarantineList> quarantine; // D88
                std::unique_ptr<juce::Component> list;
                void resized() override
                {
                    auto area = getLocalBounds();
                    rows.setBounds(area.removeFromTop(52));
                    area.removeFromTop(8);
                    if (quarantine) { quarantine->setBounds(area.removeFromTop(quarantine->preferredHeight())); area.removeFromTop(12); }
                    if (list) list->setBounds(area);
                }
            };
            auto page = std::make_unique<PluginsPage>();
            auto format = std::make_unique<style::SegmentedControl>(juce::StringArray { "AU", "VST3" });
            auto* raw = format.get();
            raw->setTitle("Preferred plugin format");
            raw->setSelected(safe->session.preferredPluginFormat() == "VST3" ? 1 : 0);
            raw->onSelect = [safe, raw](int i)
            {
                if (!safe) return;
                safe->session.setPreferredPluginFormat(i == 1 ? "VST3" : "AudioUnit");
                raw->setSelected(i);
                safe->browser.rescan();
            };
            page->rows.add("Preferred format", std::move(format), "A plugin installed in both formats loads this one; its row's menu loads the other");
            page->addAndMakeVisible(page->rows);
            // D88: the quarantine list; its selection is what Retry and Release act on.
            QuarantineList::Actions actions;
            actions.read = [safe] { return safe ? safe->session.quarantinedPlugins() : std::vector<ProjectSession::QuarantinedPlugin>(); };
            actions.select = [safe](const juce::String& plugin) { if (safe) safe->focusPlugin(plugin, true); };
            actions.retry = [safe] { if (safe) safe->commands.invoke(command::pluginRetryQuarantined); };
            actions.release = [safe] { if (safe) safe->commands.invoke(command::pluginReleaseQuarantined); };
            actions.shortcut = [safe](bool retry)
            { return safe ? safe->commands.shortcut(retry ? command::pluginRetryQuarantined : command::pluginReleaseQuarantined) : juce::String(); };
            page->quarantine = std::make_unique<QuarantineList>(std::move(actions));
            page->addAndMakeVisible(*page->quarantine);
            safe->quarantineList = page->quarantine.get();
            page->list = safe->session.createPluginSettings();
            if (page->list) { page->list->setLookAndFeel(&safe->look); page->addAndMakeVisible(*page->list); }
            return page;
        } });
    categories.push_back({ "Editing", {
        Setting { "Legato overlap", "ticks, 960 per quarter", "legato overlap ticks" },
        Setting { "Chord gestures", "Control or Command builds a chord from a note; with Option it strums",
                  "keyboard gestures chord build strum modifier control command" },
        Setting { "Anti-click fades", "5 ms on every audio part edge that has no fade", "anti click fade audio edge declick" },
        Setting { "Comp crossfade", "ms at every audio comp cut, saved with the project", "comp crossfade takes cut audio playlist" } },
        [safe]() -> std::unique_ptr<juce::Component>
        {
            if (!safe) return nullptr;
            auto rows = std::make_unique<SettingsRows>();
            auto field = std::make_unique<juce::TextEditor>();
            field->setTitle("Legato overlap (ticks)");
            field->setInputRestrictions(3, "0123456789");
            field->setText(juce::String(safe->session.legatoOverlapTicks()), juce::dontSendNotification);
            auto* raw = field.get();
            const auto commit = [safe, raw]
            {
                if (!safe) return;
                if (const auto text = raw->getText().trim(); text.isNotEmpty())
                    safe->showResult(safe->session.setLegatoOverlapTicks(text.getIntValue()));
                raw->setText(juce::String(safe->session.legatoOverlapTicks()), juce::dontSendNotification);
                safe->functionsDrawer.setLegatoOverlap(safe->session.legatoOverlapTicks());
            };
            field->onReturnKey = commit;
            field->onFocusLost = commit;
            rows->add("Legato overlap (tick)", std::move(field), "0-960 ticks, 960 per quarter; the same value as the Legato section of the MIDI functions drawer");
            // D06.3 (Keyboard › Gestures in the spec): the modifier of the build and strum gestures.
            auto modifier = std::make_unique<juce::ComboBox>();
            modifier->setTitle("Chord gestures modifier");
            modifier->addItem(juce::String::fromUTF8("⌃ Control"), 1);
            modifier->addItem(juce::String::fromUTF8("⌘ Command"), 2);
            modifier->setSelectedId(safe->session.chordGesturesUseCommand() ? 2 : 1, juce::dontSendNotification);
            auto* box = modifier.get();
            modifier->onChange = [safe, box] { if (safe) safe->session.setChordGesturesUseCommand(box->getSelectedId() == 2); };
            rows->add("Chord gestures", std::move(modifier),
                      juce::String::fromUTF8("Drag up from a note to stack thirds (⇧ by semitone); with ⌥ drag on a chord to strum it"));
            // D70: the checkbox runs the Anti-click Fades command, so it can be bound to a key.
            auto antiClick = std::make_unique<juce::ToggleButton>("On");
            antiClick->setTitle("Anti-click fades on audio parts");
            antiClick->setToggleState(safe->session.antiClickFades(), juce::dontSendNotification);
            antiClick->setTooltip(withShortcut("Anti-click fades", safe->commands.shortcut(command::antiClickFades), "  ("));
            auto* toggle = antiClick.get();
            antiClick->onClick = [safe, toggle] { if (safe) { safe->commands.invoke(command::antiClickFades); toggle->setToggleState(safe->session.antiClickFades(), juce::dontSendNotification); } };
            rows->add("Anti-click fades", std::move(antiClick),
                      "Adds a 5 ms fade to every audio part edge that has no fade. Not drawn; playback and render follow it at once.");
            // D76 board F: the project's comp crossfade, a value slider; cuts given their own length keep it.
            auto compFade = std::make_unique<juce::Slider>();
            compFade->setRange(0, audioTakes::maximumFade * 1000.0, 1);
            style::makeValueSlider(*compFade, audioTakes::defaultFade * 1000.0, false);
            compFade->setTitle("Comp crossfade (ms)");
            compFade->textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; };
            compFade->setValue(safe->session.compCrossfadeDefault() * 1000.0, juce::dontSendNotification);
            auto* slider = compFade.get();
            const auto commitFade = [safe, slider]
            {
                if (!safe) return;
                safe->showResult(safe->session.setCompCrossfadeDefault(slider->getValue() / 1000.0));
                slider->setValue(safe->session.compCrossfadeDefault() * 1000.0, juce::dontSendNotification);
                safe->refresh();
            };
            compFade->onValueChange = [slider, commitFade] { if (!slider->isMouseButtonDown()) commitFade(); };
            compFade->onDragEnd = commitFade;
            rows->add("Comp crossfade", std::move(compFade),
                      juce::String::fromUTF8("0–200 ms · 0 = hard cut · saved with the project. The crossfade at every cut of an audio comp; cuts you dragged keep their own length."));
            return rows;
        } });
    categories.push_back({ "Automation", {
        Setting { "Touch glide", "ms back to the curve", "touch glide latch automation" } },
        [safe]() -> std::unique_ptr<juce::Component>
        {
            if (!safe) return nullptr;
            auto rows = std::make_unique<SettingsRows>();
            auto field = std::make_unique<juce::TextEditor>();
            field->setTitle("Touch glide (ms)");
            field->setInputRestrictions(5, "0123456789");
            field->setText(juce::String(safe->session.automationGlideMs()), juce::dontSendNotification);
            auto* raw = field.get();
            const auto commit = [safe, raw]
            {
                if (!safe) return;
                if (const auto text = raw->getText().trim(); text.isNotEmpty())
                    safe->showResult(safe->session.setAutomationGlideMs(text.getIntValue()));
                raw->setText(juce::String(safe->session.automationGlideMs()), juce::dontSendNotification);
            };
            field->onReturnKey = commit;
            field->onFocusLost = commit;
            rows->add("Touch glide (ms)", std::move(field), "How long a released control takes to return to its curve, and Latch at stop. 0 ms jumps back");
            return rows;
        } });
    categories.push_back({ "Keyboard shortcuts", {
        Setting { "Keyboard shortcuts", "Assign, remove and reset keys", "keys keyboard shortcuts bindings hotkeys" } },
        [safe]() -> std::unique_ptr<juce::Component>
        {
            if (!safe) return nullptr;
            auto editor = std::make_unique<juce::KeyMappingEditorComponent>(*safe->commands.manager.getKeyMappings(), true);
            editor->setColours(palette::surface, palette::text);
            return editor;
        } });
    categories.push_back({ "Startup", {
        Setting { "On launch", "Show the session chooser, reopen the last session or start empty",
                  "startup launch reopen last session open recent chooser empty" } },
        [safe]() -> std::unique_ptr<juce::Component>
        {
            if (!safe) return nullptr;
            auto rows = std::make_unique<SettingsRows>();
            auto choice = std::make_unique<StartupModeChoice>(safe->session.startupMode(),
                [safe](ProjectSession::StartupMode mode) { if (safe) safe->showResult(safe->session.setStartupMode(mode)); });
            const auto last = safe->session.lastDocument();
            rows->add("On launch", std::move(choice),
                      last == juce::File() ? juce::String("No session opened or saved yet") : "Last: " + last.getFullPathName());
            return rows;
        } });
    categories.push_back({ "General", {
        Setting { "Follow playhead", "Arrangement and piano roll scroll with the playhead", "follow playhead scroll sync arrangement piano roll" },
        Setting { "Open plugin window on load", "A loaded plugin shows its window at once", "plugin window open load editor" } },
        [safe]() -> std::unique_ptr<juce::Component>
        {
            if (!safe) return nullptr;
            auto rows = std::make_unique<SettingsRows>();
            const auto toggle = [safe, &rows](const juce::String& label, int id, std::function<bool()> state, const juce::String& caption)
            {
                auto button = std::make_unique<juce::ToggleButton>("On");
                button->setTitle(label);
                button->setToggleState(state(), juce::dontSendNotification);
                auto* raw = button.get();
                button->onClick = [safe, raw, id, state] { if (!safe) return; safe->commands.invoke(id); raw->setToggleState(state(), juce::dontSendNotification); };
                rows->add(label, std::move(button), caption);
            };
            toggle("Follow playhead", command::toggleFollowPlayhead, [safe] { return safe && safe->session.followPlayhead(); },
                   "During playback, recording and after a locate, the arrangement and the piano roll scroll to keep the playhead in view");
            toggle("Open plugin on load", command::toggleOpenPluginOnLoad, [safe] { return safe && safe->session.openPluginOnLoad(); },
                   "A loaded instrument or effect opens its window at once; off, a double-click on its slot opens it");
            return rows;
        } });
    // D80: the LAME encoder MP3 renders use.
    categories.push_back({ "Render", {
        Setting { "MP3 encoder", "The LAME executable MP3 renders use", "mp3 lame encoder render export bounce" },
        Setting { "Freeze tail", "Seconds a frozen track's file runs past its last part", "freeze tail reverb release frozen track" } },
        [safe]() -> std::unique_ptr<juce::Component>
        {
            if (!safe) return nullptr;
            auto rows = std::make_unique<SettingsRows>();
            auto field = std::make_unique<juce::TextEditor>();
            field->setTitle("MP3 encoder (LAME) path");
            field->setTextToShowWhenEmpty("/opt/homebrew/bin/lame", palette::disabled);
            field->setText(safe->session.lamePath(), juce::dontSendNotification);
            auto* raw = field.get();
            const auto found = [safe] {
                const auto lame = renderExport::lameExecutable(safe->session.lamePath());
                return lame.existsAsFile() ? "In use: " + lame.getFullPathName() : juce::String("No LAME encoder found: MP3 is unavailable.");
            };
            auto* rowsRaw = rows.get();
            const auto commit = [safe, raw, found, rowsRaw]
            {
                if (!safe) return;
                safe->session.setLamePath(raw->getText());
                rowsRaw->setCaption(0, "Empty looks in /opt/homebrew/bin, /usr/local/bin and /usr/bin. " + found());
            };
            field->onReturnKey = commit;
            field->onFocusLost = commit;
            rows->add("MP3 encoder (LAME)", std::move(field), "Empty looks in /opt/homebrew/bin, /usr/local/bin and /usr/bin. " + found());
            // D81: the tail of every freeze, a value slider.
            auto tail = std::make_unique<juce::Slider>();
            tail->setRange(0, 30, 0.1);
            style::makeValueSlider(*tail, 2.0, false);
            tail->setTitle("Freeze tail (s)");
            tail->textFromValueFunction = [](double v) { return juce::String(v, 1) + " s"; };
            tail->setValue(safe->session.freezeTailSeconds(), juce::dontSendNotification);
            auto* slider = tail.get();
            const auto commitTail = [safe, slider] { if (safe) safe->session.setFreezeTailSeconds(slider->getValue()); };
            tail->onValueChange = [slider, commitTail] { if (!slider->isMouseButtonDown()) commitTail(); };
            tail->onDragEnd = commitTail;
            rows->add("Freeze tail", std::move(tail),
                      juce::String::fromUTF8("0\xe2\x80\x93" "30 s \xc2\xb7 saved for this computer. A frozen track's file runs this long past its last part, for reverbs and releases; it applies to the next freeze."));
            return rows;
        } });
    auto panel = std::make_unique<SettingsPanel>(std::move(categories), category);
    panel->onCategoryShown = [safe](int shown)
    {
        if (!safe) return;
        safe->lastSettingsCategory = shown;
        if (shown == settingsAudio) safe->showStatus("Playback stopped | Audio changes apply immediately and are saved for this computer");
        if (shown == settingsKeys) safe->showStatus("Edit shortcuts with + / remove; conflicts require reassignment. Changes are saved for this computer.");
    };
    panel->onClose = [safe] { if (safe && safe->settingsWindow) safe->settingsWindow->exitModalState(0); };
    panel->setSize(900, 700);
    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Settings";
    options.dialogBackgroundColour = palette::background;
    options.componentToCentreAround = this;
    options.associatedComponent = this;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.content.setOwned(panel.release());
    options.content->setLookAndFeel(&look);
    settingsWindow.reset(options.create());
    settingsWindow->setResizeLimits(880, 680, 1400, 1100);
    // Modal like the old Audio settings: a device change never races an edit in the main window.
    settingsWindow->enterModalState(true, juce::ModalCallbackFunction::create([safe](int)
    {
        if (safe) juce::MessageManager::callAsync([safe] { if (safe) { safe->settingsWindow.reset(); safe->updateTransport(); } });
    }), false);
    // The window is key only after the OS shows it; the search field takes the keys then.
    juce::MessageManager::callAsync([safe]
    {
        if (safe && safe->settingsWindow)
            if (auto* settings = dynamic_cast<SettingsPanel*>(safe->settingsWindow->getContentComponent())) settings->focusSearch();
    });
    updateTransport();
}
void MainComponent::showAddTracksDialog()
{
    if (addTracksWindow && addTracksWindow->isVisible()) { addTracksWindow->toFront(true); return; }
    roll.cancelGesture();
    auto panel = std::make_unique<AddTracksPanel>(session, arrangement);
    juce::Component::SafePointer<MainComponent> safe(this);
    // Closing defers the delete: the window owns the panel whose button is calling.
    const auto close = [safe] { juce::MessageManager::callAsync([safe] { if (safe) safe->addTracksWindow.reset(); }); };
    auto* raw = panel.get();
    panel->onClose = close;
    panel->onCreate = [safe, raw, close]
    {
        if (!safe) return;
        std::vector<juce::ValueTree> created;
        const auto made = safe->session.addTracks(raw->request(), &created);
        if (safe->showResult(made))
            if (const auto description = raw->chosenInstrument())
                safe->showResult(safe->session.loadInstrument(*description, created));
        safe->refresh();
        if (made.wasOk()) close();
    };
    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Add Multiple Tracks";
    options.dialogBackgroundColour = palette::background;
    options.componentToCentreAround = this;
    options.resizable = false;
    options.content.setOwned(panel.release());
    options.content->setLookAndFeel(&look);
    // Not modal: the shared colour picker opens beside it and must take clicks.
    addTracksWindow.reset(options.create());
    addTracksWindow->setVisible(true);
}
// D06.2: the open part's track takes the chords, voiced with the last write settings; the conflict
// prompt asks first when the range already holds notes.
void MainComponent::writeChordsIntoOpenPart(std::vector<chord::Event> events)
{
    const auto part = session.selectedPart();
    juce::ValueTree track;
    for (const auto& info : session.parts())
        if (info.identity == part) track = session.trackIdentity(info.track);
    if (!part.isValid() || !track.isValid()) { showStatus("Open a part to write the chords into.", true); return; }
    arrangement.writeChords(track, std::move(events), part, false);
}
void MainComponent::syncHarmonyControls()
{
    const auto& view = session.chordRollView();
    roll.syncFoldButton();
    roll.foldButton.setTooltip(withShortcut("Fold the pitch rows: Off, Scale or Used notes", commands.shortcut(command::foldToScale), " (Scale ", ")"));
    rollScaleButton.setToggleState(view.scaleRows, juce::dontSendNotification);
    rollScaleButton.setTooltip(withShortcut("Shade rows outside the scale and mark in-scale keys", commands.shortcut(command::toggleScaleRows)));
    rollHarmony.setText(roll.harmonyReadout(), juce::dontSendNotification);
}
void MainComponent::chordTrackFromSelection()
{
    std::vector<chord::HeldNote> held;
    double pixelsPerBeat = session.viewZoom().arrangementPixelsPerBeat;
    if (const auto notes = roll.selectedNotes(); !notes.empty())
    {
        const auto origin = session.editorOriginInBeats();
        for (const auto& n : notes) held.push_back({ origin + n.value.start, origin + n.value.start + n.value.duration, n.value.pitch });
        pixelsPerBeat = session.viewZoom().rollPixelsPerQuarter;
    }
    else held = session.heldNotesOfParts(session.selectedParts());
    if (held.empty()) { showStatus("Select notes or MIDI parts to read chords from.", true); return; }
    auto events = session.chordsFromNotes(held, pixelsPerBeat);
    if (events.empty()) { showStatus("No chord was recognised in the selection.", true); return; }
    double from = events.front().start, to = events.back().end;
    for (const auto& n : held) to = std::max(to, n.end);
    const auto existing = session.chords();
    const auto overlapping = std::count_if(existing.begin(), existing.end(), [from, to](const chord::Event& e)
    { return e.start < to - chord::epsilon && e.end > from + chord::epsilon; });
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto write = [safe, from, to, events]
    {
        if (!safe) return;
        safe->session.setChordLaneShown(true);
        if (safe->showResult(safe->session.replaceChords(from, to, events, "Chord track from selection")))
            safe->showStatus(juce::String((int) events.size()) + (events.size() == 1 ? " chord" : " chords") + " written on the chord track.");
        safe->refresh();
    };
    if (overlapping == 0) { write(); return; }
    messageBox = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon)
        .withTitle("The chord track already has chords there")
        .withMessage(juce::String((int) overlapping) + (overlapping == 1 ? " chord" : " chords")
                     + " in that range. Replace removes them and writes the chords heard in the selection.")
        .withAssociatedComponent(this).withButton("Replace", 1).withButton("Cancel", 0),
        [write](int choice) { if (choice == 1) write(); });
}
// D68: the notes' voices on new tracks; asks whether to keep or delete the originals.
std::vector<juce::ValueTree> MainComponent::splitSourceNotes() const
{
    std::vector<juce::ValueTree> notes;
    for (const auto& n : roll.selectedNotes()) notes.push_back(n.identity);
    if (notes.empty())
        for (const auto& part : session.selectedParts())
            for (const auto& n : session.notes(part)) notes.push_back(n.identity);
    return notes;
}
void MainComponent::splitChordIntoTracks()
{
    const auto notes = splitSourceNotes();
    int voices = 0;
    if (const auto check = session.voicesToSplit(notes, voices); check.failed()) { showStatus(check.getErrorMessage(), true); return; }
    juce::Component::SafePointer<MainComponent> safe(this);
    messageBox = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon)
        .withTitle("Split into " + juce::String(voices) + " tracks")
        .withMessage("Each voice goes to a new track below, top voice first. Keep leaves the original notes in place; "
                     "Delete removes them.")
        .withAssociatedComponent(this).withButton("Keep", 1).withButton("Delete", 2).withButton("Cancel", 0),
        [safe, notes, voices](int choice)
        {
            if (!safe || choice == 0) return;
            if (safe->showResult(safe->session.splitIntoVoiceTracks(notes, choice == 1)))
                safe->showStatus(juce::String(voices) + " voices split into new tracks.");
            safe->refresh();
        });
}
// D69: one undo step; the status says how many notes moved. Since 2026-11-13 it is the drawer's Scale
// quantize function: it applies a pending preview, else runs with the drawer's direction.
void MainComponent::quantisePitchToScale()
{
    if (session.midiPreview() == ProjectSession::MidiFunction::scaleQuantize) { applyFunction(ProjectSession::MidiFunction::scaleQuantize); return; }
    const auto request = functionRequest(ProjectSession::MidiFunction::scaleQuantize);
    int moved = 0;
    if (showResult(session.quantisePitchToScale(request.notes, moved, request.scaleDirection)))
        showStatus(juce::String(moved) + (moved == 1 ? " note" : " notes") + " moved to the scale.");
    refresh();
}
// ---- D102: MIDI functions ----------------------------------------------------------------------
int MainComponent::functionCommand(ProjectSession::MidiFunction f)
{
    switch (f)
    {
        case ProjectSession::MidiFunction::quantize: return command::midiQuantize;
        case ProjectSession::MidiFunction::humanize: return command::midiHumanize;
        case ProjectSession::MidiFunction::transpose: return command::midiTranspose;
        case ProjectSession::MidiFunction::noteOperator: return command::midiNoteOperator;
        case ProjectSession::MidiFunction::strum: return command::midiStrum;
        case ProjectSession::MidiFunction::legato: return command::legato;
        case ProjectSession::MidiFunction::scaleQuantize: return command::quantisePitchToScale;
    }
    return command::midiQuantize;
}
bool MainComponent::keepsFunctionPreview(int id)
{
    // The functions themselves (Apply), the transport and the view keep a pending preview.
    switch (id)
    {
        case command::midiQuantize: case command::midiHumanize: case command::midiTranspose: case command::midiNoteOperator: case command::midiStrum: case command::legato:
        case command::quantisePitchToScale:
        case command::playStop: case command::stop: case command::start: case command::loopTransport: case command::metronome:
        case command::zoomIn: case command::zoomOut: case command::fitRollWidth: case command::fitRollHeight:
        case command::rollZoomInVertically: case command::rollZoomOutVertically: case command::palette:
            return true;
        default:
            return false;
    }
}
ProjectSession::MidiFunctionRequest MainComponent::functionRequest(ProjectSession::MidiFunction f) const
{
    ProjectSession::MidiFunctionRequest r;
    r.function = f;
    const auto& s = functionsDrawer.settings();
    r.quantize = s.quantize;
    if (s.quantizeFollowsSnap)
    {
        const auto g = session.gridSetting();
        r.quantize.value = g.mode == grid::Mode::free ? 16 : roll.gridValueInView();
        r.quantize.feel = g.mode == grid::Mode::free ? grid::Feel::straight : g.feel;
    }
    r.humanize = s.humanize;
    r.transpose = s.transpose;
    r.noteOperator = s.noteOperator;
    r.strum = s.strum;
    r.legatoOverlapTicks = session.legatoOverlapTicks();
    r.scaleDirection = s.scaleDirection;
    r.seed = functionsDrawer.seed();
    // The arrangement's inline notes (D49) share the editor's selection.
    r.fromSelection = !roll.selectedNotes().empty() && (editorOpen || commandContext() == CommandContext::inlineNotes);
    if (r.fromSelection)
        for (const auto& n : roll.selectedNotes()) r.notes.push_back(n.identity);
    else
        for (const auto& part : session.selectedParts())
            for (const auto& n : session.notes(part)) r.notes.push_back(n.identity);
    return r;
}
juce::String MainComponent::functionScopeText(bool& any) const
{
    any = false;
    if (editorOpen && !roll.selectedNotes().empty())
    {
        std::vector<juce::ValueTree> parts;
        const auto notes = roll.selectedNotes();
        for (const auto& n : notes)
            if (const auto p = session.partOfNote(n.identity); std::find(parts.begin(), parts.end(), p) == parts.end()) parts.push_back(p);
        any = true;
        return juce::String(notes.size()) + (notes.size() == 1 ? " note" : " notes") + juce::String::fromUTF8(" \xc2\xb7 ")
            + juce::String(parts.size()) + (parts.size() == 1 ? " part" : " parts");
    }
    int parts = 0;
    for (const auto& part : session.selectedParts()) if (!session.notes(part).empty()) ++parts;
    if (parts == 0) return "Nothing to process";
    any = true;
    return "All notes of " + juce::String(parts) + (parts == 1 ? " part" : " parts");
}
void MainComponent::syncFunctionsDrawer()
{
    bool any = false;
    const auto text = functionScopeText(any);
    functionsDrawer.setTarget(text, any && !session.isRecording());
    functionsDrawer.setPreview(session.midiPreview());
    if (functionsDrawer.settings().open[static_cast<size_t>(ProjectSession::MidiFunction::scaleQuantize)] && any)
    {
        const auto notes = functionRequest(ProjectSession::MidiFunction::scaleQuantize).notes;
        const auto outside = session.notesOutsideScale(notes);
        functionsDrawer.setScaleReadout(juce::String(outside) + " of " + juce::String(notes.size()) + (notes.size() == 1 ? " note" : " notes")
                                        + " outside the scale");
    }
    else functionsDrawer.setScaleReadout({});
    const auto g = session.gridSetting();
    functionsDrawer.setSnapName("Snap (" + (g.mode == grid::Mode::free ? juce::String("1/16") : grid::name(roll.gridValueInView(), g.feel)) + ")");
    functionsDrawer.setCollapseHint(withShortcut(functionsDrawer.settings().collapsed ? "Expand MIDI functions" : "Collapse MIDI functions",
                                                 commands.shortcut(command::midiFunctions)));
}
void MainComponent::previewFunction(ProjectSession::MidiFunction f)
{
    const auto request = functionRequest(f);
    if (request.notes.empty()) { showStatus("Select notes or MIDI parts first.", true); return; }
    // Another function's preview is cancelled first, and its values go back with its notes.
    if (const auto other = session.midiPreview(); other && *other != f)
    {
        functionsDrawer.restore(*other);
        session.cancelMidiPreview();
    }
    int changed = 0;
    std::vector<juce::ValueTree> produced;
    const auto result = session.previewMidiFunction(request, changed, &produced);
    if (result.wasOk() && f == ProjectSession::MidiFunction::noteOperator && request.fromSelection) roll.setSelectedNotes(produced);
    if (result.failed()) showStatus(result.getErrorMessage(), true);
    else showStatus(ProjectSession::midiFunctionName(f) + " preview: " + juce::String(changed) + (changed == 1 ? " change" : " changes")
                    + ". Return applies, Esc cancels.");
    refresh();
}
void MainComponent::applyFunction(ProjectSession::MidiFunction f)
{
    const auto name = ProjectSession::midiFunctionName(f);
    if (session.midiPreview() == f)
    {
        session.applyMidiPreview();
        showStatus(name + " applied.");
        refresh();
        return;
    }
    const auto request = functionRequest(f);
    int changed = 0;
    std::vector<juce::ValueTree> produced;
    if (showResult(session.runMidiFunction(request, changed, &produced)))
    {
        if (f == ProjectSession::MidiFunction::noteOperator && request.fromSelection) roll.setSelectedNotes(produced);
        showStatus(name + ": " + juce::String(changed) + (changed == 1 ? " change." : " changes."));
    }
    refresh();
}
void MainComponent::transposeStep(int semitones, int octaves, bool inScale)
{
    auto request = functionRequest(ProjectSession::MidiFunction::transpose);
    request.transpose = { semitones, octaves, inScale };
    int changed = 0;
    if (showResult(session.runMidiFunction(request, changed)))
        showStatus("Transposed " + juce::String(changed) + (changed == 1 ? " note." : " notes."));
    refresh();
}
void MainComponent::cancelFunctionPreview()
{
    const auto pending = session.midiPreview();
    if (!pending) return;
    functionsDrawer.restore(*pending);
    session.cancelMidiPreview();
    showStatus("Preview cancelled.");
    refresh();
}
// ---- D103: step input ----------------------------------------------------------------------------
juce::String MainComponent::stepStatus() const
{
    const auto& s = stepInput.settings;
    const auto key = [this](int id, const char* fallback) { const auto k = commands.shortcut(id); return k.isEmpty() ? juce::String(fallback) : k; };
    const auto dot = juce::String::fromUTF8(" \xc2\xb7 ");
    return "Step input" + dot + "1/" + juce::String(s.value) + (s.feel == grid::Feel::triplet ? " triplet" : s.feel == grid::Feel::dotted ? " dotted" : "")
        + dot + (s.fixedVelocity ? "velocity " + juce::String(s.velocity) : juce::String("keyboard velocity"))
        + dot + key(command::stepRest, "-") + " rest" + dot + key(command::stepTie, "-") + " tie" + dot + key(command::stepBack, "-") + " back";
}
void MainComponent::syncStepControls()
{
    const auto& s = stepInput.settings;
    stepButton.setToggleState(stepInput.active(), juce::dontSendNotification);
    stepButton.setTooltip(withShortcut("Step input: enter notes and chords from a MIDI keyboard at the playhead", commands.shortcut(command::stepInput)));
    int index = 0;
    for (int v = s.value; v > 1; v /= 2) ++index;
    stepLengthBox.setSelectedItemIndex(index, juce::dontSendNotification);
    stepTriplet.setToggleState(s.feel == grid::Feel::triplet, juce::dontSendNotification);
    stepDotted.setToggleState(s.feel == grid::Feel::dotted, juce::dontSendNotification);
    stepTriplet.setTooltip(withShortcut("Triplet", commands.shortcut(command::stepTriplet)));
    stepDotted.setTooltip(withShortcut("Dotted", commands.shortcut(command::stepDotted)));
    stepVelocityButton.setButtonText((s.fixedVelocity ? "Velocity: " + juce::String(s.velocity) : juce::String("Velocity: Keyboard"))
                                     + juce::String::fromUTF8(" \xe2\x96\xbe"));
    roll.setStepCursor(stepInput.active() ? std::optional<double>(stepInput.stepLength()) : std::nullopt);
}
void MainComponent::setStepSettings(const StepInput::Settings& settings)
{
    stepInput.settings = settings;
    session.setStepInputSettings(StepInput::toJson(settings));
    syncStepControls();
    if (stepInput.active()) showStatus(stepStatus());
}
void MainComponent::toggleStepInput()
{
    if (stepInput.active()) { stopStepInput("Step input off."); return; }
    if (auto listening = session.startStepListening(); !showResult(listening)) return;
    if (!showResult(stepInput.start(roll.snapDown(session.positionInBeats())))) { session.stopStepListening(); return; }
    showStatus(stepStatus());
    refresh();
    resized();
}
void MainComponent::stopStepInput(const juce::String& reason)
{
    if (!stepInput.active()) return;
    stepInput.stop();
    session.stopStepListening();
    if (reason.isNotEmpty()) showStatus(reason);
    refresh();
    resized();
}
void MainComponent::stepAction(const std::function<juce::Result()>& action)
{
    if (showResult(action())) showStatus(stepStatus());
    refresh();
}
void MainComponent::updateStepInput()
{
    if (!stepInput.active()) return;
    if (session.isPlaying() || session.isRecording()) { stopStepInput("Step input off: the transport started."); return; }
    if (!editorOpen || session.selectedPart() != stepInput.part()) { stopStepInput("Step input off."); return; }
    bool missed = false;
    const auto events = session.takeStepEvents(missed);
    bool wrote = false;
    for (const auto& e : events)
    {
        const auto before = session.positionInBeats();
        if (auto result = stepInput.note(e); result.failed()) { showStatus(result.getErrorMessage(), true); break; }
        wrote |= session.positionInBeats() != before;
    }
    if (missed) showStatus("Step input missed notes.", true);
    if (wrote) { showStatus(stepStatus()); refresh(); }
}
void MainComponent::showStepVelocityMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    const auto& s = stepInput.settings;
    menu.addItem(juce::PopupMenu::Item("From keyboard").setID(1).setTicked(!s.fixedVelocity));
    menu.addSectionHeader("Fixed");
    for (const int v : { 127, 112, 100, 96, 80, 64, 48, 32 })
        menu.addItem(juce::PopupMenu::Item(juce::String(v)).setID(1000 + v).setTicked(s.fixedVelocity && s.velocity == v));
    menu.addItem(juce::PopupMenu::Item(juce::String::fromUTF8("Other…")).setID(2));
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(menuOptions(&stepVelocityButton, {}), [safe](int id)
    {
        if (!safe || id == 0) return;
        auto settings = safe->stepInput.settings;
        if (id == 1) { settings.fixedVelocity = false; safe->setStepSettings(settings); return; }
        if (id > 1000) { settings.fixedVelocity = true; settings.velocity = id - 1000; safe->setStepSettings(settings); return; }
        auto* window = new juce::AlertWindow("Step input velocity", "A fixed velocity for every step, 1-127.", juce::MessageBoxIconType::NoIcon, safe.getComponent());
        window->addTextEditor("velocity", juce::String(settings.velocity), "Velocity");
        window->addButton("Set", 1, juce::KeyPress(juce::KeyPress::returnKey));
        window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        window->enterModalState(true, juce::ModalCallbackFunction::create([safe, window](int result)
        {
            if (!safe || result != 1) return;
            const auto text = window->getTextEditorContents("velocity").trim();
            const auto value = text.getIntValue();
            if (!text.containsOnly("0123456789") || value < 1 || value > 127) { safe->showStatus("Velocity: 1-127.", true); return; }
            auto settings = safe->stepInput.settings;
            settings.fixedVelocity = true;
            settings.velocity = value;
            safe->setStepSettings(settings);
        }), true);
    });
}
// D78: Reset asks first; it is one undo step.
void MainComponent::resetTransposition()
{
    if (session.transpositions().empty()) { showStatus("There is no transposition to reset.", true); return; }
    juce::Component::SafePointer<MainComponent> safe(this);
    messageBox = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon)
        .withTitle("Reset transposition")
        .withMessage("Every transposition event is removed and the project plays as written. Undo brings them back.")
        .withAssociatedComponent(this).withButton("Reset", 1).withButton("Cancel", 0),
        [safe](int choice)
        {
            if (!safe || choice == 0) return;
            if (safe->showResult(safe->session.resetTransposition())) safe->showStatus("Transposition reset.");
            safe->refresh();
        });
}
// D78: the selected tracks (and the selected folder) follow the global transposition, or play as written. The new
// state is the opposite of the first target's.
void MainComponent::toggleFollowTransposition()
{
    const auto folder = session.selectedFolder();
    std::vector<juce::ValueTree> tracks;
    for (const auto& track : session.selectedTrackIdentities())
        if (trackKind::isMidi(track) || trackKind::isAudio(track)) tracks.push_back(track);
    if (tracks.empty() && folder.isEmpty()) { showStatus("Select a MIDI or audio track.", true); return; }
    const bool follows = !(tracks.empty() ? session.ownFolderFollowsTransposition(folder) : session.ownFollowsTransposition(tracks.front()));
    if (showResult(session.setFollowsTransposition(tracks, tracks.empty() ? std::vector<juce::String> { folder } : std::vector<juce::String> {}, follows)))
        showStatus(follows ? "Follows the global transposition." : "Plays as written.");
    refresh();
}
void MainComponent::stampChord()
{
    const auto chord = chord::at(session.chords(), session.positionInBeats());
    if (!chord) { showStatus("There is no chord at the playhead.", true); return; }
    writeChordsIntoOpenPart({ *chord });
}
void MainComponent::refreshAudioSettingsHints()
{
    if (auto* panel = audioSettingsPanel())
        {
            panel->setHints(commands.shortcut(command::selectAllAudioInputs), commands.shortcut(command::selectAllAudioOutputs));
            panel->setLatencyHints(commands.shortcut(command::lowLatencyManual), commands.shortcut(command::lowLatencyAutomatic),
                commands.shortcut(command::lowLatencyToggle), commands.shortcut(command::lowLatencyBuffer));
            panel->setLatencyState(session.lowLatencyAutomatic(), session.lowLatencyEnabled(), session.isRecording(),
                session.availableBufferSizes(), session.lowLatencyBufferSize(), session.lowLatencyStatus());
        }
}
void MainComponent::selectAllAudioChannels(bool inputs)
{
    if (inputs && !audioInputPermissionGranted())
    {
        juce::Component::SafePointer<MainComponent> safe(this);
        requestAudioInputPermission([safe](bool granted)
        {
            if (!safe) return;
            if (granted) safe->selectAllAudioChannels(true);
            else
            {
                const juce::String message = "Input permission denied. Enable Composer DAW in System Settings > Privacy & Security > Microphone.";
                safe->showStatus(message, true);
                if (auto* panel = safe->audioSettingsPanel()) panel->setFeedback(message);
            }
        });
        return;
    }
    const auto result = session.selectAllAudioChannels(inputs);
    const auto message = result.failed() ? result.getErrorMessage() : inputs
        ? "All input channels enabled. Track monitoring is unchanged." : "All output channels enabled.";
    showStatus(message, result.failed());
    if (auto* panel = audioSettingsPanel()) panel->setFeedback(message);
    updateTransport();
}
void MainComponent::showPluginSettings() { showSettings(settingsPlugins); }
void MainComponent::showTrackRouting(bool input, juce::Component* clicked)
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid() || (input && session.isRecording())) return;
    // D100: each track has one input of its kind; an audio track's In is its physical audio input.
    if (input && trackKind::isAudio(target)) { showAudioInputMenu(false, clicked); return; }
    const auto devices = input ? session.midiInputs() : session.audioOutputs();
    const auto current = input ? session.midiInputID(target) : session.audioOutputID(target);
    juce::PopupMenu menu;
    menu.addSectionHeader(session.trackName(target) + (input ? " — MIDI input" : " — Audio output"));
    if (current.isNotEmpty() && std::none_of(devices.begin(), devices.end(), [&](const auto& d) { return d.identifier == current; }))
        menu.addSectionHeader("Unavailable device — choose a replacement");
    menu.addItem(1, input ? "None" : "Default audio output", true, current.isEmpty());
    for (size_t i = 0; i < devices.size(); ++i)
        menu.addItem(static_cast<int>(i) + 10, devices[i].name, true, devices[i].identifier == current);
    if (!input)
    {
        if (session.midiOutputID(target).isNotEmpty())
            menu.addSectionHeader("Choosing audio replaces the legacy MIDI route. For hardware, load VirtualExternal in FX 1.");
        menu.addSectionHeader("Enable additional channel groups in Audio settings");
    }
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(menuOptions(clicked, { input ? "input" : "output" }),
        [safe, target, input, devices](int id)
        {
            if (!safe || !id) return;
            const auto device = id == 1 ? juce::String() :
                id >= 10 && id < 10 + static_cast<int>(devices.size()) ? devices[static_cast<size_t>(id - 10)].identifier : juce::String();
            if (id != 1 && (id < 10 || id >= 10 + static_cast<int>(devices.size()))) return;
            safe->showResult(input ? safe->session.setMidiInput(device, target) : safe->session.setAudioOutput(device, target));
            safe->refresh();
        });
}
// D100: the empty-space menu of the sequencer track column and the mixer bank, at the pointer.
void MainComponent::showTrackCreationMenu(juce::Point<int> screen)
{
    auto menu = trackCreationMenu::build([this](int id) { return commands.shortcut(id); }, true,
                                         [this](int id) { return commands.enabled(id); });
    menu.setLookAndFeel(&look);
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screen.x, screen.y, 1, 1 }),
        [safe](int id) { if (safe && id != 0) safe->commands.invoke(id); });
}
void MainComponent::showBusOutputMenu(juce::Component* clicked)
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid()) return;
    const auto destinations = session.busDestinations(target);
    const auto current = session.trackOutputDestination(target);
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    menu.addSectionHeader(session.trackName(target) + " — Output: " + session.audioOutputName(target));
    const auto master = session.masterTrackIdentity();
    const auto masterName = master.isValid() ? session.trackName(master) : juce::String("Default audio output");
    if (session.trackOutputUnresolved(target))
        menu.addSectionHeader("Saved bus destination is missing: choose an output to resolve it");
    menu.addItem(1, masterName, true, !current.isValid() || (master.isValid() && current == master));
    if (destinations.empty())
        menu.addSectionHeader("No bus destinations yet: create a bus first");
    for (size_t i = 0; i < destinations.size(); ++i)
        menu.addItem(10 + static_cast<int>(i), "Bus: " + session.trackName(destinations[i]), true,
            current.isValid() && current == destinations[i]);
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(menuOptions(clicked, { "output" }),
        [safe, target, destinations](int id)
        {
            if (!safe || !id) return;
            if (id == 1) safe->showResult(safe->session.resetTrackOutput(target));
            else if (juce::isPositiveAndBelow(id - 10, static_cast<int>(destinations.size())))
                safe->showResult(safe->session.setTrackOutput(target, destinations[static_cast<size_t>(id - 10)]));
            safe->refresh();
        });
}
void MainComponent::showControllerLaneMenu()
{
    if (!session.selectedPart().isValid()) return;
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    menu.addSectionHeader("Controller lane");
    // The common controllers first; the rest of the range stays reachable by number.
    const int common[] { 1, 2, 7, 10, 11, 64, 66, 67, 71, 74 };
    juce::PopupMenu controllers;
    for (int number : common)
        controllers.addItem (30000 + number, style::controllerName (number));
    controllers.addSeparator();
    juce::PopupMenu extra;
    extra.addItem (40000 + controller::pitchBendType, "Pitch bend");
    extra.addItem (40000 + controller::channelPressureType, "Channel pressure");
    controllers.addSubMenu ("Pitch bend and pressure", extra);
    controllers.addSeparator();
    controllers.addItem (1, "Other CC...");
    menu.addSubMenu ("Add controller lane", controllers);
    // D61.2: the same picker as the arrangement's, for a Region lane of the part's track.
    juce::PopupMenu::Item region (juce::String::fromUTF8 ("Automation (region)\xe2\x80\xa6"));
    region.itemID = command::automationAddRegionLane;
    region.shortcutKeyDescription = commands.shortcut (command::automationAddRegionLane);
    menu.addItem (std::move (region));
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto part = session.selectedPart();
    menu.showMenuAsync (menuAnchor::options(nullptr), [safe, part] (int id)
    {
        if (safe == nullptr || id == 0) return;
        if (id == command::automationAddRegionLane) { safe->commands.invoke (id); return; }
        if (id == 1)
        {
            auto* window = new juce::AlertWindow ("Other CC", "Controller number 0-127", juce::MessageBoxIconType::NoIcon, safe);
            window->addTextEditor ("number", "", "Number");
            window->addButton ("Add", 1, juce::KeyPress (juce::KeyPress::returnKey));
            window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, part, window] (int result)
            {
                if (safe == nullptr || result != 1) return;
                const auto number = window->getTextEditorContents ("number").getIntValue();
                safe->showResult (safe->session.addControllerLane (part, number));
                safe->refresh();
                safe->roll.focusControllerLaneType (number);
            }), true);
            return;
        }
        const auto type = id >= 40000 ? id - 40000 : id - 30000;
        safe->showResult (safe->session.addControllerLane (part, type));
        safe->refresh();
        safe->roll.focusControllerLaneType (type);
    });
}
void MainComponent::showControllerLaneContextMenu()
{
    const auto part = session.selectedPart();
    const auto type = roll.controllerLaneType();
    if (! part.isValid() || type < 0) return;
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    for (const auto id : { command::addControllerLane, command::renameControllerLane,
                           command::collapseControllerLane, command::simplifyControllerLane,
                           command::editControllerCurvature, command::resetControllerCurvature,
                           command::removeControllerLane })
        if (const auto* entry = commands.find (id))
        {
            juce::PopupMenu::Item item (entry->name);
            item.itemID = id;
            item.shortcutKeyDescription = commands.shortcut (id);
            item.isEnabled = commands.enabled (id);
            if (id == command::addControllerLane) menu.addSeparator();
            menu.addItem (std::move (item));
        }
    juce::Component::SafePointer<MainComponent> safe (this);
    menu.showMenuAsync (menuAnchor::options(nullptr),
                        [safe] (int id) { if (safe && id) safe->commands.invoke (id); });
}
// D69: the note commands of the selected notes, each with its live binding.
void MainComponent::showNoteContextMenu(juce::Point<int> screen)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    for (const int id : std::initializer_list<int> { command::quantisePitchToScale, command::splitChordIntoTracks, command::chordTrackFromSelection, 0,
                           command::midiQuantize, command::midiHumanize, command::midiTranspose, command::midiNoteOperator, command::midiStrum })
        if (id == 0) menu.addSeparator(); // D102: the drawer's functions with its current values
        else if (const auto* entry = commands.find(id))
        {
            juce::PopupMenu::Item item(entry->name);
            item.itemID = id;
            item.shortcutKeyDescription = commands.shortcut(id);
            item.isEnabled = commands.enabled(id);
            menu.addItem(std::move(item));
        }
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screen.x, screen.y, 1, 1 }),
                       [safe](int id) { if (safe && id) safe->commands.invoke(id); });
}
void MainComponent::editControllerCurvature()
{
    if (! roll.hasControllerCurveTarget()) return;
    auto* window = new juce::AlertWindow ("Controller curvature", "Curvature in percent: 0 is straight, positive bows upward, -100 to 100.",
                                          juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("curvature", juce::String (juce::roundToInt (roll.controllerCurvature())), "Curvature %");
    window->addButton ("Apply", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safe (this);
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window] (int result)
    {
        if (safe == nullptr || result != 1) return;
        const auto text = window->getTextEditorContents ("curvature").trim().upToFirstOccurrenceOf ("%", false, false).trim();
        const auto valid = text.isNotEmpty() && text.containsOnly ("+-0123456789.");
        safe->showResult (valid ? safe->roll.setControllerCurvature (text.getDoubleValue())
                                : juce::Result::fail ("Curvature must be a number from -100 to 100 percent."));
        safe->refresh();
    }), true);
}
void MainComponent::toggleControllerLaneCollapsed()
{
    const auto part = session.selectedPart();
    const auto type = roll.controllerLaneType();
    if (part.isValid() && type >= 0)
    {
        const auto lanes = session.controllerLanes (part);
        for (const auto& lane : lanes)
            if (lane.type == type)
            {
                showResult (session.setControllerLaneCollapsed (part, type, ! lane.collapsed));
                break;
            }
    }
    refresh();
}
void MainComponent::showSendsMenu(juce::Component* clicked)
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid() || session.isRecording()) return;
    const bool canSend = trackRole::acceptsSends(session.role(target));
    // Assigned sends always show, so a send the composer made stays editable; new ones only to
    // destinations that would not close a feedback loop.
    auto buses = session.sendDestinations(target);
    const auto existing = session.sends(target);
    for (const auto& entry : session.fxBuses())
        if (std::any_of(existing.begin(), existing.end(), [&](const auto& s) { return s.bus == entry.bus; })
            && std::none_of(buses.begin(), buses.end(), [&](const auto& b) { return b.bus == entry.bus; }))
            buses.push_back(entry);
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    menu.addSectionHeader(session.trackName(target) + " — Sends");
    if (!canSend)
        menu.addSectionHeader("An FX track feeds from sends only; it cannot send");
    // D93: creating the destination here also creates the send into it, in one undo step.
    menu.addItem(1, "Send to New FX Track", canSend);
    menu.addItem(2, "Send to New Bus Track", canSend);
    menu.addSeparator();
    static constexpr double levels[] { -60.0, -24.0, -18.0, -12.0, -6.0, -3.0, 0.0, 6.0 };
    for (const auto& bus : buses)
    {
        const auto found = std::find_if(existing.begin(), existing.end(), [&](const auto& s) { return s.bus == bus.bus; });
        const bool routed = found != existing.end();
        juce::PopupMenu channel;
        juce::PopupMenu::Item toggle(routed ? (found->enabled ? "Mute send" : "Enable send") : "Create send");
        toggle.itemID = 1000 + bus.bus * 10 + 0;
        channel.addItem(std::move(toggle));
        if (routed)
        {
            juce::PopupMenu level;
            for (size_t i = 0; i < std::size(levels); ++i)
                level.addItem(10000 + bus.bus * 100 + static_cast<int>(i),
                    juce::String(levels[i], 1) + " dB", true, std::abs(found->levelDb - levels[i]) < 0.05);
            channel.addSubMenu("Level: " + juce::String(found->levelDb, 1) + " dB", level);
            channel.addItem(1000 + bus.bus * 10 + 1, sendPosition::label(sendPosition::Type::preFader), true, found->preFader);
            channel.addItem(1000 + bus.bus * 10 + 2, sendPosition::label(sendPosition::Type::postFader), true, !found->preFader);
            channel.addSeparator();
            channel.addItem(1000 + bus.bus * 10 + 3, "Remove send");
        }
        // The submenu title carries the send state; JUCE has no ticked submenu item here.
        menu.addSubMenu("Send to " + bus.name + (routed ? (found->enabled ? "  (on)" : "  (muted)") : "  (off)"),
            channel, trackRole::acceptsSends(session.role(target)));
    }
    if (buses.empty() && canSend) menu.addSectionHeader("No FX or bus track to send into yet");
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(menuOptions(clicked, { "sends", "newSend" }),
        [safe, target, existing](int id)
        {
            if (!safe || !id) return;
            if (id == 1 || id == 2)
            {
                safe->showResult(safe->session.sendToNewChannel({ target },
                    id == 1 ? ProjectSession::TrackRole::fx : ProjectSession::TrackRole::bus));
                safe->refresh();
                return;
            }
            static constexpr double levels[] { -60.0, -24.0, -18.0, -12.0, -6.0, -3.0, 0.0, 6.0 };
            const auto select = [&](int bus) -> std::optional<ProjectSession::SendInfo>
            {
                const auto found = std::find_if(existing.begin(), existing.end(), [&](const auto& s) { return s.bus == bus; });
                return found == existing.end() ? std::optional<ProjectSession::SendInfo>() : std::optional<ProjectSession::SendInfo>(*found);
            };
            if (id >= 10000)
            {
                const int index = (id - 10000) % 100, bus = (id - 10000) / 100;
                if (!juce::isPositiveAndBelow(index, static_cast<int>(std::size(levels)))) return;
                if (const auto send = select(bus))
                    safe->showResult(safe->session.setSend(target, bus, send->enabled, levels[index], send->preFader));
                safe->refresh();
                return;
            }
            if (id >= 1000)
            {
                const int action = (id - 1000) % 10, bus = (id - 1000) / 10;
                const auto send = select(bus);
                if (action == 3) safe->showResult(safe->session.removeSend(target, bus));
                else if (send && action == 0) safe->showResult(safe->session.setSend(target, bus, !send->enabled, send->levelDb, send->preFader));
                else if (send && action == 1) safe->showResult(safe->session.setSend(target, bus, send->enabled, send->levelDb, true));
                else if (send && action == 2) safe->showResult(safe->session.setSend(target, bus, send->enabled, send->levelDb, false));
                else if (!send && action == 0) safe->showResult(safe->session.setSend(target, bus, true, 0.0, false));
                safe->refresh();
            }
        });
}
void MainComponent::showNewFxSendMenu(juce::Component* clicked)
{
    // UI10.7: the picker opens beside the button; no menu lists plugins.
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid() || session.isRecording()) return;
    const auto available = session.effects();
    if (available.isEmpty()) { commands.invoke(command::discoverPlugins); return; }
    juce::Component::SafePointer<MainComponent> safe(this);
    PluginPicker::launch(std::make_unique<PluginPicker>(session, "New FX send", available, "Audio effects",
        "Loaded on a new FX return that " + session.trackName(target) + " sends into", "Create",
        [safe](const juce::PluginDescription& plugin) { if (safe) safe->createSendWithEffect(plugin); }),
        PluginPicker::beside(clicked));
}
void MainComponent::showEffectPicker(int at, juce::Component* clicked)
{
    // UI10.7: an insert's picker, with "New rack" as its first row.
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid()) return;
    juce::Component::SafePointer<MainComponent> safe(this);
    auto picker = std::make_unique<PluginPicker>(session, "Add audio effect", session.effects(), "Audio effects",
        session.trackName(target) + (at < 0 ? juce::String::fromUTF8(" \xc2\xb7 after the last insert") : juce::String::fromUTF8(" \xc2\xb7 before insert ") + juce::String(at + 1)), "Load",
        [safe, target, at](const juce::PluginDescription& plugin)
        {
            if (!safe) return;
            safe->showResult(safe->session.loadEffect(plugin, target, at));
            safe->refresh();
        });
    picker->setLeadingAction("New rack", "an empty FX rack in this slot", [safe] { if (safe) safe->commands.invoke(command::newRack); });
    PluginPicker::launch(std::move(picker), PluginPicker::beside(clicked != nullptr ? clicked : menuAnchor::requested().getComponent()));
}
void MainComponent::showInstrumentPicker(juce::Component* clicked)
{
    // UI10.7: the instrument slot's picker, with "New instrument rack" as its first row.
    const auto selectedTrack = session.selectedTrackIdentity();
    if (!selectedTrack.isValid() || session.isLoadingInstrument()) return;
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto selectTarget = [safe, selectedTrack]
    {
        if (!safe) return false;
        for (int i = 0; i < safe->session.trackNames().size(); ++i)
            if (safe->session.trackIdentity(i) == selectedTrack) { safe->session.selectTrack(i); return true; }
        return false;
    };
    auto picker = std::make_unique<PluginPicker>(session, "Choose instrument", session.instruments(), "Instruments",
        "FX 1 (VI) of " + session.trackName(selectedTrack), "Load",
        [safe, selectTarget](const juce::PluginDescription& plugin)
        {
            if (!safe || !selectTarget()) return;
            safe->showResult(safe->session.loadInstrument(plugin));
            safe->refresh();
        });
    if (session.instrumentName() == "None")
        picker->setLeadingAction("New instrument rack", "a rack in FX 1", [safe, selectTarget] { if (safe && selectTarget()) safe->putInstrumentRack(false); });
    PluginPicker::launch(std::move(picker), PluginPicker::beside(clicked != nullptr ? clicked : menuAnchor::requested().getComponent()));
}
bool MainComponent::createSendWithEffect(const juce::PluginDescription& description)
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid() || description.isInstrument) return false;
    const int sourceIndex = session.selectedTrackIndex();
    const auto fxBefore = session.fxTracks();
    if (!showResult(session.addFxTrack())) return false;
    // The new return is the FX channel that was not there before; the master is not one of them.
    juce::ValueTree fxTrack;
    for (const auto& candidate : session.fxTracks())
        if (std::find(fxBefore.begin(), fxBefore.end(), candidate) == fxBefore.end()) { fxTrack = candidate; break; }
    if (!fxTrack.isValid()) return false;
    if (!showResult(session.loadEffect(description, fxTrack)))
    {
        // A return without the requested effect is not what the composer asked for.
        showResult(session.deleteTracks({ fxTrack }));
        if (sourceIndex >= 0) session.selectTrack(sourceIndex);
        refresh();
        return false;
    }
    int bus = -1;
    for (const auto& entry : session.fxBuses())
        if (entry.track == fxTrack) bus = entry.bus;
    const bool sent = bus >= 0 && showResult(session.setSend(target, bus, true, 0.0, false));
    if (sourceIndex >= 0) session.selectTrack(sourceIndex);
    refresh();
    return sent;
}
void MainComponent::showEffectMenu(int focusSlot, juce::Component* clicked)
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid()) return;
    const auto loaded = session.effectNames(target);
    const auto available = session.effects();
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    menu.addSectionHeader(session.trackName(target) + " — Audio effects");
    const bool hasFocusSlot = focusSlot >= 0 && focusSlot < loaded.size();
    // A strip row opens its own slot's actions directly: editor, bypass, order and removal.
    if (hasFocusSlot)
    {
        // D88: the quarantine commands act on this slot's plugin; a quarantined one has no editor or bypass.
        const auto plugin = session.effectPluginIdentifier(focusSlot, target);
        const bool held = session.quarantineReason(plugin).isNotEmpty();
        focusPlugin(plugin);
        menu.addSectionHeader(loaded[focusSlot] + (held ? " — quarantined" : session.effectBypassed(focusSlot, target) ? " — bypassed" : " — active"));
        addQuarantineItems(menu, plugin, 40);
        menu.addItem(30, "Open editor", !held);
        menu.addItem(31, session.effectBypassed(focusSlot, target) ? "Enable insert" : "Bypass insert", !held);
        menu.addItem(32, "Move earlier", focusSlot > 0);
        menu.addItem(33, "Move later", focusSlot + 1 < loaded.size());
        menu.addItem(34, "Remove insert");
        // Inserting between two existing inserts: before or after the slot (UI10.7: the picker, no lists).
        menu.addItem(4, "Insert effect before this slot...", !available.isEmpty());
        menu.addItem(5, "Insert effect after this slot...", !available.isEmpty());
        menu.addSeparator();
    }
    if (available.isEmpty()) menu.addItem(1, "Discover plugins...");
    else menu.addItem(3, "Load audio effect...");
    // D59: a rack is an insert too; it opens in the FX Racks tab.
    menu.addItem(9000, "New rack");
    for (int i = 0; i < loaded.size(); ++i)
    {
        juce::PopupMenu slot;
        // Three IDs per slot, decoded below as (id - 10) / 3: a stride of two made slots collide.
        slot.addItem(10 + i * 3, "Open editor");
        slot.addItem(11 + i * 3, session.effectBypassed(i, target) ? "Enable insert" : "Bypass insert");
        slot.addItem(12 + i * 3, "Remove");
        menu.addSubMenu(loaded[i] + (session.effectBypassed(i, target) ? " (bypassed)" : ""), slot);
    }
    if (loaded.isEmpty()) menu.addSectionHeader("No audio effects on this channel");
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(menuOptions(clicked, { "effect:" + juce::String(focusSlot), "effect:-1" }),
        [safe, target, available, focusSlot, loaded](int id)
        {
            if (!safe || !id) return;
            if (id == 1) { safe->commands.invoke(command::discoverPlugins); return; }
            if (id == 9000) { safe->commands.invoke(command::newRack); return; }
            if (id >= 3 && id <= 5)
            {
                // Load at the end, before this slot or after it, like the lists below.
                const int at = id == 3 ? -1 : id == 4 ? focusSlot : focusSlot + 1 < loaded.size() ? focusSlot + 1 : -1;
                safe->showEffectPicker(at, nullptr);
                return;
            }
            if (id >= 100 && id < 100 + available.size())
            {
                safe->showResult(safe->session.loadEffect(available[id - 100], target));
                safe->refresh();
                return;
            }
            if (id >= 200 && id < 200 + available.size())
            {
                safe->showResult(safe->session.loadEffect(available[id - 200], target, focusSlot));
                safe->refresh();
                return;
            }
            if (id >= 300 && id < 300 + available.size())
            {
                const int before = focusSlot + 1 < loaded.size() ? focusSlot + 1 : -1;
                safe->showResult(safe->session.loadEffect(available[id - 300], target, before));
                safe->refresh();
                return;
            }
            if (id >= 40 && id <= 43)
            {
                safe->commands.invoke(id == 40 ? command::pluginRetryQuarantined : id == 41 ? command::pluginReleaseQuarantined
                                    : id == 42 ? command::showQuarantinedPlugins : command::pluginQuarantine);
                return;
            }
            if (id >= 30 && id <= 34)
            {
                if (id == 30) safe->openEffectEditor(focusSlot);
                else if (id == 31) safe->toggleEffectBypass(focusSlot);
                else if (id == 32) safe->moveEffect(focusSlot, -1);
                else if (id == 33) safe->moveEffect(focusSlot, 1);
                else if (id == 34) safe->showResult(safe->session.removeEffect(focusSlot, target));
                safe->refresh();
                return;
            }
            if (id >= 10)
            {
                const int slot = (id - 10) / 3, action = (id - 10) % 3;
                if (action == 0) safe->openEffectEditor(slot);
                else if (action == 1) safe->toggleEffectBypass(slot);
                else safe->showResult(safe->session.removeEffect(slot, target));
                safe->refresh();
            }
        });
}
// D88 ---------------------------------------------------------------------------------------------
void MainComponent::focusPlugin(const juce::String& pluginIdentifier, bool anyTrack)
{
    pluginFocus = { pluginIdentifier, session.selectedTrackIdentity(), anyTrack };
}
juce::String MainComponent::quarantineTarget(bool quarantined) const
{
    const auto fits = [&](const juce::String& plugin)
    { return plugin.isNotEmpty() && session.quarantineReason(plugin).isNotEmpty() == quarantined; };
    const auto track = session.selectedTrackIdentity();
    if ((pluginFocus.anyTrack || pluginFocus.track == track) && fits(pluginFocus.plugin)) return pluginFocus.plugin;
    // D87: an ARA plugin lives in no slot; the selected ARA part stands for it.
    if (const auto part = araEditorPart(); part.isValid())
        if (const auto plugin = session.araPluginIdentifier(part); fits(plugin)) return plugin;
    if (!track.isValid()) return {};
    if (const auto plugin = session.instrumentPluginIdentifier(track); fits(plugin)) return plugin;
    if (quarantined)
        for (int slot = 0; slot < session.effectNames(track).size(); ++slot)
            if (const auto plugin = session.effectPluginIdentifier(slot, track); fits(plugin)) return plugin;
    return {};
}
void MainComponent::addQuarantineItems(juce::PopupMenu& menu, const juce::String& pluginIdentifier, int firstItemID)
{
    if (pluginIdentifier.isEmpty()) return;
    const auto add = [&](int offset, int commandID, const juce::String& text)
    {
        juce::PopupMenu::Item item(text);
        item.itemID = firstItemID + offset;
        item.shortcutKeyDescription = commands.shortcut(commandID);
        menu.addItem(std::move(item));
    };
    if (session.quarantineReason(pluginIdentifier).isNotEmpty())
    {
        add(0, command::pluginRetryQuarantined, "Retry quarantined plugin");
        add(1, command::pluginReleaseQuarantined, "Release plugin from quarantine");
        add(2, command::showQuarantinedPlugins, juce::String::fromUTF8("Show quarantined plugins…"));
        menu.addSeparator();
    }
    else add(3, command::pluginQuarantine, "Quarantine plugin");
}
void MainComponent::quarantineFocusedPlugin()
{
    const auto plugin = quarantineTarget(false);
    // The name is read once it is quarantined: an ARA plugin (D87) is in no slot to read it from.
    if (showResult(session.quarantinePlugin(plugin))) showStatus(session.pluginDisplayName(plugin) + " is quarantined. Its slots keep their settings.");
    refresh();
    if (quarantineList) quarantineList->refresh();
}
void MainComponent::retryQuarantinedPlugin()
{
    const auto plugin = quarantineTarget(true);
    const auto name = session.pluginDisplayName(plugin);
    if (showResult(session.retryQuarantinedPlugin(plugin))) showStatus(name + " loaded and is released from quarantine.");
    refresh();
    if (quarantineList) quarantineList->refresh();
}
void MainComponent::releaseQuarantinedPlugin()
{
    const auto plugin = quarantineTarget(true);
    const auto name = session.pluginDisplayName(plugin);
    if (showResult(session.releaseQuarantinedPlugin(plugin))) showStatus(name + " is released from quarantine.");
    refresh();
    if (quarantineList) quarantineList->refresh();
}
void MainComponent::showQuarantineNotice()
{
    quarantineNotice.reset();
    session.settlePluginLoads();
    auto slots = session.quarantinedSlots();
    if (slots.empty()) return;
    const auto count = static_cast<int>(slots.size());
    juce::Component::SafePointer<MainComponent> safe(this);
    // Closed on the next message: a button of the notice is still inside its own click.
    const auto close = [safe]
    {
        juce::MessageManager::callAsync([safe] { if (safe) { safe->quarantineNotice.reset(); safe->showMissingAudioNotice(); safe->focusEditor(); } });
    };
    quarantineNotice = std::make_unique<QuarantineNotice>(std::move(slots),
        [safe] { if (safe) safe->commands.invoke(command::showQuarantinedPlugins); }, close);
    addAndMakeVisible(*quarantineNotice);
    quarantineNotice->setBounds(getLocalBounds());
    quarantineNotice->toFront(true);
    // After the open's own focus move: Return and Escape belong to the notice while it shows.
    juce::MessageManager::callAsync([safe] { if (safe && safe->quarantineNotice && safe->quarantineNotice->isShowing()) safe->quarantineNotice->grabKeyboardFocus(); });
    showStatus(juce::String(count) + (count == 1 ? " slot holds a quarantined plugin in this project." : " slots hold quarantined plugins in this project."), true);
}
void MainComponent::openFromFinder(const juce::File& file) { openRecent(file); }
// D87: Edit with ARA plugin. With one plugin able to take the selection it is used; with several, the caller
// names one or a menu asks. Parts already in another ARA plugin are switched only after a confirmation.
void MainComponent::editWithAra(juce::String plugin)
{
    const auto parts = session.selectedArrangementParts();
    std::vector<ProjectSession::AraPlugin> usable;
    for (const auto& candidate : session.araPlugins())
        if (session.canEditWithAra(parts, candidate.id) && (plugin.isEmpty() || candidate.id == plugin)) usable.push_back(candidate);
    if (usable.empty()) { showStatus("Select an audio part to edit with an ARA plugin.", true); return; }
    juce::Component::SafePointer<MainComponent> safe(this);
    if (usable.size() > 1)
    {
        juce::PopupMenu menu;
        for (size_t i = 0; i < usable.size(); ++i) menu.addItem(static_cast<int>(i) + 1, usable[i].name);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(arrangement), [safe, usable](int chosen)
        { if (safe && chosen > 0) safe->editWithAra(usable[static_cast<size_t>(chosen) - 1].id); });
        return;
    }
    const auto chosen = usable.front();
    const auto enter = [safe, parts, chosen]
    {
        if (!safe) return;
        safe->araPanel.release(); // a part that changes plugin closes the first one's editor
        if (safe->showResult(safe->session.editWithAra(parts, chosen.id)))
        {
            safe->session.setMixerShown(false);
            safe->session.setRacksShown(false);
            safe->setEditorOpen(true);
        }
        else safe->refresh();
    };
    if (!session.araEditSwitchesPlugin(parts, chosen.id)) { enter(); return; }
    style::NoticeContent content;
    content.question = true;
    content.heading = "Edit with " + chosen.name + "?";
    content.body = "Some selected parts are edited in another ARA plugin. Their edits there are discarded; Undo brings them back.";
    content.secondary = "Cancel";
    content.primary = "Edit with " + chosen.name + juce::String::fromUTF8(" \xe2\x86\xa9");
    const auto close = [safe] { juce::MessageManager::callAsync([safe] { if (safe) { safe->araQuestion.reset(); safe->araPanel.setCovered(false); safe->focusEditor(); } }); };
    araPanel.setCovered(true); // the plugin's native view would sit above the question
    araQuestion = std::make_unique<style::NoticeBox>(content, nullptr, [close, enter] { close(); juce::MessageManager::callAsync(enter); }, close);
    addAndMakeVisible(*araQuestion);
    araQuestion->setBounds(getLocalBounds());
    araQuestion->toFront(true);
    // After the command's own focus move: Return and Escape belong to the question while it shows.
    juce::MessageManager::callAsync([safe] { if (safe && safe->araQuestion && safe->araQuestion->isShowing()) safe->araQuestion->grabKeyboardFocus(); });
}
// Render ARA to audio blocks while the plugin renders and runs the message loop for it: the window takes no
// input and every command is suspended until it returns.
bool MainComponent::renderAraParts(const std::vector<juce::ValueTree>& parts)
{
    if (araRendering) return false;
    araPanel.release(); // the editor of a part that leaves ARA closes first
    juce::Result result = juce::Result::ok();
    {
        const juce::ScopedValueSetter<bool> busy(araRendering, true);
        juce::StringArray names;
        for (const auto& part : parts) if (session.canRenderAra({ part })) names.add(session.partName(part));
        araRenderView = std::make_unique<AraRenderOverlay>(names);
        addAndMakeVisible(*araRenderView);
        araRenderView->setBounds(getLocalBounds());
        araRenderView->toFront(false);
        setEnabled(false);
        juce::MouseCursor::showWaitCursor();
        showStatus(juce::String::fromUTF8("Rendering ARA to audio\xe2\x80\xa6"));
        result = session.renderAra(parts);
        juce::MouseCursor::hideWaitCursor();
        setEnabled(true);
        araRenderView.reset();
    }
    const bool ok = showResult(result);
    if (ok) showStatus(parts.size() > 1 ? "The ARA parts are rendered to audio." : "The ARA part is rendered to audio.");
    refresh();
    return ok;
}
// D79: glue. MIDI parts alone join at once; audio is rendered; MIDI with audio asks first (board 2).
void MainComponent::glueParts(const std::vector<juce::ValueTree>& parts)
{
    if (glueRendering || glueQuestion) return;
    const auto groups = session.glueGroups(parts);
    if (groups.empty()) { showStatus("Glue: choose two or more parts on a track.", true); return; }
    if (const auto refusal = session.glueRefusal(groups); refusal.isNotEmpty()) { showStatus(refusal, true); return; }
    std::vector<const ProjectSession::GlueGroup*> hybrid, audio;
    for (const auto& group : groups)
    {
        if (group.kind == ProjectSession::GlueKind::hybrid) hybrid.push_back(&group);
        if (group.kind == ProjectSession::GlueKind::audio) audio.push_back(&group);
    }
    if (hybrid.empty()) { runGlue(parts); return; }
    style::NoticeContent content;
    content.question = true;
    if (hybrid.size() == 1 && audio.empty())
    {
        const auto& group = *hybrid.front();
        juce::StringArray midi, wave;
        for (const auto& part : group.parts) (session.isAudioPart(part) ? wave : midi).add(session.partName(part));
        content.heading = "Glue " + group.trackName + " to audio?";
        content.body = (midi.size() == 1 ? "The MIDI part " + midi[0] + " is" : "The MIDI parts " + midi.joinIntoString(", ") + " are")
                       + " played through " + group.instrument + " and become" + (midi.size() == 1 ? "s" : "") + " audio, together with "
                       + wave.joinIntoString(", ") + ".\nThe result is one audio part. Undo restores "
                       + (group.parts.size() == 2 ? "both parts." : "the parts.");
    }
    else
    {
        // One line per track (board 2, second wording): the hybrid tracks with their instruments, then the audio ones.
        juce::StringArray names, first, second;
        for (const auto& group : groups) if (group.kind != ProjectSession::GlueKind::midi) names.add(group.trackName);
        for (const auto* group : hybrid) first.add(group->trackName + ": the MIDI is played through " + group->instrument);
        for (const auto* group : audio) second.add(group->trackName + ": " + juce::String(static_cast<int>(group->parts.size())) + " audio parts are rendered into one");
        content.heading = "Glue " + names.joinIntoString(", ") + " to audio?";
        content.body = first.joinIntoString("; ") + "." + (second.isEmpty() ? juce::String() : "\n" + second.joinIntoString("; ") + ".");
    }
    content.secondary = "Cancel";
    content.primary = juce::String::fromUTF8("Glue to Audio \xe2\x86\xa9");
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto close = [safe] { juce::MessageManager::callAsync([safe] { if (safe) { safe->glueQuestion.reset(); safe->focusEditor(); } }); };
    glueQuestion = std::make_unique<style::NoticeBox>(content, nullptr,
        [close, safe, parts] { close(); juce::MessageManager::callAsync([safe, parts] { if (safe) safe->runGlue(parts); }); }, close);
    addAndMakeVisible(*glueQuestion);
    glueQuestion->setBounds(getLocalBounds());
    glueQuestion->toFront(true);
    juce::MessageManager::callAsync([safe] { if (safe && safe->glueQuestion && safe->glueQuestion->isShowing()) safe->glueQuestion->grabKeyboardFocus(); });
}
void MainComponent::runGlue(const std::vector<juce::ValueTree>& parts)
{
    if (glueRendering) return;
    const auto groups = session.glueGroups(parts);
    std::vector<juce::String> rendering;
    for (const auto& group : groups) if (group.kind != ProjectSession::GlueKind::midi) rendering.push_back(group.trackName);
    juce::Result result = juce::Result::ok();
    if (rendering.empty()) result = session.glueParts(parts);
    else
    {
        // The render blocks and runs the message loop: the bar covers the window and every command is suspended.
        const juce::ScopedValueSetter<bool> busy(glueRendering, true);
        auto bar = std::make_unique<GlueRenderBar>();
        addAndMakeVisible(*bar);
        bar->setBounds(getLocalBounds());
        bar->toFront(true);
        if (bar->isShowing()) bar->grabKeyboardFocus(); // Escape cancels
        const auto total = static_cast<int>(rendering.size());
        result = session.glueParts(parts, [&](float progress)
        {
            const auto index = std::min(total - 1, static_cast<int>(progress * static_cast<float>(total)));
            bar->setProgress(progress, "Rendering " + rendering[static_cast<size_t>(index)] + juce::String::fromUTF8(" \xc2\xb7 ")
                                       + juce::String(index + 1) + " of " + juce::String(total) + (total == 1 ? " track" : " tracks"));
            return !bar->cancelled;
        });
        bar.reset();
    }
    if (showResult(result)) showStatus("Glued.");
    refresh();
    focusEditor();
}
// D80: File > Render… opens the dialog in its own window, on the last settings (else the first preset, else the
// defaults). Render closes it and runs the render: an overwrite question first when files exist, then the card that
// covers the window while it runs (every command but Cancel Render is suspended) and shows the summary after it.
namespace
{
struct RenderWindow final : juce::DocumentWindow
{
    RenderWindow(const juce::String& title, std::function<void()> close)
        : juce::DocumentWindow(title, palette::surface, juce::DocumentWindow::closeButton), onClose(std::move(close))
    {
        setUsingNativeTitleBar(true);
        setResizable(false, false);
    }
    void closeButtonPressed() override { if (onClose) onClose(); }
    std::function<void()> onClose;
};
}
RenderDialog* MainComponent::renderDialogContent() const
{
    return renderWindow ? dynamic_cast<RenderDialog*>(renderWindow->getContentComponent()) : nullptr;
}
void MainComponent::openRenderDialog()
{
    if (rendering) return;
    if (renderWindow) { renderWindow->toFront(true); return; }
    auto initial = session.lastRenderSettings();
    if (!initial)
    {
        const auto presets = session.renderPresets();
        initial = presets.empty() ? renderExport::Settings() : presets.front().second;
    }
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto close = [safe] { juce::MessageManager::callAsync([safe] { if (safe) { safe->renderWindow.reset(); safe->focusEditor(); } }); };
    auto dialog = std::make_unique<RenderDialog>(session, *initial);
    dialog->onCancel = close;
    dialog->onRender = [safe, close](const renderExport::Settings& settings) {
        close();
        juce::MessageManager::callAsync([safe, settings] { if (safe) safe->runRender(settings); });
    };
    const auto project = session.file() != juce::File() ? session.file().getFileNameWithoutExtension() : juce::String("Untitled");
    renderWindow = std::make_unique<RenderWindow>(juce::String::fromUTF8("Render \xe2\x80\x94 ") + project, close);
    renderWindow->setContentOwned(dialog.release(), true);
    renderWindow->centreAroundComponent(this, renderWindow->getWidth(), renderWindow->getHeight());
    renderWindow->setVisible(true);
    renderWindow->toFront(true);
}
void MainComponent::renderAgain()
{
    if (const auto last = session.lastRenderSettings()) runRender(*last);
}
void MainComponent::runRender(const renderExport::Settings& settings, std::optional<bool> keepBoth)
{
    if (rendering || renderQuestion) return;
    const auto lame = renderExport::lameExecutable(session.lamePath());
    auto plan = session.renderPlan(settings, keepBoth.value_or(false));
    if (plan.empty()) { showStatus("Render: choose a source and a range with something to render.", true); return; }
    juce::Component::SafePointer<MainComponent> safe(this);
    if (!keepBoth)
    {
        juce::StringArray existing;
        for (const auto& f : plan) if (f.file.exists()) existing.add(f.file.getFileName());
        if (!existing.isEmpty())
        {
            // Asked once per render (board 2): Replace all, Keep both (" 2" added), or Cancel.
            style::NoticeContent content;
            content.question = true;
            content.heading = juce::String(existing.size()) + (existing.size() == 1 ? " file already exists in " : " files already exist in ")
                              + session.renderFolder(settings).getFileName() + ".";
            content.body = existing[0] + (existing.size() > 1 ? " and " + juce::String(existing.size() - 1) + (existing.size() == 2 ? " other." : " others.") : juce::String("."))
                           + "\nKeep both adds \" 2\" to the new names.";
            content.cancel = "Cancel";
            content.secondary = "Keep both";
            content.primary = juce::String::fromUTF8("Replace all \xe2\x86\xa9");
            const auto close = [safe] { juce::MessageManager::callAsync([safe] { if (safe) { safe->renderQuestion.reset(); safe->focusEditor(); } }); };
            renderQuestion = std::make_unique<style::NoticeBox>(content,
                [safe, settings] { juce::MessageManager::callAsync([safe, settings] { if (safe) { safe->renderQuestion.reset(); safe->runRender(settings, true); } }); },
                [safe, settings] { juce::MessageManager::callAsync([safe, settings] { if (safe) { safe->renderQuestion.reset(); safe->runRender(settings, false); } }); }, close);
            addAndMakeVisible(*renderQuestion);
            renderQuestion->setBounds(getLocalBounds());
            renderQuestion->toFront(true);
            juce::MessageManager::callAsync([safe] { if (safe && safe->renderQuestion && safe->renderQuestion->isShowing()) safe->renderQuestion->grabKeyboardFocus(); });
            return;
        }
    }
    session.setLastRenderSettings(settings);
    ProjectSession::RenderOutcome outcome;
    juce::Result result = juce::Result::ok();
    {
        // The render blocks and runs the message loop: the card covers the window and every command but Cancel Render
        // is suspended.
        const juce::ScopedValueSetter<bool> busy(rendering, true);
        renderStatus = std::make_unique<RenderStatusView>(plan, settings.realTime);
        addAndMakeVisible(*renderStatus);
        renderStatus->setBounds(getLocalBounds());
        renderStatus->toFront(true);
        if (auto* window = getTopLevelComponent()) window->toFront(true);
        if (renderStatus->isShowing()) renderStatus->grabKeyboardFocus(); // Escape cancels
        result = session.render(settings, plan, lame, [this](const ProjectSession::RenderProgress& p) {
            renderStatus->setProgress(p);
            return !renderStatus->cancelled;
        }, outcome);
    }
    if (result.failed())
    {
        renderStatus.reset();
        const auto finished = static_cast<int>(outcome.files.size());
        if (result.getErrorMessage() == "Render cancelled.")
            showStatus("Render cancelled" + (finished > 0 ? juce::String::fromUTF8(" \xc2\xb7 ") + juce::String(finished) + (finished == 1 ? " file finished." : " files finished.") : juce::String(".")));
        else showResult(result);
        focusEditor();
        return;
    }
    if (settings.importTracks && settings.range != renderExport::RangeKind::markers && !outcome.files.empty())
    {
        juce::Array<juce::File> rendered;
        for (const auto& f : outcome.files) rendered.add(f.file);
        if (const auto imported = session.importAudio(rendered, {}, session.beatAtSeconds(outcome.files.front().start)); imported.failed())
            outcome.warnings.add(imported.getErrorMessage());
    }
    juce::String format = renderExport::formatName(settings.format) + " "
                          + (settings.format == renderExport::Format::mp3 ? juce::String(settings.mp3Kbps) + " kb/s"
                             : settings.bitDepth == 32 ? juce::String("32-bit float") : juce::String(settings.bitDepth) + "-bit")
                          + juce::String::fromUTF8(" \xc2\xb7 ") + juce::String((settings.sampleRate > 0 ? settings.sampleRate : session.engineSampleRate()) / 1000.0, 1) + " kHz";
    if (settings.normalise == renderExport::Normalise::peak) format << juce::String::fromUTF8(" \xc2\xb7 ") << juce::String(settings.peakTarget, 1).replace("-", juce::String::fromUTF8("\xe2\x88\x92")) << (settings.truePeak ? " dBTP" : " dBFS");
    if (settings.normalise == renderExport::Normalise::lufs) format << juce::String::fromUTF8(" \xc2\xb7 ") << juce::String(settings.lufsTarget, 1).replace("-", juce::String::fromUTF8("\xe2\x88\x92")) << " LUFS";
    if (settings.normalise != renderExport::Normalise::off) format << (settings.commonGain ? ", one gain" : ", per file");
    const auto first = outcome.files.empty() ? juce::File() : outcome.files.front().file;
    if (settings.reveal && first.exists()) first.revealToUser();
    renderStatus->showSummary(outcome, format, [first] { if (first.exists()) first.revealToUser(); },
                              [safe] { juce::MessageManager::callAsync([safe] { if (safe) { safe->renderStatus.reset(); safe->focusEditor(); } }); });
    showStatus("Rendered " + juce::String(static_cast<int>(outcome.files.size())) + (outcome.files.size() == 1 ? " file." : " files."));
    refresh();
}
// D81 freeze. The freeze blocks and runs the message loop behind the render card, as a render does.
std::vector<juce::ValueTree> MainComponent::freezeTargets(const juce::ValueTree& clicked) const
{
    const auto& selection = session.selectedTrackIdentities();
    if (clicked.isValid() && std::find(selection.begin(), selection.end(), clicked) == selection.end()) return { clicked };
    if (!selection.empty()) return selection;
    const auto active = clicked.isValid() ? clicked : session.selectedTrackIdentity();
    return active.isValid() ? std::vector<juce::ValueTree> { active } : std::vector<juce::ValueTree> {};
}
void MainComponent::freezeTracks(const std::vector<juce::ValueTree>& tracks)
{
    if (rendering || freezeNotice) return;
    std::vector<juce::ValueTree> able;
    juce::StringArray names;
    juce::String refusal;
    for (const auto& track : tracks)
    {
        const auto reason = session.freezeRefusal(track);
        if (reason.isEmpty()) { able.push_back(track); names.add(session.trackName(track)); }
        else if (refusal.isEmpty()) refusal = reason;
    }
    if (able.empty()) { showStatus(refusal.isNotEmpty() ? refusal : juce::String("Select a track to freeze."), true); return; }
    int frozen = 0;
    juce::Result result = juce::Result::ok();
    {
        const juce::ScopedValueSetter<bool> busy(rendering, true);
        renderStatus = std::make_unique<RenderStatusView>(names, "FREEZE " + juce::String::fromUTF8("\xc2\xb7") + " RENDERING", "Freezing",
                                                          "Cancel keeps the tracks already frozen; the current one stays live.");
        addAndMakeVisible(*renderStatus);
        renderStatus->setBounds(getLocalBounds());
        renderStatus->toFront(true);
        if (renderStatus->isShowing()) renderStatus->grabKeyboardFocus(); // Escape cancels
        result = session.freezeTracks(able, [this](const ProjectSession::FreezeProgress& p)
        {
            ProjectSession::RenderProgress shown;
            shown.file = p.track; shown.files = p.tracks; shown.fileProgress = p.trackProgress; shown.total = p.total; shown.name = p.name; shown.preparing = p.preparing;
            renderStatus->setProgress(shown);
            return !renderStatus->cancelled;
        }, &frozen);
    }
    renderStatus.reset();
    const auto count = juce::String(frozen) + (frozen == 1 ? " track frozen." : " tracks frozen.");
    if (result.wasOk()) showStatus(count);
    else if (result.getErrorMessage() == "Freeze cancelled.") showStatus("Freeze cancelled" + juce::String::fromUTF8(" \xc2\xb7 ") + count);
    else showResult(result);
    refresh();
    focusEditor();
}
void MainComponent::unfreezeTracks(const std::vector<juce::ValueTree>& tracks)
{
    if (rendering) return;
    std::vector<juce::ValueTree> frozen;
    for (const auto& track : tracks) if (session.trackFrozen(track)) frozen.push_back(track);
    const auto result = session.unfreezeTracks(frozen);
    if (result.failed()) showResult(result);
    else showStatus(juce::String(static_cast<int>(frozen.size())) + (frozen.size() == 1 ? " track unfrozen." : " tracks unfrozen."));
    refresh();
}
MainComponent::DisableTargets MainComponent::disableTargets() const
{
    const auto folder = session.selectedFolder();
    if (folder.isNotEmpty())
    {
        // A selected folder row: no track selected, or only the folder's own bus.
        const auto& selection = session.selectedTrackIdentities();
        const auto bus = session.folder(folder).bus;
        if (selection.empty() || (selection.size() == 1 && bus.isValid() && selection.front() == bus)) return { {}, { folder } };
    }
    return { freezeTargets(), {} };
}
bool MainComponent::canSetDisabled(bool disabled) const
{
    if (rendering || session.isRecording()) return false;
    const auto targets = disableTargets();
    for (const auto& id : targets.folders)
        if (session.folderDisabled(id) != disabled && session.folderDisablingParent(id).isEmpty()) return true;
    for (const auto& track : targets.tracks)
        if (session.disabledOwn(track) != disabled && session.disableRefusal(track).isEmpty()) return true;
    return false;
}
void MainComponent::setTracksDisabled(std::optional<bool> wanted)
{
    if (rendering) return;
    const auto targets = disableTargets();
    // The toggle disables while any target can be disabled; when every one is, it enables them.
    const bool disable = wanted.value_or(canSetDisabled(true));
    if (const auto result = session.setTracksDisabled(targets.tracks, targets.folders, disable); result.failed())
        arrangement.showRefusal(juce::Desktop::getMousePosition(), result.getErrorMessage());
    else showStatus(juce::String(disable ? "Disabled" : "Enabled") + (targets.folders.empty() ? "" : " the folder") + ".");
    refresh();
}
void MainComponent::toggleFreeze(const juce::ValueTree& clicked)
{
    const auto targets = freezeTargets(clicked);
    std::vector<juce::ValueTree> live;
    bool anyFrozen = false;
    for (const auto& track : targets)
    {
        if (session.trackFrozen(track)) anyFrozen = true;
        else if (session.freezeRefusal(track).isEmpty()) live.push_back(track);
    }
    // Live tracks among them freeze; when every one that can be frozen already is, they unfreeze.
    if (!live.empty()) freezeTracks(live);
    else if (anyFrozen) unfreezeTracks(targets);
    else freezeTracks(targets); // says why not
}
ProjectSession::BounceSource MainComponent::bounceSource() const
{
    // From a track's menu the tracks are meant, whatever part is selected.
    if (commandContext() != CommandContext::tracks)
        if (auto parts = session.selectedArrangementParts(); !parts.empty()) return { std::move(parts), {} };
    return { {}, freezeTargets() };
}
bool MainComponent::bounceHasSource() const
{
    const auto source = bounceSource();
    if (!source.parts.empty()) return true;
    for (const auto& track : source.tracks) if (session.canHoldParts(track) && session.trackHasParts(track)) return true;
    return false;
}
BounceDialog* MainComponent::bounceDialogContent() const
{
    return bounceWindow ? dynamic_cast<BounceDialog*>(bounceWindow->getContentComponent()) : nullptr;
}
void MainComponent::openBounceDialog()
{
    if (rendering) return;
    if (bounceWindow) { bounceWindow->toFront(true); return; }
    const auto source = bounceSource();
    // Nothing that any choice could bounce: say why, with no dialog.
    ProjectSession::BounceSettings widest;
    widest.signal = ProjectSession::BounceSignal::instrument;
    if (const auto plan = session.bouncePlan(widest, source); plan.targets.empty()) { arrangement.showRefusal(juce::Desktop::getMousePosition(), plan.refusal); return; }
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto close = [safe] { juce::MessageManager::callAsync([safe] { if (safe) { safe->bounceWindow.reset(); safe->focusEditor(); } }); };
    auto dialog = std::make_unique<BounceDialog>(session.lastBounceSettings().value_or(ProjectSession::BounceSettings()),
                                                 [safe, source](const ProjectSession::BounceSettings& settings)
                                                 { return safe ? safe->session.bouncePlan(settings, source) : ProjectSession::BouncePlan(); });
    dialog->setSize(BounceDialog::width, dialog->preferredHeight());
    dialog->onCancel = close;
    dialog->onBounce = [safe, close, source](const ProjectSession::BounceSettings& settings) {
        close();
        juce::MessageManager::callAsync([safe, settings, source] { if (safe) safe->runBounce(settings, source); });
    };
    dialog->onHeightChanged = [safe] {
        if (auto* content = safe ? safe->bounceDialogContent() : nullptr) safe->bounceWindow->setContentComponentSize(BounceDialog::width, content->preferredHeight());
    };
    bounceWindow = std::make_unique<RenderWindow>("Bounce in Place", close);
    bounceWindow->setContentOwned(dialog.release(), true);
    bounceWindow->centreAroundComponent(this, bounceWindow->getWidth(), bounceWindow->getHeight());
    bounceWindow->setVisible(true);
    bounceWindow->toFront(true);
}
void MainComponent::bounceAgain()
{
    if (const auto last = session.lastBounceSettings()) runBounce(*last, bounceSource());
}
void MainComponent::runBounce(const ProjectSession::BounceSettings& settings, const ProjectSession::BounceSource& source)
{
    if (rendering) return;
    const auto plan = session.bouncePlan(settings, source);
    if (plan.targets.empty()) { arrangement.showRefusal(juce::Desktop::getMousePosition(), plan.refusal); return; }
    juce::StringArray names;
    for (const auto& target : plan.targets) names.add(target.trackName + juce::String::fromUTF8(" \xc2\xb7 ") + target.name);
    int parts = 0, tracks = 0;
    juce::Result result = juce::Result::ok();
    {
        const juce::ScopedValueSetter<bool> busy(rendering, true);
        renderStatus = std::make_unique<RenderStatusView>(names, "BOUNCE " + juce::String::fromUTF8("\xc2\xb7") + " RENDERING", "Bouncing",
                                                          "Cancel leaves the project as it was; no file is kept.");
        addAndMakeVisible(*renderStatus);
        renderStatus->setBounds(getLocalBounds());
        renderStatus->toFront(true);
        if (renderStatus->isShowing()) renderStatus->grabKeyboardFocus(); // Escape cancels
        result = session.bounceInPlace(settings, source, [this](const ProjectSession::BounceProgress& p)
        {
            ProjectSession::RenderProgress shown;
            shown.file = p.part; shown.files = p.parts; shown.fileProgress = p.partProgress; shown.total = p.total; shown.name = p.name; shown.preparing = p.preparing;
            renderStatus->setProgress(shown);
            return !renderStatus->cancelled;
        }, &parts, &tracks);
    }
    renderStatus.reset();
    if (result.wasOk())
        showStatus("Bounced " + juce::String(parts) + (parts == 1 ? " part" : " parts")
                   + (settings.newTrack ? " to " + juce::String(tracks) + (tracks == 1 ? " new track." : " new tracks.") : juce::String(" in place.")));
    else if (result.getErrorMessage() == "Bounce cancelled.") showStatus("Bounce cancelled.");
    else showResult(result);
    refresh();
    focusEditor();
}
void MainComponent::pollFreezes()
{
    if (rendering || freezeNotice || quarantineNotice || missingAudioNotice || loadingView != nullptr
        || juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) return;
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto close = [safe] { juce::MessageManager::callAsync([safe] { if (safe) { safe->freezeNotice.reset(); safe->focusEditor(); } }); };
    const auto show = [this, safe](std::unique_ptr<style::NoticeBox> box)
    {
        freezeNotice = std::move(box);
        addAndMakeVisible(*freezeNotice);
        freezeNotice->setBounds(getLocalBounds());
        freezeNotice->toFront(true);
        juce::MessageManager::callAsync([safe] { if (safe && safe->freezeNotice && safe->freezeNotice->isShowing()) safe->freezeNotice->grabKeyboardFocus(); });
    };
    if (const auto missing = session.takeMissingFreezes(); !missing.empty())
    {
        style::NoticeContent content;
        const auto count = static_cast<int>(missing.size());
        content.title = "Frozen audio missing";
        content.heading = juce::String(count) + (count == 1 ? " frozen track was unfrozen" : " frozen tracks were unfrozen");
        content.body = juce::String(count == 1 ? "Its" : "Their") + " frozen audio could not be found, so " + (count == 1 ? "its" : "their")
                       + " plugins were loaded again.\nNothing in the track changed; freeze it again when you want.";
        content.captions = { "Track", "File", "Last location" };
        for (const auto& entry : missing) content.rows.push_back({ entry.track, entry.file, "Frozen/ in this project" });
        content.primary = juce::String::fromUTF8("OK \xe2\x86\xa9");
        show(std::make_unique<style::NoticeBox>(std::move(content), nullptr, close, close));
        showStatus(content.heading + ".", true);
        refresh();
        return;
    }
    const auto stale = session.takeNewlyStaleFreezes();
    if (stale.empty()) return;
    juce::StringArray names;
    for (const auto& track : stale) names.add(session.trackName(track));
    const auto one = stale.size() == 1;
    style::NoticeContent content;
    content.question = true;
    content.heading = one ? names[0] + " no longer matches the project" : juce::String(static_cast<int>(stale.size())) + " frozen tracks no longer match the project";
    content.body = session.freezeStaleCause(stale) + (one ? " Its" : " Their") + " frozen audio plays as it was until " + (one ? "it is" : "they are") + " frozen again."
                   + (one ? juce::String() : "\n" + names.joinIntoString(", "));
    content.cancel = "Later";
    content.secondary = "Unfreeze";
    content.primary = juce::String::fromUTF8("Refreeze now \xe2\x86\xa9");
    show(std::make_unique<style::NoticeBox>(std::move(content),
        [safe, stale] { juce::MessageManager::callAsync([safe, stale] { if (safe) { safe->freezeNotice.reset(); safe->unfreezeTracks(stale); safe->focusEditor(); } }); },
        [safe, stale] { juce::MessageManager::callAsync([safe, stale] { if (safe) { safe->freezeNotice.reset(); safe->freezeTracks(stale); } }); }, close));
    refresh();
}
// Reverse, Normalise and Strip Silence work on the audio file: an ARA part among the selection is rendered
// first, after a question (board 4 of the D87 mockup).
void MainComponent::afterAraRender(const juce::String& verb, const juce::String& reason, const juce::String& outcome, std::function<void()> then)
{
    std::vector<juce::ValueTree> ara;
    for (const auto& part : session.selectedArrangementParts()) if (session.isAraPart(part)) ara.push_back(part);
    if (ara.empty()) { then(); return; }
    for (const auto& part : ara)
        if (!session.canRenderAra({ part }))
        {
            const auto view = session.audioPart(part);
            showStatus(session.partName(part) + ": " + (view ? view->araPlugin + " " + view->araProblem : juce::String("its ARA plugin is unavailable"))
                       + ". Remove ARA from the part first.", true);
            return;
        }
    const auto view = session.audioPart(ara.front());
    const auto plugin = view ? view->araPlugin : juce::String("the plugin");
    style::NoticeContent content;
    content.question = true;
    content.heading = "Render ARA edits first?";
    content.body = reason + " Rendering writes " + plugin + "'s edits into a new file in the project, then " + outcome + ".";
    content.secondary = "Cancel";
    content.primary = "Render and " + verb + juce::String::fromUTF8(" \xe2\x86\xa9");
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto close = [safe] { juce::MessageManager::callAsync([safe] { if (safe) { safe->araQuestion.reset(); safe->araPanel.setCovered(false); safe->focusEditor(); } }); };
    const auto render = [safe, ara, then] { if (safe && safe->renderAraParts(ara)) then(); };
    araPanel.setCovered(true); // the plugin's native view would sit above the question
    araQuestion = std::make_unique<style::NoticeBox>(content, nullptr, [close, render] { close(); juce::MessageManager::callAsync(render); }, close);
    addAndMakeVisible(*araQuestion);
    araQuestion->setBounds(getLocalBounds());
    araQuestion->toFront(true);
    // After the command's own focus move: Return and Escape belong to the question while it shows.
    juce::MessageManager::callAsync([safe] { if (safe && safe->araQuestion && safe->araQuestion->isShowing()) safe->araQuestion->grabKeyboardFocus(); });
}
// D05: the audio files the File menu's Import Audio… chooses go to the selected audio or MIDI track at the
// playhead; with no such track selected, each file gets a new audio track.
void MainComponent::chooseAudioToImport()
{
    juce::Component::SafePointer<MainComponent> safe(this);
    chooser = std::make_unique<juce::FileChooser>("Import audio", juce::File(), "*.wav;*.aif;*.aiff;*.caf;*.mp3;*.m4a;*.aac;*.flac;*.ogg", true, false, this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                         | juce::FileBrowserComponent::canSelectMultipleItems,
        [safe](const juce::FileChooser& chosen)
        {
            if (!safe || chosen.getResults().isEmpty()) return;
            const auto track = safe->session.selectedTrackIdentity();
            const bool holds = track.isValid() && safe->session.role(track) == ProjectSession::TrackRole::hybrid;
            safe->importAudioFiles(chosen.getResults(), holds ? track : juce::ValueTree(), safe->session.positionInBeats());
        });
}
void MainComponent::importAudioFiles(const juce::Array<juce::File>& files, const juce::ValueTree& track, double beat)
{
    if (!showResult(session.importAudio(files, track, std::max(0.0, beat)))) return;
    arrangement.updatePendingImport();
}
void MainComponent::updateAudioImport()
{
    if (!session.importing()) return;
    arrangement.updatePendingImport();
    const auto report = session.updateAudioImport();
    if (!report) return;
    arrangement.updatePendingImport();
    refresh();
    showStatus(report->message, !report->refused.empty() || report->message.contains("shorter"));
    if (!report->refused.empty()) showRefusedFiles(*report);
}
void MainComponent::showRefusedFiles(const ProjectSession::ImportReport& report)
{
    if (refusedCallout) refusedCallout->dismiss();
    juce::Component::SafePointer<MainComponent> safe(this);
    auto view = std::make_unique<RefusedFilesView>(report.refused, report.imported, [safe]
    { juce::MessageManager::callAsync([safe] { if (safe && safe->refusedCallout) safe->refusedCallout->dismiss(); }); });
    const auto anchor = arrangement.importAnchor();
    refusedCallout = &juce::CallOutBox::launchAsynchronously(std::move(view),
        anchor.isEmpty() ? arrangement.getScreenBounds().withSizeKeepingCentre(1, 1) : anchor, nullptr);
}
// D05 board 2: once on open, the notice in the D88 box lists the missing files; Relink… runs the command.
void MainComponent::showMissingAudioNotice()
{
    missingAudioNotice.reset();
    const auto missing = session.missingAudio();
    if (missing.empty()) return;
    style::NoticeContent content;
    const auto count = static_cast<int>(missing.size());
    content.title = "Missing audio";
    content.heading = juce::String(count) + (count == 1 ? " audio file is missing" : " audio files are missing");
    content.body = "Their parts stay in place and play silence. Relink asks for one file, then looks in the same folder for the "
                   "others by name. Relinked files are copied into the project.";
    content.captions = { "File", "Parts", "Last location" };
    for (const auto& entry : missing)
        content.rows.push_back({ entry.fileName,
            entry.tracks.joinIntoString(", ") + juce::String::fromUTF8(" · ") + juce::String(entry.parts) + (entry.parts == 1 ? " part" : " parts"),
            juce::File::isAbsolutePath(entry.reference) ? juce::File(entry.reference).getParentDirectory().getFullPathName()
                                                        : entry.reference.upToLastOccurrenceOf("/", true, false) + " in this project" });
    content.secondary = "Later";
    content.primary = juce::String::fromUTF8("Relink… ↩");
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto close = [safe]
    { juce::MessageManager::callAsync([safe] { if (safe) { safe->missingAudioNotice.reset(); safe->focusEditor(); } }); };
    missingAudioNotice = std::make_unique<style::NoticeBox>(std::move(content), nullptr,
        [safe] { juce::MessageManager::callAsync([safe] { if (safe) safe->commands.invoke(command::relinkMissingAudio); }); }, close);
    addAndMakeVisible(*missingAudioNotice);
    missingAudioNotice->setBounds(getLocalBounds());
    missingAudioNotice->toFront(true);
    juce::MessageManager::callAsync([safe] { if (safe && safe->missingAudioNotice && safe->missingAudioNotice->isShowing()) safe->missingAudioNotice->grabKeyboardFocus(); });
    showStatus(juce::String(count) + (count == 1 ? " audio file is missing in this project." : " audio files are missing in this project."), true);
}
// D106 board 3: a take the disk stopped is already in the project; the notice says where it stopped and what was kept.
void MainComponent::showRecordingStopped(const ProjectSession::AudioRecordingStop& stopped)
{
    recordingStoppedNotice.reset();
    style::NoticeContent content;
    content.title = "Recording stopped";
    content.heading = stopped.heading;
    content.body = stopped.cause + " The take is in the project, one Undo step as usual.";
    content.captions = { "Track", "File", "Kept" };
    for (const auto& row : stopped.rows) content.rows.push_back({ row.track, row.file, row.kept });
    content.primary = juce::String::fromUTF8("OK ↩");
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto close = [safe]
    { juce::MessageManager::callAsync([safe] { if (safe) { safe->recordingStoppedNotice.reset(); safe->focusEditor(); } }); };
    recordingStoppedNotice = std::make_unique<style::NoticeBox>(std::move(content), nullptr, nullptr, close);
    addAndMakeVisible(*recordingStoppedNotice);
    recordingStoppedNotice->setBounds(getLocalBounds());
    recordingStoppedNotice->toFront(true);
    juce::MessageManager::callAsync([safe] { if (safe && safe->recordingStoppedNotice && safe->recordingStoppedNotice->isShowing()) safe->recordingStoppedNotice->grabKeyboardFocus(); });
    showStatus(stopped.heading + ". " + stopped.cause, true);
    refresh();
}
void MainComponent::relinkMissingAudio()
{
    const auto missing = session.missingAudio();
    if (missing.empty()) { showStatus("No audio file is missing."); return; }
    const auto reference = missing.front().reference;
    juce::Component::SafePointer<MainComponent> safe(this);
    chooser = std::make_unique<juce::FileChooser>("Locate " + missing.front().fileName, juce::File(),
                                                  "*.wav;*.aif;*.aiff;*.caf;*.mp3;*.m4a;*.aac;*.flac;*.ogg", true, false, this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe, reference](const juce::FileChooser& chosen)
        {
            if (!safe || chosen.getResult() == juce::File()) return;
            if (safe->showResult(safe->session.relinkMissingAudio(reference, chosen.getResult()))) safe->arrangement.updatePendingImport();
        });
}
void MainComponent::addAudioFolder()
{
    juce::Component::SafePointer<MainComponent> safe(this);
    chooser = std::make_unique<juce::FileChooser>("Add a folder to the Browser", juce::File(), juce::String(), true, false, this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safe](const juce::FileChooser& chosen)
        {
            if (!safe || chosen.getResult() == juce::File()) return;
            if (safe->showResult(safe->session.addAudioFolder(chosen.getResult()))) safe->browser.audioFiles().rescan();
        });
}
void MainComponent::openEffectEditor(int slot)
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid()) return;
    // D83: a disabled track's plugins are not loaded; the call-out says so where the click was.
    if (session.trackDisabled(target)) { arrangement.showRefusal(juce::Desktop::getMousePosition(), trackDisable::message); return; }
    // D59: a rack slot opens its box in the FX Racks tab instead of a plugin window; D59.3a: the
    // Plugin slot too when it holds an instrument rack.
    if (const auto rack = slot >= 0 ? session.rackAtSlot(slot, target) : session.instrumentRack(target); rack.isNotEmpty())
    {
        showLowerTab(LowerTab::racks);
        rackEditor.focusRack(rack);
        return;
    }
    showResult(slot < 0 ? session.showInstrumentEditor() : session.showEffectEditor(slot, target));
}
void MainComponent::toggleInstrumentBypass()
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid()) return;
    showResult(session.setInstrumentBypassed(target, !session.instrumentBypassed(target)));
    refresh();
}
void MainComponent::toggleEffectBypass(int slot)
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid()) return;
    showResult(session.setEffectBypassed(slot, target, !session.effectBypassed(slot, target)));
    refresh();
}
void MainComponent::moveEffect(int slot, int delta)
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid()) return;
    showResult(session.moveEffect(slot, target, delta));
    refresh();
}
void MainComponent::setInspectorVisible(bool visible)
{
    inspectorVisible = visible;
    refresh();
    if (visible) strip.grabKeyboardFocus();
    else arrangement.focusTimeline();
}
void MainComponent::showAudioInputMenu(bool groups, juce::Component* clicked)
{
    const auto target = session.selectedTrackIdentity();
    if (session.isRecording() || (!groups && !target.isValid())) return;
    if (!audioInputPermissionGranted())
    {
        juce::Component::SafePointer<MainComponent> safe(this);
        requestAudioInputPermission([safe, groups](bool granted)
        {
            if (!safe) return;
            if (granted) safe->showAudioInputMenu(groups);
            else safe->showStatus("Audio input permission denied. Enable Composer DAW in System Settings > Privacy & Security > Microphone.", true);
        });
        return;
    }
    session.initialisePlayback();
    const auto inputs = session.audioInputs();
    const auto current = session.audioInputID(target);
    juce::PopupMenu menu;
    menu.addSectionHeader(groups ? "Audio input groups — computer setting" : session.trackName(target) + " — Audio input");
    menu.addSectionHeader("Enable input channels in Audio settings. Audio recording is not enabled.");
    if (!groups)
    {
        menu.addItem(1, "None", true, current.isEmpty());
        if (current.isNotEmpty()) menu.addSectionHeader("Saved: " + session.audioInputName(target));
    }
    for (size_t i = 0; i < inputs.size(); ++i)
    {
        const int id = 10 + static_cast<int>(i) * 2;
        if (groups)
        {
            juce::PopupMenu group;
            group.addItem(id, "Mono"); group.addItem(id + 1, "Stereo pair with next channel");
            menu.addSubMenu(inputs[i].name, group);
        }
        else menu.addItem(id, inputs[i].name, true, inputs[i].identifier == current);
    }
    juce::PopupMenu::Item settings("Audio settings...");
    settings.itemID = 2; settings.shortcutKeyDescription = commands.shortcut(command::audioSettings);
    menu.addItem(std::move(settings));
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(menuOptions(clicked, { "input" }),
        [safe, target, groups, inputs](int id)
        {
            if (!safe || !id) return;
            if (id == 2) { safe->commands.invoke(command::audioSettings); return; }
            const int index = (id - 10) / 2;
            if (!groups && id == 1) safe->showResult(safe->session.setAudioInput({}, target));
            else if (id >= 10 && juce::isPositiveAndBelow(index, inputs.size()))
                safe->showResult(groups ? safe->session.setAudioInputChannels(inputs[index].identifier, (id - 10) % 2 + 1)
                    : safe->session.setAudioInput(inputs[index].identifier, target));
            safe->refresh();
        });
}
void MainComponent::toggleAudioMonitoring()
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid() || session.isRecording()) return;
    // No confirmation (the composer's choice, 2026-11-15): the command's description names the feedback risk.
    showResult(session.setAudioMonitoring(!session.audioMonitoring(target), target));
    refresh();
}
void MainComponent::showInstrumentMenu(juce::Component* clicked)
{
    if (!session.selectedTrackIdentity().isValid()) return;
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    const auto list = session.instruments();
    menu.addSectionHeader(session.trackNames()[session.selectedTrackIndex()] + " — FX 1 (VI): " + session.instrumentName());
    if (session.midiOutputID().isNotEmpty())
    {
        menu.addSectionHeader("Legacy MIDI route retained: " + session.midiOutputID());
        menu.addSectionHeader("Choose VirtualExternal below to replace this route; configure MIDI and audio in its editor.");
    }
    const auto addAction = [&](int itemID, int commandID, const juce::String& text, bool enabled)
    {
        juce::PopupMenu::Item item(text);
        item.itemID = itemID;
        item.isEnabled = enabled;
        item.shortcutKeyDescription = commands.shortcut(commandID);
        menu.addItem(std::move(item));
    };
    const auto selected = session.selectedTrackIdentity();
    const bool rack = session.instrumentRack(selected).isNotEmpty(), empty = session.instrumentName() == "None";
    // D88: the quarantine commands act on the Plugin slot's plugin.
    const auto hosted = session.instrumentPluginIdentifier(selected);
    const bool held = session.quarantineReason(hosted).isNotEmpty();
    focusPlugin(hosted);
    addQuarantineItems(menu, hosted, 40);
    addAction(1, command::discoverPlugins, "Discover plugins...", true);
    addAction(2, command::instrumentEditor, rack ? "Open instrument rack" : "Open instrument editor", !empty && !held);
    addAction(3, command::removeInstrument, rack ? "Remove instrument rack" : "Remove instrument", !empty);
    // D59.3a: an instrument rack in the slot; with one there, an instrument chosen below joins it.
    addAction(4, command::newInstrumentRack, "New instrument rack", empty && !session.isLoadingInstrument());
    addAction(5, command::wrapInstrumentRack, "Wrap in rack", !empty && !rack && !session.isLoadingInstrument());
    if (rack) menu.addSectionHeader("An instrument chosen below joins the rack");
    menu.addSeparator();
    // UI10.7: no menu lists plugins; the picker chooses.
    if (list.isEmpty()) menu.addSectionHeader("No instruments scanned");
    else menu.addItem(6, empty ? "Choose instrument..." : "Replace instrument...", !session.isLoadingInstrument());
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto selectedTrack = session.selectedTrackIdentity();
    menu.showMenuAsync(menuOptions(clicked, { "instrument" }),
        [safe, list, selectedTrack](int id)
        {
            if (!safe || id == 0) return;
            if (id == 1) { safe->showPluginSettings(); return; }
            if (id >= 40 && id <= 43)
            {
                safe->commands.invoke(id == 40 ? command::pluginRetryQuarantined : id == 41 ? command::pluginReleaseQuarantined
                                    : id == 42 ? command::showQuarantinedPlugins : command::pluginQuarantine);
                return;
            }
            const auto selectTarget = [safe, selectedTrack]
            {
                for (int i = 0; i < safe->session.trackNames().size(); ++i)
                    if (safe->session.trackIdentity(i) == selectedTrack) { safe->session.selectTrack(i); return true; }
                return false;
            };
            if (id == 6) { safe->showInstrumentPicker(nullptr); return; }
            if (!selectTarget()) return;
            if (id == 2) safe->openEffectEditor(-1);
            else if (id == 3) safe->showResult(safe->session.removeInstrument());
            else if (id == 4 || id == 5) { safe->putInstrumentRack(id == 5); return; }
            else if (id >= 10 && id - 10 < list.size()) safe->showResult(safe->session.loadInstrument(list[id - 10]));
            safe->refresh();
        });
}
void MainComponent::showBrowser(Browser::Segment segment)
{
    const bool closing = browserVisible && browser.segment() == segment;
    browserVisible = !closing;
    if (browserVisible) { playlistVisible = monitorFxVisible = false; browser.setSegment(segment); browser.rescan(); }
    resized();
}

std::pair<int, juce::String> MainComponent::belowSelection() const
{
    const auto selected = session.selectedTrackIdentity();
    if (!selected.isValid() || session.role(selected) != ProjectSession::TrackRole::hybrid) return { session.trackNames().size(), {} };
    return { session.selectedTrackIndex() + 1, session.trackFolder(selected) };
}

juce::ValueTree MainComponent::insertTrackPreset(const juce::ValueTree& preset, int beforeTrackIndex, const juce::String& folder)
{
    juce::StringArray missing;
    std::vector<juce::ValueTree> created;
    const auto result = session.loadTrackPreset(preset, beforeTrackIndex, folder, &missing, &created);
    refresh();
    if (!showResult(result) || created.empty()) return {};
    juce::String loaded = session.trackName(created.front());
    if (created.size() > 1) loaded << " (" << juce::String(static_cast<int>(created.size())) << " channels)";
    showStatus(missing.isEmpty() ? loaded + " loaded."
                                 : loaded + " loaded. Not found: " + missing.joinIntoString(", ") + juce::String::fromUTF8(" — sends dropped, output to Master."));
    return created.front();
}

void MainComponent::insertPlugin(const juce::PluginDescription& plugin)
{
    if (plugin.isInstrument)
    {
        const auto [index, folder] = belowSelection();
        showResult(session.addInstrumentTrack(plugin, index, folder));
        refresh();
        return;
    }
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid()) { showResult(juce::Result::fail("Select a track for the effect.")); return; }
    showResult(session.loadEffect(plugin, target));
    refresh();
}

void MainComponent::dropRackPreset(const juce::ValueTree& preset, const juce::String& name, const juce::ValueTree& track,
                                   int beforeTrackIndex, const juce::String& folder)
{
    if (track.isValid())
    {
        // On a channel: the rack joins its chain (an instrument preset asks before replacing the Plugin slot).
        for (int i = 0; i < session.trackNames().size(); ++i)
            if (session.trackIdentity(i) == track) { session.selectTrack(i); break; }
        refresh();
        rackEditor.insertPreset(preset, name);
        refresh();
        return;
    }
    juce::String created;
    const auto result = session.addTrackWithRack(preset, name, beforeTrackIndex, folder, &created);
    refresh();
    if (showResult(result)) rackEditor.focusRack(created);
}

void MainComponent::dropInstrument(const juce::ValueTree& track, const juce::PluginDescription& plugin)
{
    if (!track.isValid()) return;
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto load = [safe, track, plugin]
    {
        if (safe == nullptr) return;
        safe->showResult(safe->session.loadInstrument(plugin, { track }));
        safe->refresh();
    };
    const auto current = session.instrumentName(track);
    if (current == "None") { load(); return; }
    instrumentQuestion = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon)
        .withTitle("Replace the instrument " + current + " on " + session.trackName(track) + "?")
        .withMessage(plugin.name + " takes the Plugin slot.")
        .withAssociatedComponent(this).withButton("Cancel", 0).withButton("Replace", 1),
        [load](int answer) { if (answer == 1) load(); });
}

bool MainComponent::canSaveTrackPreset() const
{
    if (session.selectedFolder().isNotEmpty()) return true;
    const auto track = session.selectedTrackIdentity();
    return track.isValid() && session.role(track) != ProjectSession::TrackRole::master;
}

void MainComponent::saveTrackPreset()
{
    const auto folder = session.selectedFolder();
    const auto track = session.selectedTrackIdentity();
    if (!canSaveTrackPreset()) return;
    const auto preset = session.trackPreset(track, folder);
    if (!preset.isValid()) { showResult(juce::Result::fail("This channel cannot be saved as a preset.")); return; }
    const auto kind = preset["kind"].toString();
    const auto name = folder.isNotEmpty() ? session.folder(folder).name : session.trackName(track);
    const int count = preset["count"];
    const auto message = kind == "folder" || kind == "busfolder"
        ? "Saves the folder " + name + " and its " + juce::String(count) + (count == 1 ? " track" : " tracks")
              + ": instruments and their state, racks, volume, pan, sends and routing. No parts."
        : juce::String("Saves the track: its instrument and state, racks, volume, pan, sends and routing. No parts.");
    trackSaver.open(*this, { session.trackLibraryRoot(), presetLibrary::trackExtension, "Save track as preset", message, name,
                             [preset] { return preset; } });
}

void MainComponent::putInstrumentRack(bool wrap)
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid()) return;
    const auto result = wrap ? session.wrapInstrumentInRack(target) : session.addInstrumentRack(target);
    showResult(result);
    refresh();
    if (result.wasOk())
    {
        showLowerTab(LowerTab::racks);
        rackEditor.focusRack(session.instrumentRack(target));
    }
}
void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(palette::background);
    if (rollScaleButton.isVisible() && !rollToolDivider.isEmpty())
    {
        g.setColour(palette::divider);
        g.fillRect(rollToolDivider);
    }
    // UI09: the transport casts a soft edge into its margin instead of a rule.
    style::paintRegionShadow(g, transportBounds, { 0, 1 });
    // The transport is one drawn surface, not a row of stock controls.
    style::paintTransportBar(g, transportBounds);
    // No section rules: the menu row, the transport bar and the channel strip are separated by
    // margins and their own surfaces, never by a long thin line.
    if (roll.isVisible()) g.drawVerticalLine(roll.getRight() + 14, static_cast<float>(roll.getY()), static_cast<float>(getHeight() - 36));
    // UI10: a 1 × 12 divider tick between the panel switch's words: the control's own separator.
    g.setColour(palette::divider);
    for (const auto* left : { static_cast<const juce::Component*>(&editorButton), static_cast<const juce::Component*>(&mixerButton) })
        if (left->isVisible())
            g.fillRect(left->getRight() + 5, left->getBounds().getCentreY() - 6, 1, 12);
}
void MainComponent::paintOverChildren(juce::Graphics& g)
{
    if (loadingView || chooserView) return; // D97/D98: the launch screens cover the whole window
    // D57: both position slots read as one seven-segment counter, red only while recording; the
    // primary slot shows its plain editor while it is being typed into.
    const auto colour = session.isRecording() ? palette::danger : palette::text;
    if (!positionField.hasKeyboardFocus(true))
        style::paintSegmentDisplay(g, positionField.getBounds(), positionField.getText(), colour);
    if (secondaryPosition.isVisible())
        style::paintSegmentDisplay(g, secondaryPosition.getBounds(), secondaryPosition.getButtonText(), colour);
}
void MainComponent::resized()
{
    if (commandPalette) commandPalette->setBounds(getLocalBounds());
    if (chooserView) chooserView->setBounds(getLocalBounds());
    if (quarantineNotice) quarantineNotice->setBounds(getLocalBounds());
    if (araQuestion) araQuestion->setBounds(getLocalBounds());
    if (araRenderView) araRenderView->setBounds(getLocalBounds());
    if (missingAudioNotice) missingAudioNotice->setBounds(getLocalBounds());
    if (recordingStoppedNotice) recordingStoppedNotice->setBounds(getLocalBounds());
    if (freezeNotice) freezeNotice->setBounds(getLocalBounds());
    if (loadingView) { loadingView->setBounds(getLocalBounds()); loadingView->toFront(false); }
    // One chrome order for every surface: menu row, transport bar, then the editing area.
    const int pad = style::metrics::workspacePadding;
    const int menuY = pad - 4;
   #if JUCE_MAC
    // F05: the system bar holds the menus; the transport bar is the first chrome row.
    transportBounds = { pad, menuY, getWidth() - pad * 2, style::metrics::transportHeight };
   #else
    menuBar.setBounds(pad, menuY, 132, style::metrics::menuBarHeight);
    commandsButton.setBounds(getWidth() - pad - 28, menuY, 28, style::metrics::menuBarHeight);
    subtitle.setBounds(menuBar.getRight() + 12, menuY, commandsButton.getX() - menuBar.getRight() - 24,
                       style::metrics::menuBarHeight);
    transportBounds = { pad, menuBar.getBottom() + 4, getWidth() - pad * 2, style::metrics::transportHeight };
   #endif
    int x = transportBounds.getX() + 8;
    const int ty = transportBounds.getY() + (style::metrics::transportHeight - style::metrics::toolTarget) / 2;
    // The play caret takes its own 16 pixels of the transport row instead of a second row.
    constexpr int caretWidth = 16;
    for (auto* button : { &rewindButton, &playButton })
    {
        button->setBounds(x, ty, style::metrics::toolTarget, style::metrics::toolTarget);
        x += style::metrics::toolTarget + 2;
    }
    playModeButton.setBounds(playButton.getRight(), ty, caretWidth, style::metrics::toolTarget);
    x = playModeButton.getRight() + 2;
    for (auto* button : { &stopButton, &recordButton, &captureButton, &punchButton, &loopButton, &metronomeButton })
    {
        button->setBounds(x, ty, style::metrics::toolTarget, style::metrics::toolTarget);
        x += style::metrics::toolTarget + 2;
        // D66: the record-mode chip follows Capture MIDI, before Punch.
        if (button == &captureButton)
        {
            recordModeButton.setBounds(x, ty + 2, recordModeWidth, style::metrics::toolTarget - 4);
            x += recordModeWidth + 4;
        }
        if (button == &metronomeButton)
        {
            countInButton.setBounds(x, ty + 2, countInWidth, style::metrics::toolTarget - 4);
            x += countInWidth + 4;
        }
    }
    x += 4;
    auto transport = [&](juce::Component& component, int width)
    { component.setBounds(x, ty + 2, width, style::metrics::toolTarget - 4); x += width + 6; };
    // D61: READ follows Click, sized like TAP.
    transport(automationReadButton, 44);
    // Tempo, tap and the Conductor glyph follow the metronome: the tempo controls stay together.
    transport(tempoLabel, 36);
    transport(tempoField, 70);
    transport(tapButton, 44);
    conductorButton.setBounds(x, ty, style::metrics::toolTarget, style::metrics::toolTarget);
    // 10 px before the counters keeps the row whole at the 1024 px minimum window with READ in it.
    x += style::metrics::toolTarget + 10;
    transport(positionFormatButton, 64);
    transport(positionField, 112);
    // D65: the time counter yields to the transport glyphs when the right-hand group would overlap it.
    const int rightGroup = transportBounds.getRight() - 8 - 112 - 6
   #if JUCE_MAC
        - style::metrics::toolTarget - 6
   #endif
        ;
    secondaryPosition.setVisible(x + 112 <= rightGroup);
    if (secondaryPosition.isVisible()) transport(secondaryPosition, 112);
    else secondaryPosition.setBounds({});
    // D60: MONITOR and its on/off glyph sit at the right end of the transport bar
    // (F05: on macOS the Commands search glyph sits just before it; D93 removed the settings glyph, settings live in the app menu).
    const int monitorHeight = style::metrics::toolTarget - 4;
    monitorFxButton.setBounds(transportBounds.getRight() - 8 - 112, ty + 2, 112, monitorHeight);
   #if JUCE_MAC
    commandsButton.setBounds(monitorFxButton.getX() - 6 - style::metrics::toolTarget, ty,
                             style::metrics::toolTarget, style::metrics::toolTarget);
   #endif
    monitorBypassButton.setBounds(112 - monitorHeight, 0, monitorHeight, monitorHeight);
    const int toolbarY = getHeight() - 44 - lowerPanelHeight() + 12;
    // The lower panels live between the side drawers, which take the whole height.
    const int lowerLeft = inspectorVisible ? 18 + style::metrics::inspectorWidth + 12 : 18;
    const int dockWidth = browserVisible ? browser.preferredWidth() : style::metrics::inspectorWidth;
    const int lowerRight = getWidth() - 18 - (playlistVisible || monitorFxVisible || browserVisible ? dockWidth + 12 : 0);
    mixerSectionsButton.setBounds(lowerLeft, toolbarY + 2, 84, style::metrics::controlHeight);
    x = lowerLeft;
    for (auto* button : { &rollSelectButton, &rollDrawButton, &rollPaintButton, &rollEraseButton, &rollCutButton, &rollShapeButton })
    {
        button->setBounds(x, toolbarY, style::metrics::toolTarget, style::metrics::toolTarget);
        x += style::metrics::toolTarget + 4;
    }
    // Every bodied control of a tool row is controlHeight tall, centred in the toolTarget row, as in
    // the arrangement's row (composer, 2026-11-12); the tool glyphs keep their toolTarget square.
    const int controlY = toolbarY + (style::metrics::toolTarget - style::metrics::controlHeight) / 2;
    // The board: the shape menu beside the Shape tool, part of its drawing.
    rollShapeMenu.setBounds(x, controlY, 150, style::metrics::controlHeight);
    x += 150 + 8;
    // D06.3: SCALE follows the tools, past a divider: they are view toggles, not tools.
    rollToolDivider = { x, toolbarY + 4, 1, style::metrics::toolTarget - 8 };
    x += 9;
    rollScaleButton.setBounds(x, controlY, 60, style::metrics::controlHeight); x += 60 + 8;
    auto place = [&](juce::Component& component, int width)
    { component.setBounds(x, controlY, width, style::metrics::controlHeight); x += width + 8; };
    place(snapLabel, 40); place(snapBox, 112); place(feelBox, 92);
    // D103: STEP follows Length. While it is on, its length, feel and velocity take the place of Length,
    // which step entry does not use, so the row still fits beside the fits. (Legato lives in the drawer.)
    const bool stepping = stepInput.active();
    if (!stepping) { place(lengthLabel, 52); place(lengthBox, 108); }
    place(stepButton, 52);
    if (stepping)
    {
        place(stepLengthBox, 64);
        stepTriplet.setBounds(x - 4, controlY, 24, style::metrics::controlHeight); x += 24;
        stepDotted.setBounds(x, controlY, 24, style::metrics::controlHeight); x += 24 + 8;
        place(stepVelocityButton, 140);
    }
    const int toolRowEnd = x;
    closeEditorButton.setBounds(lowerRight - 28, toolbarY, 28, 28);
    rollFitHeightButton.setBounds(closeEditorButton.getX() - 40, toolbarY, 28, 28);
    rollFitWidthButton.setBounds(rollFitHeightButton.getX() - 32, toolbarY, 28, 28);
    {
        // D06.3: the Selection readout sits right-aligned before the fits; on a short row it yields.
        const int right = rollFitWidthButton.getX() - 12, floor = toolRowEnd + 4;
        const bool room = right - 52 - 6 - 104 >= floor;
        rollHarmony.setBounds(room ? juce::Rectangle<int>(right - 104, controlY, 104, style::metrics::controlHeight) : juce::Rectangle<int>());
        rollHarmonyCaption.setBounds(room ? juce::Rectangle<int>(right - 104 - 6 - 52, controlY, 52, style::metrics::controlHeight) : juce::Rectangle<int>());
    }
    contentTop = transportBounds.getBottom() + 12;
    const bool visible = editorOpen;
    panelTop = getHeight() - 44 - lowerPanelHeight();
    const int rollY = panelTop + 48;
    // Side drawers (the channel strip on the left; the playlist, Monitor FX and the Browser docked
    // right) take the whole height between the transport bar and the status row. The arrangement and
    // the lower panels (MIDI editor, Mixer, FX Racks) share the width between them.
    const int stripWidth = style::metrics::inspectorWidth;
    const int stripX = 18;
    const int drawerHeight = getHeight() - contentTop - 44;
    const int seqX = lowerLeft;
    const int sequenceHeight = visible ? panelTop - contentTop : drawerHeight;
    inspectorViewport.setVisible(inspectorVisible);
    if (inspectorVisible)
    {
        inspectorViewport.setBounds(stripX, contentTop, stripWidth, drawerHeight);
        const int contentWidth = stripWidth - inspectorViewport.getScrollBarThickness();
        strip.setSize(contentWidth, strip.getHeight());
        // Fill a taller panel so the fader gains throw instead of leaving dead space below M/S.
        strip.setSize(contentWidth, std::max(strip.preferredHeight(), drawerHeight));
    }
    // D53: the playlist docks right, the channel strip's mirror; the arrangement keeps the rest.
    // D60, D94: Monitor FX and the Browser take the same dock; the three panels are exclusive. The
    // Browser keeps its own width.
    const int playlistWidth = getWidth() - 18 - lowerRight;
    playlistPanel.setVisible(playlistVisible);
    playlistPanel.setBounds(getWidth() - 18 - style::metrics::inspectorWidth, contentTop, style::metrics::inspectorWidth, drawerHeight);
    monitorFxPanel.setVisible(monitorFxVisible);
    monitorFxPanel.setBounds(playlistPanel.getBounds());
    browser.setVisible(browserVisible);
    browser.setBounds(getWidth() - 18 - dockWidth, contentTop, dockWidth, drawerHeight);
    const int centreWidth = getWidth() - seqX - 18 - playlistWidth;
    arrangement.setBounds(seqX, contentTop, centreWidth, sequenceHeight);
    editorDivider.setBounds(seqX, panelTop, centreWidth, 10);
    // Editor and Mixer centred in the status row; messages sit right-aligned at its right end.
    inspectorButton.setBounds(18, getHeight() - 33, 24, 24);
    // UI10: EDITOR | MIXER | FX RACKS, flat text centred as one group; paint() draws the ticks between.
    {
        const auto widthOf = [](const juce::Button& b)
        { return juce::roundToInt(juce::GlyphArrangement::getStringWidth(style::font(style::metrics::body), b.getButtonText())) + 20; };
        const int y = getHeight() - 34, h = 26, gap = 11; // the status row's line, as BROWSER
        const int total = widthOf(editorButton) + widthOf(mixerButton) + widthOf(racksButton) + gap * 2;
        int x = getWidth() / 2 - total / 2;
        for (auto* b : { static_cast<juce::Button*>(&editorButton), static_cast<juce::Button*>(&mixerButton), static_cast<juce::Button*>(&racksButton) })
        { b->setBounds(x, y, widthOf(*b), h); x = b->getRight() + gap; }
    }
    // D94: BROWSER closes the status row at the right, lit while the Browser shows.
    browserButton.setBounds(getWidth() - 18 - 92, getHeight() - 34, 92, 26);
    browserButton.setToggleState(browserVisible, juce::dontSendNotification);
    status.setBounds(racksButton.getRight() + 12, getHeight() - 33, browserButton.getX() - racksButton.getRight() - 24, 24);
    // Both tabs keep their geometry while hidden, so commands that read it stay meaningful.
    mixer.setBounds(seqX, rollY, centreWidth, getHeight() - rollY - 44);
    // D87: the ARA editor's header takes the tool row's place, right under the divider.
    araPanel.setBounds(seqX, panelTop + 12, centreWidth, std::max(0, getHeight() - panelTop - 12 - 44));
    audioPanel.setBounds(araPanel.getBounds()); // D73: the audio editor's header takes the same place
    rackEditor.setBounds(mixer.getBounds());
    // The note inspector column keeps the roll's right edge, inside the shared width.
    const int inspectorX = seqX + centreWidth - 218;
    // D102: the drawer takes the editor's left edge, from below the tool row; the roll keeps the rest.
    const int drawerWidth = functionsDrawer.preferredWidth();
    functionsDrawer.setBounds(seqX, rollY, drawerWidth, std::max(0, getHeight() - rollY - 44));
    roll.setBounds(seqX + drawerWidth + 8, rollY, std::max(0, centreWidth - 248 - drawerWidth - 8), getHeight() - rollY - 44);
    if (!visible) return;
    inspectorTitle.setBounds(inspectorX, rollY, 204, 26);
    selectedCount.setBounds(inspectorX, rollY + 27, 204, 26);
    int y = rollY + 58;
    for (size_t i = 0; i < fields.size(); ++i)
    {
        fieldLabels[i].setBounds(inspectorX, y, 200, 20);
        fields[i].setBounds(inspectorX, y + 24, 192, 28);
        y += 52;
    }
    duplicateButton.setBounds(inspectorX, y + 4, 92, 28);
    deleteButton.setBounds(inspectorX + 100, y + 4, 92, 28);
    help.setBounds(inspectorX, y + 48, 200, std::max(0, getHeight() - y - 96));
}
void MainComponent::followPlayhead(double beat)
{
    // shortcut: reads the setting from the properties file each tick; cache it if profiling shows the cost.
    if (!session.followPlayhead()) return;
    arrangement.revealPlayhead(beat);
    if (editorOpen) roll.revealPlayhead(beat);
}
void MainComponent::timerCallback()
{
    updateStepInput();
    session.updateRecordingPreview();
    if (auto stopped = session.checkAudioRecording()) showRecordingStopped(*stopped); // D106
    if (auto unlinked = session.takeTakeGroupNotice()) { showTakesNotice(*unlinked, false); showStatus(*unlinked, true); } // D76
    session.updateChordRecording();
    session.updateCaptureClock();
    // D65: about 4 Hz; the session copies the input buffer only when it changed.
    if (++captureTicks >= 8) { captureTicks = 0; updateCaptureButton(); }
    session.updateTapState(juce::Time::getMillisecondCounterHiRes() * 0.001);
    updateAudioImport(); // D05
    pollFreezes(); // D81
    if (!chooserView && !loadingView && !rendering && !araRendering && !glueRendering
        && !juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        if (const auto warning = session.pollRecovery(); warning.isNotEmpty()) showStatus(warning, true);
    if (!session.isRecording() && !rendering) session.reconcileDisabled(); // D83: a track moved into or out of a disabled folder
    if (wasRecording && !session.isRecording())
    {
        wasRecording = false;
        refresh();
        // D78 rule 9: a take under a transposition is written at played − offset; what fell outside 0–127 is reported.
        if (const int dropped = session.droppedTransposedNotes(); dropped > 0)
            showStatus(juce::String(dropped) + (dropped == 1 ? " note" : " notes") + juce::String::fromUTF8(" outside 0–127 after the transposition were not recorded."), true);
    }
    if (session.stopAtProjectEnd()) { refresh(); showStatus("Stopped at the project end"); }
    // 4 ticks at 30 Hz: the 120 ms tap flash.
    if (tapFlashTicks > 0 && --tapFlashTicks == 0) tapButton.setToggleState(false, juce::dontSendNotification);
    const auto beat = session.displayPositionInBeats();
    roll.setPlayhead(beat);
    arrangement.setPlayhead(beat);
    if (session.isPlaying() || session.isRecording()) followPlayhead(beat);
    if (++statusTicks < 6) return;
    statusTicks = 0;
    const auto status = session.instrumentLoadStatus();
    if (status != lastLoadStatus)
    {
        lastLoadStatus = status;
        if (status.isNotEmpty()) showStatus(status, status.startsWith("Failed"));
    }
    // Poll document dirtiness without cancelling in-progress piano-roll or arrangement gestures.
    const auto name = session.file() == juce::File() ? "Senza titolo" : session.file().getFileName();
    subtitle.setText(name + (session.isModified() ? " *" : ""), juce::dontSendNotification);
    if (onTitleChanged) onTitleChanged(name + (session.isModified() ? " *" : "") + " - Composer DAW");
    updateTransport();
}
void MainComponent::RecordModeChip::paintButton(juce::Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds().toFloat();
    style::paintControlBody(g, getLocalBounds(), (over || down) && isEnabled() ? palette::field.brighter(0.08f) : palette::field,
                            style::ControlDepth::raised, isEnabled(), over);
    const auto word = takes::name(mode);
    const auto wordColour = !isEnabled() ? palette::disabled : mode == takes::Mode::replace ? palette::danger
                          : mode == takes::Mode::newTake ? palette::accent : palette::secondary;
    const auto ink = isEnabled() ? palette::secondary : palette::disabled;
    g.setFont(style::font(style::metrics::small)); // the same 11 px as the automation mode chips
    auto text = style::controlBody(getLocalBounds(), style::ControlDepth::raised).reduced(7, 0);
    g.setColour(ink);
    g.drawText("REC", text.removeFromLeft(24), juce::Justification::centredLeft, false);
    g.drawText(juce::String::fromUTF8("\xe2\x96\xbe"), text.removeFromRight(8), juce::Justification::centredRight, false);
    g.setColour(wordColour);
    g.drawText(word, text.withTrimmedLeft(2), juce::Justification::centredLeft, false);
    if (style::showsFocusRing(*this))
    {
        g.setColour(palette::accent.withAlpha(0.8f));
        g.drawRoundedRectangle(area.reduced(0.75f), 2.0f, 1.5f);
    }
}
void MainComponent::showRecordModeMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    for (const auto& [id, mode] : { std::pair { command::recordModeMerge, takes::Mode::merge },
                                    std::pair { command::recordModeReplace, takes::Mode::replace },
                                    std::pair { command::recordModeNewTake, takes::Mode::newTake } })
    {
        juce::PopupMenu::Item item(takes::name(mode));
        item.itemID = id;
        item.isTicked = mode == session.recordMode();
        item.isEnabled = !session.isRecording();
        item.shortcutKeyDescription = commands.shortcut(id);
        if (mode == takes::Mode::replace) item.colour = palette::danger;
        menu.addItem(std::move(item));
    }
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(menuAnchor::options(&recordModeButton), [safe](int chosen)
    {
        if (safe != nullptr && chosen != 0) safe->commands.invoke(chosen);
    });
}
void MainComponent::showCountInMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    const auto bars = session.countIn();
    const bool idle = !session.isPlaying() && !session.isRecording();
    const auto add = [&](int id, const juce::String& text, bool ticked)
    {
        juce::PopupMenu::Item item(text);
        item.itemID = id;
        item.isTicked = ticked;
        item.isEnabled = idle;
        item.shortcutKeyDescription = commands.shortcut(id);
        menu.addItem(std::move(item));
    };
    add(command::countInOff, "Off", bars == ProjectSession::CountIn::off);
    add(command::countInOneBar, "1 bar", bars == ProjectSession::CountIn::oneBar);
    add(command::countInTwoBars, "2 bars", bars == ProjectSession::CountIn::twoBars);
    menu.addSeparator();
    add(command::countInOnPlay, "Also on Play (not only Record)", session.countInOnPlay());
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(menuAnchor::options(&countInButton), [safe](int chosen)
    {
        if (safe != nullptr && chosen != 0) safe->commands.invoke(chosen);
    });
}
void MainComponent::updateCountInButton()
{
    const auto bars = session.countIn();
    const bool on = bars != ProjectSession::CountIn::off;
    countInButton.setButtonText(bars == ProjectSession::CountIn::oneBar ? "1 BAR" : bars == ProjectSession::CountIn::twoBars ? "2 BARS" : "COUNT");
    countInButton.setToggleState(on, juce::dontSendNotification);
    countInButton.setEnabled(!session.isPlaying() && !session.isRecording());
    countInButton.setTooltip(on ? juce::String("Count-in: ") + (bars == ProjectSession::CountIn::oneBar ? "1 bar" : "2 bars")
                                    + (session.countInOnPlay() ? " before Play and Record" : " before Record") + " (click only)"
                                : juce::String("Count-in off"));
}
void MainComponent::showTrackRecordModeMenu(const juce::ValueTree& track, juce::Component& anchor)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    const auto own = session.trackRecordMode(track);
    for (const auto& [id, mode] : { std::pair { command::trackRecordModeGlobal, std::optional<takes::Mode>() },
                                    std::pair { command::trackRecordModeMerge, std::optional(takes::Mode::merge) },
                                    std::pair { command::trackRecordModeReplace, std::optional(takes::Mode::replace) },
                                    std::pair { command::trackRecordModeNewTake, std::optional(takes::Mode::newTake) } })
    {
        juce::PopupMenu::Item item(mode ? takes::name(*mode) : "Global (" + takes::name(session.recordMode()) + ")");
        item.itemID = id;
        item.isTicked = own == mode;
        item.isEnabled = !session.isRecording();
        item.shortcutKeyDescription = commands.shortcut(id);
        if (mode == takes::Mode::replace) item.colour = palette::danger;
        menu.addItem(std::move(item));
        if (!mode) menu.addSeparator();
    }
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(menuAnchor::options(&anchor), [safe, track](int chosen)
    {
        if (safe == nullptr || chosen == 0) return;
        const std::optional<takes::Mode> mode = chosen == command::trackRecordModeMerge ? std::optional(takes::Mode::merge)
            : chosen == command::trackRecordModeReplace ? std::optional(takes::Mode::replace)
            : chosen == command::trackRecordModeNewTake ? std::optional(takes::Mode::newTake) : std::nullopt;
        safe->showResult(safe->session.setTrackRecordMode(track, mode));
        safe->refresh();
    });
}
void MainComponent::updateCaptureButton()
{
    const auto& phrase = session.pendingCapture();
    const bool ready = phrase.has_value();
    captureButton.setEnabled(ready);
    captureButton.setToggleState(ready, juce::dontSendNotification); // ready is the accent glyph
    auto tip = withShortcut(commands.find(command::captureMidi)->name, commands.shortcut(command::captureMidi), "  (");
    if (ready)
        tip << " - " << phrase->notes << (phrase->notes == 1 ? " note, " : " notes, ")
            << juce::String(phrase->editEnd - phrase->editStart, 1) << " s";
    else tip << " - nothing to capture";
    captureButton.setTooltip(tip);
}
void MainComponent::updateTransport()
{
    refreshAudioSettingsHints();
    session.updateMidiInputs();
    recordButton.setEnabled(session.canRecord());
    recordButton.setToggleState(session.isRecording(), juce::dontSendNotification);
    recordButton.setTooltip(withShortcut(commands.find(command::record)->name, commands.shortcut(command::record), "  ("));
    updateCaptureButton();
    const bool modeChanged = std::exchange(recordModeButton.mode, session.recordMode()) != session.recordMode();
    recordModeButton.setEnabled(!session.isRecording());
    recordModeButton.setTitle("Record mode: " + takes::name(session.recordMode()));
    recordModeButton.setTooltip("Record mode: " + takes::name(session.recordMode()) + " (tracks on Global follow it)");
    if (modeChanged) recordModeButton.repaint();
    updateCountInButton();
    if (!session.checkMidiConnection()) showStatus("Legacy MIDI unavailable; route retained. Load VirtualExternal in FX 1 and configure its MIDI/audio return.", true);
    if (const auto warning = session.takeArticulationPlaybackError(); warning.isNotEmpty()) showStatus(warning, true);
    playButton.setEnabled(session.canPlay() && !session.isPlaying());
    // The play-start mode is a document setting, so its caret stays available while the transport runs.
    playModeButton.setEnabled(session.canPlay());
    arrangement.updateTrackControls();
    playButton.setToggleState(session.isPlaying(), juce::dontSendNotification);
    loopButton.setToggleState(session.isLooping(), juce::dontSendNotification);
    punchButton.setToggleState(session.punchEnabled(), juce::dontSendNotification);
    punchButton.setEnabled(session.canPlay());
    loopButton.setEnabled(session.canPlay());
    metronomeButton.setToggleState(session.metronomeEnabled(), juce::dontSendNotification);
    automationReadButton.setToggleState(session.automationRead(), juce::dontSendNotification);
    metronomeButton.setEnabled(session.canPlay());
    conductorButton.setToggleState(session.conductorEnabled(), juce::dontSendNotification);
    const auto primary = session.transportFormat(0), secondary = session.transportFormat(1);
    positionFormatButton.setButtonText(timecode::name(primary));
    positionField.setTitle(juce::String("Position, ") + timecode::name(primary));
    if (!positionField.hasKeyboardFocus(true)) positionField.setText(session.formatPosition(primary, session.displayPositionInBeats()), false);
    secondaryPosition.setButtonText(session.formatPosition(secondary, session.displayPositionInBeats()));
    secondaryPosition.setTooltip(juce::String(timecode::name(secondary)) + ": click to choose the format");
    if (!tempoField.hasKeyboardFocus(true)) tempoField.setText(juce::String(session.tempo(), 2), false);
    // The counters change colour with the record state, which their own controls do not repaint.
    repaint(positionField.getBounds().getUnion(secondaryPosition.getBounds()));
}
void MainComponent::showStatus(juce::String text, bool error)
{
    status.setColour(juce::Label::textColourId, error ? palette::danger : palette::text);
    status.setText(text, juce::dontSendNotification);
}
bool MainComponent::showResult(const juce::Result& result)
{
    if (result.failed())
    {
        // D76 board E: processing a part with takes offers to flatten its comp.
        if (result.getErrorMessage().endsWith(ProjectSession::flattenFirst)) showTakesNotice(result.getErrorMessage(), true);
        showStatus(result.getErrorMessage(), true);
        return false;
    }
    return true;
}
// D76 board E: a NoticeBox for audio takes: a refused processing (primary Flatten Comp, which flattens the selected
// parts with takes), or a New take pass that unlinked tracks from their take group.
void MainComponent::showTakesNotice(const juce::String& message, bool offerFlatten)
{
    takesNotice.reset();
    style::NoticeContent content;
    content.title = "Audio takes";
    content.heading = message;
    content.body = offerFlatten ? "Flatten Comp turns what the comp plays into ordinary parts with crossfades; then run the command again."
                                : "Each track keeps its takes and its comp; they no longer comp together.";
    content.primary = offerFlatten ? juce::String::fromUTF8("Flatten Comp ↩") : juce::String::fromUTF8("OK ↩");
    if (offerFlatten) content.secondary = "OK";
    juce::Component::SafePointer<MainComponent> safe(this);
    const auto close = [safe] { juce::MessageManager::callAsync([safe] { if (safe) { safe->takesNotice.reset(); safe->focusEditor(); } }); };
    const auto flatten = [safe, close]
    {
        close();
        juce::MessageManager::callAsync([safe] { if (safe) safe->commands.invoke(command::takeFlatten); });
    };
    takesNotice = std::make_unique<style::NoticeBox>(std::move(content), offerFlatten ? std::function<void()>(close) : nullptr,
                                                     offerFlatten ? std::function<void()>(flatten) : std::function<void()>(close), close);
    addAndMakeVisible(*takesNotice);
    takesNotice->setBounds(getLocalBounds());
    takesNotice->toFront(true);
    juce::MessageManager::callAsync([safe] { if (safe && safe->takesNotice && safe->takesNotice->isShowing()) safe->takesNotice->grabKeyboardFocus(); });
}
// The mixer tab never gets shorter than its strips' fixed bottom (48: the tab row above it).
int MainComponent::editorMinimum() const
{
    if (araShown()) return std::max(360, 12 + araPanel.minimumHeight()); // D87: never shorter than the plugin's editor
    return session.mixerShown() ? std::max(360, 48 + mixer.minimumHeight()) : 360;
}
juce::ValueTree MainComponent::araEditorPart() const
{
    if (session.selectedPart().isValid()) return {};
    const auto part = session.activeArrangementPart();
    return session.isAraPart(part) ? part : juce::ValueTree();
}
bool MainComponent::handleAraEditorKey(const juce::KeyPress& key)
{
    // D17 for plugin editors: the plugin keeps every key but play/stop, stop and go to start, under their live
    // bindings. Record (a plain letter by default) stays with the plugin, which may be taking text.
    if (!araShown() || araPanel.embeddedEditor() == nullptr) return false;
    const auto id = commands.manager.getKeyMappings()->findCommandForKeyPress(key);
    for (const auto transport : { command::playStop, command::stop, command::start })
        if (id == transport) return commands.invoke(id);
    return false;
}
juce::ValueTree MainComponent::audioEditorPart() const
{
    if (session.selectedPart().isValid()) return {};
    const auto part = session.activeArrangementPart();
    // D76: a part with takes is edited on its take lanes; the editor would show only its first file.
    return session.isAudioPart(part) && !session.isAraPart(part) && !session.isAudioTakePart(part) ? part : juce::ValueTree();
}
std::vector<juce::ValueTree> MainComponent::audioEditorParts() const
{
    std::vector<juce::ValueTree> shown;
    if (!audioEditorPart().isValid()) return shown;
    for (const auto& part : session.selectedArrangementParts())
        if (session.isAudioPart(part) && !session.isAraPart(part) && !session.isAudioTakePart(part)) shown.push_back(part);
    if (shown.empty()) shown.push_back(audioEditorPart());
    return shown;
}
bool MainComponent::audioEditorShown() const
{
    return editorOpen && !session.mixerShown() && !session.racksShown() && audioEditorPart().isValid();
}
bool MainComponent::araShown() const
{
    return editorOpen && !session.mixerShown() && !session.racksShown() && araEditorPart().isValid();
}

int MainComponent::lowerPanelHeight() const
{
    // FX Racks keeps its own height, apart from the editor's and the mixer's; it opens at the tallest allowed.
    const int tallest = std::max(editorMinimum(), getHeight() - 394);
    const int own = araShown() && araHeight > 0 ? araHeight : editorHeight;
    return std::clamp(session.racksShown() ? (racksHeight > 0 ? racksHeight : tallest) : own, editorMinimum(), tallest);
}

void MainComponent::showLowerTab(LowerTab tab)
{
    roll.cancelGesture();
    session.setMixerShown(tab == LowerTab::mixer);
    session.setRacksShown(tab == LowerTab::racks);
    setEditorOpen(true);
}
juce::PopupMenu MainComponent::mixerSectionsMenu() const
{
    juce::PopupMenu menu;
    const std::pair<int, int> rows[] { { command::mixerSectionInput, ProjectSession::mixerInput },
        { command::mixerSectionTrim, ProjectSession::mixerTrim }, { command::mixerSectionInserts, ProjectSession::mixerInserts },
        { command::mixerSectionSends, ProjectSession::mixerSends }, { command::mixerSectionRecord, ProjectSession::mixerRecord },
        { command::mixerSectionOutput, ProjectSession::mixerOutput } };
    // UI10.6: each row toggles its section and the menu stays open, so several sections change in one visit.
    auto* self = const_cast<MainComponent*>(this);
    for (const auto& [id, section] : rows)
        if (const auto* entry = commands.find(id))
        {
            juce::Component::SafePointer<MainComponent> safe(self);
            menu.addCustomItem(id, std::make_unique<style::ToggleMenuItem>(entry->name, commands.shortcut(id),
                [safe, section = section] { return safe != nullptr && (safe->session.mixerSections() & section) != 0; },
                [safe, id = id] { if (safe) safe->commands.invoke(id); }, commands.enabled(id)), nullptr, entry->name);
        }
    return menu;
}
void MainComponent::setEditorOpen(bool open)
{
    roll.cancelGesture();
    editorOpen = open && (session.mixerShown() || session.racksShown() || session.selectedPart().isValid() || araEditorPart().isValid()
                          || audioEditorPart().isValid());
    refresh();
    if (editorOpen && araShown()) return; // D87: the plugin's editor takes the keyboard when clicked
    if (editorOpen && audioEditorShown()) { audioPanel.grabKeyboardFocus(); return; }
    if (editorOpen) roll.focusEditor();
    else editorButton.grabKeyboardFocus();
}
bool MainComponent::handlePluginKey(const juce::KeyPress& key)
{
    // A plugin window is a second window that still owns the composer's transport. Only shortcuts
    // without Command, Control or Option travel there, so a plugin's text editing and its own
    // shortcuts keep their meaning, and the registry suppresses single keys in a text context.
    const auto modifiers = key.getModifiers();
    if (modifiers.isCommandDown() || modifiers.isCtrlDown() || modifiers.isAltDown()) return false;
    return dispatchCommandKey(key, commandContext());
}
juce::PopupMenu MainComponent::playModeMenu() const
{
    // The dropdown projects the registry and nothing else: no second action list.
    juce::PopupMenu menu;
    menu.addSectionHeader("Play starts");
    for (const auto id : { command::playModeResume, command::playModePrevious })
    {
        const auto* entry = commands.find(id);
        if (entry == nullptr) continue;
        juce::PopupMenu::Item item(entry->name);
        item.itemID = id;
        item.shortcutKeyDescription = commands.shortcut(id);
        item.isEnabled = commands.enabled(id);
        item.isTicked = (session.playStartMode() == ProjectSession::PlayStartMode::resume)
            == (id == command::playModeResume);
        menu.addItem(std::move(item));
    }
    return menu;
}
juce::PopupMenu MainComponent::rulerRowsMenu() const
{
    juce::PopupMenu menu;
    menu.addSectionHeader("Timeline rows");
    const int ids[] { command::toggleRulerBars, command::toggleRulerTimecode, command::toggleRulerTime, command::toggleRulerSamples };
    for (size_t i = 0; i < std::size(ids); ++i)
        if (const auto* entry = commands.find(ids[i]))
        {
            juce::PopupMenu::Item item(entry->name);
            item.itemID = ids[i];
            item.shortcutKeyDescription = commands.shortcut(ids[i]);
            item.isEnabled = commands.enabled(ids[i]);
            item.isTicked = (session.rulerRows() & timecode::bit(timecode::formats[i])) != 0;
            menu.addItem(std::move(item));
        }
    if (const auto* entry = commands.find(command::timecodeSettings))
    {
        menu.addSeparator();
        juce::PopupMenu::Item item(entry->name);
        item.itemID = command::timecodeSettings;
        item.shortcutKeyDescription = commands.shortcut(command::timecodeSettings);
        item.isEnabled = commands.enabled(command::timecodeSettings);
        menu.addItem(std::move(item));
    }
    // D90: and the locator actions.
    menu.addSectionHeader("Locators");
    const auto locators = locatorMenu(); // the iterator only references the menu
    for (juce::PopupMenu::MenuItemIterator it(locators); it.next();) menu.addItem(it.getItem());
    // D45: both rulers also offer the marker actions.
    menu.addSectionHeader("Markers");
    // Markers and blocks are added from the "+" on their lane headers.
    for (const auto id : { command::addMarkerTrack, command::showMarkerList })
        if (const auto* entry = commands.find(id))
        {
            juce::PopupMenu::Item item(entry->name);
            item.itemID = id;
            item.shortcutKeyDescription = commands.shortcut(id);
            item.isEnabled = commands.enabled(id);
            menu.addItem(std::move(item));
        }
    // D06.1: the chord track is shown from the same menu.
    menu.addSectionHeader("Chords");
    if (const auto* entry = commands.find(command::showChordTrack))
    {
        juce::PopupMenu::Item item(entry->name);
        item.itemID = command::showChordTrack;
        item.shortcutKeyDescription = commands.shortcut(command::showChordTrack);
        item.isEnabled = commands.enabled(command::showChordTrack);
        item.isTicked = session.chordLaneShown();
        menu.addItem(std::move(item));
    }
    // D78: and the Transpose lane under it.
    if (const auto* entry = commands.find(command::showTransposeTrack))
    {
        juce::PopupMenu::Item item(entry->name);
        item.itemID = command::showTransposeTrack;
        item.shortcutKeyDescription = commands.shortcut(command::showTransposeTrack);
        item.isEnabled = commands.enabled(command::showTransposeTrack);
        item.isTicked = session.transposeLaneShown();
        menu.addItem(std::move(item));
    }
    if (const auto* entry = commands.find(command::toggleRollTransposeRow))
    {
        juce::PopupMenu::Item item(entry->name);
        item.itemID = command::toggleRollTransposeRow;
        item.shortcutKeyDescription = commands.shortcut(command::toggleRollTransposeRow);
        item.isEnabled = commands.enabled(command::toggleRollTransposeRow);
        item.isTicked = session.chordRollView().transposeRow;
        menu.addItem(std::move(item));
    }
    // D53: the arrangement track is added from the same menu as a marker track.
    menu.addSectionHeader("Arrangement");
    for (const auto id : { command::showArrangementTrack })
        if (const auto* entry = commands.find(id))
        {
            juce::PopupMenu::Item item(entry->name);
            item.itemID = id;
            item.shortcutKeyDescription = commands.shortcut(id);
            item.isEnabled = commands.enabled(id);
            item.isTicked = id == command::showArrangementTrack && session.arrangementTrackShown();
            menu.addItem(std::move(item));
        }
    return menu;
}
std::optional<locator::Range> MainComponent::selectionRange() const
{
    const auto context = commandContext();
    if (context == CommandContext::notes || context == CommandContext::inlineNotes)
    {
        const auto notes = roll.selectedNotes();
        if (notes.empty()) return {};
        const auto origin = session.editorOriginInBeats();
        locator::Range range { 1.0e9, 0 };
        for (const auto& note : notes)
        {
            range.start = std::min(range.start, origin + note.value.start);
            range.end = std::max(range.end, origin + note.value.start + note.value.duration);
        }
        return range;
    }
    if (context != CommandContext::parts) return {};
    std::optional<locator::Range> range;
    for (const auto& part : session.parts())
        if (session.isPartSelected(part.identity))
            range = range ? locator::Range { std::min(range->start, part.start), std::max(range->end, part.start + part.length) }
                          : locator::Range { part.start, part.start + part.length };
    return range;
}
juce::PopupMenu MainComponent::locatorMenu() const
{
    juce::PopupMenu menu;
    // Zero is a separator between the loop, punch and project groups.
    const int ids[] { command::setLoopFromSelection, command::setLoopStartAtPlayhead, command::setLoopEndAtPlayhead, command::clearLoop,
                      0, command::togglePunch, command::setPunchFromSelection, command::setPunchInAtPlayhead,
                      command::setPunchOutAtPlayhead, command::clearPunch,
                      0, command::setProjectStartAtPlayhead, command::setProjectEndAtPlayhead, command::projectEndFollowsContent };
    for (const int id : ids)
    {
        if (id == 0) { menu.addSeparator(); continue; }
        if (const auto* entry = commands.find(id))
        {
            juce::PopupMenu::Item item(entry->name);
            item.itemID = id;
            item.shortcutKeyDescription = commands.shortcut(id);
            item.isEnabled = commands.enabled(id);
            item.isTicked = id == command::togglePunch && session.punchEnabled();
            menu.addItem(std::move(item));
        }
    }
    return menu;
}
void MainComponent::showRulerRowsMenu(juce::Point<int> screen)
{
    juce::Component::SafePointer<MainComponent> safe(this);
    rulerRowsMenu().showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screen.x, screen.y, 1, 1 }),
        [safe](int id) { if (safe && id) safe->commands.invoke(id); });
}
void MainComponent::showTransportFormatMenu(int field)
{
    juce::PopupMenu menu;
    menu.addSectionHeader(field == 0 ? "Primary position" : "Secondary position");
    for (size_t i = 0; i < timecode::formats.size(); ++i)
        menu.addItem(static_cast<int>(i) + 1, timecode::name(timecode::formats[i]), true, session.transportFormat(field) == timecode::formats[i]);
    auto& target = field == 0 ? positionFormatButton : secondaryPosition;
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&target), [safe, field](int id)
    {
        if (safe == nullptr || id == 0) return;
        safe->session.setTransportFormat(field, timecode::formats[static_cast<size_t>(id - 1)]);
        safe->updateTransport();
    });
}
void MainComponent::showAutomationModeMenu(const juce::ValueTree& track, juce::Component& chip)
{
    // The board: Read, Touch, Latch, Write (in danger), then All channels to Read; each a registry
    // command with its live binding, acting on the selected channels (the chip's own when it is not
    // among them).
    juce::PopupMenu menu;
    menu.setLookAndFeel(&look);
    const auto current = session.automationMode(track);
    for (const auto& [id, mode] : { std::pair { command::automationModeRead, tracktion::AutomationMode::read },
                                    std::pair { command::automationModeTouch, tracktion::AutomationMode::touch },
                                    std::pair { command::automationModeLatch, tracktion::AutomationMode::latch },
                                    std::pair { command::automationModeWrite, tracktion::AutomationMode::write } })
    {
        juce::PopupMenu::Item item(ProjectSession::automationModeName(mode));
        item.itemID = id;
        item.isTicked = mode == current;
        item.isEnabled = !session.isRecording();
        item.shortcutKeyDescription = commands.shortcut(id);
        if (mode == tracktion::AutomationMode::write) item.colour = palette::danger;
        menu.addItem(std::move(item));
    }
    menu.addSeparator();
    juce::PopupMenu::Item all("All channels to Read");
    all.itemID = command::automationModeAllRead;
    all.shortcutKeyDescription = commands.shortcut(command::automationModeAllRead);
    menu.addItem(std::move(all));
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(menuAnchor::options(&chip), [safe, track](int chosen)
    {
        if (safe == nullptr || chosen == 0) return;
        if (safe->arrangement.onTrackCommand) safe->arrangement.onTrackCommand(chosen, track);
    });
}
void MainComponent::showAutomationSettings() { showSettings(settingsAutomation); }
void MainComponent::showTimecodeSettings()
{
    auto* window = new juce::AlertWindow("Timecode settings", "Frame rate and the timecode at project start. "
                                         "Time and Samples always count from project zero.", juce::MessageBoxIconType::NoIcon, this);
    juce::StringArray names;
    for (auto rate : timecode::rates) names.add(timecode::name(rate));
    window->addComboBox("rate", names, "Frame rate");
    if (auto* box = window->getComboBoxComponent("rate"))
        box->setSelectedItemIndex(static_cast<int>(session.timecodeRate()), juce::dontSendNotification);
    window->addTextEditor("start", session.timecodeStart(), "Start timecode (hh:mm:ss:ff)");
    window->addButton("Apply", 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safe(this);
    window->enterModalState(true, juce::ModalCallbackFunction::create([safe, window](int result)
    {
        if (safe == nullptr || result != 1) return;
        const auto index = std::clamp(window->getComboBoxComponent("rate")->getSelectedItemIndex(), 0, static_cast<int>(timecode::rates.size()) - 1);
        if (safe->showResult(safe->session.setTimecode(timecode::rates[static_cast<size_t>(index)], window->getTextEditorContents("start"))))
            safe->refresh();
    }), true);
}
void MainComponent::locateMarker(std::optional<marker::Marker> target, const juce::String& missing)
{
    if (!target) { showStatus(missing, true); return; }
    if (!showResult(session.seek(target->start))) return;
    roll.setPlayhead(session.positionInBeats());
    arrangement.setPlayhead(session.positionInBeats());
    updateTransport();
    showStatus("Marker " + juce::String(target->id) + ": " + target->name);
}
void MainComponent::showGoToMarker()
{
    auto* window = new juce::AlertWindow("Go to marker", "Type a marker id or part of its name.", juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor("marker", {}, "Marker");
    window->addButton("Go", 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safe(this);
    window->enterModalState(true, juce::ModalCallbackFunction::create([safe, window](int result)
    {
        if (safe == nullptr || result != 1) return;
        const auto query = window->getTextEditorContents("marker");
        safe->locateMarker(marker::find(safe->session.markers(), query), "No marker matches \"" + query.trim() + "\"");
    }), true);
}
void MainComponent::showMarkerList()
{
    if (markerListWindow) { markerListWindow->toFront(true); return; }
    auto list = std::make_unique<MarkerList>(session);
    juce::Component::SafePointer<MainComponent> safe(this);
    list->onChanged = [safe] { if (safe) safe->refresh(); };
    list->onError = [safe](juce::String text) { if (safe) safe->showStatus(text, true); };
    list->onSelect = [safe](std::vector<int> ids) { if (safe) safe->arrangement.selectMarkers(std::move(ids)); };
    list->onLocate = [safe](double beat)
    {
        if (safe && safe->showResult(safe->session.seek(beat)) && safe->arrangement.onSeek) safe->arrangement.onSeek();
    };
    list->onChooseColour = [safe](const juce::String& what, juce::Colour initial, std::function<void(juce::Colour)> apply)
    { if (safe) safe->arrangement.chooseColour(what, initial, std::move(apply)); };
    list->onPlayFrom = [safe](std::optional<double> beat)
    {
        if (safe == nullptr) return;
        // Playing: Space stops, as everywhere. Stopped: locate to the chosen marker, then play.
        if (!safe->session.isPlaying() && beat && safe->showResult(safe->session.seek(*beat)) && safe->arrangement.onSeek)
            safe->arrangement.onSeek();
        safe->commands.invoke(command::playStop);
    };
    list->select(arrangement.selectedMarkers());
    list->setSize(820, 360);
    struct Window : juce::DialogWindow
    {
        Window(MainComponent& o) : DialogWindow("Markers", palette::background, true, true), owner(o) {}
        void closeButtonPressed() override { juce::MessageManager::callAsync([safe = juce::Component::SafePointer<MainComponent>(&owner)]
                                                                              { if (safe) safe->markerListWindow.reset(); }); }
        MainComponent& owner;
    };
    auto* window = new Window(*this);
    window->setUsingNativeTitleBar(true);
    window->setResizable(true, false);
    window->setContentOwned(list.release(), true);
    window->centreAroundComponent(this, 820, 360);
    window->setVisible(true);
    markerListWindow.reset(window);
}
void MainComponent::showTapMenu()
{
    juce::PopupMenu menu;
    const auto trigger = session.tapTrigger();
    menu.addSectionHeader(trigger ? "MIDI trigger: " + trigger->describe() : juce::String("No MIDI trigger"));
    for (const auto id : { command::tapTempoLearn, command::tapTempoClear })
        if (const auto* entry = commands.find(id))
        {
            juce::PopupMenu::Item item(entry->name);
            item.itemID = id;
            item.shortcutKeyDescription = commands.shortcut(id);
            item.isEnabled = commands.enabled(id);
            menu.addItem(std::move(item));
        }
    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(tapButton)
        .withTargetScreenArea(tapButton.localAreaToGlobal(tapButton.getLocalBounds())),
        [safe](int id) { if (safe && id) safe->commands.invoke(id); });
}
void MainComponent::showPlayModeMenu()
{
    juce::Component::SafePointer<MainComponent> safe(this);
    playModeMenu().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(playModeButton)
        .withTargetScreenArea(playModeButton.localAreaToGlobal(playModeButton.getLocalBounds())),
        [safe](int id) { if (safe && id) safe->commands.invoke(id); });
}
void MainComponent::changeGrid(const std::function<void(grid::Setting&)>& change)
{
    auto setting = session.gridSetting();
    change(setting);
    if (!(setting == session.gridSetting())) roll.setGrid(setting);
    else syncGridControls();
}
void MainComponent::syncGridControls()
{
    gridControls::sync(snapBox, feelBox, session.gridSetting(), roll.gridValue());
    arrangement.syncGrid();
}
void MainComponent::refresh()
{
    roll.refresh();
    syncFunctionsDrawer();
    syncHarmonyControls();
    if (markerListWindow)
        if (auto* list = dynamic_cast<MarkerList*>(markerListWindow->getContentComponent()))
        {
            list->refresh();
            list->select(arrangement.selectedMarkers());
        }
    syncGridControls();
    const bool hasPart = session.selectedPart().isValid();
    const bool mixerTab = session.mixerShown(), racksTab = session.racksShown();
    const auto araPart = araEditorPart(); // D87: an ARA audio part's editor takes the roll's place
    const auto audioPart = audioEditorPart(); // D73: and a plain audio part's, the audio editor
    if (!hasPart && !araPart.isValid() && !audioPart.isValid() && !mixerTab && !racksTab) editorOpen = false;
    const bool visible = editorOpen;
    const bool araTab = visible && !mixerTab && !racksTab && araPart.isValid();
    const bool audioTab = visible && !mixerTab && !racksTab && audioPart.isValid();
    const bool rollShown = visible && !mixerTab && !racksTab && !araTab && !audioTab;
    editorButton.setEnabled(hasPart || araPart.isValid() || audioPart.isValid());
    inspectorButton.setToggleState(inspectorVisible, juce::dontSendNotification);
    editorButton.setToggleState(rollShown || araTab || audioTab, juce::dontSendNotification);
    audioPanel.setVisible(audioTab);
    if (audioTab) { audioPanel.show(audioEditorParts(), session.activeArrangementPart()); closeEditorButton.toFront(false); }
    else if (!session.audioQuantisePreviewing()) audioPanel.release();
    araPanel.setVisible(araTab);
    if (araTab) { araPanel.show(araPart); closeEditorButton.toFront(false); }
    else if (!araPanel.isDetached()) araPanel.release(); // a floating ARA editor stays open
    mixerButton.setToggleState(visible && mixerTab, juce::dontSendNotification);
    racksButton.setToggleState(visible && racksTab, juce::dontSendNotification);
    editorDivider.setVisible(visible);
    for (auto* control : std::initializer_list<juce::Component*> {
            &roll, &functionsDrawer, &inspectorTitle, &selectedCount, &help, &duplicateButton, &deleteButton,
            &rollSelectButton, &rollDrawButton, &rollPaintButton, &rollEraseButton, &rollCutButton, &rollShapeButton, &rollShapeMenu,
            &snapLabel, &snapBox, &feelBox, &lengthLabel, &lengthBox,
            &rollFitWidthButton, &rollFitHeightButton,
            &rollHarmonyCaption, &rollHarmony, &rollScaleButton, &stepButton })
        control->setVisible(rollShown);
    for (auto* control : std::initializer_list<juce::Component*> { &stepLengthBox, &stepTriplet, &stepDotted, &stepVelocityButton })
        control->setVisible(rollShown && stepInput.active());
    for (auto* control : std::initializer_list<juce::Component*> { &lengthLabel, &lengthBox })
        control->setVisible(rollShown && !stepInput.active());
    syncStepControls();
    for (auto& field : fields) field.setVisible(rollShown);
    for (auto& label : fieldLabels) label.setVisible(rollShown);
    closeEditorButton.setVisible(visible);
    mixerSectionsButton.setVisible(visible && mixerTab);
    mixer.setVisible(visible && mixerTab);
    if (mixer.isVisible()) mixer.refresh();
    rackEditor.setVisible(visible && racksTab);
    if (rackEditor.isVisible() || rackEditor.hasWindows()) rackEditor.refresh(); // a detached rack window follows edits with the tab hidden
    inspectorViewport.setVisible(inspectorVisible);
    if (inspectorVisible) strip.refresh();
    if (playlistVisible) playlistPanel.refresh();
    arrangement.setPlaylistShown(playlistVisible);
    updateMonitorFx();
    resized();
    arrangement.refresh();
    updateToolStates();
    repaint();
    const auto name = session.file() == juce::File() ? "Senza titolo" : session.file().getFileName();
    subtitle.setText(name + (session.isModified() ? " *" : ""), juce::dontSendNotification);
    subtitle.setTooltip(session.file() == juce::File() ? "Untitled composition" : session.file().getFullPathName());
    if (onTitleChanged) onTitleChanged(name + (session.isModified() ? " *" : "") + " - Composer DAW");
    updateInspector();
    updateTransport();
}
void MainComponent::updateInspector()
{
    const auto notes = roll.selectedNotes();
    selectedCount.setText(notes.empty() ? "No notes" : juce::String(static_cast<int>(notes.size())) + (notes.size() == 1 ? " note" : " notes"), juce::dontSendNotification);
    const auto valueFor = [](const NoteValue& v, size_t i)
    { return i == 0 ? static_cast<double>(v.pitch) : i == 1 ? v.start + 1 : i == 2 ? v.duration : static_cast<double>(v.velocity); };
    for (size_t i = 0; i < fields.size(); ++i)
    {
        fields[i].setEnabled(!notes.empty());
        if (notes.empty()) { fields[i].setText({}, false); continue; }
        const auto value = valueFor(notes.front().value, i);
        const bool mixed = std::any_of(notes.begin(), notes.end(), [&](const auto& note) { return valueFor(note.value, i) != value; });
        fields[i].setText(mixed ? juce::String() : juce::String(value, i == 0 || i == 3 ? 0 : 3), false);
        fields[i].setTextToShowWhenEmpty("Mixed values", palette::secondary);
    }
    duplicateButton.setEnabled(!notes.empty());
    deleteButton.setEnabled(!notes.empty());
}
void MainComponent::applyField(size_t index)
{
    const auto text = fields[index].getText().trim().toStdString();
    double value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc() || parsed.ptr != text.data() + text.size() || !std::isfinite(value)
        || ((index == 0 || index == 3) && (value != std::floor(value) || value < 0 || value > 127)))
    { showStatus("Enter a valid number and press Return.", true); return; }
    auto notes = roll.selectedNotes();
    for (auto& note : notes)
    {
        if (index == 0) note.value.pitch = static_cast<int>(value);
        else if (index == 1) note.value.start = value - 1;
        else if (index == 2) note.value.duration = value;
        else note.value.velocity = static_cast<int>(value);
    }
    if (showResult(session.editNotes(notes))) { refresh(); showStatus("Value applied to the selection."); }
}
bool MainComponent::keyPressed(const juce::KeyPress& key, juce::Component* source)
{
    if (source == &positionField || source == &tempoField)
    {
        if (key.getKeyCode() == juce::KeyPress::escapeKey) { updateTransport(); roll.focusEditor(); return true; }
        if (key.getKeyCode() != juce::KeyPress::returnKey) return false;
        if (source == &positionField)
        {
            const auto format = session.transportFormat(0);
            if (const auto beat = session.parsePosition(format, positionField.getText()))
            { if (showResult(session.seek(*beat))) { roll.focusEditor(); refresh(); } }
            else
            {
                const char* examples[] { "bar.beat.tick, such as 5.1.000", "hh:mm:ss:ff, such as 01:00:10:00",
                                         "h:mm:ss.mmm, such as 0:01:30.500", "a whole number of samples" };
                showStatus(juce::String("Enter a position as ") + examples[static_cast<int>(format)] + " and press Return.", true);
            }
            return true;
        }
        const auto text = static_cast<juce::TextEditor*>(source)->getText().trim().toStdString();
        double value = 0;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
        if (parsed.ec != std::errc() || parsed.ptr != text.data() + text.size() || !std::isfinite(value))
            showStatus("Enter a valid number and press Return.", true);
        else if (showResult(session.setTempo(value)))
        { roll.focusEditor(); refresh(); }
        return true;
    }
    // TextEditor's return callback is deferred; commit before a following Save can refresh the fields.
    for (size_t i = 0; i < fields.size(); ++i)
        if (source == &fields[i])
        {
            if (key.getKeyCode() == juce::KeyPress::returnKey) { applyField(i); return true; }
            if (key.getKeyCode() == juce::KeyPress::escapeKey) { updateInspector(); roll.focusEditor(); return true; }
        }
    return false;
}
void MainComponent::undo()
{
    const auto context = commandContext();
    const bool inAudioEditor = audioPanel.isVisible() && audioPanel.hasKeyboardFocus(true); // D77: it keeps the keys
    const auto step = session.undoDescription();
    roll.cancelGesture();
    const bool undone = session.undo();
    refresh();
    // The status row names the step, so a run of undos shows what each one took back.
    showStatus(undone ? "Undo" + juce::String::fromUTF8(" \xc2\xb7 ") + (step.isNotEmpty() ? step : juce::String("unnamed step")) : juce::String("Nothing to undo"));
    if (inAudioEditor) audioPanel.grabKeyboardFocus();
    else if (context == CommandContext::notes) roll.focusEditor();
    else if (context == CommandContext::tempo) arrangement.focusTempo();
    else arrangement.focusTimeline();
}
void MainComponent::redo()
{
    const auto context = commandContext();
    const bool inAudioEditor = audioPanel.isVisible() && audioPanel.hasKeyboardFocus(true); // D77: it keeps the keys
    const auto step = session.redoDescription();
    roll.cancelGesture();
    const bool redone = session.redo();
    refresh();
    showStatus(redone ? "Redo" + juce::String::fromUTF8(" \xc2\xb7 ") + (step.isNotEmpty() ? step : juce::String("unnamed step")) : juce::String("Nothing to redo"));
    if (inAudioEditor) audioPanel.grabKeyboardFocus();
    else if (context == CommandContext::notes) roll.focusEditor();
    else if (context == CommandContext::tempo) arrangement.focusTempo();
    else arrangement.focusTimeline();
}
bool MainComponent::keyPressed(const juce::KeyPress& key)
{
    if (session.learningTapTrigger() && key.getKeyCode() == juce::KeyPress::escapeKey)
    { session.learnTapTrigger(false); showStatus("MIDI tap learning cancelled"); return true; }
    if (commandPalette && commandPalette->isVisible())
    {
        if (commands.manager.getKeyMappings()->findCommandForKeyPress(key) == command::palette)
        { dismissCommandPalette(); return true; }
        return false;
    }
    return dispatchCommandKey(key, commandContext());
}
void MainComponent::confirmDiscard(std::function<void()> continuation)
{
    roll.cancelGesture();
    session.stop();
    session.synchronisePluginState();
    if (!session.isModified()) { continuation(); return; }
    if (awaitingDecision) return;
    awaitingDecision = true;
    juce::Component::SafePointer<MainComponent> safe(this);
    messageBox = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Save changes?")
        .withMessage("The composition has unsaved changes.").withAssociatedComponent(this)
        .withButton("Save", 1).withButton("Don't Save", 2).withButton("Cancel", 0),
        [safe, continuation = std::move(continuation)](int result)
        {
            if (!safe) return;
            safe->awaitingDecision = false;
            if (result == 1)
                safe->saveDocument(false, [continuation](bool saved) { if (saved) continuation(); });
            else if (result == 2) continuation();
        });
}
void MainComponent::requestClose(std::function<void()> continuation)
{
    confirmDiscard([this, continuation = std::move(continuation)]
    {
        session.retireRecovery();
        continuation();
    });
}
void MainComponent::newDocument()
{
    juce::Component::SafePointer<MainComponent> safe(this);
    confirmDiscard([safe]
    {
        if (safe && safe->showResult(safe->session.newComposition(false)))
        {
            safe->roll.resetProposedNoteLength();
            safe->clearTrackSearches();
            safe->refresh();
            safe->showStatus("New empty composition.");
        }
    });
}
void MainComponent::closeDocument()
{
    juce::Component::SafePointer<MainComponent> safe(this);
    confirmDiscard([safe]
    {
        if (!safe || !safe->showResult(safe->session.newComposition(false))) return;
        safe->roll.resetProposedNoteLength();
        safe->clearTrackSearches();
        safe->refresh();
        safe->showStartupChooser({});
    });
}
void MainComponent::openDocument()
{
    juce::Component::SafePointer<MainComponent> safe(this);
    chooser = std::make_unique<juce::FileChooser>("Open composition", session.file(), "*.composer", true, false, this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& chosen)
        {
            const auto file = chosen.getResult();
            if (!safe || file == juce::File()) return;
            safe->confirmDiscard([safe, file]
            {
                if (safe && safe->showResult(safe->session.open(file))) safe->documentOpened();
            });
        });
}
// D101: a search is view state of one document; a new or reopened document starts unfiltered.
void MainComponent::clearTrackSearches()
{
    arrangement.setTrackSearchText({});
    mixer.setSearchText({});
}
void MainComponent::documentOpened()
{
    if (chooserView) juce::MessageManager::callAsync([safe = juce::Component::SafePointer<MainComponent>(this)] { if (safe) safe->chooserView.reset(); });
    // F03: the document reopens with its own editor panel and selection.
    editorOpen = session.documentEditorOpen();
    editorHeight = session.documentEditorHeight();
    racksHeight = session.documentRacksHeight();
    roll.resetProposedNoteLength();
    clearTrackSearches();
    refresh();
    arrangement.restoreFitView();
    // D29: a legacy document gains the master on open; the composer is told once.
    const auto notice = session.masterCreatedForDocument()
        ? "Master track added and channels routed into it. Save to keep it." : juce::String();
    auto status = juce::StringArray();
    if (notice.isNotEmpty()) status.add(notice);
    if (session.pluginWarnings().isNotEmpty()) status.add(session.pluginWarnings());
    showStatus(status.isEmpty() ? "Composition reopened." : status.joinIntoString("\n"), !status.isEmpty());
    showQuarantineNotice();
    if (!quarantineNotice) showMissingAudioNotice(); // D05: after the quarantine notice when both apply
    // An opened document starts in its editor, with no control selected.
    focusEditor();
}
namespace
{
// D97: the launch screen over the workspace while the last session loads: its name, path and the
// plugins it will instantiate. Painted once; Tracktion's load that follows blocks the message thread.
struct StartupLoadingView final : juce::Component, private juce::Timer
{
    StartupLoadingView(const juce::File& file, juce::String heading, std::vector<ProjectSession::PluginPlace> list)
        : session(file), verb(std::move(heading)), plugins(std::move(list))
    {
        setTitle(verb + " " + (file == juce::File() ? "Untitled session" : file.getFileNameWithoutExtension()));
        setInterceptsMouseClicks(true, true); // nothing underneath takes a click while it loads
        startTimerHz(60);
    }
    // Indeterminate sweep (approved board): a 30 % highlight crosses the track every 1.6 s, eased at both
    // ends. Only the bar repaints. While one plugin instantiates on the message thread it pauses.
    static constexpr double sweepSeconds = 1.6;
    double phase() const { return std::fmod((juce::Time::getMillisecondCounterHiRes() - started) / 1000.0, sweepSeconds) / sweepSeconds; }
    void timerCallback() override { if (!barArea.isEmpty()) repaint(barArea.getSmallestIntegerContainer()); }
    const double started = juce::Time::getMillisecondCounterHiRes();
    juce::Rectangle<float> barArea;
    void paint(juce::Graphics& g) override
    {
        constexpr int width = 440, shown = 12;
        const int rows = std::min(static_cast<int>(plugins.size()), shown) + (static_cast<int>(plugins.size()) > shown ? 1 : 0);
        const int height = 18 + 26 + 18 + 14 + 18 + 18 + rows * 26 + 14 + 18;
        auto area = getLocalBounds().withSizeKeepingCentre(width, height);
        // The same damask canvas and startup panel as the chooser (UI10 startup revision).
        style::paintStartupBackdrop(g, getLocalBounds());
        style::paintStartupPanel(g, area.expanded(style::startupPanelPadX, style::startupPanelPadY));
        const auto line = [&](int h, const juce::String& text, float size, juce::Colour colour, bool bold = false)
        {
            g.setColour(colour);
            g.setFont(bold ? style::font(size).boldened() : style::font(size));
            g.drawText(text, area.removeFromTop(h), juce::Justification::centredLeft, true);
        };
        line(18, verb, 13.0f, palette::secondary);
        line(26, (session == juce::File() ? juce::String("Untitled session") : session.getFileNameWithoutExtension()), 20.0f, palette::text, true);
        line(18, session.getFullPathName(), 13.0f, palette::secondary);
        area.removeFromTop(6);
        auto bar = area.removeFromTop(4).toFloat();
        barArea = bar;
        style::paintSweepBar(g, bar, phase());
        area.removeFromTop(14);
        line(18, plugins.empty() ? juce::String("No plugins to load")
                                 : "Loading " + juce::String(plugins.size()) + (plugins.size() == 1 ? " active plugin" : " active plugins"),
             13.0f, palette::secondary);
        for (int i = 0; i < std::min(static_cast<int>(plugins.size()), shown); ++i)
        {
            auto row = area.removeFromTop(26);
            const auto& entry = plugins[(size_t) i];
            g.setFont(style::font(12.0f));
            g.setColour(palette::secondary);
            const int placeWidth = juce::roundToInt(juce::TextLayout::getStringWidth(style::font(12.0f), entry.place)) + 4;
            g.drawText(entry.place, row.removeFromRight(std::min(placeWidth, width / 2)), juce::Justification::centredRight, true);
            g.setFont(style::font(14.0f));
            g.setColour(palette::text);
            g.drawText(entry.plugin, row.withTrimmedLeft(20), juce::Justification::centredLeft, true);
        }
        if (static_cast<int>(plugins.size()) > shown)
            line(26, juce::String::fromUTF8("    … and ") + juce::String(static_cast<int>(plugins.size()) - shown) + " more", 14.0f, palette::secondary);
        area.removeFromTop(14);
        line(18, "Large sample libraries can take a while.", 13.0f, palette::secondary);
    }
    juce::File session;
    juce::String verb;
    std::vector<ProjectSession::PluginPlace> plugins;
};
}
void MainComponent::startup()
{
    recovery::clearInterruptedWork(session.recoveryDirectory());
    const auto crashed = session.interruptedStartupDocument();
    if (crashed != juce::File()) session.markStartupLoad({});
    if (!showRecoveryChooser(crashed)) continueStartup(crashed);
}
void MainComponent::continueStartup(const juce::File& interrupted)
{
    using Mode = ProjectSession::StartupMode;
    chooserView.reset();
    menuModel->menuItemsChanged();
    const auto crashed = interrupted.isAChildOf(session.recoveryDirectory()) ? juce::File() : interrupted;
    const auto mode = session.startupMode();
    const auto last = session.lastDocument();
    if (mode == Mode::reopenLast && crashed == juce::File() && projectPackage::exists(last))
    {
        openWithLoadingScreen(last, false);
        return;
    }
    showResult(session.newComposition(false));
    roll.resetProposedNoteLength();
    refresh();
    if (mode == Mode::chooser)
    {
        showStartupChooser(crashed);
        if (crashed != juce::File())
            showStatus("The app closed while loading " + crashed.getFileNameWithoutExtension() + " last time; it is not preselected.", true);
        return;
    }
    if (crashed != juce::File()) showStatus("The last session was not reopened: the app closed while loading it last time.", true);
    else if (mode == Mode::reopenLast && last != juce::File())
        showStatus("The last session is no longer at " + last.getFullPathName() + ". A new session is open.", true);
}
bool MainComponent::showRecoveryChooser(const juce::File& crashed)
{
    auto entries = recovery::available(session.recoveryDirectory());
    if (entries.empty()) return false;
    recoveryInterrupted = crashed;
    const auto later = [safe = juce::Component::SafePointer<MainComponent>(this)](int command)
    {
        juce::MessageManager::callAsync([safe, command] { if (safe) safe->commands.invoke(command); });
    };
    StartupChooser::Actions actions;
    actions.openRecovery = [later] { later(command::openRecoveryCopy); };
    actions.discardRecovery = [later] { later(command::discardRecoveryCopy); };
    actions.newSession = [later] { later(command::continueStartup); };
    chooserView = std::make_unique<StartupChooser>(std::move(entries), crashed, std::move(actions));
    updateCommandHints();
    addAndMakeVisible(*chooserView);
    chooserView->setBounds(getLocalBounds());
    chooserView->toFront(false);
    chooserView->focusInitial();
    menuModel->menuItemsChanged();
    return true;
}
void MainComponent::openRecoveryCopy()
{
    if (!chooserView || !chooserView->isRecovery() || !chooserView->canOpenSelected()) return;
    const auto checkpoint = chooserView->selectedFile();
    const auto work = session.recoveryDirectory().getChildFile("Work-" + juce::Uuid().toString());
    if (!recovery::stageOpen(checkpoint, work))
    {
        work.deleteRecursively();
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Session recovery",
                                             "Could not prepare the recovery copy for opening.", "OK", this);
        return;
    }
    openWithLoadingScreen(work, true, checkpoint);
}
void MainComponent::discardRecoveryCopy()
{
    if (!chooserView || !chooserView->isRecovery() || chooserView->hasDiscardQuestion()) return;
    const auto selected = chooserView->selectedFile();
    if (selected == juce::File()) return;
    juce::Component::SafePointer<MainComponent> safe(this);
    chooserView->confirmDiscard([safe, selected]
    {
        if (!safe) return;
        if (!recovery::retire(selected.getParentDirectory()))
        {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Session recovery",
                                                 "Could not discard the recovery copy.", "OK", safe.getComponent());
            return;
        }
        const auto crashed = safe->recoveryInterrupted;
        if (!safe->showRecoveryChooser(crashed)) safe->continueStartup(crashed);
    });
}
void MainComponent::showStartupChooser(const juce::File& crashed)
{
    juce::Component::SafePointer<MainComponent> safe(this);
    // Actions run after the click or key that asked for them, so the chooser can close itself.
    const auto later = [safe](std::function<void(MainComponent&)> run)
    { juce::MessageManager::callAsync([safe, run] { if (safe) run(*safe); }); };
    StartupChooser::Actions actions;
    actions.open = [later](const juce::File& file) { later([file](MainComponent& main) { main.openRecent(file); }); };
    actions.remove = [later](const juce::File& file) { later([file](MainComponent& main) { main.removeRecent(file); }); };
    actions.newSession = [later] { later([](MainComponent& main) { main.chooserView.reset(); main.showStatus("New empty session."); main.focusEditor(); }); };
    actions.openOther = [later] { later([](MainComponent& main) { main.openDocument(); }); };
    actions.audioSettings = [later] { later([](MainComponent& main) { main.commands.invoke(command::audioSettings); }); };
    chooserView = std::make_unique<StartupChooser>(session.recentDocuments(), crashed, std::move(actions));
    chooserView->setButtonKeys(commands.shortcut(command::audioSettings), commands.shortcut(command::openDocument),
                               commands.shortcut(command::newDocument));
    addAndMakeVisible(*chooserView);
    chooserView->setBounds(getLocalBounds());
    chooserView->toFront(false);
    chooserView->focusInitial();
}
void MainComponent::openWithLoadingScreen(const juce::File& file, bool fromChooser, const juce::File& recoveredFrom)
{
    const bool recovering = recoveredFrom != juce::File();
    const auto heading = recovering ? juce::String("Opening recovery copy")
        : fromChooser ? juce::String("Opening session") : juce::String("Opening last session");
    loadingView = std::make_unique<StartupLoadingView>(recovering ? recovery::originalFile(recoveredFrom) : file,
                                                       heading, ProjectSession::activePlugins(file));
    addAndMakeVisible(*loadingView);
    loadingView->setBounds(getLocalBounds());
    loadingView->toFront(false);
    // The screen holds keyboard focus while it shows: a closing chooser would otherwise hand its focus to
    // the first focusable control behind it (the transport's Back to start), drawn with a focus ring.
    loadingView->setWantsKeyboardFocus(true);
    loadingView->grabKeyboardFocus();
    chooserView.reset();
    menuModel->menuItemsChanged(); // the registry is suspended while the screen shows
    juce::Component::SafePointer<MainComponent> safe(this);
    // The Edit builds on Tracktion's loader thread, so the screen keeps painting its sweeping bar;
    // plugins still instantiate on the message thread one at a time, where the bar pauses.
    session.markStartupLoad(recovering ? recoveredFrom : file);
    loadHandle = session.openAsync(file, [safe, file, fromChooser, recoveredFrom](juce::Result result)
    {
        if (!safe) return;
        safe->session.markStartupLoad({});
        safe->loadingView.reset();
        safe->menuModel->menuItemsChanged();
        // Release the finished loader later: this callback may run before openAsync has returned it.
        juce::MessageManager::callAsync([safe] { if (safe && safe->loadingView == nullptr) safe->loadHandle.reset(); });
        if (result.wasOk())
        {
            safe->documentOpened();
            if (recoveredFrom != juce::File())
                safe->showStatus("Recovery copy opened. Use Save As to keep it." + safe->session.takeRecoveryNotice());
            return;
        }
        if (recoveredFrom != juce::File())
        {
            file.deleteRecursively();
            if (!safe->showRecoveryChooser(safe->recoveryInterrupted)) safe->continueStartup(safe->recoveryInterrupted);
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Session recovery",
                                                 result.getErrorMessage(), "OK", safe.getComponent());
            return;
        }
        if (!fromChooser)
        {
            safe->showResult(safe->session.newComposition(false));
            safe->roll.resetProposedNoteLength();
            safe->clearTrackSearches();
        }
        safe->refresh();
        safe->showStatus((fromChooser ? "The session could not be opened: " : "The last session could not be opened: ")
                         + result.getErrorMessage(), true);
        if (fromChooser && safe->session.file() == juce::File() && !safe->session.isModified()) safe->showStartupChooser({});
        else safe->focusEditor();
    }, recoveredFrom);
}
void MainComponent::openRecent(const juce::File& file)
{
    if (!projectPackage::exists(file)) { showStatus("Not found: " + file.getFullPathName(), true); return; }
    // From the chooser the session behind is the empty launch one; from the menu it may hold work.
    if (chooserView) { openWithLoadingScreen(file, true); return; }
    juce::Component::SafePointer<MainComponent> safe(this);
    confirmDiscard([safe, file] { if (safe) safe->openWithLoadingScreen(file, true); });
}
void MainComponent::removeRecent(const juce::File& file)
{
    if (!showResult(session.removeRecentDocument(file))) return;
    if (chooserView) chooserView->setRecents(session.recentDocuments());
    menuModel->menuItemsChanged();
    showStatus("Removed " + file.getFileNameWithoutExtension() + " from the recent sessions; the file is kept.");
}
void MainComponent::clearRecentSessions()
{
    if (session.recentDocuments().empty()) return;
    juce::Component::SafePointer<MainComponent> safe(this);
    messageBox = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Clear recent sessions?")
        .withMessage("The list of recent sessions is emptied. No file is deleted.").withAssociatedComponent(this)
        .withButton("Clear", 1).withButton("Cancel", 0),
        [safe](int result)
        {
            if (!safe || result != 1) return;
            safe->showResult(safe->session.clearRecentDocuments());
            if (safe->chooserView) safe->chooserView->setRecents({});
            safe->menuModel->menuItemsChanged();
        });
}
juce::PopupMenu MainComponent::recentMenu()
{
    juce::PopupMenu menu;
    juce::Component::SafePointer<MainComponent> safe(this);
    for (const auto& recent : session.recentDocuments())
    {
        juce::PopupMenu::Item item(recent.file.getFileNameWithoutExtension());
        item.itemID = -1; // JUCE: an action item needs no ID; recent files are data, not registry commands
        item.isEnabled = projectPackage::exists(recent.file);
        item.action = [safe, file = recent.file] { if (safe) safe->openRecent(file); };
        menu.addItem(std::move(item));
    }
    if (menu.getNumItems() == 0) menu.addItem(juce::PopupMenu::Item("No recent sessions").setID(0).setEnabled(false));
    menu.addSeparator();
    if (commands.find(command::clearRecentSessions) != nullptr)
    {
        juce::PopupMenu::Item item("Clear Menu");
        item.itemID = command::clearRecentSessions;
        item.shortcutKeyDescription = commands.shortcut(command::clearRecentSessions);
        item.isEnabled = commands.enabled(command::clearRecentSessions);
        item.commandManager = &commands.manager;
        menu.addItem(std::move(item));
    }
    return menu;
}
void MainComponent::saveDocument(bool saveAs, std::function<void(bool)> completion)
{
    roll.cancelGesture();
    // F03: the editor panel and the selected part are saved with the document.
    session.setDocumentViewState(editorOpen, editorHeight);
    session.setDocumentRacksHeight(racksHeight);
    arrangement.forgetEndedFits();
    if (!saveAs && session.file() != juce::File())
    {
        const bool saved = showResult(session.save(session.file()));
        if (saved) { refresh(); showStatus("Composition saved."); }
        if (completion) completion(saved);
        return;
    }
    juce::Component::SafePointer<MainComponent> safe(this);
    auto initial = session.file() == juce::File()
        ? juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Senza titolo.composer") : session.file();
    chooser = std::make_unique<juce::FileChooser>("Save composition", initial, "*.composer", true, false, this);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                        | juce::FileBrowserComponent::warnAboutOverwriting,
        [safe, completion](const juce::FileChooser& chosen)
        {
            auto file = chosen.getResult();
            if (!safe || file == juce::File()) { if (completion) completion(false); return; }
            const auto original = file;
            if (file.getFileExtension().isEmpty()) file = file.withFileExtension("composer");
            auto save = [safe, file, completion]
            {
                if (!safe) return;
                safe->session.setDocumentViewState(safe->editorOpen, safe->editorHeight);
                safe->session.setDocumentRacksHeight(safe->racksHeight);
                const bool saved = safe->showResult(safe->session.save(file));
                if (saved) { safe->refresh(); safe->showStatus("Composition saved."); }
                if (completion) completion(saved);
            };
            if (file != original && file.exists())
                safe->messageBox = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
                    .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Replace the document?")
                    .withMessage(file.getFileName() + " already exists.").withAssociatedComponent(safe.getComponent())
                    .withButton("Replace", 1).withButton("Cancel", 0),
                    [save, completion](int result)
                    { if (result != 0) save(); else if (completion) completion(false); });
            else save();
        });
}
void MainComponent::midiDocument(bool exporting)
{
    roll.cancelGesture();
    juce::Component::SafePointer<MainComponent> safe(this);
    auto initial = exporting ? juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Arrangement.mid") : juce::File();
    chooser = std::make_unique<juce::FileChooser>(exporting ? "Export MIDI arrangement" : "Import MIDI as a new project", initial,
                                               "*.mid;*.midi", true, false, this);
    const auto flags = juce::FileBrowserComponent::canSelectFiles | (exporting
        ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
        : juce::FileBrowserComponent::openMode);
    chooser->launchAsync(flags, [safe, exporting](const juce::FileChooser& chosen)
    {
        if (!safe) return;
        const auto original = chosen.getResult();
        if (original == juce::File()) return;
        const auto file = exporting && original.getFileExtension().isEmpty() ? original.withFileExtension("mid") : original;
        auto perform = [safe, exporting, file]
        {
            if (!safe) return;
            const auto result = exporting ? safe->session.exportMidi(file) : safe->session.importMidi(file);
            if (safe->showResult(result))
            {
                if (!exporting) { safe->roll.resetProposedNoteLength(); safe->clearTrackSearches(); }
                safe->refresh();
                safe->showStatus(exporting ? "MIDI arrangement exported." : "MIDI imported as a new project. Save it as a .composer document.");
            }
        };
        if (!exporting) safe->confirmDiscard(perform);
        else if (file != original && file.existsAsFile())
            safe->messageBox = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Replace the MIDI file?")
                .withMessage(file.getFileName() + " already exists.").withAssociatedComponent(safe.getComponent())
                .withButton("Replace", 1).withButton("Cancel", 0),
                [perform](int result) { if (result == 1) perform(); });
        else perform();
    });
}

void MainComponent::updateMonitorFx()
{
    auto& fx = session.monitorFx();
    const bool on = fx.enabled();
    monitorFxButton.setToggleState(on, juce::dontSendNotification);
    monitorBypassButton.setToggleState(on, juce::dontSendNotification);
    const auto describe = on ? "Monitor on: every output pair plays the master through its Monitor FX"
                             : "Monitor off: the master plays on its own route";
    const auto hint = [this](int id)
    {
        const auto* entry = commands.find(id);
        return entry == nullptr ? juce::String() : withShortcut(entry->name, commands.shortcut(id));
    };
    monitorFxButton.setTooltip(juce::String(describe) + " | " + hint(command::toggleMonitorFxPanel));
    monitorBypassButton.setTooltip(juce::String(describe) + " | " + hint(command::bypassMonitorFx));
    if (monitorFxVisible) monitorFxPanel.refresh();
}
}
