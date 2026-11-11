#include "ChannelStrip.h"
#include "MenuAnchor.h"
#include <cmath>

namespace composer
{
namespace
{
constexpr int gutter = 10, headingHeight = 16, columnGap = 6;
constexpr int faderMinimumHeight = 208;
constexpr int knobSize = 44, knobColumn = 46, iconSize = 22, placementColumn = 40, powerColumn = 26;
// Send rows match the insert rows, so their level knob stays modest.
constexpr int sendRowHeight = 26, sendKnobColumn = 28, sendValueColumn = 40, valueColumn = 44, placementColumnSend = 22;

style::ChannelRole paintRole(ProjectSession::TrackRole role)
{
    if (role == ProjectSession::TrackRole::fx) return style::ChannelRole::fxReturn;
    // A bus (and so a bus folder) keeps a neutral strip like a track; its colour only tints the name box.
    return style::ChannelRole::track;
}

using channelText::dbText;
using channelText::panText;
using channelText::widthText;

// Destination and mute state only: the row carries its own level knob and placement control.
juce::String sendName(const ProjectSession::SendInfo& send)
{
    const auto destination = send.resolved ? send.destination : "Unresolved bus " + juce::String(send.bus + 1);
    return destination + (send.enabled ? juce::String() : " (muted)");
}

juce::String sendSignature(const ProjectSession::SendInfo& send)
{
    return send.resolved ? send.destination : "?" + juce::String(send.bus);
}

float meterFraction(double db) { return ProjectSession::MeterBallistics::fraction(db); }

const std::optional<ProjectSession::SendInfo> findSend(const std::vector<ProjectSession::SendInfo>& sends, int bus)
{
    for (const auto& send : sends)
        if (send.bus == bus) return send;
    return {};
}
}

//==============================================================================
ChannelStrip::PowerButton::PowerButton(const juce::String& accessibleName) : juce::Button(accessibleName)
{
    setTitle(accessibleName);
    setTooltip(accessibleName);
    setDescription(accessibleName);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
}

void ChannelStrip::PowerButton::paintButton(juce::Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds().toFloat();
    if (over || down)
    {
        g.setColour(palette::field.withAlpha(down ? 0.9f : 0.6f));
        g.fillRoundedRectangle(area.reduced(1.0f), 3);
    }
    // Accent on accent would vanish: inside a lit control the on glyph takes the text colour.
    if (onAccentFill && getToggleState() && isEnabled()) strokeGlyph(g, area, palette::text);
    else paintGlyph(g, area, getToggleState(), isEnabled(), over);
}

void ChannelStrip::PowerButton::paintGlyph(juce::Graphics& g, juce::Rectangle<float> area, bool enabled, bool active, bool over)
{
    const auto colour = !active ? palette::disabled
                      : enabled ? (over ? palette::accent.brighter(0.25f) : palette::accent)
                                : palette::secondary;
    strokeGlyph(g, area, colour);
}

void ChannelStrip::PowerButton::strokeGlyph(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour)
{
    // A small button (the mixer's 16 px) keeps a readable ring: the inset shrinks with the size.
    const auto side = juce::jmin(area.getWidth(), area.getHeight());
    const auto radius = side * 0.5f - juce::jmin(7.0f, side * 0.22f);
    const auto centre = area.getCentre();
    g.setColour(colour);
    // Power glyph: an arc with a gap at the top plus the vertical bar through it.
    // JUCE measures a centred arc from "12 o'clock" clockwise, so the gap sits at the top.
    const auto gap = 0.5f;
    juce::Path arc;
    arc.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, gap,
                      juce::MathConstants<float>::twoPi - gap, true);
    g.strokePath(arc, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // The bar runs from above the ring through the gap and stops at the centre, like the ⏻ mark.
    g.drawLine(centre.x, centre.y - radius - juce::jmin(3.5f, radius * 0.6f), centre.x, centre.y + radius * 0.2f, 1.5f);
}

ChannelStrip::TapButton::TapButton(const juce::String& accessibleName) : juce::Button(accessibleName)
{
    setTitle(accessibleName);
    setWantsKeyboardFocus(false);
    setMouseClickGrabsKeyboardFocus(false);
    setPreFader(false);
}

void ChannelStrip::TapButton::setPreFader(bool pre)
{
    setToggleState(pre, juce::dontSendNotification);
    setTooltip(pre ? "Pre-fader send: click for post-fader" : "Post-fader send: click for pre-fader");
    setDescription(getTooltip());
}

void ChannelStrip::TapButton::paintButton(juce::Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds().toFloat();
    if (over || down)
    {
        g.setColour(palette::field.withAlpha(down ? 0.9f : 0.6f));
        g.fillRoundedRectangle(area.reduced(1.0f), 3);
    }
    // Pre is the exception, so it lights; post (the default) stays quiet.
    const auto side = juce::jmin(16.0f, juce::jmin(area.getWidth(), area.getHeight()) - 2.0f);
    style::drawIcon(g, getToggleState() ? style::Icon::sendPre : style::Icon::sendPost, area.withSizeKeepingCentre(side, side),
                    !isEnabled() ? palette::disabled : getToggleState() ? palette::accent : palette::secondary);
}

float ChannelStrip::faderFraction(juce::Slider& fader, float meterFraction)
{
    // MeterBallistics fractions are linear over -60..+6 dB; silence stays at the bottom.
    return meterFraction <= 0.0f ? 0.0f : faderFractionForDb(fader, meterFraction * 66.0 - 60.0);
}

//==============================================================================
void ChannelStrip::SlotButton::mouseUp(const juce::MouseEvent& e)
{
    // Left click is the everyday action; the option menu lives on the right button only.
    if (e.mods.isPopupMenu())
    {
        if (onMenu) onMenu();
        return;
    }
    juce::TextButton::mouseUp(e);
}

ChannelStrip::WidthKnob::WidthKnob() : juce::Slider(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRange(ProjectSession::minimumWidth, ProjectSession::maximumWidth, 0.01);
    setDoubleClickReturnValue(true, 1.0);
    setTitle("Stereo width");
    setDescription("Mid/side width for the selected channel: 0% mono, 100% unchanged stereo. "
                   "Double-click resets to 100%. Drag is one undo step.");
    setTooltip(getDescription());
}

void ChannelStrip::WidthKnob::paint(juce::Graphics& g)
{
    // Off screen (snapshots, tests) there are no frames to glide on, so the face shows the value itself.
    const auto face = isShowing() ? shown : static_cast<float>(getValue());
    style::paintWidthKnob(g, getLocalBounds().toFloat(), face, isEnabled(), isMouseOverOrDragging(), hasKeyboardFocus(true));
}

void ChannelStrip::WidthKnob::easeTowardValue()
{
    // The fan glides to a new value (reset, another track, undo) instead of jumping.
    const auto target = static_cast<float>(getValue());
    if (shown == target) return;
    shown = std::abs(target - shown) < 0.004f ? target : shown + (target - shown) * 0.35f;
    repaint();
}

void ChannelStrip::showAutomationMenu(const juce::String& key, juce::Component& anchor)
{
    if (!target.isValid() || key.isEmpty()) return;
    automationMenu::show(session, target, key, anchor, [this] { notifyChanged(); },
                         [this](const juce::Result& r) { if (onResult) onResult(r); }, commandShortcut);
}

//==============================================================================
ChannelStrip::ChannelStrip(ProjectSession& s) : session(s)
{
    setTitle("Channel strip");
    setDescription("Complete channel strip for the selected channel: input, trim, plugin, insert effects, "
                   "sends, output, pan, fader, level meter, mute and solo.");
    setWantsKeyboardFocus(false);
    nameLabel.setFont(style::font(style::metrics::heading));
    // A long channel name truncates with an ellipsis instead of shrinking the type.
    nameLabel.setMinimumHorizontalScale(1.0f);
    emptyLabel.setFont(style::font(style::metrics::body));
    emptyLabel.setColour(juce::Label::textColourId, palette::secondary);
    emptyLabel.setJustificationType(juce::Justification::centredTop);
    emptyLabel.setText("No channel selected\n\nSelect a channel in the arrangement to inspect its strip.\n"
                       "Use Actions > Toggle channel strip inspector to hide or show it.",
                       juce::dontSendNotification);
    for (auto* label : { &trimValue, &panValue, &widthValue, &faderValue })
    {
        label->setJustificationType(juce::Justification::centred);
        label->setFont(style::font(style::metrics::small));
        label->setColour(juce::Label::textColourId, palette::secondary);
    }
    nameLabel.setTitle("Channel name");
    emptyLabel.setTitle("Channel strip empty state");
    trimValue.setTitle("Input trim value");
    panValue.setTitle("Pan value");
    widthValue.setTitle("Stereo width value");
    faderValue.setTitle("Fader value");

    // Trim and pan are knobs so the linear fader owns the only long throw on the strip.
    trimKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    trimKnob.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    trimKnob.setRange(ProjectSession::trimMinimumDb, ProjectSession::trimMaximumDb, 0.1);
    trimKnob.setDoubleClickReturnValue(true, 0.0);
    trimKnob.setTitle("Input trim");
    trimKnob.setDescription("Audio gain stage before the instrument and the insert effects, -24 to +24 dB. "
                            "Double-click resets to 0 dB. Drag is one undo step.");
    trimKnob.onDragStart = [this] { if (target.isValid()) session.beginChannelGesture("Input trim"); };
    trimKnob.onDragEnd = [this] { session.endChannelGesture(); notifyChanged(); };
    trimKnob.onValueChange = [this] { applyTrim(); };

    panKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    panKnob.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    panKnob.setRange(-1.0, 1.0, 0.01);
    panKnob.setDoubleClickReturnValue(true, 0.0);
    panKnob.setTitle("Pan");
    panKnob.setDescription("Tracktion pan for the selected channel. Double-click centres. Drag is one undo step.");
    panKnob.onDragStart = [this] { if (target.isValid()) session.beginChannelGesture("Channel pan"); };
    panKnob.onDragEnd = [this] { session.endChannelGesture(); notifyChanged(); };
    panKnob.onValueChange = [this] { applyPan(); };

    // Pan and width are the two halves of the stereo image: L/R and mid/side.
    widthKnob.onDragStart = [this] { if (target.isValid()) session.beginChannelGesture("Stereo width"); };
    widthKnob.onDragEnd = [this] { session.endChannelGesture(); notifyChanged(); };
    widthKnob.onValueChange = [this] { applyWidth(); };

    faderSlider.setSliderStyle(juce::Slider::LinearVertical);
    faderSlider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    // Tracktion's volume tops out at +6 dB, so the fader's range is the engine's.
    faderSlider.setRange(ProjectSession::faderMinimumDb, ProjectSession::faderMaximumDb, 0.1);
    faderSlider.setSkewFactorFromMidPoint(-18.0);
    faderSlider.setDoubleClickReturnValue(true, 0.0);
    faderSlider.setTitle("Fader");
    faderSlider.setDescription("Tracktion channel fader in dB with a long throw; the level meter is post-fader "
                               "and carries the dB scale. Double-click resets to 0 dB. Drag is one undo step.");
    faderSlider.onDragStart = [this] { if (target.isValid()) session.beginChannelGesture("Channel fader"); };
    faderSlider.onDragEnd = [this] { session.endChannelGesture(); notifyChanged(); };
    faderSlider.onValueChange = [this] { applyFader(); };
    panKnob.onAutomationMenu = [this] { showAutomationMenu("channel/pan", panKnob); };
    widthKnob.onAutomationMenu = [this] { showAutomationMenu("channel/width", widthKnob); };
    faderSlider.onAutomationMenu = [this] { showAutomationMenu("channel/volume", faderSlider); };

    muteButton.setTitle("Mute");
    muteButton.setDescription("Mute the selected channel.");
    muteButton.onClick = [this]
    {
        if (!target.isValid()) return;
        if (onResult) onResult(session.setTrackState({ target }, false, muteButton.getToggleState()));
        notifyChanged();
    };
    soloButton.setTitle("Solo");
    soloButton.setDescription("Solo the selected channel; solo is additive.");
    soloButton.onClick = [this]
    {
        if (!target.isValid()) return;
        if (onResult) onResult(session.setTrackState({ target }, true, soloButton.getToggleState()));
        notifyChanged();
    };
    outputButton.setTitle("Output destination");
    outputButton.onClick = [this] { if (onOutputMenu) onOutputMenu(); };
    menuAnchor::mark(outputButton, "output");
    // D29: the master's mono listen is a strip control as well as an Actions command.
    monoButton.setTitle("Mono listening");
    monoButton.setDescription("Listen to the master in mono. The fold is applied after the master fader "
                              "and the meter shows the folded signal. Saved with the document and undoable.");
    monoButton.setTooltip(monoButton.getDescription());
    monoButton.setClickingTogglesState(false);
    monoButton.onClick = [this]
    {
        if (!target.isValid()) return;
        if (onResult) onResult(session.setMasterMono(!session.masterMono()));
        notifyChanged();
    };

    // Record and monitor are the same affordances as the arrangement header, icons included.
    armButton.setTitle("Arm");
    armButton.setDescription("Arm this channel as the recording target; the track header shows the same state.");
    armButton.setClickingTogglesState(false);
    armButton.onClick = [this]
    {
        if (!target.isValid() || session.isRecording()) return;
        if (onResult) onResult(session.toggleRecordArm(target));
        notifyChanged();
    };
    monitorButton.setTitle("Monitor");
    monitorButton.setDescription("Monitor the selected MIDI input on this channel; the track header shows the same state.");
    monitorButton.setClickingTogglesState(false);
    monitorButton.onClick = [this]
    {
        if (!target.isValid() || session.isRecording()) return;
        session.setMonitoring(!session.monitoring(target), target);
        notifyChanged();
    };

    for (auto* component : std::initializer_list<juce::Component*> {
            &nameLabel, &emptyLabel, &trimKnob, &panKnob, &widthKnob, &faderSlider,
            &trimValue, &panValue, &widthValue, &faderValue, &muteButton, &soloButton, &monoButton, &outputButton,
            &armButton, &monitorButton, &timeOffset, &chainLatency, &pdcWait, &modeChip })
    {
        addAndMakeVisible(component);
        makePointerOnly(*component);
    }

    timeOffset.setSliderStyle(juce::Slider::IncDecButtons);
    timeOffset.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 132, 24);
    timeOffset.setRange(-1000, 1000, 0.01);
    timeOffset.setTextValueSuffix(" ms");
    timeOffset.setTitle("Track time offset");
    timeOffset.setTooltip("Negative plays earlier, positive later. Musical positions stay fixed. Double-click or Option-click resets to zero.");
    timeOffset.setDoubleClickReturnValue(true, 0, juce::ModifierKeys::altModifier);
    makePointerOnly(timeOffset);
    for (auto* child : timeOffset.getChildren())
    {
        child->setTitle("Track time offset " + child->getName());
        makePointerOnly(*child);
    }
    timeOffset.onValueChange = [this]
    {
        if (!target.isValid()) return;
        const auto result = session.setTrackTimeOffsetMs(target, timeOffset.getValue());
        if (onResult) onResult(result);
        if (result.failed()) timeOffset.setValue(session.trackTimeOffsetMs(target), juce::dontSendNotification);
        notifyChanged();
    };
    for (auto* component : std::initializer_list<juce::Component*> {&timeOffset, &chainLatency, &pdcWait})
    {
        addAndMakeVisible(component);
        makePointerOnly(*component);
    }
    chainLatency.setTitle("Plugin chain latency"); pdcWait.setTitle("Maximum PDC balancing wait");
    for (auto* label : {&chainLatency, &pdcWait}) label->setFont(style::font(style::metrics::small));
    rebuild();
    startTimerHz(25);
}

