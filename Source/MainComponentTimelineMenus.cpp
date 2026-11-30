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
#include "MainComponentHelpers.h"

namespace composer
{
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
void MainComponent::showAutomationModeMenu(const juce::ValueTree& track, juce::Component& chip, bool direct)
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
    menu.showMenuAsync(menuAnchor::options(&chip), [safe, track, direct](int chosen)
    {
        if (safe == nullptr || chosen == 0) return;
        if (direct && chosen != command::automationModeAllRead)
        {
            const auto mode = chosen == command::automationModeTouch ? tracktion::AutomationMode::touch
                : chosen == command::automationModeLatch ? tracktion::AutomationMode::latch
                : chosen == command::automationModeWrite ? tracktion::AutomationMode::write : tracktion::AutomationMode::read;
            safe->showResult(safe->session.setAutomationMode({ track }, mode));
            safe->refresh();
        }
        else if (direct) safe->commands.invoke(chosen);
        else if (safe->arrangement.onTrackCommand) safe->arrangement.onTrackCommand(chosen, track);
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
}
