// MainComponent: painting and layout of the window.
#include "MainComponentHelpers.h"

namespace composer
{
void MainComponent::layoutStrips(int x, int y, int height)
{
    inspectorViewport.setBounds(x, y, style::metrics::inspectorWidth, height);
    const int width = style::metrics::inspectorWidth - inspectorViewport.getScrollBarThickness();
    const int column = (width - ChannelStrip::columnGapWidth) / 2;
    auto left = strip.naturalSections(), right = secondStrip.naturalSections();
    for (size_t i = 2; i < left.size(); ++i) left[i] = right[i] = std::max(left[i], right[i]);
    right[0] = right[1] = 0;
    strip.setSize(width, strip.getHeight());
    secondStrip.setSize(column, secondStrip.getHeight());
    const int columns = height * 2 / 3; // D109: the two columns take two thirds of the drawer
    strip.alignSections(left, columns);
    secondStrip.alignSections(right, columns);
    const int header = strip.headerHeight();
    // Fill a taller panel: the columns sit on its bottom edge.
    const int content = std::max({ strip.preferredHeight(), secondStrip.preferredHeight() + header, height });
    strip.setSize(width, content);
    secondStrip.setBounds(column + ChannelStrip::columnGapWidth, header, column, content - header);
}
void MainComponent::setInspectorVisible(bool visible)
{
    inspectorVisible = visible;
    refresh();
    if (visible) strip.grabKeyboardFocus();
    else arrangement.focusTimeline();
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
    for (const auto* left : { static_cast<const juce::Component*>(&editorButton), static_cast<const juce::Component*>(&mixerButton),
                              static_cast<const juce::Component*>(&assistantButton) })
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
    // The glyphs and MONITOR FX at the right end; the counters stop before them.
    const int rightGroup = transportBounds.getRight() - 8 - 112 - 6
   #if JUCE_MAC
        - style::metrics::toolTarget - 6
   #endif
        ;
    // At the minimum width the format word gives up what the bars counter needs.
    transport(positionFormatButton, juce::jlimit(44, 64, rightGroup - x - 6 - 112));
    transport(positionField, 112);
    // D65: the time counter yields to the transport glyphs when the right-hand group would overlap it.
    secondaryPosition.setVisible(x + 112 <= rightGroup);
    if (secondaryPosition.isVisible()) transport(secondaryPosition, 112);
    else secondaryPosition.setBounds({});
    // UI11: the device format follows the time counter, compact when the full form does not fit, and
    // yields before it.
    const int formatWidth = !secondaryPosition.isVisible() ? 0
                          : x + style::FormatDisplay::wideWidth <= rightGroup ? style::FormatDisplay::wideWidth
                          : x + style::FormatDisplay::compactWidth <= rightGroup ? style::FormatDisplay::compactWidth : 0;
    formatDisplay.setVisible(formatWidth > 0);
    if (formatWidth > 0) transport(formatDisplay, formatWidth);
    else formatDisplay.setBounds({});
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
    const int lowerRight = getWidth() - 18 - (playlistVisible || monitorFxVisible || browserVisible ? dockWidth + 12
        : assistantVisible ? AssistantPanel::width + 12 : 0);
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
    const int drawerHeight = getHeight() - contentTop - 44;
    const int seqX = lowerLeft;
    const int sequenceHeight = visible ? panelTop - contentTop : drawerHeight;
    inspectorViewport.setVisible(inspectorVisible);
    if (inspectorVisible) layoutStrips(18, contentTop, drawerHeight);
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
    // D89: the Assistant shares the right dock; opening any other drawer closes it.
    if (playlistVisible || monitorFxVisible || browserVisible) assistantVisible = false;
    assistantPanel.setVisible(assistantVisible);
    assistantPanel.setBounds(getWidth() - 18 - AssistantPanel::width, contentTop, AssistantPanel::width, drawerHeight);
    assistantButton.setToggleState(assistantVisible, juce::dontSendNotification);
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
    // ASSISTANT | BROWSER read like the centred tabs: text-sized targets, the same gap and tick.
    const auto dockWidthOf = [](const juce::Button& b)
    { return juce::roundToInt(juce::GlyphArrangement::getStringWidth(style::font(style::metrics::body), b.getButtonText())) + 20; };
    browserButton.setBounds(getWidth() - 18 - dockWidthOf(browserButton), getHeight() - 34, dockWidthOf(browserButton), 26);
    browserButton.setToggleState(browserVisible, juce::dontSendNotification);
    assistantButton.setBounds(browserButton.getX() - 11 - dockWidthOf(assistantButton), getHeight() - 34, dockWidthOf(assistantButton), 26);
    mcpIndicator.setBounds(assistantButton.getX() - 56, getHeight() - 33, 52, 24);
    const int statusEnd = mcpIndicator.isVisible() ? mcpIndicator.getX() : assistantButton.getX();
    status.setBounds(racksButton.getRight() + 12, getHeight() - 33, statusEnd - racksButton.getRight() - 24, 24);
    if (assistantQuestion) assistantQuestion->setBounds(getLocalBounds());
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
}