ChannelStrip::~ChannelStrip() { stopTimer(); }

void ChannelStrip::makePointerOnly(juce::Component& component)
{
    component.setWantsKeyboardFocus(false);
    component.setMouseClickGrabsKeyboardFocus(false);
}

void ChannelStrip::paint(juce::Graphics& g)
{
    const auto role = target.isValid() ? session.role(target) : ProjectSession::TrackRole::hybrid;
    // The surface stays neutral; a track colour never washes it.
    style::paintChannelBackground(g, getLocalBounds(), paintRole(role), juce::Colours::transparentBlack, false);
    g.setFont(style::font(style::metrics::small));
    for (const auto& [title, y] : headingRows)
    {
        // Letterspaced caption only: section titles carry no disabled divider rule.
        g.setColour(palette::secondary);
        g.drawText(title.toUpperCase(), gutter, y, getWidth() - gutter * 2, headingHeight - 4,
                   juce::Justification::centredLeft, true);
    }
    if (empty) return;
    if (!meterArea.isEmpty())
    {
        g.setColour(palette::divider);
        g.drawRect(meterArea.expanded(1, 1), 1);
        const auto barWidth = (meterArea.getWidth() - 4) / 2;
        const auto onFader = [this](float fraction) { return faderFraction(faderSlider, fraction); };
        style::paintLevelMeter(g, meterArea.withWidth(barWidth).toFloat(),
                               style::LevelMeterState { onFader(ballistics.peakL), onFader(ballistics.holdL), clipTicks > 0 });
        style::paintLevelMeter(g, meterArea.withTrimmedLeft(barWidth + 4).withWidth(barWidth).toFloat(),
                               style::LevelMeterState { onFader(ballistics.peakR), onFader(ballistics.holdR), clipTicks > 0 });
        g.setColour(palette::secondary);
        g.setFont(style::font(style::metrics::small));
        g.drawText("L", meterArea.withWidth(barWidth).withY(meterArea.getBottom() + 2).withHeight(14),
                   juce::Justification::centred);
        g.drawText("R", meterArea.withTrimmedLeft(barWidth + 4).withWidth(barWidth)
                        .withY(meterArea.getBottom() + 2).withHeight(14), juce::Justification::centred);
        paintMeterScale(g, meterArea, false, [this](double db) { return faderFractionForDb(faderSlider, db); });
    }
}

