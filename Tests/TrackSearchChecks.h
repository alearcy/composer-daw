#pragma once

// D101: the track band's search filters the arrangement rows and, separately, the mixer bank.
static void checkTrackSearch(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("TrackSearch"));
    require(session.renameTrack(session.trackIdentity(0), "Violins 1").wasOk(), "Search fixture: first track");
    for (const auto* name : { "Violins 2", "Violas", "Horns", "Viola solo" })
    {
        require(session.addTrack().wasOk(), "Search fixture: add track");
        require(session.renameTrack(session.selectedTrackIdentity(), name).wasOk(), "Search fixture: name track");
    }
    require(session.addFxTrack().wasOk(), "Search fixture: FX return");
    const auto byName = [&](const juce::String& name)
    {
        for (int i = 0; i < session.trackNames().size(); ++i)
            if (session.trackName(session.trackIdentity(i)) == name) return session.trackIdentity(i);
        return juce::ValueTree();
    };
    require(session.createFolder("Strings", { byName("Violins 1"), byName("Violins 2"), byName("Violas"), byName("Viola solo") }).wasOk(),
            "Search fixture: Strings folder");
    const auto strings = session.trackFolder(byName("Violins 1"));
    session.setFolderCollapsed(strings, true);
    require(session.setTracksHidden({ byName("Viola solo") }, true).wasOk(), "Search fixture: hide Viola solo");

    Arrangement arrangement(session);
    arrangement.setSize(1000, 600);
    arrangement.refresh();
    const auto shownNames = [&]
    {
        juce::StringArray names;
        for (const auto& row : arrangement.rowInfo())
            if (row.isFolder) names.add("[" + session.folder(row.folder).name + "]");
            else if (row.track >= 0) names.add(session.trackName(session.trackIdentity(row.track)));
        return names;
    };
    const auto before = shownNames();
    require(!before.contains("Violins 1") && !before.contains("Viola solo") && before.contains("[Strings]") && before.contains("Horns"),
            "Unfiltered rows keep the folder collapsed and the hidden track out");
    const bool undoBefore = session.canUndo();

    arrangement.setTrackSearchText("vio");
    auto filtered = shownNames();
    require(filtered.contains("[Strings]") && filtered.contains("Violins 1") && filtered.contains("Violins 2")
        && filtered.contains("Violas") && filtered.contains("Viola solo") && !filtered.contains("Horns"),
            "A search keeps the matches, their folder open and a hidden match");
    require(filtered.contains("FX 1") && filtered.contains("Master"), "The bottom block is never filtered");
    require(session.folderCollapsed(strings) && session.trackHidden(byName("Viola solo")),
            "A search changes neither the saved collapse nor the visibility");
    require(session.canUndo() == undoBefore, "A search adds no undo step");

    arrangement.setTrackSearchText("  VIOLA ");
    filtered = shownNames();
    require(filtered.contains("Violas") && filtered.contains("Viola solo") && !filtered.contains("Violins 1"),
            "Matching is a trimmed, case-insensitive substring");

    arrangement.setTrackSearchText("celli");
    filtered = shownNames();
    require(!filtered.contains("[Strings]") && !filtered.contains("Horns") && filtered.contains("Master"),
            "No match leaves only the bottom block");

    arrangement.setTrackSearchText({});
    require(shownNames() == before, "Clearing the search restores the previous rows exactly");

    // The mixer's search is its own: the arrangement's stays empty, and the dock is never filtered.
    const auto names = [&](const std::vector<juce::ValueTree>& channels)
    {
        juce::StringArray result;
        for (const auto& channel : channels) if (channel.isValid()) result.add(session.trackName(channel));
        return result;
    };
    const auto layout = session.mixerLayout(trackFilter::normalised("Vio"));
    std::vector<juce::ValueTree> bank;
    for (const auto& column : layout.bank) bank.push_back(column.track);
    require(names(bank) == juce::StringArray({ "Violins 1", "Violins 2", "Violas", "Viola solo" }),
            "The mixer search keeps the matches in bank order, the hidden one included");
    require(names(layout.dock) == names(session.mixerLayout().dock), "The mixer dock is never filtered");

    Mixer mixer(session);
    mixer.setSize(1200, 700);
    mixer.refresh();
    mixer.setSearchText("horn");
    require(names(mixer.bankChannels()) == juce::StringArray({ "Horns" }) && arrangement.trackSearchText().isEmpty(),
            "Each surface filters only itself");
    mixer.setSearchText({});
    require(names(mixer.bankChannels()).contains("Horns") && !names(mixer.bankChannels()).contains("Viola solo"),
            "Clearing the mixer search restores its bank");
    // D101 fix: a click on the mixer focuses the mixer, never hands the focus to its search field.
    require(mixer.getWantsKeyboardFocus(), "The mixer takes the focus a click gives it");

    // The clear control is a glyph inside the field (no button child): a press on it empties the field.
    composer::style::SearchField field;
    field.setSize(200, 22);
    require(field.clearArea().isEmpty(), "An empty field shows no clear glyph");
    field.setSearchText("vio");
    const auto glyph = field.clearArea();
    require(!glyph.isEmpty() && glyph.getRight() == field.getWidth() && field.getNumChildComponents() == 1,
            "The clear glyph sits at the right edge, painted, with no child button");
    const auto at = glyph.getCentre().toFloat();
    field.mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at,
        juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 1.0f, 0, 0, 0, 0, &field, &field,
        juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false));
    require(field.getText().isEmpty(), "A press on the clear glyph empties the field");
}
