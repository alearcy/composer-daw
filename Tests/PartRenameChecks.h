#pragma once

namespace composer
{
struct PartRenameFixture
{
    explicit PartRenameFixture(const juce::File& directory) : session(directory), arrangement(session)
    {
        arrangement.setSize(1000, 260);
        arrangement.onChanged = [this] { arrangement.refresh(); };
    }
    juce::TextEditor* editor() const
    {
        juce::Viewport* viewport = nullptr;
        for (auto* child : arrangement.getChildren())
            if (auto* v = dynamic_cast<juce::Viewport*>(child)) viewport = v;
        if (viewport == nullptr) return nullptr;
        auto* timeline = viewport->getViewedComponent();
        for (auto* child : timeline->getChildren())
            if (auto* e = dynamic_cast<juce::TextEditor*>(child); e && e->getTitle() == "Part name") return e;
        return nullptr;
    }
    juce::Viewport* viewport() const
    {
        for (auto* child : arrangement.getChildren())
            if (auto* v = dynamic_cast<juce::Viewport*>(child)) return v;
        return nullptr;
    }
    ProjectSession session;
    Arrangement arrangement;
};

inline bool pressPartEditor(juce::TextEditor* editor, int code, int modifiers = 0)
{
    return static_cast<juce::Component*>(editor)->keyPressed(juce::KeyPress(code, modifiers, 0));
}
inline bool menuHas(const juce::PopupMenu& menu, int itemID, juce::String* label = nullptr, juce::String* hint = nullptr)
{
    for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
    {
        const auto& item = it.getItem();
        if (item.itemID != itemID) continue;
        if (label != nullptr) *label = item.text;
        if (hint != nullptr) *hint = item.shortcutKeyDescription;
        return true;
    }
    return false;
}
inline PartInfo partInfo(const ProjectSession& session, const juce::ValueTree& identity)
{
    for (const auto& part : session.parts())
        if (part.identity == identity) return part;
    return {};
}
struct PartRenameChecks
{
    static void checkCommand(const juce::File& directory);
};
}