// dB ticks turn the meter into a readable instrument instead of a decorated bar.
void ChannelStrip::paintMeterScale(juce::Graphics& g, juce::Rectangle<int> meter, bool labelsLeft,
                                   const std::function<float(double)>& fractionFor)
{
    // 0 dB first, so a short meter always keeps the unity label.
    static constexpr double ticks[] { 0.0, 6.0, -6.0, -12.0, -24.0, -36.0, -48.0 };
    g.setFont(style::font(style::metrics::small));
    std::vector<int> labels;
    for (const auto db : ticks)
    {
        const auto fraction = static_cast<double>(fractionFor ? fractionFor(db) : meterFraction(db));
        const auto y = meter.getY() + juce::roundToInt((1.0 - fraction) * static_cast<double>(meter.getHeight()));
        const int tick = db == 0.0 ? 6 : 4;
        g.setColour(db == 0.0 ? palette::secondary : palette::divider);
        g.fillRect(labelsLeft ? meter.getX() - 2 - tick : meter.getRight() + 4, y, tick, 1);
        // A short meter keeps every tick but only the labels that do not collide.
        if (std::any_of(labels.begin(), labels.end(), [y](int other) { return std::abs(y - other) < 12; })) continue;
        labels.push_back(y);
        g.setColour(palette::secondary);
        if (labelsLeft)
            g.drawText(juce::String(static_cast<int>(db)), meter.getX() - 40, y - 6, 30, 12, juce::Justification::centredRight, false);
        else
            g.drawText(juce::String(static_cast<int>(db)), meter.getRight() + 12, y - 6, 30, 12,
                       juce::Justification::centredLeft, false);
    }
}

void ChannelStrip::resized()
{
    layoutContent();
}

void ChannelStrip::showEmptyState(bool shouldBeEmpty)
{
    empty = shouldBeEmpty;
    for (auto* component : std::initializer_list<juce::Component*> {
            &nameLabel, &trimKnob, &panKnob, &widthKnob, &faderSlider,
            &trimValue, &panValue, &widthValue, &faderValue, &muteButton, &soloButton, &monoButton, &outputButton,
            &armButton, &monitorButton, &timeOffset, &chainLatency, &pdcWait, &modeChip })
        component->setVisible(!empty);
    emptyLabel.setVisible(empty);
}

