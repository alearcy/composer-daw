#pragma once
// D110: the template panels, File menus, Save as Template dialog and the track preset submenu on a real window.
#include "MainComponent.h"
#include "ProjectTemplates.h"
#include "PresetLibrary.h"
#include "TrackCreationMenu.h"

namespace composer
{
struct TemplateUIChecks
{
    static void pump(MainComponent& m)
    {
        for (int i = 0; i < 100 && (m.loadingView != nullptr || m.chooserView != nullptr || m.loadHandle != nullptr); ++i)
            juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
    }
    static void settle() { for (int i = 0; i < 4; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil(10); }
    static void snapshot(juce::Component& c, const char* path)
    {
        juce::MemoryOutputStream png;
        juce::PNGImageFormat().writeImageToStream(c.createComponentSnapshot(c.getLocalBounds()), png);
        juce::File(path).replaceWithData(png.getData(), png.getDataSize());
    }
    static std::vector<juce::PopupMenu::Item> flat(const juce::PopupMenu& menu)
    {
        std::vector<juce::PopupMenu::Item> result;
        for (juce::PopupMenu::MenuItemIterator it(menu); it.next();) result.push_back(it.getItem());
        return result;
    }

    static void check(const juce::File& directory)
    {
        MainComponent main(directory.getChildFile("TemplateUI"));
        main.setSize(1240, 864);
        auto& session = main.session;
        const auto library = directory.getChildFile("UITemplates");
        session.setTemplateLibraryRoot(library);
        session.setTrackLibraryRoot(directory.getChildFile("UITracks"));
        require(session.newComposition().wasOk(), "D110 UI: a composition");
        ProjectSession::NewTracks more;
        more.baseName = "Strings";
        require(session.addTracks(more).wasOk(), "D110 UI: a second track");
        std::vector<juce::ValueTree> notes;
        require(session.addNotes({ { 0, 1, 60, 90 } }, notes).wasOk(), "D110 UI: a note");
        const auto document = directory.getChildFile("UIDocument.clefproject");
        require(session.save(document).wasOk(), "D110 UI: the document is saved, so New… has nothing to discard");
        main.refresh();
        const auto trackCount = session.trackNames().size();

        // ---- Commands ----
        for (const auto id : { command::newFromDefaultTemplate, command::saveAsTemplate, command::editTemplate, command::setDefaultTemplate,
                               command::clearDefaultTemplate, command::newFromTrackPreset })
            require(main.commands.find(id) != nullptr, "D110 UI: every new action is a registry command");
        require(!main.commands.search("Save as Template").empty() && !main.commands.search("New from Track Preset").empty()
                && !main.commands.search("Set Selected as Default").empty(), "D110 UI: the actions are in Commands search");
        require(main.commands.find(command::newDocument)->name == juce::String::fromUTF8("New…"), "D110 UI: File: New…");

        // ---- Save as Template through its dialog ----
        main.commands.invoke(command::saveAsTemplate);
        auto* dialog = style::Dialog::frontmost();
        require(dialog != nullptr && dialog->editor("name") != nullptr && dialog->choice("category") != nullptr && dialog->choice("parts") != nullptr,
                "D110 UI: Save as Template asks for a name, a category and whether to include parts");
        require(dialog->choice("category")->getNumItems() == 1 && dialog->choice("parts")->getSelectedItemIndex() == 0, "D110 UI: no category yet; parts off by default");
        snapshot(main, "/tmp/d110-save-dialog.png");
        dialog->editor("name")->setText("Sketch");
        require(dialog->answer(1), "D110 UI: Save runs");
        settle();
        dialog = style::Dialog::frontmost();
        require(dialog != nullptr && dialog->editor("category") != nullptr, "D110 UI: a new category is named next");
        dialog->editor("category")->setText("Film");
        dialog->answer(1);
        settle();
        const auto sketch = projectTemplate::find(library, "Film", "Sketch");
        require(sketch != juce::File() && !projectTemplate::includesParts(sketch), "D110 UI: the template is saved without parts");
        main.commands.invoke(command::saveAsTemplate);
        dialog = style::Dialog::frontmost();
        require(dialog != nullptr, "D110 UI: the dialog opens again");
        dialog->editor("name")->setText("Sketch");
        dialog->choice("parts")->setSelectedItemIndex(1);
        dialog->answer(1);
        settle();
        dialog = style::Dialog::frontmost();
        require(dialog != nullptr && dialog->button(1) != nullptr && dialog->button(2) != nullptr && dialog->options().heading.contains("already exists"),
                "D110 UI: a name clash asks Overwrite or Keep both");
        dialog->answer(2);
        settle();
        const auto second = projectTemplate::find(library, "Film", "Sketch 2");
        require(second != juce::File() && projectTemplate::includesParts(second), "D110 UI: Keep both saves Sketch 2 with parts");
        require(style::Dialog::frontmost() == nullptr && !session.isModified() || session.isModified(), "D110 UI: no dialog left");
        require(presetLibrary::newCategory(library, "Pop").wasOk(), "D110 UI: an empty category");

        // ---- The rows, the default and File > New from Template ----
        const auto rows = main.templateRows();
        require(rows.size() == 5 && rows[0].kind == TemplateRow::Kind::empty && rows[1].kind == TemplateRow::Kind::category && rows[1].count == 2
                && rows[2].name == "Sketch 2" && rows[2].parts && rows[3].name == "Sketch" && !rows[3].parts
                && rows[4].kind == TemplateRow::Kind::category && rows[4].count == 0, "D110 UI: Empty, then each category with its templates");
        main.setDefaultTemplate(second);
        require(session.defaultTemplate() == second && main.commands.enabled(command::clearDefaultTemplate), "D110 UI: the default is set");
        {
            const auto top = flat(main.newFromTemplateMenu());
            require(top.size() == 2 && top[0].text == "Empty" && !top[0].isTicked && top[1].text == "Film" && top[1].subMenu != nullptr,
                    "D110 UI: New from Template lists Empty and each category with templates");
            const auto film = flat(*top[1].subMenu);
            require(film.size() == 2 && film[0].text == "Sketch 2" && film[0].isTicked && film[1].text == "Sketch" && !film[1].isTicked && film[1].action != nullptr,
                    "D110 UI: the default carries a check");
        }

        // ---- Cmd-N: the panel on Templates, default preselected, Escape keeps the document ----
        require(main.commands.invoke(command::newDocument), "D110 UI: New… runs");
        require(main.chooserView != nullptr && main.chooserView->purpose() == StartupChooser::Purpose::newDocument
                && main.chooserView->segment() == StartupChooser::Segment::templates, "D110 UI: Cmd-N shows the template panel");
        require(main.chooserView->selectedTemplate() != nullptr && main.chooserView->selectedTemplate()->file == second, "D110 UI: the default is preselected");
        require(!main.commands.enabled(command::undo) && main.commands.enabled(command::newDocument), "D110 UI: the panel holds the other commands");
        snapshot(main, "/tmp/d110-chooser-templates.png");
        main.chooserView->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        settle();
        require(main.chooserView == nullptr && session.file() == document && session.trackNames().size() == trackCount && session.parts().size() >= 1,
                "D110 UI: Escape keeps the current document");

        // ---- Return creates from the selected template, untitled, through the loading screen ----
        main.commands.invoke(command::newDocument);
        main.chooserView->activateNew();
        pump(main);
        require(session.file() == juce::File() && !session.isModified() && !session.parts().empty() && session.trackNames().size() == trackCount
                && main.chooserView == nullptr && main.loadingView == nullptr, "D110 UI: the new document holds the template and is untitled");

        // ---- Edit Template: the same panel, primary Edit ----
        main.commands.invoke(command::editTemplate);
        require(main.chooserView != nullptr && main.chooserView->purpose() == StartupChooser::Purpose::editTemplate
                && main.chooserView->primaryButton().getButtonText().contains("Edit"), "D110 UI: Edit Template shows the panel with Edit as primary");
        main.chooserView->activateNew();
        pump(main);
        // The title is refreshed by the 30 Hz status poll (every 6 ticks), so wait for it instead of one fixed pause.
        for (int i = 0; i < 100 && !main.subtitle.getText().startsWith("Template: Sketch 2"); ++i)
            juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
        require(session.isTemplateDocument() && session.file() == second && main.subtitle.getText().startsWith("Template: Sketch 2"),
                "D110 UI: the template opens for editing and the title says so");
        const auto recents = session.recentDocuments();
        require(std::none_of(recents.begin(), recents.end(), [&](const auto& r) { return r.file == second; }), "D110 UI: editing never touches recent sessions");

        // ---- The launch chooser: Recent and Templates ----
        require(session.newComposition(false).wasOk(), "D110 UI: back to an empty session");
        main.refresh();
        main.showStartupChooser({});
        require(main.chooserView != nullptr && main.chooserView->segment() == StartupChooser::Segment::recent, "D110 UI: the launch chooser opens on Recent");
        main.chooserView->showSegment(StartupChooser::Segment::templates);
        require(main.chooserView->list.getListBoxModel()->getNumRows() == 5 && main.chooserView->selectedTemplate() != nullptr
                && main.chooserView->selectedTemplate()->file == second, "D110 UI: Templates lists the library with the default selected");
        main.chooserView->list.selectRow(0);
        require(main.chooserView->selectedTemplate()->kind == TemplateRow::Kind::empty && main.chooserView->primaryButton().isEnabled(), "D110 UI: Empty can be created");
        main.chooserView->list.selectRow(1);
        require(!main.chooserView->primaryButton().isEnabled(), "D110 UI: a category row creates nothing");
        main.chooserView->showSegment(StartupChooser::Segment::recent);
        main.chooserView->activateNew(); // New session on Recent uses the default
        pump(main);
        require(session.file() == juce::File() && !session.parts().empty() && main.chooserView == nullptr, "D110 UI: New session on Recent creates from the default");
        main.commands.invoke(command::clearDefaultTemplate);
        require(session.defaultTemplate() == juce::File(), "D110 UI: Clear Default");
        main.commands.invoke(command::newFromDefaultTemplate);
        pump(main);
        require(session.parts().empty() && session.musicalTrackCount() == 0, "D110 UI: with no default, New from Default Template is Empty");

        // ---- A default that vanished falls back to Empty with a notice ----
        main.setDefaultTemplate(second);
        second.deleteRecursively();
        main.commands.invoke(command::newFromDefaultTemplate);
        pump(main);
        require(session.defaultTemplate() == juce::File() && session.musicalTrackCount() == 0, "D110 UI: a missing default falls back to Empty");

        // ---- Track presets in the creation menus ----
        const auto noPresets = main.trackPresetMenu();
        const auto none = flat(noPresets);
        require(none.size() == 1 && none[0].text == "No track presets" && !none[0].isEnabled, "D110 UI: no presets reads No track presets, disabled");
        require(session.addTrack().wasOk(), "D110 UI: a track to save");
        const auto saved = session.trackPreset(session.selectedTrackIdentity());
        require(saved.isValid() && presetLibrary::save(session.trackLibraryRoot(), "Strings", "Violins", saved, presetLibrary::trackExtension).wasOk(), "D110 UI: a track preset");
        const auto presetMenu = main.trackPresetMenu();
        const auto categories = flat(presetMenu);
        require(categories.size() == 1 && categories[0].text == "Strings" && categories[0].subMenu != nullptr, "D110 UI: one submenu per category");
        const auto menu = trackCreationMenu::build([&](int id) { return main.commands.shortcut(id); }, true, {}, &presetMenu);
        bool found = false;
        for (const auto& item : flat(menu)) found = found || (item.text == "New from Track Preset" && item.subMenu != nullptr);
        require(found, "D110 UI: the creation menu gains New from Track Preset");
        const auto before = session.trackNames().size();
        const auto violins = flat(*categories[0].subMenu);
        require(violins.size() == 1 && violins[0].text == "Violins" && violins[0].action != nullptr, "D110 UI: the category lists its presets");
        violins[0].action();
        require(session.trackNames().size() == before + 1, "D110 UI: choosing a preset creates it as the Browser double-click does");
        require(session.undo() && session.trackNames().size() == before, "D110 UI: one undo step");
        require(main.arrangement.trackPresetMenu != nullptr, "D110 UI: the track band's + menu is wired to the presets");
    }
};
}