inline void checkPartRenaming(const juce::File& directory)
{
    PartRenameFixture fixture(directory.getChildFile("InlinePartRename"));
    auto& session = fixture.session;
    auto& arrangement = fixture.arrangement;
    require(session.addTrack().wasOk(), "Create part rename track");
    arrangement.refresh();
    require(session.addPart(1, 20).wasOk(), "Create second part");
    arrangement.refresh();
    auto* editor = fixture.editor();
    require(editor != nullptr && !editor->isVisible(), "Inline part editor exists hidden");
    const auto parts = session.parts();
    require(parts.size() == 2, "Part rename fixture");
    const auto first = parts[0].identity, second = parts[1].identity;
    const auto firstName = parts[0].name, secondName = parts[1].name;
    const auto tracksBefore = session.trackNames();

    session.selectPart(first);
    arrangement.refresh();
    const auto menu = ArrangementChecks::menu(arrangement, second);
    juce::String renameLabel, renameHint;
    require(menuHas(menu, 6, &renameLabel, &renameHint) && renameLabel == "Rename Part...",
        "Part menu offers Rename Part");
    require(renameHint == juce::KeyPress(juce::KeyPress::F2Key, juce::ModifierKeys::shiftModifier, 0)
                             .getTextDescriptionWithIcons(), "Rename hint matches its key");
    int legacy = 0;
    for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
    {
        const int id = it.getItem().itemID;
        if (id == 1 || id == 2 || id == 3 || id == 4 || id == 5) ++legacy;
    }
    require(legacy == 5, "Existing part actions remain");
    const auto emptyMenu = ArrangementChecks::menu(arrangement, {});
    require(!menuHas(emptyMenu, 6) && !menuHas(emptyMenu, 1) && menuHas(emptyMenu, 5), "Empty space offers no rename");

    ArrangementChecks::act(arrangement, 6, second);
    require(editor->isVisible() && editor->getText() == secondName,
        "Menu rename targets the clicked part, not the selection and prefills its name");
    require(session.selectedPart() == first, "Opening the menu action does not move the selection");
    editor->setText("  Strings  ", false);
    require(pressPartEditor(editor, juce::KeyPress::returnKey) && session.partName(second) == "Strings"
        && session.partName(first) == firstName && !editor->isVisible(), "Enter trims and commits the clicked part");
    require(session.trackNames() == tracksBefore, "Renaming a part never renames its track");
    require(session.undo() && session.partName(second) == secondName && session.partName(first) == firstName,
        "One undo restores the previous part name");
    require(session.redo() && session.partName(second) == "Strings", "Redo restores the part name");

    ArrangementChecks::act(arrangement, 6, second);
    editor->setText("discard", false);
    require(pressPartEditor(editor, juce::KeyPress::escapeKey) && !editor->isVisible()
        && session.partName(second) == "Strings", "Escape cancels without mutating");

    ArrangementChecks::act(arrangement, 6, second);
    editor->setText("   ", false);
    require(pressPartEditor(editor, juce::KeyPress::returnKey) && editor->isVisible()
        && session.partName(second) == "Strings" && editor->getDescription().contains("non-blank"),
        "Blank input keeps editing with accessible feedback and no mutation");
    static_cast<juce::Component*>(editor)->focusLost(juce::Component::focusChangedDirectly);
    require(editor->isVisible() && session.partName(second) == "Strings", "Blank outside click does not mutate or close");
    editor->setText("  Legato  ", false);
    static_cast<juce::Component*>(editor)->focusLost(juce::Component::focusChangedDirectly);
    require(!editor->isVisible() && session.partName(second) == "Legato", "Outside focus commits the trimmed name");
    require(session.undo() && session.partName(second) == "Strings", "Rejected blank input left no history entry");
    require(session.redo(), "Restore renamed part");

    const auto before = partInfo(session, second);
    const auto notesBefore = session.notes(second).size();
    const auto lengthBefore = session.lengthInBeats();
    ArrangementChecks::act(arrangement, 6, second);
    editor->setText("Long expressive divisi passage for sixteen first violins", false);
    require(pressPartEditor(editor, juce::KeyPress::returnKey), "Long name commits");
    const auto after = partInfo(session, second);
    require(after.name == "Long expressive divisi passage for sixteen first violins"
        && after.track == before.track && after.start == before.start && after.length == before.length
        && session.notes(second).size() == notesBefore && session.lengthInBeats() == lengthBefore,
        "Renaming keeps identity, placement, length, notes and the selected part's content");
    require(session.partName(first) == firstName && session.selectedPart() == first,
        "Renaming isolates the other part and the selection");
    session.undo();

    session.selectPart(second);
    arrangement.refresh();
    arrangement.performCommand(command::renamePart);
    require(editor->isVisible() && editor->getText() == session.partName(second), "Command prefills the selected part");
    require(pressPartEditor(editor, juce::KeyPress::escapeKey), "Command cancel");

    for (int height : trackHeight::presets)
    {
        require(session.setTrackHeight(session.trackIdentity(1), height).wasOk(), "Part rename height fixture");
        arrangement.refresh();
        session.selectPart(second);
        arrangement.performCommand(command::renamePart);
        const int rowTop = 24 + locator::bandHeight + session.tempoTrackHeight() + style::trackBandHeight + session.trackHeight(session.trackIdentity(0)); // ruler, D42 tempo row
        require(editor->isVisible() && editor->getHeight() >= 14 && editor->getY() == rowTop + 1
            && editor->getBottom() <= rowTop + height, "Editor fits every track-height preset");
        pressPartEditor(editor, juce::KeyPress::escapeKey);
    }
    require(session.setTrackHeight(session.trackIdentity(1), trackHeight::normal).wasOk(), "Restore part height");
    arrangement.refresh();

    require(session.addPart(0, 200).wasOk(), "Create a far-right part");
    arrangement.refresh();
    auto farPart = juce::ValueTree();
    for (const auto& part : session.parts()) if (part.track == 0 && part.start >= 200) farPart = part.identity;
    require(farPart.isValid(), "Far part identity");
    auto* viewport = fixture.viewport();
    viewport->setViewPosition(0, 0);
    ArrangementChecks::act(arrangement, 6, farPart);
    require(editor->isVisible() && editor->getX() >= viewport->getViewPositionX() + arrangement.trackColumnWidth()
        && editor->getRight() <= viewport->getViewPositionX() + viewport->getMaximumVisibleWidth(),
        "Opening a scrolled-out part scrolls its label into view beside the fixed column");
    pressPartEditor(editor, juce::KeyPress::escapeKey);

    const auto persistedName = session.partName(second);
    require(persistedName == "Legato", "Fixture ends on the committed name");
    const auto file = directory.getChildFile("InlinePartRename.composer");
    require(session.save(file).wasOk() && session.open(file).wasOk(), "Save renamed parts");
    bool persisted = false;
    for (const auto& part : session.parts()) if (part.name == persistedName) persisted = true;
    require(persisted, "Part names survive save and reopen");

    auto reopenedSecond = juce::ValueTree();
    for (const auto& part : session.parts()) if (part.name == persistedName) reopenedSecond = part.identity;
    ArrangementChecks::act(arrangement, 6, reopenedSecond);
    require(editor->isVisible() && pressPartEditor(editor, juce::KeyPress::escapeKey), "Reopened part renames");
    require(session.deletePart(reopenedSecond).wasOk(), "Delete target during inline editing");
    arrangement.refresh();
    require(!editor->isVisible(), "Removed part closes the editor safely");
    ArrangementChecks::act(arrangement, 6, reopenedSecond);
    require(!editor->isVisible(), "Stale identity cannot redirect a part rename");

    session.selectPart(first);
    arrangement.refresh();
    arrangement.performCommand(command::renamePart);
    require(editor->isVisible(), "Editor reusable after deletion");
    const auto image = arrangement.createComponentSnapshot(arrangement.getLocalBounds());
    juce::MemoryOutputStream output;
    require(juce::PNGImageFormat().writeImageToStream(image, output)
        && juce::File("/tmp/d23-part-rename.png").replaceWithData(output.getData(), output.getDataSize()),
        "Render part renaming");
    pressPartEditor(editor, juce::KeyPress::escapeKey);
}