juce::TextButton& ChannelStrip::addButton(const juce::String& text, const juce::String& description,
                                          std::function<void()> action)
{
    auto button = std::make_unique<juce::TextButton>(text);
    auto& row = *button;
    row.setTitle(text);
    row.setDescription(description);
    row.setTooltip(description);
    row.onClick = std::move(action);
    makePointerOnly(row);
    addAndMakeVisible(row);
    owned.push_back(std::move(button));
    return row;
}

void ChannelStrip::pushPluginLatency(int slot)
{
    auto label = std::make_unique<juce::Label>();
    const auto seconds = session.pluginLatencySeconds(target, slot);
    const auto rate = session.trackLatency(target).sampleRate;
    label->setTitle(slot < 0 ? "Instrument declared latency" : "Insert declared latency " + juce::String(slot + 1));
    label->setText("Latency: " + (rate > 0 ? juce::String(juce::roundToInt(seconds * rate)) + " smp / " : juce::String())
        + juce::String(seconds * 1000, 2) + " ms", juce::dontSendNotification);
    label->setFont(style::font(style::metrics::small));
    label->setColour(juce::Label::textColourId, palette::secondary);
    label->setTooltip("Plugin-declared processing delay, not CPU usage. Only you decide whether to bypass it.");
    addAndMakeVisible(*label);
    makePointerOnly(*label);
    pushControl(*label, 18, 4);
    owned.push_back(std::move(label));
}

void ChannelStrip::styleSlot(juce::TextButton& button, bool active, bool muted)
{
    const auto fill = active ? palette::content : palette::field;
    button.setColour(juce::TextButton::buttonColourId, fill);
    button.setColour(juce::TextButton::textColourOffId,
                     muted ? palette::disabled : active ? foregroundOn(fill) : palette::text);
}

automationMenu::WithMenu<juce::Slider>& ChannelStrip::addKnob(const juce::String& name, const juce::String& description, double minimum,
                                    double maximum, double value, std::function<void(double)> action)
{
    auto knob = std::make_unique<automationMenu::WithMenu<juce::Slider>>(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
    auto& row = *knob;
    row.setTitle(name);
    row.setDescription(description);
    row.setTooltip(description);
    row.setRange(minimum, maximum, 0.1);
    row.setValue(value, juce::dontSendNotification);
    row.setDoubleClickReturnValue(true, juce::jlimit(minimum, maximum, 0.0));
    row.onDragStart = [this, live = &row] { if (target.isValid()) session.beginChannelGesture(live->getTitle()); };
    row.onDragEnd = [this] { session.endChannelGesture(); notifyChanged(); };
    row.onValueChange = [callback = std::move(action), live = &row] { if (callback) callback(live->getValue()); };
    makePointerOnly(row);
    addAndMakeVisible(row);
    owned.push_back(std::move(knob));
    return row;
}

void ChannelStrip::pushHeading(const juce::String& title)
{
    Block block;
    block.kind = BlockKind::heading;
    block.heading = title;
    block.gapAfter = 0;
    blocks.push_back(std::move(block));
}

void ChannelStrip::pushControl(juce::Component& component, int height, int gapAfter)
{
    pushRow({ { &component, 0 } }, height, gapAfter);
}

void ChannelStrip::pushRow(std::initializer_list<Column> columns, int height, int gapAfter, bool centred)
{
    Block block;
    size_t index = 0;
    for (const auto& column : columns)
    {
        if (column.component == nullptr || index >= block.columns.size()) continue;
        addAndMakeVisible(*column.component);
        block.columns[index++] = column;
    }
    block.height = height;
    block.gapAfter = gapAfter;
    block.centred = centred;
    blocks.push_back(std::move(block));
}

void ChannelStrip::layoutContent()
{
    headingRows.clear();
    const int width = juce::jmax(60, getWidth() - gutter * 2);
    // Natural height uses the minimum fader; spare height in a taller panel goes to the fader,
    // so the long throw is never wasted and the strip only scrolls when it really is too short.
    int naturalHeight = 6;
    for (const auto& block : blocks)
        naturalHeight += block.kind == BlockKind::heading ? headingHeight
                        : block.kind == BlockKind::fader ? faderMinimumHeight + 20 + block.gapAfter
                        : block.height + block.gapAfter;
    const int stretch = juce::jmax(0, getHeight() - 8 - naturalHeight);

    int y = 6;
    for (const auto& block : blocks)
    {
        if (block.kind == BlockKind::heading)
        {
            headingRows.emplace_back(block.heading, y);
            y += headingHeight;
            continue;
        }
        if (block.kind == BlockKind::fader)
        {
            const int faderWidth = 52, meterWidth = 52;
            const int height = faderMinimumHeight + stretch;
            const auto& fader = block.columns[0];
            const auto& value = block.columns[1];
            if (fader.component != nullptr) fader.component->setBounds(gutter, y, faderWidth, height);
            if (value.component != nullptr) value.component->setBounds(gutter, y + height + 2, faderWidth, 16);
            // The meter spans exactly the fader's travel (inside the cap's inset), so one scale reads both.
            const int inset = getLookAndFeel().getSliderThumbRadius(faderSlider);
            meterArea = { gutter + faderWidth + 14, y + inset, meterWidth, juce::jmax(0, height - inset * 2) };
            y += height + 20 + block.gapAfter;
            continue;
        }
        int fixed = 0, fills = 0, present = 0;
        for (const auto& column : block.columns)
        {
            if (column.component == nullptr) continue;
            ++present;
            if (column.width > 0) fixed += column.width; else ++fills;
        }
        const int remaining = juce::jmax(0, width - fixed - columnGap * juce::jmax(0, present - 1));
        const int share = fills > 0 ? remaining / fills : 0;
        int x = gutter;
        if (block.centred) x += remaining / 2;
        for (const auto& column : block.columns)
        {
            if (column.component == nullptr) continue;
            const int columnWidth = column.width > 0 ? column.width : share;
            column.component->setBounds(x, y, columnWidth, block.height);
            x += columnWidth + columnGap;
        }
        y += block.height + block.gapAfter;
    }
    contentHeight = naturalHeight + 8;
    emptyLabel.setBounds(gutter, 24, juce::jmax(60, getWidth() - gutter * 2), 200);
}

void ChannelStrip::rebuild()
{
    if (gestureActive()) return;
    owned.clear();
    blocks.clear();
    headingRows.clear();
    target = session.selectedTrackIdentity();
    renderedSignature = modelSignature();
    renderedName = target.isValid() ? session.trackName(target) : juce::String();
    showEmptyState(!target.isValid());
    if (!target.isValid())
    {
        const int previousHeight = contentHeight;
        layoutContent();
        repaint();
        if (contentHeight != previousHeight && onLayoutChanged) onLayoutChanged();
        return;
    }

    const auto role = session.role(target);
    const bool hybrid = trackRole::acceptsClips(role);
    // D29: the master ends the mix. The summed channels arrive already trimmed and panned, so the
    // master has no input section, no input trim and no stereo-width stage; it keeps ordinary pan.
    const bool master = role == ProjectSession::TrackRole::master;
    const bool recording = session.recordingOn(target);
    const bool armed = session.armedTrackIdentity() == target;

    // ---- Identity: name and, for hybrid channels, the record/monitor pair on one line -------
    nameLabel.setText(renderedName, juce::dontSendNotification);
    nameLabel.setTooltip(renderedName);
    if (hybrid)
    {
        armButton.setVisible(true);
        monitorButton.setVisible(true);
        armButton.setCapturing(recording);
        armButton.setToggleState(armed || recording, juce::dontSendNotification);
        armButton.setEnabled(!session.isRecording());
        armButton.repaint();
        monitorButton.setToggleState(session.monitoring(target) || recording, juce::dontSendNotification);
        monitorButton.setEnabled(!session.isRecording());
        pushRow({ { &nameLabel, 0 }, { &armButton, iconSize }, { &monitorButton, iconSize } }, 24, 4);
    }
    else
    {
        armButton.setVisible(false);
        monitorButton.setVisible(false);
        pushControl(nameLabel, 24, 4);
    }

    // ---- Input: a master sums channels instead of taking an input ------------------------
    if (!master)
    {
        pushHeading("Input");
        if (hybrid)
        {
            juce::String midiName = "None";
            const auto inputID = session.midiInputID(target);
            if (inputID.isNotEmpty())
            {
                midiName = "Unavailable";
                for (const auto& device : session.midiInputs())
                    if (device.identifier == inputID) midiName = device.name;
            }
            auto& midi = addButton("MIDI: " + midiName, "Choose the MIDI input for this channel", [this] { if (onInputMenu) onInputMenu(); });
            auto& audio = addButton("Audio: " + session.audioInputName(target),
                                    "Choose the physical audio input for this channel", [this] { if (onInputMenu) onInputMenu(); });
            menuAnchor::mark(midi, "input");
            menuAnchor::mark(audio, "input");
            pushRow({ { &midi, 0 }, { &audio, 0 } }, 24, 4);
            // D66, the board: the track's record mode under the input; Global shows the global word.
            const auto own = session.trackRecordMode(target);
            const auto mode = own.value_or(session.recordMode());
            auto& record = addButton((own ? takes::name(mode) : "Global (" + takes::name(mode) + ")") + juce::String::fromUTF8(" \xe2\x96\xbe"),
                                     "Record mode of this track: Global follows the transport's", {});
            record.onClick = [this, &record] { if (onRecordModeMenu) onRecordModeMenu(target, record); };
            record.setTitle("Record mode: " + record.getButtonText());
            record.setColour(juce::TextButton::textColourOffId, !own ? palette::secondary : mode == takes::Mode::replace ? palette::danger
                                                                : mode == takes::Mode::newTake ? palette::accent : palette::secondary);
            auto label = std::make_unique<juce::Label>();
            label->setText("Record", juce::dontSendNotification);
            label->setTitle("Record");
            label->setFont(style::font(style::metrics::small));
            label->setColour(juce::Label::textColourId, palette::secondary);
            makePointerOnly(*label);
            addAndMakeVisible(*label);
            auto* recordCaption = label.get();
            owned.push_back(std::move(label));
            pushRow({ { recordCaption, 70 }, { &record, 0 } }, 24, own && *own != session.recordMode() ? 2 : 4);
            if (own && *own != session.recordMode())
            {
                auto note = std::make_unique<juce::Label>();
                note->setText("Overrides global " + takes::name(session.recordMode()), juce::dontSendNotification);
                note->setTitle(note->getText());
                note->setFont(style::font(10.0f));
                note->setColour(juce::Label::textColourId, palette::secondary);
                makePointerOnly(*note);
                addAndMakeVisible(*note);
                auto& shown = *note;
                owned.push_back(std::move(note));
                pushControl(shown, 14, 4);
            }
        }
        else
        {
            auto& source = addButton(role == ProjectSession::TrackRole::fx ? "Receives aux sends"
                                                                          : "Receives track outputs",
                                     "Routing channels hold no clips, MIDI input or instrument", [] {});
            source.setEnabled(false);
            pushControl(source, 24, 4);
        }
    }

    // ---- Trim: a lone channel stage, knob centred with its value underneath --------------
    // The trim is an input stage, so the master never shows one.
    if (!master)
    {
        pushHeading("Trim");
        trimKnob.setValue(session.inputTrimDb(target), juce::dontSendNotification);
        trimValue.setText(dbText(session.inputTrimDb(target)), juce::dontSendNotification);
        {
            auto first = std::make_unique<juce::Component>(), last = std::make_unique<juce::Component>();
            auto& leading = *first;
            auto& trailing = *last;
            makePointerOnly(leading);
            makePointerOnly(trailing);
            addAndMakeVisible(leading);
            addAndMakeVisible(trailing);
            owned.push_back(std::move(first));
            owned.push_back(std::move(last));
            pushRow({ { &leading, 0 }, { &trimKnob, knobColumn }, { &trailing, 0 } }, knobSize, 0);
            // The spacers only reserve width; they are not controls and carry no accessible name.
            leading.setVisible(false);
            trailing.setVisible(false);
        }
        trimValue.setJustificationType(juce::Justification::centred);
        pushControl(trimValue, 14, 6);
    }
    else
    {
        trimKnob.setVisible(false);
        trimValue.setVisible(false);
    }

    // ---- Inserts: FX 1 is the instrument slot when a virtual instrument is loaded ----------
    pushHeading("Inserts");
    if (hybrid)
    {
        const auto instrumentName = session.instrumentName(target);
        auto instrumentSlot = std::make_unique<SlotButton>(
            "FX 1: " + (instrumentName == "None" ? juce::String("Choose instrument...") : instrumentName));
        auto& instrument = *instrumentSlot;
        instrument.setTitle(instrument.getButtonText());
        const bool loaded = instrumentName != "None";
        instrument.setDescription(loaded ? "Open the instrument editor. Right-click to load, replace or remove it"
                                         : "Choose the instrument for FX 1");
        instrument.setTooltip(instrument.getDescription());
        instrument.onMenu = [this] { if (onInstrumentMenu) onInstrumentMenu(); };
        instrument.onClick = [this, loaded]
        {
            if (onEffectOpen && loaded) onEffectOpen(-1);
            else if (onInstrumentMenu) onInstrumentMenu();
        };
        makePointerOnly(instrument);
        menuAnchor::mark(instrument, "instrument");
        addAndMakeVisible(instrument);
        owned.push_back(std::move(instrumentSlot));
        // FX 1 is an insert, so it carries the same power glyph as every other slot.
        const bool bypassed = session.instrumentBypassed(target);
        styleSlot(instrument, loaded && !bypassed, bypassed);
        auto power = std::make_unique<PowerButton>("FX 1 instrument power");
        auto& toggle = *power;
        toggle.setToggleState(loaded && !bypassed, juce::dontSendNotification);
        toggle.setEnabled(loaded);
        toggle.onClick = [this]
        {
            const juce::ScopedValueSetter<bool> guard(inControlCallback, true);
            if (onInstrumentBypass) onInstrumentBypass();
            triggerAsyncUpdate();
        };
        addAndMakeVisible(toggle);
        owned.push_back(std::move(power));
        pushRow({ { &instrument, 0 }, { &toggle, powerColumn } }, 26, 0);
        if (loaded) pushPluginLatency(-1);
    }
    const auto effectNames = session.effectNames(target);
    const int firstEffectSlot = hybrid ? 2 : 1;
    for (int i = 0; i < effectNames.size(); ++i)
    {
        const int slot = i;
        const bool bypassed = session.effectBypassed(slot, target);
        auto openButton = std::make_unique<SlotButton>("FX " + juce::String(firstEffectSlot + i) + ": " + effectNames[i]);
        auto& open = *openButton;
        open.setTitle(open.getButtonText());
        open.setDescription("Open this insert's editor. Right-click for bypass, order, insert and remove");
        open.setTooltip(open.getDescription());
        open.onMenu = [this, slot] { if (onEffectMenu) onEffectMenu(slot); };
        open.onClick = [this, slot] { if (onEffectOpen) onEffectOpen(slot); };
        makePointerOnly(open);
        menuAnchor::mark(open, "effect:" + juce::String(slot));
        addAndMakeVisible(open);
        owned.push_back(std::move(openButton));
        styleSlot(open, !bypassed, bypassed);
        auto power = std::make_unique<PowerButton>("Insert " + juce::String(firstEffectSlot + i) + " power");
        auto& toggle = *power;
        toggle.setToggleState(!bypassed, juce::dontSendNotification);
        toggle.onClick = [this, slot]
        {
            const juce::ScopedValueSetter<bool> guard(inControlCallback, true);
            if (onEffectBypass) onEffectBypass(slot);
            triggerAsyncUpdate();
        };
        addAndMakeVisible(toggle);
        owned.push_back(std::move(power));
        pushRow({ { &open, 0 }, { &toggle, powerColumn } }, 26, 0);
        pushPluginLatency(slot);
    }
    auto& addEffect = addButton("Add audio effect...", "Load a VST3 or Audio Unit effect after the instrument",
                                [this] { if (onEffectMenu) onEffectMenu(-1); });
    menuAnchor::mark(addEffect, "effect:-1");
    pushControl(addEffect, 24, 6);

    // The master sums every channel and ends the signal path, so it has no sends at all.
    if (role != ProjectSession::TrackRole::master)
    {
        // ---- Sends: one row per FX or bus track, created and adjusted in a single step -------------
        pushHeading("Sends");
        if (trackRole::acceptsSends(role))
        {
            const auto buses = session.fxBuses();
            const auto open = session.sendDestinations(target);
            const auto existing = session.sends(target);
            for (const auto& bus : buses)
            {
                const int aux = bus.bus;
                const auto send = findSend(existing, aux);
                // D93: no "Send to" row for itself or a destination that would close a feedback loop.
                if (!send && std::none_of(open.begin(), open.end(), [aux](const auto& b) { return b.bus == aux; })) continue;
                if (!send)
                {
                    // Choosing a destination creates the slot immediately: no second trip to a menu.
                    auto& create = addButton("Send to " + bus.name,
                                             "Create this send at 0 dB post-fader and show its level knob",
                                             [this, aux]
                                             {
                                                 if (onResult) onResult(session.setSend(target, aux, true, 0.0, false));
                                                 notifyChanged();
                                             });
                    pushRow({ { &create, 0 } }, sendRowHeight, 4);
                    continue;
                }
                auto& name = addButton(bus.name, "Open this send's menu: mute, level, placement or remove",
                                       [this] { if (onSendsMenu) onSendsMenu(); });
                styleSlot(name, send->enabled, !send->enabled);
                menuAnchor::mark(name, "sends");
                auto& level = addKnob("Send level to " + bus.name, "Send level in dB into this FX or bus track",
                                      -60.0, 24.0, send->levelDb,
                                      [this, aux](double value)
                                      {
                                          const auto current = findSend(session.sends(target), aux);
                                          if (!current) return;
                                          if (onResult) onResult(session.setSend(target, aux, current->enabled, value, current->preFader));
                                      });
                level.onAutomationMenu = [this, aux, knob = &level]
                { showAutomationMenu(session.sendAutomationKey(target, aux), *knob); };
                auto placement = std::make_unique<TapButton>("Send to " + bus.name + " placement");
                auto& choose = *placement;
                choose.setPreFader(send->preFader);
                choose.onClick = [this, aux]
                {
                    const auto current = findSend(session.sends(target), aux);
                    if (!current) return;
                    if (onResult) onResult(session.setSend(target, aux, current->enabled, current->levelDb, !current->preFader));
                    notifyChanged();
                };
                addAndMakeVisible(choose);
                owned.push_back(std::move(placement));
                auto value = std::make_unique<juce::Label>();
                auto& readout = *value;
                readout.setTitle("Send level to " + bus.name + " in dB");
                readout.setFont(style::font(style::metrics::small));
                readout.setColour(juce::Label::textColourId, palette::secondary);
                readout.setJustificationType(juce::Justification::centredRight);
                readout.setText(dbText(send->levelDb, -60.0), juce::dontSendNotification);
                makePointerOnly(readout);
                addAndMakeVisible(readout);
                owned.push_back(std::move(value));
                // The knob keeps its own dB readout in step while it is dragged.
                level.onValueChange = [this, aux, readout = &readout, knob = &level]
                {
                    readout->setText(dbText(knob->getValue(), -60.0), juce::dontSendNotification);
                    const auto current = findSend(session.sends(target), aux);
                    if (!current) return;
                    if (onResult) onResult(session.setSend(target, aux, current->enabled, knob->getValue(), current->preFader));
                };
                // A send can be bypassed like an insert, so it ends in the same power glyph.
                auto power = std::make_unique<PowerButton>("Send to " + bus.name + " power");
                auto& toggle = *power;
                toggle.setToggleState(send->enabled, juce::dontSendNotification);
                toggle.onClick = [this, aux]
                {
                    const auto current = findSend(session.sends(target), aux);
                    if (!current) return;
                    if (onResult) onResult(session.setSend(target, aux, !current->enabled, current->levelDb, current->preFader));
                    notifyChanged();
                };
                addAndMakeVisible(toggle);
                owned.push_back(std::move(power));
                // Order matches the rest of the strip: placement, slot, level knob, dB readout, power.
                pushRow({ { &choose, placementColumnSend }, { &name, 0 }, { &level, sendKnobColumn },
                          { &readout, sendValueColumn }, { &toggle, powerColumn } }, sendRowHeight, 4);
            }
            for (const auto& send : existing)
                if (!send.resolved)
                {
                    auto& name = addButton("Unresolved bus " + juce::String(send.bus + 1),
                                           "This send points at a missing FX return", [this] { if (onSendsMenu) onSendsMenu(); });
                    styleSlot(name, false, true);
                    menuAnchor::mark(name, "sends");
                    pushRow({ { &name, 0 } }, sendRowHeight, 4);
                }
            // Choosing the effect is the whole setup: return, insert and send in one step.
            auto& newSend = addButton("New FX send...",
                                      "Create an FX return, load the chosen effect on it and send into it at 0 dB",
                                      [this] { if (onNewSend) onNewSend(); else if (onSendsMenu) onSendsMenu(); });
            menuAnchor::mark(newSend, "newSend");
            pushControl(newSend, 24, 4);
        }
        else
        {
            auto& row = addButton("FX returns feed from sends only", "An FX return cannot send into another return", [] {});
            row.setEnabled(false);
            pushControl(row, 24, 4);
        }
    }

    // D62, the board: under the sends, the mode chip and the lanes with a curve.
    {
        const auto caption = [this](const juce::String& text)
        {
            auto label = std::make_unique<juce::Label>();
            label->setText(text, juce::dontSendNotification);
            label->setTitle(text);
            label->setFont(style::font(style::metrics::small));
            label->setColour(juce::Label::textColourId, palette::secondary);
            makePointerOnly(*label);
            addAndMakeVisible(*label);
            auto& shown = *label;
            owned.push_back(std::move(label));
            return &shown;
        };
        modeChip.onClick = [this] { if (onAutomationModeMenu) onAutomationModeMenu(target, modeChip); };
        syncMode();
        pushRow({ { caption("Automation"), 70 }, { &modeChip, 0 } }, 24, 4);
        juce::StringArray names;
        for (const auto& item : session.automationTargets(target))
            if (item.automated) names.add(item.name);
        auto* lanes = caption(names.isEmpty() ? juce::String("none") : "A " + juce::String(names.size()) + juce::String::fromUTF8(" \xc2\xb7 ") + names.joinIntoString(", "));
        lanes->setColour(juce::Label::textColourId, palette::text);
        lanes->setTooltip("Parameters with a curve on this channel");
        lanes->setTitle("Automation lanes: " + lanes->getText());
        pushRow({ { caption("Lanes"), 70 }, { lanes, 0 } }, 18, 6);
    }

    pushHeading("Timing");
    const auto latency = session.trackLatency(target);
    const auto text = [&](int samples)
    {
        return juce::String(samples) + " smp / " + juce::String(samples * 1000.0 / latency.sampleRate, 2) + " ms";
    };
    chainLatency.setText("Chain: " + (latency.sampleRate > 0 ? text(latency.chainSamples) : juce::String("Unavailable")), juce::dontSendNotification);
    pdcWait.setText("PDC wait: " + (latency.pdcWaitSamples >= 0 && latency.sampleRate > 0 ? text(latency.pdcWaitSamples) : juce::String("No playback graph")), juce::dontSendNotification);
    pdcWait.setTooltip("Largest actual balancing delay across this channel's output paths. Downstream plugin processing is separate.");
    pushControl(chainLatency, 18, 0); pushControl(pdcWait, 18, 4);
    timeOffset.setValue(session.trackTimeOffsetMs(target), juce::dontSendNotification);
    timeOffset.setEnabled(!session.isRecording());
    pushControl(timeOffset, 24, 8);

    // ---- Pan and width, immediately before the fader ------------------------------------
    // The master keeps the ordinary pan and no width control: listening in mono is the MONO button.
    pushHeading(master ? juce::String("Pan") : juce::String("Pan / Width"));
    panKnob.setValue(session.trackPan(target), juce::dontSendNotification);
    panValue.setText(panText(session.trackPan(target)), juce::dontSendNotification);
    widthKnob.setValue(session.trackWidth(target), juce::dontSendNotification);
    widthValue.setText(widthText(session.trackWidth(target)), juce::dontSendNotification);
    widthKnob.setVisible(!master);
    widthValue.setVisible(!master);
    // Knobs close together, each with its value label underneath (as on a mixer strip).
    constexpr int panWidthColumn = 56;
    if (master)
    {
        pushRow({ { &panKnob, panWidthColumn } }, knobSize, 0, true);
        pushRow({ { &panValue, panWidthColumn } }, 16, 8, true);
    }
    else
    {
        pushRow({ { &panKnob, panWidthColumn }, { &widthKnob, panWidthColumn } }, knobSize, 0, true);
        pushRow({ { &panValue, panWidthColumn }, { &widthValue, panWidthColumn } }, 16, 8, true);
    }

    // ---- Fader and meter: the long throw is the only title-less control ------------------
    faderSlider.setValue(session.trackGainDb(target), juce::dontSendNotification);
    if (role == ProjectSession::TrackRole::hybrid) faderSlider.removeColour(juce::Slider::thumbColourId);
    else faderSlider.setColour(juce::Slider::thumbColourId, roleColour(role));
    faderValue.setText(dbText(session.trackGainDb(target)), juce::dontSendNotification);
    Block fader;
    fader.kind = BlockKind::fader;
    fader.columns[0] = { &faderSlider, 0 };
    fader.columns[1] = { &faderValue, 0 };
    fader.height = faderMinimumHeight;
    fader.gapAfter = 8;
    blocks.push_back(std::move(fader));

    // ---- Mute and solo (mute and mono on the master), then the output destination --------
    muteButton.setToggleState(session.trackMuted(target), juce::dontSendNotification);
    soloButton.setToggleState(session.trackSoloed(target), juce::dontSendNotification);
    if (role == ProjectSession::TrackRole::master)
    {
        // The master keeps mute, has no meaningful solo, and adds the mono listen.
        soloButton.setVisible(false);
        monoButton.setVisible(true);
        monoButton.setToggleState(session.masterMono(), juce::dontSendNotification);
        monoButton.setTooltip(session.masterMono() ? "Mono listening on" : "Mono listening off");
        pushRow({ { &muteButton, 0 }, { &monoButton, 0 } }, 28, 6);
    }
    else
    {
        soloButton.setVisible(true);
        monoButton.setVisible(false);
        pushRow({ { &muteButton, 0 }, { &soloButton, 0 } }, 28, 6);
    }
    pushHeading("Output");
    outputButton.setButtonText(session.audioOutputName(target));
    outputButton.setDescription(role == ProjectSession::TrackRole::master
        ? "Choose the hardware output the master feeds"
        : "Choose the master output or a subgroup bus for this channel");
    outputButton.setTooltip("Output: " + session.audioOutputName(target));
    pushControl(outputButton, 26, 6);

    const int previousHeight = contentHeight;
    layoutContent();
    repaint();
    if (contentHeight != previousHeight && onLayoutChanged) onLayoutChanged();
}

juce::String ChannelStrip::modelSignature() const
{
    const auto identity = session.selectedTrackIdentity();
    if (!identity.isValid()) return "none";
    juce::String signature = session.trackName(identity) + "|" + juce::String(static_cast<int>(session.role(identity)))
        + "|" + session.instrumentName(identity) + "|" + session.audioOutputName(identity)
        + "|ib" + juce::String(session.instrumentBypassed(identity) ? "1" : "0")
        + "|" + session.midiInputID(identity) + "|" + session.audioInputID(identity) + session.audioInputName(identity)
        + "|arm" + juce::String(session.armedTrackIdentity() == identity ? "1" : "0")
        + "|mon" + juce::String(session.monitoring(identity) ? "1" : "0")
        + "|rec" + juce::String(session.recordingOn(identity) ? "1" : "0")
        + "|busy" + juce::String(session.isRecording() ? "1" : "0");
    const auto effects = session.effectNames(identity);
    for (const auto& name : effects) signature += "|fx:" + name;
    for (int slot = 0; slot < effects.size(); ++slot)
        signature += session.effectBypassed(slot, identity) ? "|byp" : "|on";
    for (const auto& send : session.sends(identity))
        signature += "|send:" + sendSignature(send) + "," + juce::String(send.levelDb, 1)
            + (send.enabled ? "1" : "0") + (send.preFader ? "p" : "o");
    signature += "|auto" + juce::String(session.automatedParameterCount(identity));
    signature += "|m" + juce::String(session.trackMuted(identity) ? "1" : "0")
        + "|s" + juce::String(session.trackSoloed(identity) ? "1" : "0");
    if (session.role(identity) == ProjectSession::TrackRole::master)
        signature += "|mono" + juce::String(session.masterMono() ? "1" : "0");
    signature += "|g" + juce::String(session.trackGainDb(identity), 2) + "|p" + juce::String(session.trackPan(identity), 3)
        + "|t" + juce::String(session.inputTrimDb(identity), 2)
        + "|w" + juce::String(session.trackWidth(identity), 3);
    const auto latency = session.trackLatency(identity);
    signature += "|latency:" + juce::String(latency.chainSamples) + ":" + juce::String(latency.pdcWaitSamples)
        + ":" + juce::String(latency.sampleRate) + ":" + juce::String(session.trackTimeOffsetMs(identity));
    for (int slot = -1; slot < effects.size(); ++slot)
        signature += ":" + juce::String(session.pluginLatencySeconds(identity, slot), 9);
    return signature;
}

void ChannelStrip::refresh()
{
    if (inControlCallback) { triggerAsyncUpdate(); return; }
    if (gestureActive()) return;
    if (modelSignature() != renderedSignature) rebuild();
}

void ChannelStrip::notifyChanged()
{
    const juce::ScopedValueSetter<bool> guard(inControlCallback, true);
    if (onChanged) onChanged();
    triggerAsyncUpdate();
}

bool ChannelStrip::gestureActive() const
{
    for (auto* child : getChildren())
        if (child->isVisible() && child->isMouseButtonDown()) return true;
    return false;
}

void ChannelStrip::applyTrim()
{
    if (empty || !target.isValid()) return;
    trimValue.setText(dbText(trimKnob.getValue()), juce::dontSendNotification);
    if (auto result = session.setInputTrimDb(target, trimKnob.getValue()); result.failed())
        if (onResult) onResult(result);
    repaint();
}

void ChannelStrip::applyPan()
{
    if (empty || !target.isValid()) return;
    panValue.setText(panText(panKnob.getValue()), juce::dontSendNotification);
    if (auto result = session.setTrackPan(target, panKnob.getValue()); result.failed())
        if (onResult) onResult(result);
}

void ChannelStrip::applyWidth()
{
    if (empty || !target.isValid()) return;
    widthValue.setText(widthText(widthKnob.getValue()), juce::dontSendNotification);
    if (auto result = session.setTrackWidth(target, widthKnob.getValue()); result.failed())
        if (onResult) onResult(result);
}

void ChannelStrip::applyFader()
{
    if (empty || !target.isValid()) return;
    const auto db = faderSlider.getValue();
    faderValue.setText(dbText(db), juce::dontSendNotification);
    if (auto result = session.setTrackGainDb(target, db); result.failed())
        if (onResult) onResult(result);
}

void ChannelStrip::syncMode()
{
    if (empty || !target.isValid()) return;
    modeChip.show(session.automationMode(target), session.automationWriting(target), session.automationRead(),
                  commandShortcut ? commandShortcut(command::automationModeCycle) : juce::String());
}

void ChannelStrip::timerCallback()
{
    if (empty || !target.isValid() || !isShowing()) return;
    // Selection and model changes made outside the strip converge here without fighting a drag;
    // the signature costs ~30 session queries, so it is compared every 4th tick only.
    if (++tick % 4 == 0 && !gestureActive() && modelSignature() != renderedSignature) rebuild();
    syncMode();
    const auto reading = session.trackMeter(target);
    ballistics.update(reading);
    if (reading.clipped) clipTicks = 30;
    else if (clipTicks > 0) --clipTicks;
    if (meterArea.isEmpty()) repaint();
    else repaint(meterArea.expanded(0, 18));
}

juce::String ChannelStrip::selectedChannelName() const { return renderedName; }
bool ChannelStrip::showsEmptyState() const { return empty; }

juce::StringArray ChannelStrip::sectionTitles() const
{
    juce::StringArray titles;
    for (const auto& block : blocks)
        if (block.kind == BlockKind::heading) titles.add(block.heading);
    return titles;
}

int ChannelStrip::controlCount() const
{
    // Interactive controls only: buttons and knobs actually shown for the current channel.
    int count = 0;
    for (auto* child : getChildren())
        if (child->isVisible() && (dynamic_cast<juce::Button*>(child) != nullptr || dynamic_cast<juce::Slider*>(child) != nullptr))
            ++count;
    return count;
}
}