inline void composer::PartRenameChecks::checkCommand(const juce::File& directory)
{
    MainComponent main(directory.getChildFile("PartRenameCommand"));
    main.setSize(1040, 740);
    const auto selected = main.session.selectedPart();
    require(selected.isValid(), "Command fixture part");
    require(main.commands.find(command::renamePart) != nullptr, "Rename Part is registered");
    const auto results = main.commands.search("Rename selected part");
    require(std::find(results.begin(), results.end(), command::renamePart) != results.end(),
        "Rename Part appears in Commands search");
    require(main.commands.shortcut(command::renamePart).isNotEmpty(), "Rename Part has a default keystroke");

    juce::Viewport* viewport = nullptr;
    for (auto* child : main.arrangement.getChildren())
        if (auto* v = dynamic_cast<juce::Viewport*>(child)) viewport = v;
    require(viewport != nullptr, "Command fixture viewport");
    auto* timeline = viewport->getViewedComponent();
    juce::TextEditor* editor = nullptr;
    for (auto* child : timeline->getChildren())
        if (auto* e = dynamic_cast<juce::TextEditor*>(child); e && e->getTitle() == "Part name") editor = e;
    require(editor != nullptr && !editor->isVisible(), "Command fixture editor");

    main.session.selectPart(selected);
    main.refresh();
    const auto menu = ArrangementChecks::menu(main.arrangement, selected);
    juce::String hint;
    require(menuHas(menu, 6, nullptr, &hint) && hint == main.commands.shortcut(command::renamePart),
        "Part menu hint uses the live command binding");
    const auto binding = juce::KeyPress(juce::KeyPress::F7Key);
    auto& mappings = *main.commands.manager.getKeyMappings();
    mappings.clearAllKeyPresses(command::renamePart);
    mappings.addKeyPress(command::renamePart, binding);
    require(main.commands.shortcut(command::renamePart) == binding.getTextDescriptionWithIcons(),
        "Rename Part accepts a user-assigned keystroke");
    require(!timeline->keyPressed(juce::KeyPress(juce::KeyPress::F2Key, juce::ModifierKeys::shiftModifier, 0)),
        "Remapped Rename Part no longer answers its old key");
    require(timeline->keyPressed(binding) && editor->isVisible()
        && editor->getText() == main.session.partName(selected), "Remapped key renames the selected part");
    require(pressPartEditor(editor, juce::KeyPress::escapeKey), "Remapped key cancel");
    mappings.dispatchPendingMessages();

    mappings.resetToDefaultMapping(command::renamePart);
    require(main.commands.enabled(command::renamePart), "Rename Part enabled with a valid part");
    for (const auto& part : main.session.parts()) main.session.deletePart(part.identity);
    main.refresh();
    require(!main.session.selectedPart().isValid(), "Command fixture has no part left");
    require(!main.commands.enabled(command::renamePart) && !main.commands.invoke(command::renamePart),
        "Rename Part is disabled without a valid part");
    require(!editor->isVisible(), "Disabled command opens nothing");
}

inline void checkPartRenameCommand(const juce::File& directory) { composer::PartRenameChecks::checkCommand(directory); }
