#include "RackEditor.h"
#include "ChannelStrip.h"
#include "Commands.h"
#include "PluginWindow.h"
#include "RackModulatorNodes.h"
#include "PresetLibrary.h"
#include "PluginList.h"
#include "PluginPicker.h"

namespace composer
{
namespace
{
constexpr int minimumBoxWidth = 520, spineWidth = 32, newRackWidth = 120, gap = 8, headerHeight = 32, pinTop = 32, pinStep = 18;
constexpr int captionRow = 18; // an Articulation Split's column captions push its rows and pins down, with air under them
// Each graph is a fixed canvas larger than any box; the box scrolls over it in both directions.
constexpr int canvasWidth = 1800, canvasHeight = 1000, canvasMargin = 40;
constexpr float pinRadius = 4.0f, flowSpacing = 22.0f;
// D59.2: plugin nodes show their exposed parameters as rows of small knobs under the badge.
constexpr int exposedPerRow = 4, exposedRow = 64, pluginBody = 84, nodeKnob = 34;
using Cable = ProjectSession::RackCable;
using Node = ProjectSession::RackNode;

class ArticulationColourButton final : public juce::TextButton
{
public:
    std::function<void()> onPopup;
    void mouseDown(const juce::MouseEvent& event) override
    {
        if (event.mods.isPopupMenu()) { if (isEnabled() && onPopup) onPopup(); }
        else juce::TextButton::mouseDown(event);
    }
    void mouseUp(const juce::MouseEvent& event) override
    { if (!event.mods.isPopupMenu()) juce::TextButton::mouseUp(event); }
};

juce::Colour pinColour(bool midi) { return midi ? style::colours::midi : palette::accent; }
bool isEnd(const Node& node) { return node.id == ProjectSession::rackInput || node.id == ProjectSession::rackOutput; }

int sendsWidth(const Node& node)
{
    float width = 58;
    const auto font = style::font(style::metrics::small);
    for (const auto& text : node.articulationSends) width = std::max(width, juce::TextLayout::getStringWidth(font, text) + 12.0f);
    return juce::roundToInt(std::ceil(width));
}

int nodeWidth(const Node& node)
{
    if (isEnd(node)) return 52;
    if (node.type == rackNode::gainType) return 210;
    if (node.type == rackNode::crossoverType) return 330;
    if (node.type == rackNode::mixType) return 168;
    if (node.type == rackNode::emptyType) return 200; // D59.5: room for "Drop a plugin" between the pin labels
    if (node.type == rackNode::msEncodeType || node.type == rackNode::msDecodeType) return 126;
    // D59.3a MIDI nodes, laid out as in the "MIDI FX nodes" mockup board.
    if (node.type == rackNode::keySplitType) return 360;
    if (node.type == rackNode::velocitySplitType) return 300;
    if (node.type == rackNode::velocityCurveType) return 300;
    if (node.type == rackNode::midiFilterType) return 270;
    if (node.type == rackNode::transposeType) return 240;
    if (node.type == rackNode::channelType) return 200;
    if (node.type == rackNode::midiMergeType) return 120;
    // D59.3b, as in the "Node catalog — MIDI FX" board.
    if (node.type == rackNode::articulationType) return 602 + sendsWidth(node) - 58;
    if (node.type == rackNode::rangeGuardType) return 340;
    if (node.type == rackNode::ccRemapType) return 250;
    if (node.type == rackNode::arpeggiatorType) return 460;
    // D59.4, as the "D59.4 · Modulators" board.
    if (node.type == rackNode::lfoType) return 400;
    if (node.type == rackNode::envelopeType) return 480;
    if (node.type == rackNode::pumpType) return 440;
    return 184;
}

int nodeHeight(const Node& node)
{
    const int ccRows = node.listRows;
    const auto pins = static_cast<int>(std::max(node.inputs.size(), node.outputs.size()));
    int body = pinTop + std::max(1, pins) * pinStep + 4;
    if (node.type == rackNode::gainType) body = std::max(body, 128);
    if (node.type == rackNode::crossoverType) body = std::max(body, 150);
    if (node.type == rackNode::mixType) body = std::max(body, 96);
    if (node.type == rackNode::keySplitType) body = std::max(body, 192);
    if (node.type == rackNode::velocitySplitType) body = std::max(body, 128);
    if (node.type == rackNode::velocityCurveType) body = std::max(body, 112);
    if (node.type == rackNode::midiFilterType) body = std::max(body, 150);
    if (node.type == rackNode::transposeType) body = std::max(body, 112);
    if (node.type == rackNode::channelType) body = std::max(body, 84);
    // An articulation row sits beside its output pin; the row buttons and Active go under them.
    if (node.type == rackNode::articulationType) body = pinTop + captionRow + static_cast<int>(node.outputs.size()) * pinStep + 30;
    if (node.type == rackNode::rangeGuardType) body = std::max(body, 112);
    if (node.type == rackNode::ccRemapType) body = std::max(body, 30 + ccRows * 22 + 28);
    if (node.type == rackNode::arpeggiatorType) body = std::max(body, 268);
    // D59.4: rows of controls under the pins; an LFO also lists its targets.
    // Board 9: one control row, the display, one knob row (knob, caption, value), then the targets.
    if (node.type == rackNode::lfoType) body = std::max(body, 26 + 28 + 72 + 68 + node.modTargets.size() * 18 + 8);
    if (node.type == rackNode::envelopeType) body = std::max(body, 26 + 24 + 70 + 58 + 26 + node.modTargets.size() * 18 + 8);
    if (node.type == rackNode::pumpType) body = std::max(body, 26 + 28 + 72 + 68 + node.modTargets.size() * 18 + 8);
    if (node.plugin) body = std::max(body, pluginBody) + (node.exposed.size() + exposedPerRow - 1) / exposedPerRow * exposedRow;
    if (node.missing) body = std::max(body, 96); // D59.5: the caption and Replace… under the pins
    return body;
}

// D59.4 review 3: a folded node is one 22 px header line (power, name, "~" when modulated, ▸) with one
// unlabelled pin per port on its edges, 14 px apart; it grows only when a side has several pins.
constexpr int foldedPinStep = 14;
int foldedPins(const Node& node)
{
    return static_cast<int>(std::max(node.inputs.size(), node.outputs.size() + (node.modulator ? 1u : 0u)));
}
int foldedHeight(const Node& node) { return foldedPins(node) <= 1 ? 24 : 10 + foldedPinStep * foldedPins(node); }
int foldedWidth(const Node& node)
{
    const int name = juce::roundToInt(juce::TextLayout::getStringWidth(style::font(12.0f).boldened(), node.name));
    return juce::jlimit(110, nodeWidth(node), 24 + name + 8 + 22 + 20);
}

// D59.4 review 3 (board 9): a synced rate is one knob stepping through the note values with their
// triplet and dotted forms, slowest on the left. `length` gives a value's relative duration.
std::vector<std::pair<int, int>> feelSteps(int count, double (*length)(int))
{
    std::vector<std::pair<int, int>> steps;
    for (int r = 0; r < count; ++r) for (int f = 0; f < 3; ++f) steps.push_back({ r, f });
    const auto duration = [length](const std::pair<int, int>& s) { return length(s.first) * (s.second == 1 ? 2.0 / 3.0 : s.second == 2 ? 1.5 : 1.0); };
    std::stable_sort(steps.begin(), steps.end(), [&](const auto& a, const auto& b) { return duration(a) > duration(b); });
    return steps;
}
juce::StringArray feelLabels(const std::vector<std::pair<int, int>>& steps, const juce::StringArray& names)
{
    juce::StringArray labels;
    for (const auto& [r, f] : steps) labels.add(names[r] + (f == 1 ? " T" : f == 2 ? juce::String::fromUTF8(" ·") : juce::String()));
    return labels;
}

juce::String kindOf(const Node& node)
{
    if (isEnd(node)) return "rack";
    if (node.plugin) return node.missing ? "missing" : "plugin";
    if (node.type == rackNode::emptyType) return node.caption.isNotEmpty() ? node.caption : juce::String("empty");
    if (node.type == rackNode::midiMergeType) return "routing";
    if (rackNode::isMidiType(node.type)) return "MIDI FX";
    if (node.type == rackNode::pumpType) return "FX " + juce::String::fromUTF8("·") + " modulator";
    if (node.modulator) return "modulator";
    if (node.type == rackNode::crossoverType || node.type == rackNode::msEncodeType) return "splitter";
    if (node.type == rackNode::msDecodeType || node.type == rackNode::mixType) return "merge";
    return "utility";
}

juce::String formatBadge(const juce::String& format)
{
    if (format == "AudioUnit") return "AU";
    if (format.isNotEmpty()) return format.toUpperCase();
    return "PLUG";
}

juce::String hertzText(double hz)
{
    return hz >= 1000.0 ? juce::String(hz / 1000.0, hz >= 10000.0 ? 1 : 2) + " kHz" : juce::String(juce::roundToInt(hz)) + " Hz";
}

// "3.2k", "3200", "3.2 kHz" and "250 hz" all read as frequencies.
double parseHertz(juce::String text)
{
    text = text.trim().toLowerCase().removeCharacters(" ");
    const bool kilo = text.containsChar('k');
    const auto value = text.retainCharacters("0123456789.").getDoubleValue();
    return kilo ? value * 1000.0 : value;
}

// Cables read left to right: a horizontal tangent at each pin, like the mockups.
juce::Path cablePath(juce::Point<float> from, juce::Point<float> to)
{
    const auto pull = std::max(30.0f, std::abs(to.x - from.x) * 0.5f);
    juce::Path path;
    path.startNewSubPath(from);
    path.cubicTo(from.translated(pull, 0), to.translated(-pull, 0), to);
    return path;
}

float distanceToPath(const juce::Path& path, juce::Point<float> point)
{
    juce::Point<float> nearest;
    path.getNearestPoint(point, nearest);
    return nearest.getDistanceFrom(point);
}

// D59.4: a modulated knob's swing as a thin capDark arc and a dot at the live value, on the knob's
// own sweep (the same one the macro arcs use). The knob itself stays on its base.
constexpr float sweepStart = juce::MathConstants<float>::pi * 1.2f, sweepSpan = juce::MathConstants<float>::pi * 1.6f;
juce::Point<float> onSweep(juce::Rectangle<float> knob, float radius, double at)
{
    const auto angle = sweepStart + sweepSpan * static_cast<float>(juce::jlimit(0.0, 1.0, at));
    return knob.getCentre().getPointOnCircumference(radius, angle);
}
void paintModulationRing(juce::Graphics& g, juce::Rectangle<float> knob, const ProjectSession::ModulationView& view, float outset)
{
    const auto radius = std::min(knob.getWidth(), knob.getHeight()) * 0.5f + outset;
    juce::Path arc;
    arc.addCentredArc(knob.getCentreX(), knob.getCentreY(), radius, radius, 0.0f,
                      sweepStart + sweepSpan * static_cast<float>(view.low), sweepStart + sweepSpan * static_cast<float>(view.high), true);
    g.setColour(palette::modulation);
    g.strokePath(arc, juce::PathStrokeType(2.0f));
    g.setColour(palette::text);
    g.fillEllipse(juce::Rectangle<float>(5.0f, 5.0f).withCentre(onSweep(knob, radius, view.live)));
}
void paintDropEdge(juce::Graphics& g, juce::Rectangle<float> area)
{
    juce::Path edge, dashed;
    edge.addRoundedRectangle(area.expanded(2.0f), 3.0f);
    const float dashes[] { 3.0f, 2.0f };
    juce::PathStrokeType(1.0f).createDashedStroke(dashed, edge, dashes, 2);
    g.setColour(palette::modulation);
    g.fillPath(dashed);
}

// Board 9: the "~" chip on a modulated control: solid accent with a dark glyph, so it reads as a button.
class ModChip final : public juce::Button
{
public:
    ModChip() : Button("~") {}
    void paintButton(juce::Graphics& g, bool over, bool down) override
    {
        g.setColour(down ? palette::accent.darker(0.2f) : over ? palette::accent.brighter(0.15f) : palette::accent);
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 2.0f);
        g.setColour(palette::background);
        g.setFont(style::font(13.0f).boldened());
        g.drawText("~", getLocalBounds().translated(0, -1), juce::Justification::centred, false);
    }
};

// The "open in a window" glyph: a frame with an arrow leaving its top right corner.
class DetachButton final : public juce::Button
{
public:
    DetachButton() : Button("Detach rack") { setTitle("Detach rack"); }
    void paintButton(juce::Graphics& g, bool over, bool down) override
    {
        const auto area = getLocalBounds().toFloat().reduced(3.0f);
        g.setColour(down ? palette::accent : over ? palette::text : palette::secondary);
        juce::Path frame;
        frame.startNewSubPath(area.getCentreX(), area.getY());
        frame.lineTo(area.getX(), area.getY());
        frame.lineTo(area.getX(), area.getBottom());
        frame.lineTo(area.getRight(), area.getBottom());
        frame.lineTo(area.getRight(), area.getCentreY());
        g.strokePath(frame, juce::PathStrokeType(1.4f));
        juce::Path arrow;
        arrow.startNewSubPath(area.getCentreX() - 1, area.getCentreY() + 1);
        arrow.lineTo(area.getRight(), area.getY());
        arrow.startNewSubPath(area.getRight() - 5, area.getY());
        arrow.lineTo(area.getRight(), area.getY());
        arrow.lineTo(area.getRight(), area.getY() + 5);
        g.strokePath(arrow, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
};
}

//==============================================================================
// The Crossover's display: a live spectrum of its input, each band shaded and named, and the split
// lines, which a drag moves. Band frequencies are typed in the fields below it.
class CrossoverDisplay final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    CrossoverDisplay(RackEditor& owner, ProjectSession& s, juce::String rackID, juce::String nodeID)
        : editor(owner), session(s), rack(std::move(rackID)), node(std::move(nodeID))
    {
        setTitle("Crossover spectrum");
        setTooltip("Drag a split line to move it; the bands are shaded below the live spectrum");
        smoothed.fill(-100.0f);
        startTimerHz(20);
    }
    int bands() const { return juce::roundToInt(session.rackNodeValue(rack, node, "bands")); }
    double split(int k) const { return session.rackNodeValue(rack, node, "split" + juce::String(k + 1)); }
    float xFor(double hz) const
    {
        const auto t = std::log(juce::jlimit(20.0, 20000.0, hz) / 20.0) / std::log(1000.0);
        return static_cast<float>(t) * static_cast<float>(getWidth());
    }
    double hzFor(float x) const
    {
        return 20.0 * std::pow(1000.0, juce::jlimit(0.0f, 1.0f, x / static_cast<float>(std::max(1, getWidth()))));
    }
    void paint(juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        g.setColour(palette::canvas);
        g.fillRoundedRectangle(area, 2.0f);
        const int count = bands();
        // Bands alternate two quiet tones and carry their names, so the split reads at a glance.
        float left = 0;
        for (int b = 0; b < count; ++b)
        {
            const float right = b < count - 1 ? xFor(split(b)) : area.getRight();
            g.setColour(b % 2 == 0 ? palette::canvas : palette::accent.withAlpha(0.07f));
            g.fillRect(juce::Rectangle<float>(left, 0, right - left, area.getHeight()));
            g.setColour(palette::secondary);
            g.setFont(style::font(9.0f));
            g.drawText(rackNode::CrossoverNode::bandName(b, count), juce::Rectangle<float>(left + 3, 2, std::max(0.0f, right - left - 6), 11),
                       juce::Justification::centredLeft, true);
            left = right;
        }
        juce::Path curve;
        for (int x = 0; x < getWidth(); ++x)
        {
            const auto db = levelAt(static_cast<float>(x));
            const auto y = juce::jmap(juce::jlimit(-90.0f, 0.0f, db), -90.0f, 0.0f, area.getBottom() - 1, area.getY() + 12);
            if (x == 0) curve.startNewSubPath(0, y); else curve.lineTo(static_cast<float>(x), y);
        }
        auto fill = curve;
        fill.lineTo(area.getRight(), area.getBottom());
        fill.lineTo(0, area.getBottom());
        fill.closeSubPath();
        g.setColour(style::colours::capDark.withAlpha(0.22f));
        g.fillPath(fill);
        g.setColour(style::colours::capDark);
        g.strokePath(curve, juce::PathStrokeType(1.2f));
        for (int k = 0; k < count - 1; ++k)
        {
            g.setColour(k == dragging || k == hover ? palette::text : palette::accent);
            g.drawLine(xFor(split(k)), 0, xFor(split(k)), area.getBottom(), 1.5f);
        }
    }
    void mouseMove(const juce::MouseEvent& event) override
    {
        const auto near = nearestSplit(event.position.x);
        if (near != hover) { hover = near; repaint(); }
        setMouseCursor(near >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown(const juce::MouseEvent& event) override
    {
        dragging = nearestSplit(event.position.x);
        if (dragging >= 0) session.beginChannelGesture("Crossover split");
    }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (dragging < 0) return;
        const auto result = session.setRackNodeValue(rack, node, "split" + juce::String(dragging + 1), hzFor(event.position.x));
        if (result.failed() && editor.onResult) editor.onResult(result);
        repaint();
        if (onSplitMoved) onSplitMoved();
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (dragging < 0) return;
        dragging = -1;
        session.endChannelGesture();
        if (onSplitMoved) onSplitMoved();
        repaint();
    }
    std::function<void()> onSplitMoved;

private:
    int nearestSplit(float x) const
    {
        for (int k = 0; k < bands() - 1; ++k)
            if (std::abs(xFor(split(k)) - x) <= 5.0f) return k;
        return -1;
    }
    float levelAt(float x) const
    {
        const auto hz = hzFor(x);
        const auto bin = juce::jlimit(1, size / 2 - 1, juce::roundToInt(hz / rate * size));
        return smoothed[(size_t) bin];
    }
    void timerCallback() override
    {
        if (!isShowing()) return;
        std::array<float, size * 2> data {};
        if (!session.rackSpectrumInput(rack, node, data.data(), size, rate)) return;
        window.multiplyWithWindowingTable(data.data(), size);
        fft.performFrequencyOnlyForwardTransform(data.data());
        for (int i = 1; i < size / 2; ++i)
        {
            // Ballistics: instant attack, a gentle fall, so the curve reads as a level and not as noise.
            const auto db = juce::Decibels::gainToDecibels(data[(size_t) i] * 4.0f / static_cast<float>(size), -100.0f);
            smoothed[(size_t) i] = db > smoothed[(size_t) i] ? db : smoothed[(size_t) i] - 1.5f;
        }
        repaint();
    }
    static constexpr int order = 11, size = 1 << order;
    RackEditor& editor;
    ProjectSession& session;
    juce::String rack, node;
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { static_cast<size_t>(size), juce::dsp::WindowingFunction<float>::hann };
    std::array<float, size / 2> smoothed {};
    double rate = 44100;
    int dragging = -1, hover = -1;
};

//==============================================================================
// D59.3a: the Key Split's keyboard (zones shaded and named, overlaps hatched, split lines dragged
// to a key) and the Velocity Split's 1-127 bar (the overlap band, its two edges dragged).
class MidiSplitDisplay final : public juce::Component, public juce::SettableTooltipClient
{
public:
    MidiSplitDisplay(RackEditor& owner, ProjectSession& s, juce::String rackID, juce::String nodeID, bool keys)
        : editor(owner), session(s), rack(std::move(rackID)), node(std::move(nodeID)), keyboard(keys)
    {
        setTitle(keyboard ? "Key Split keyboard" : "Velocity Split range");
        setTooltip(keyboard ? "Drag a split line to another key; each zone feeds its own output pin"
                            : "Drag either edge of the overlap: below it Soft plays, above it Loud, inside it both");
    }
    std::function<void()> onMoved;
    double value(const juce::String& key) const { return session.rackNodeValue(rack, node, key); }
    // The edges a drag moves: the splits (keyboard) or the overlap's two ends (velocity).
    juce::StringArray handles() const
    {
        if (!keyboard) return { "low", "high" };
        juce::StringArray keys;
        for (int k = 1; k < juce::roundToInt(value("zones")); ++k) keys.add("split" + juce::String(k));
        return keys;
    }
    float xFor(double v) const
    {
        const auto span = keyboard ? 128.0 : 127.0, start = keyboard ? 0.0 : 1.0;
        return static_cast<float>((v - start) / span) * static_cast<float>(getWidth());
    }
    double valueAt(float x) const
    {
        const auto t = juce::jlimit(0.0f, 1.0f, x / static_cast<float>(std::max(1, getWidth())));
        return keyboard ? std::floor(t * 128.0 + 0.5) : std::round(1.0 + t * 126.0);
    }
    void paint(juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        g.setColour(palette::canvas);
        g.fillRoundedRectangle(area, 2.0f);
        if (keyboard) paintKeys(g, area); else paintVelocity(g, area);
        for (const auto& key : handles())
        {
            const auto x = xFor(value(key));
            g.setColour(key == dragging || key == hover ? palette::text : style::colours::midi);
            g.drawLine(x, 0, x, area.getBottom(), 1.5f);
        }
    }
    void mouseMove(const juce::MouseEvent& e) override
    {
        const auto near = nearest(e.position.x);
        if (near != hover) { hover = near; repaint(); }
        setMouseCursor(near.isNotEmpty() ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseExit(const juce::MouseEvent&) override { hover.clear(); repaint(); }
    void mouseDown(const juce::MouseEvent& e) override
    {
        dragging = nearest(e.position.x);
        if (dragging.isNotEmpty()) session.beginChannelGesture(keyboard ? "Key split point" : "Velocity split overlap");
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (dragging.isEmpty()) return;
        const auto result = session.setRackNodeValue(rack, node, dragging, valueAt(e.position.x));
        if (result.failed() && editor.onResult) editor.onResult(result);
        repaint();
        if (onMoved) onMoved();
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (dragging.isEmpty()) return;
        dragging.clear();
        session.endChannelGesture();
        if (onMoved) onMoved();
        repaint();
    }

private:
    juce::String nearest(float x) const
    {
        for (const auto& key : handles())
            if (std::abs(xFor(value(key)) - x) <= 5.0f) return key;
        return {};
    }
    void paintKeys(juce::Graphics& g, juce::Rectangle<float> area)
    {
        // Black keys as short bars over a white strip, so the octaves read at a glance.
        const auto keyWidth = area.getWidth() / 128.0f;
        for (int n = 0; n < 128; ++n)
            if (juce::MidiMessage::isMidiNoteBlack(n))
            {
                g.setColour(palette::divider);
                g.fillRect(juce::Rectangle<float>(n * keyWidth, area.getBottom() - 16.0f, keyWidth, 10.0f));
            }
        const int zones = juce::roundToInt(value("zones"));
        const auto overlap = value("overlap");
        float left = 0;
        for (int z = 0; z < zones; ++z)
        {
            const float right = z < zones - 1 ? xFor(value("split" + juce::String(z + 1))) : area.getRight();
            g.setColour(z % 2 == 0 ? palette::canvas.withAlpha(0.0f) : style::colours::midi.withAlpha(0.10f));
            g.fillRect(juce::Rectangle<float>(left, 0, std::max(0.0f, right - left), area.getHeight()));
            g.setColour(palette::secondary);
            g.setFont(style::font(9.0f));
            const auto name = zones == 2 ? juce::String(z == 0 ? "Low" : "High") : "Zone " + juce::String(z + 1);
            g.drawText(name, juce::Rectangle<float>(left + 3, 2, std::max(0.0f, right - left - 6), 11), juce::Justification::centredLeft, true);
            left = right;
        }
        if (overlap > 0)
            for (int k = 1; k < zones; ++k)
            {
                const auto s = value("split" + juce::String(k));
                g.setColour(style::colours::midi.withAlpha(0.22f));
                g.fillRect(juce::Rectangle<float>(xFor(s - overlap * 0.5), 12, xFor(s + overlap * 0.5) - xFor(s - overlap * 0.5), area.getHeight() - 12));
            }
        g.setColour(palette::secondary);
        g.setFont(style::font(8.0f));
        for (int octave = 0; octave <= 8; octave += 2)
        {
            const int n = 24 + octave * 12;
            g.drawText(rackNode::noteName(n), juce::Rectangle<float>(xFor(n) - 14, area.getBottom() - 6.0f - 10.0f - 9.0f, 28, 9), juce::Justification::centred, false);
        }
    }
    void paintVelocity(juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto low = std::min(value("low"), value("high")), high = std::max(value("low"), value("high"));
        g.setColour(style::colours::midi.withAlpha(0.22f));
        g.fillRect(juce::Rectangle<float>(xFor(low), 0, std::max(1.0f, xFor(high) - xFor(low)), area.getHeight()));
        g.setColour(palette::secondary);
        g.setFont(style::font(9.0f));
        g.drawText("Soft", area.withRight(xFor(low)).reduced(3, 0), juce::Justification::centredLeft, true);
        g.drawText("Loud", area.withLeft(xFor(high)).reduced(3, 0), juce::Justification::centredRight, true);
        g.drawText(juce::String(juce::roundToInt(low)) + juce::String::fromUTF8(" · ") + juce::String(juce::roundToInt(high)),
                   juce::Rectangle<float>(xFor(low), 0, std::max(30.0f, xFor(high) - xFor(low)), area.getHeight()), juce::Justification::centred, false);
    }
    RackEditor& editor;
    ProjectSession& session;
    juce::String rack, node;
    bool keyboard;
    juce::String dragging, hover;
};

//==============================================================================
// D59.3b: a Range Guard's range on a keyboard strip (C0 to C8 labels, as the Key Split's).
class RangeDisplay final : public juce::Component, public juce::SettableTooltipClient
{
public:
    RangeDisplay(ProjectSession& s, juce::String rackID, juce::String nodeID) : session(s), rack(std::move(rackID)), node(std::move(nodeID))
    {
        setTitle("Range Guard range");
        setTooltip("The instrument's range: notes outside it fold by octaves to the nearest one inside");
    }
    void paint(juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        g.setColour(palette::canvas);
        g.fillRoundedRectangle(area, 2.0f);
        const auto keyWidth = area.getWidth() / 128.0f;
        const auto x = [&](double n) { return static_cast<float>(n) * keyWidth; };
        const auto low = std::min(session.rackNodeValue(rack, node, "low"), session.rackNodeValue(rack, node, "high"));
        const auto high = std::max(session.rackNodeValue(rack, node, "low"), session.rackNodeValue(rack, node, "high"));
        g.setColour(style::colours::midi.withAlpha(0.22f));
        g.fillRect(juce::Rectangle<float>(x(low), 0, x(high + 1) - x(low), area.getHeight()));
        for (int n = 0; n < 128; ++n)
            if (juce::MidiMessage::isMidiNoteBlack(n))
            {
                g.setColour(palette::divider);
                g.fillRect(juce::Rectangle<float>(x(n), area.getBottom() - 12.0f, keyWidth, 8.0f));
            }
        g.setColour(style::colours::midi);
        g.drawLine(x(low), 0, x(low), area.getBottom(), 1.5f);
        g.drawLine(x(high + 1), 0, x(high + 1), area.getBottom(), 1.5f);
        g.setColour(palette::secondary);
        g.setFont(style::font(8.0f));
        for (int octave = 0; octave <= 8; octave += 2)
        {
            const int n = 24 + octave * 12;
            g.drawText(rackNode::noteName(n), juce::Rectangle<float>(x(n) - 14, 1, 28, 9), juce::Justification::centred, false);
        }
    }

private:
    ProjectSession& session;
    juce::String rack, node;
};

// D59.3b: the Arpeggiator's steps. Each column: a velocity bar (drag it), then rest and tie cells.
class ArpStepGrid final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ArpStepGrid(RackEditor& owner, ProjectSession& s, juce::String rackID, juce::String nodeID)
        : editor(owner), session(s), rack(std::move(rackID)), node(std::move(nodeID))
    {
        setTitle("Arpeggiator steps");
        setTooltip("Drag a bar for the step's velocity; r rests the step, t ties it to the one before");
    }
    std::function<void()> onChanged;
    static constexpr int cellHeight = 14;
    int count() const { return juce::roundToInt(session.rackNodeValue(rack, node, "steps")); }
    juce::Rectangle<float> column(int step) const
    {
        const auto width = static_cast<float>(getWidth()) / static_cast<float>(rackNode::ArpeggiatorNode::maximumSteps);
        return { width * static_cast<float>(step), 0.0f, width, static_cast<float>(getHeight()) };
    }
    juce::Rectangle<float> bar(int step) const { return column(step).withTrimmedBottom(2.0f * cellHeight + 4.0f).reduced(1.5f, 0.0f); }
    juce::Rectangle<float> cell(int step, bool tie) const
    {
        const auto c = column(step).reduced(1.5f, 0.0f);
        return c.withTop(c.getBottom() - (tie ? 1.0f : 2.0f) * cellHeight - (tie ? 0.0f : 2.0f)).withHeight(static_cast<float>(cellHeight));
    }
    void paint(juce::Graphics& g) override
    {
        const int steps = count();
        g.setFont(style::font(9.0f));
        for (int i = 0; i < rackNode::ArpeggiatorNode::maximumSteps; ++i)
        {
            const bool used = i < steps;
            const auto key = juce::String(i + 1);
            const bool rest = session.rackNodeValue(rack, node, "rest" + key) != 0.0;
            const bool tie = session.rackNodeValue(rack, node, "tie" + key) != 0.0;
            const auto area = bar(i);
            g.setColour(palette::canvas);
            g.fillRect(area);
            const auto level = static_cast<float>(session.rackNodeValue(rack, node, "velocity" + key));
            g.setColour(style::colours::midi.withAlpha(!used ? 0.18f : rest ? 0.3f : 0.9f));
            g.fillRect(area.withTop(area.getBottom() - area.getHeight() * level));
            for (int t = 0; t < 2; ++t)
            {
                const bool on = t == 0 ? rest : tie;
                const auto box = cell(i, t == 1);
                g.setColour(on ? style::colours::midi.withAlpha(used ? 0.85f : 0.3f) : palette::canvas);
                g.fillRect(box);
                g.setColour(on ? palette::background : palette::secondary.withAlpha(used ? 1.0f : 0.4f));
                g.drawText(t == 0 ? "r" : "t", box, juce::Justification::centred, false);
            }
            if (i == 0 || (i + 1) % 4 == 0)
            {
                g.setColour(palette::secondary.withAlpha(used ? 1.0f : 0.4f));
                g.drawText(key, area.withHeight(10.0f), juce::Justification::centred, false);
            }
        }
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        const int step = stepAt(e.position.x);
        if (step < 0) return;
        for (int t = 0; t < 2; ++t)
            if (cell(step, t == 1).contains(e.position))
            {
                const auto key = (t == 0 ? "rest" : "tie") + juce::String(step + 1);
                const auto result = session.setRackNodeValue(rack, node, key, session.rackNodeValue(rack, node, key) != 0.0 ? 0 : 1);
                if (result.failed() && editor.onResult) editor.onResult(result);
                repaint();
                if (onChanged) onChanged();
                return;
            }
        dragging = true;
        session.beginChannelGesture("Arpeggiator step velocity");
        mouseDrag(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!dragging) return;
        const int step = stepAt(e.position.x);
        if (step < 0) return;
        const auto area = bar(step);
        const auto level = juce::jlimit(0.0f, 1.0f, (area.getBottom() - e.position.y) / std::max(1.0f, area.getHeight()));
        const auto result = session.setRackNodeValue(rack, node, "velocity" + juce::String(step + 1), level);
        if (result.failed() && editor.onResult) editor.onResult(result);
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (!dragging) return;
        dragging = false;
        session.endChannelGesture();
        if (onChanged) onChanged();
    }

private:
    int stepAt(float x) const
    {
        const auto width = static_cast<float>(getWidth()) / static_cast<float>(rackNode::ArpeggiatorNode::maximumSteps);
        const int step = static_cast<int>(x / std::max(1.0f, width));
        return juce::isPositiveAndBelow(step, rackNode::ArpeggiatorNode::maximumSteps) ? step : -1;
    }
    RackEditor& editor;
    ProjectSession& session;
    juce::String rack, node;
    bool dragging = false;
};

//==============================================================================
//==============================================================================
// D59.4: the LFO's shape over one cycle and a dot where it plays now. A Custom shape is edited here:
// drag a point, drag a segment to bend it, double-click to add a point, Delete removes the selected
// one (oxblood); the end points stay on the cycle's edges. Each edit is one undo step, on release.
class LfoShapeDisplay final : public juce::Component, public juce::SettableTooltipClient
{
public:
    LfoShapeDisplay(ProjectSession& owner, juce::String rackID, juce::String nodeID) : session(owner), rack(std::move(rackID)), node(std::move(nodeID))
    {
        setTitle("LFO shape");
        setWantsKeyboardFocus(true);
        reload();
    }
    std::function<void(const juce::Result&)> onCommit;
    void reload()
    {
        if (dragging >= 0 || bending >= 0) return;
        points = rackNode::LfoNode::parsePoints(session.rackNodeText(rack, node, "points"));
        if (selected >= static_cast<int>(points.size())) selected = -1;
        setTooltip(custom() ? "Custom shape: drag points, drag a segment to bend it, double-click to add a point, Delete removes the selected one"
                            : "The LFO's shape over one cycle; the dot is where it plays now");
    }
    int selectedPoint() const { return selected; }
    const std::vector<rackNode::LfoNode::Point>& shapePoints() const { return points; }
    void paint(juce::Graphics& g) override
    {
        const auto area = plot();
        g.setColour(palette::canvas);
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 2.0f);
        const int divisions = custom() ? snapDivisions() : 0;
        g.setColour(palette::grid);
        for (int i = 1; i < divisions; ++i) g.fillRect(area.getX() + area.getWidth() * static_cast<float>(i) / static_cast<float>(divisions), 0.0f, 1.0f, static_cast<float>(getHeight()));
        juce::Path centre;
        centre.startNewSubPath(area.getX(), area.getCentreY());
        centre.lineTo(area.getRight(), area.getCentreY());
        juce::Path dashed;
        const float dashes[] { 2.0f, 3.0f };
        juce::PathStrokeType(1.0f).createDashedStroke(dashed, centre, dashes, 2);
        g.setColour(palette::divider);
        g.fillPath(dashed);
        juce::Path shape;
        const int shapeIndex = currentShape();
        for (int i = 0; i <= 160; ++i)
        {
            const auto x = static_cast<float>(i) / 160.0f;
            const auto p = at(x, valueAt(shapeIndex, x));
            if (i == 0) shape.startNewSubPath(p); else shape.lineTo(p);
        }
        g.setColour(palette::modulation);
        g.strokePath(shape, juce::PathStrokeType(1.5f));
        if (shapeIndex == rackNode::LfoNode::custom)
            for (size_t i = 0; i < points.size(); ++i)
            {
                const auto c = at(points[i].x, points[i].y);
                const bool picked = static_cast<int>(i) == selected;
                const auto r = picked ? 4.5f : 3.5f;
                g.setColour(picked ? palette::selection : palette::cap);
                g.fillEllipse(juce::Rectangle<float>(r * 2, r * 2).withCentre(c));
                if (picked) { g.setColour(palette::text); g.drawEllipse(juce::Rectangle<float>(r * 2, r * 2).withCentre(c), 1.0f); }
            }
        // Where the LFO plays now: its phase, at the value it sends (before depth).
        const auto depth = std::max(0.01, session.rackNodeValue(rack, node, "depth"));
        const auto live = juce::jlimit(-1.0, 1.0, session.rackNodeValue(rack, node, "live") / depth);
        g.setColour(palette::accent);
        g.fillEllipse(juce::Rectangle<float>(5.0f, 5.0f).withCentre(at(static_cast<float>(session.rackNodeValue(rack, node, "phaseNow")), static_cast<float>(live))));
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (!custom()) return;
        dragging = bending = -1;
        for (size_t i = 0; i < points.size(); ++i)
            if (at(points[i].x, points[i].y).getDistanceFrom(e.position) <= 7.0f) { selected = dragging = static_cast<int>(i); repaint(); return; }
        // Near the curve between two points: bend that segment.
        const auto x = juce::jlimit(0.0f, 1.0f, (e.position.x - plot().getX()) / plot().getWidth());
        for (size_t i = 0; i + 1 < points.size(); ++i)
            if (x >= points[i].x && x <= points[i + 1].x && std::abs(at(x, valueAt(rackNode::LfoNode::custom, x)).y - e.position.y) <= 8.0f)
            {
                bending = static_cast<int>(i);
                bendStart = points[i].bend;
                return;
            }
        selected = -1;
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        auto& list = points;
        if (dragging >= 0)
        {
            auto& p = list[(size_t) dragging];
            const bool end = dragging == 0 || dragging == static_cast<int>(list.size()) - 1;
            if (!end)
            {
                const auto low = list[(size_t) dragging - 1].x, high = list[(size_t) dragging + 1].x;
                p.x = juce::jlimit(low, high, snap((e.position.x - plot().getX()) / plot().getWidth()));
            }
            p.y = juce::jlimit(-1.0f, 1.0f, (plot().getCentreY() - e.position.y) / (plot().getHeight() * 0.5f));
            repaint();
        }
        else if (bending >= 0)
        {
            list[(size_t) bending].bend = juce::jlimit(-1.0f, 1.0f, bendStart + static_cast<float>(e.getDistanceFromDragStartY()) / 60.0f);
            repaint();
        }
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        const bool edited = dragging >= 0 || bending >= 0;
        dragging = bending = -1;
        if (edited) commit();
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (!custom() || points.size() >= (size_t) rackNode::LfoNode::maximumPoints) return;
        const auto x = snap((e.position.x - plot().getX()) / plot().getWidth());
        if (x <= 0.0f || x >= 1.0f) return;
        const rackNode::LfoNode::Point added { x, juce::jlimit(-1.0f, 1.0f, (plot().getCentreY() - e.position.y) / (plot().getHeight() * 0.5f)), 0.0f };
        const auto place = std::upper_bound(points.begin(), points.end(), x, [](float v, const auto& p) { return v < p.x; });
        selected = static_cast<int>(place - points.begin());
        points.insert(place, added);
        commit();
    }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if ((key != juce::KeyPress::deleteKey && key != juce::KeyPress::backspaceKey) || !custom()) return false;
        if (selected <= 0 || selected >= static_cast<int>(points.size()) - 1) return true; // the ends stay
        points.erase(points.begin() + selected);
        selected = -1;
        commit();
        return true;
    }

private:
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced(5.0f, 5.0f); }
    juce::Point<float> at(float x, float y) const
    {
        const auto area = plot();
        return { area.getX() + x * area.getWidth(), area.getCentreY() - y * area.getHeight() * 0.5f };
    }
    int currentShape() const { return juce::roundToInt(session.rackNodeValue(rack, node, "shape")); }
    bool custom() const { return currentShape() == rackNode::LfoNode::custom; }
    int snapDivisions() const
    {
        static constexpr int divisions[] { 0, 8, 16, 32 };
        return divisions[juce::jlimit(0, 3, juce::roundToInt(session.rackNodeValue(rack, node, "snap")))];
    }
    float snap(float x) const
    {
        x = juce::jlimit(0.0f, 1.0f, x);
        const int d = snapDivisions();
        return d > 0 ? std::round(x * static_cast<float>(d)) / static_cast<float>(d) : x;
    }
    float valueAt(int shape, float x) const { return rackNode::LfoNode::shapeAt(shape, x, 0, points.data(), static_cast<int>(points.size())); }
    void commit()
    {
        const auto result = session.setRackNodeText(rack, node, "points", rackNode::LfoNode::formatPoints(points));
        if (onCommit) onCommit(result);
        reload();
        repaint();
    }
    ProjectSession& session;
    juce::String rack, node;
    std::vector<rackNode::LfoNode::Point> points;
    int selected = -1, dragging = -1, bending = -1;
    float bendStart = 0.0f;
};

// D59.4: the Envelope's stages as set (A, H, D, S, R), or the followed level in Follow.
class EnvelopeDisplay final : public juce::Component
{
public:
    EnvelopeDisplay(ProjectSession& owner, juce::String rackID, juce::String nodeID) : session(owner), rack(std::move(rackID)), node(std::move(nodeID))
    {
        setTitle("Envelope shape");
    }
    void paint(juce::Graphics& g) override
    {
        g.setColour(palette::canvas);
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 2.0f);
        const auto area = getLocalBounds().toFloat().reduced(4.0f, 5.0f);
        const auto value = [&](const char* key) { return session.rackNodeValue(rack, node, key); };
        const int mode = juce::roundToInt(value("mode"));
        g.setFont(style::font(10.0f));
        if (mode == rackNode::EnvelopeNode::follow)
        {
            const auto live = juce::jlimit(0.0, 1.0, value("live"));
            g.setColour(palette::modulation);
            g.fillRect(area.withTop(area.getBottom() - area.getHeight() * static_cast<float>(live)));
            g.setColour(palette::secondary);
            g.drawText("Follows the Audio pin's level", area.reduced(4.0f, 0.0f), juce::Justification::topLeft, false);
            return;
        }
        // Each stage's width grows with the square root of its time, so short ones stay visible.
        const auto width = [](double ms) { return 0.25 + std::sqrt(std::max(0.0, ms) / 1000.0); };
        const bool hold = mode == rackNode::EnvelopeNode::ahdsr, sustain = mode >= rackNode::EnvelopeNode::ads;
        const bool release = mode >= rackNode::EnvelopeNode::adsr;
        std::vector<std::pair<juce::String, double>> stages { { "A", width(value("attack")) } };
        if (hold) stages.push_back({ "H", width(value("hold")) });
        stages.push_back({ "D", width(value("decay")) });
        if (sustain) stages.push_back({ "S", 1.2 });
        if (release) stages.push_back({ "R", width(value("release")) });
        double total = 0.0;
        for (auto& stage : stages) total += stage.second;
        const auto level = static_cast<float>(sustain ? value("sustain") : 0.0);
        juce::Path path;
        auto x = area.getX();
        const auto y = [&](float v) { return area.getBottom() - v * area.getHeight(); };
        path.startNewSubPath(x, y(0.0f));
        for (const auto& [name, share] : stages)
        {
            const auto w = static_cast<float>(share / total) * area.getWidth();
            const auto end = name == "A" || name == "H" ? 1.0f : name == "R" ? 0.0f : level;
            path.lineTo(x + w, y(end));
            g.setColour(palette::secondary);
            g.drawText(name, juce::Rectangle<float>(x, area.getBottom() - 12.0f, w, 12.0f), juce::Justification::centred, false);
            x += w;
            g.setColour(palette::grid);
            if (x < area.getRight() - 1.0f) g.fillRect(x, area.getY(), 1.0f, area.getHeight());
        }
        g.setColour(palette::modulation);
        g.strokePath(path, juce::PathStrokeType(1.5f));
    }

private:
    ProjectSession& session;
    juce::String rack, node;
};

// D59.4: the Pump's duck over four triggers, with the triggers marked under it.
class PumpDisplay final : public juce::Component
{
public:
    PumpDisplay(ProjectSession& owner, juce::String rackID, juce::String nodeID) : session(owner), rack(std::move(rackID)), node(std::move(nodeID))
    {
        setTitle("Pump curve");
    }
    void paint(juce::Graphics& g) override
    {
        g.setColour(palette::canvas);
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 2.0f);
        const auto area = getLocalBounds().toFloat().reduced(4.0f, 5.0f).withTrimmedBottom(5.0f);
        const auto value = [&](const char* key) { return session.rackNodeValue(rack, node, key); };
        const int trigger = juce::roundToInt(value("trigger"));
        static constexpr double beats[] { 4.0, 2.0, 1.0, 0.5, 0.25 };
        // One trigger per quarter of the display: its length in ms at 120 bpm, so the curve's proportions read true.
        const auto period = trigger == rackNode::PumpNode::grid ? beats[juce::jlimit(0, 4, juce::roundToInt(value("rate")))] * 500.0 : 500.0;
        const auto attack = std::min(0.5, value("attack") / period), release = std::min(1.0 - attack, value("release") / period);
        const auto depth = static_cast<float>(std::abs(value("depth")) / 48.0);
        const auto bend = static_cast<float>(value("curve"));
        const auto quarter = area.getWidth() / 4.0f;
        juce::Path path;
        for (int hit = 0; hit < 4; ++hit)
        {
            for (int i = 0; i <= 48; ++i)
            {
                const auto t = static_cast<double>(i) / 48.0;
                float duck = 0.0f;
                if (t < attack) duck = static_cast<float>(t / std::max(1.0e-6, attack));
                else if (t < attack + release) duck = 1.0f - rackNode::PumpNode::shaped(static_cast<float>((t - attack) / std::max(1.0e-6, release)), bend);
                const juce::Point<float> p { area.getX() + quarter * (static_cast<float>(hit) + static_cast<float>(t)), area.getY() + duck * depth * area.getHeight() };
                if (hit == 0 && i == 0) path.startNewSubPath(p); else path.lineTo(p);
            }
            g.setColour(trigger == rackNode::PumpNode::sidechainHit ? palette::sidechain : trigger == rackNode::PumpNode::midiNote ? palette::midi : palette::secondary);
            g.fillRect(area.getX() + quarter * static_cast<float>(hit), area.getBottom() + 1.0f, 2.0f, 4.0f);
        }
        g.setColour(palette::accent);
        g.strokePath(path, juce::PathStrokeType(1.5f));
    }

private:
    ProjectSession& session;
    juce::String rack, node;
};

//==============================================================================
// D59.4: a mod cable's amount on its modulator's target row: drag up or down, or double-click to type.
class AmountField final : public juce::Label
{
public:
    std::function<void()> onDragStart, onDragEnd;
    std::function<void(double)> onDragged;
    double value = 0.0;
    static juce::String text(double amount) { return (amount > 0 ? "+" : "") + juce::String(juce::roundToInt(amount * 100.0)) + " %"; }
    void show(double amount) { value = amount; if (!isBeingEdited()) setText(text(amount), juce::dontSendNotification); }
    void mouseDown(const juce::MouseEvent& e) override { start = value; dragged = false; juce::Label::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!dragged && std::abs(e.getDistanceFromDragStartY()) < 2) return;
        if (!dragged && onDragStart) onDragStart();
        dragged = true;
        const auto next = juce::jlimit(-1.0, 1.0, start - e.getDistanceFromDragStartY() / 200.0);
        show(next);
        if (onDragged) onDragged(next);
    }
    void mouseUp(const juce::MouseEvent& e) override
    {
        if (dragged && onDragEnd) onDragEnd();
        dragged = false;
        juce::Label::mouseUp(e);
    }

private:
    double start = 0.0;
    bool dragged = false;
};

class RackEditor::NodeView final : public juce::Component, public juce::TooltipClient
{
public:
    NodeView(Graph& owner, const Node& data);
    // D59.4 review 3: folded nodes show their header only; `peek` opens one for the length of a mod-pin drag.
    bool folded() const { return foldedView; }
    void showFolded(bool fold);
    juce::String getTooltip() override;
    void labelFoldButton();
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    // In and Out rails centre their pins vertically; ordinary nodes list them under the title.
    int pinsTop(bool output) const
    {
        if (foldedView) return 12 - pinStep / 2 + 4;
        if (node.type == rackNode::articulationType) return pinTop + captionRow;
        if (!isEnd(node)) return pinTop;
        return (getHeight() - static_cast<int>((output ? node.outputs : node.inputs).size()) * pinStep) / 2 + 4;
    }
    juce::Point<float> pinCentre(bool output, int pin) const
    {
        const auto y = static_cast<float>(foldedView ? getY() + 12 + pin * foldedPinStep : getY() + pinsTop(output) + pin * pinStep + pinStep / 2 - 4);
        return { static_cast<float>(output ? getRight() : getX()), y };
    }
    void sync();
    void syncActive(); // an Articulation Split's readout follows triggers played into it
    void paintOverChildren(juce::Graphics&) override;
    void layoutMidi();
    Node node;

private:
    juce::Slider& knob(const juce::String& key, const juce::String& title, double low, double high, double fallback, bool normalised = false);
    void showMenu();
    void showParamsMenu();
    void applyMapState();
    Graph& graph;
    ChannelStrip::PowerButton power { "Node power" };
    bool foldedView = false;
    juce::TextButton foldButton;          // ▾ folds an open node, ▸ opens a folded one
    ModChip modulatedChip; // on a folded node's header: it is modulated
    juce::TextButton params { juce::String::fromUTF8("Params ▾") };
    std::vector<std::unique_ptr<juce::Component>> controls;
    // `normalised` controls are plugin parameters driven 0..1; the others use the node's own units.
    // D59.4: on a modulator a knob's value line is its one readout, typed into on double-click (`value`).
    // A stepped knob (`step` set) shows a setting's options, or a pair of them, rather than a parameter; it has no key.
    struct Control { juce::Slider* slider; juce::String key, title; bool normalised = false; juce::Label* value = nullptr; std::function<int()> step; };
    juce::Slider& stepKnob(const juce::String& title, const juce::StringArray& labels, int fallback, std::function<int()> read, std::function<juce::Result(int)> write);
    juce::Label* valueLine(juce::Slider&, const juce::String& title, std::function<void(const juce::String&)> commit);
    juce::Slider& feelKnob(const juce::String& title, const juce::StringArray& names, double (*length)(int), int fallbackIndex);
    juce::String rateKey() const { return node.type == rackNode::lfoType ? "rateIndex" : "rate"; } // a synced rate's setting
    // D59.4: "~" on a modulated control opens its modulation callout; a modulator's target rows.
    std::vector<std::pair<juce::Button*, juce::String>> modChips;
    struct TargetRow { juce::Label* name; AmountField* amount; juce::TextButton* edit; juce::TextButton* remove; ProjectSession::Modulation modulation; };
    std::vector<TargetRow> targetRows;
    void buildModulationControls();
    std::vector<Control> sliders;
    std::unique_ptr<CrossoverDisplay> display;
    std::vector<std::unique_ptr<juce::Label>> splitFields;
    juce::StringArray fieldKeys; // the parameter each field edits, aligned with splitFields
    // D59.3a plain settings: a toggle flips 0/1, a choice opens a menu of `options` (value = index).
    // A segment is one option of a segmented control: lit while the setting holds it; a flip segment
    // (T, ·) goes back to 0 when clicked lit.
    struct Setting { juce::TextButton* button; juce::String key; juce::StringArray options; juce::String prefix; int segment = -1; bool flip = false; };
    std::vector<Setting> settings;
    std::unique_ptr<juce::Component> midiDisplay; // the Key Split keyboard or the Velocity Split bar
    std::unique_ptr<juce::Label> ccEntry;         // the MIDI Filter's "+ CC" field
    juce::TextButton& setting(const juce::String& key, const juce::String& title, const juce::StringArray& options = {}, const juce::String& prefix = {});
    juce::TextButton& segment(const juce::String& key, const juce::String& title, const juce::String& text, int option, bool flip = false);
    juce::TextButton* titledControl(const juce::String& title) const;
    void syncSettings();
    juce::TextButton& action(const juce::String& title, std::function<void()> onClick);
    juce::Label& field(const juce::String& key, const juce::String& title, const juce::String& tip);
    // D59.3b: a text setting (articulation name or trigger), committed as typed, refused when invalid.
    juce::Label& textField(const juce::String& key, const juce::String& title, const juce::String& tip);
    std::vector<std::unique_ptr<juce::Label>> textFields;
    juce::StringArray textKeys; // aligned with textFields
    std::vector<std::unique_ptr<juce::ToggleButton>> skipFirstButtons;
    std::vector<std::unique_ptr<ArticulationColourButton>> colourButtons;
    juce::TextButton* activeButton = nullptr; // an Articulation Split's "Active" readout and menu
    void showArticulationMenu();
    void buildCcRemap();
    std::vector<std::pair<juce::Label*, juce::Label*>> remapRows;
    std::vector<std::pair<NodeView*, juce::Point<int>>> moving;
    bool cableDrag = false;
    // D59.4 modulators: the LFO's shape editor, the Pump's note menu.
    LfoShapeDisplay* lfoShape = nullptr;
    juce::TextButton* noteButton = nullptr;
    void layoutModulator();
    void syncModulator();
    void showNoteMenu();
public:
    void showSidechainMenu();
private:
    // Dragging the end of a modulated knob's arc sets its one source's amount.
    struct ArcDrag { juce::String key; ProjectSession::Modulation modulation; double base = 0.0; bool active = false; } arcDrag;
public:
    // D59.2: a mappable control under point (local coordinates), by parameter ID.
    juce::String controlAt(juce::Point<int>) const;
    // False for a control shown dimmed (it does not apply in the node's current mode).
    bool controlEnabled(const juce::String& key) const
    {
        for (auto& control : sliders) if (control.key == key) return control.slider->isEnabled() && control.slider->isVisible();
        for (size_t i = 0; i < splitFields.size(); ++i) if (fieldKeys[(int) i] == key) return splitFields[i]->isEnabled() && splitFields[i]->isVisible();
        return true;
    }
    // The control a parameter is shown on, in this view's coordinates; empty when it is not shown.
    juce::Rectangle<int> controlBounds(const juce::String& key) const;
    // The hollow mod output under the audio outputs (graph coordinates).
    juce::Point<float> modPin() const { return pinCentre(true, static_cast<int>(node.outputs.size())); }
    // Where a mod cable to a folded node ends: under its "~" chip (graph coordinates).
    juce::Point<float> foldedCableEnd() const
    {
        const auto chip = modulatedChip.getBounds().toFloat() + getPosition().toFloat();
        return modulatedChip.isVisible() ? juce::Point<float>(chip.getCentreX(), chip.getBottom() + 1.0f)
                                         : juce::Point<float>(static_cast<float>(getX()), static_cast<float>(getY() + 12));
    }
};

//==============================================================================
class RackEditor::Graph final : public juce::Component, public juce::DragAndDropTarget
{
public:
    Graph(RackEditor& owner, const ProjectSession::Rack& data)
        : editor(owner), rack(data), macros(owner.session.macros(data.id)), mods(owner.session.modulations(data.id))
    {
        // D59.4: Rack In's SC pin is grey until the rack hears a sidechain source.
        const auto plugin = owner.session.rackPluginState(data.id);
        if (plugin.isValid())
            for (const auto& source : owner.session.sidechainSources(plugin)) sidechainLinked = sidechainLinked || source.linked;
        setTitle(rack.name + " graph");
        setWantsKeyboardFocus(true);
        for (const auto& node : rack.nodes)
        {
            auto view = std::make_unique<NodeView>(*this, node);
            addAndMakeVisible(*view);
            nodes.push_back(std::move(view));
        }
        shown = extent();
        setSize(shown.getWidth(), shown.getHeight());
    }
    // A node's place on the fixed canvas (canvas coordinates); positions are 0..1 inside it.
    static juce::Rectangle<int> placeOf(const Node& node)
    {
        const int w = nodeWidth(node), h = nodeHeight(node);
        return { canvasMargin + juce::roundToInt(node.position.x * static_cast<float>(std::max(0, canvasWidth - 2 * canvasMargin - w))),
                 canvasMargin + juce::roundToInt(node.position.y * static_cast<float>(canvasHeight - 2 * canvasMargin - h)), w, h };
    }
    // The part of the canvas worth scrolling: the nodes with room around them (clear of the rails)
    // to drag further, so moving or deleting nodes shrinks the scroll range again.
    juce::Rectangle<int> extent() const
    {
        juce::Rectangle<int> all;
        for (auto& view : nodes)
            if (!isEnd(view->node)) all = all.isEmpty() ? placeOf(view->node) : all.getUnion(placeOf(view->node));
        const juce::Rectangle<int> canvas(std::max(canvasWidth, all.getRight() + canvasMargin), canvasHeight);
        if (all.isEmpty()) all = canvas.withSizeKeepingCentre(2, 2);
        return all.expanded(240, 160).getIntersection(canvas);
    }
    // The graph covers the extent, grown to fill a larger viewport with the extent centred in it.
    void fit(int width, int height)
    {
        shown = extent();
        setSize(std::max(shown.getWidth(), width), std::max(shown.getHeight(), height));
    }
    // Where canvas (0, 0) sits in graph coordinates.
    juce::Point<int> origin() const { return { (getWidth() - shown.getWidth()) / 2 - shown.getX(), (getHeight() - shown.getHeight()) / 2 - shown.getY() }; }
    void resized() override
    {
        const auto o = origin();
        for (auto& view : nodes)
            if (!isEnd(view->node))
            {
                // A folded node keeps its top left where the open one sits.
                auto bounds = placeOf(view->node) + o;
                if (view->folded()) bounds.setSize(foldedWidth(view->node), foldedHeight(view->node));
                view->setBounds(bounds);
            }
        placeEnds();
    }
    // In and Out are not boxes: they are rails pinned to the visible area's left and right edges,
    // so the signal always enters left and leaves right whatever is scrolled into view.
    void placeEnds()
    {
        auto* scroller = viewport();
        const auto area = scroller != nullptr ? scroller->getViewArea() : getLocalBounds();
        for (auto& view : nodes)
        {
            if (!isEnd(view->node)) continue;
            const int w = nodeWidth(view->node);
            view->setBounds(view->node.id == ProjectSession::rackInput ? area.getX() : area.getRight() - w, area.getY(), w, area.getHeight());
            view->toFront(false);
        }
    }
    juce::Rectangle<int> contentBounds() const
    {
        juce::Rectangle<int> all;
        for (auto& view : nodes)
            if (!isEnd(view->node)) all = all.isEmpty() ? view->getBounds() : all.getUnion(view->getBounds());
        return all.isEmpty() ? juce::Rectangle<int>(canvasWidth, canvasHeight).withPosition(origin()) : all;
    }
    void paint(juce::Graphics& g) override
    {
        // The graph's dotted grid: a recessed working surface, not a card.
        g.fillAll(palette::canvas);
        g.setColour(palette::grid);
        const auto clip = g.getClipBounds();
        for (int y = (clip.getY() / 16) * 16 + 8; y < clip.getBottom(); y += 16)
            for (int x = (clip.getX() / 16) * 16 + 8; x < clip.getRight(); x += 16) g.fillRect(x, y, 1, 1);
        // D59.5: an empty rack says how to fill it, in the middle of what is in view.
        if (emptyRack() || fillHover)
        {
            auto* scroller = viewport();
            const auto area = scroller != nullptr ? scroller->getViewArea() : getLocalBounds();
            if (emptyRack())
            {
                g.setColour(palette::secondary);
                g.setFont(style::font(12.0f));
                g.drawFittedText("Drag a template or preset here, or right-click to add a node", area.reduced(80, 0), juce::Justification::centred, 2);
            }
            if (fillHover)
            {
                g.setColour(palette::accent.withAlpha(0.8f));
                g.drawRect(area.toFloat().reduced(1.0f), 1.5f);
            }
        }
        const bool playing = editor.flowing;
        for (const auto& cable : rack.cables)
        {
            const auto [from, to] = ends(cable);
            if (from.isOrigin() && to.isOrigin()) continue;
            const bool selected = editor.focused == rack.id
                && std::find(editor.cableSelection.begin(), editor.cableSelection.end(), cable) != editor.cableSelection.end();
            const bool dim = bypassed(cable.source) || bypassed(cable.dest);
            const auto path = cablePath(from, to);
            g.setColour(selected ? palette::text : cableColour(cable).withAlpha(dim ? 0.35f : 1.0f));
            g.strokePath(path, juce::PathStrokeType(selected ? 3.0f : 2.0f));
            if (playing && !dim)
            {
                // While the transport runs, light dots travel each cable from source to destination;
                // text-white with a dark rim so they read against any cable colour.
                const auto length = path.getLength();
                for (auto d = std::fmod(editor.phase, flowSpacing); d < length; d += flowSpacing)
                {
                    const auto dot = juce::Rectangle<float>(5.0f, 5.0f).withCentre(path.getPointAlongPath(d));
                    g.setColour(palette::background);
                    g.fillEllipse(dot.expanded(1.0f));
                    g.setColour(palette::text);
                    g.fillEllipse(dot);
                }
            }
        }
    }
    void paintOverChildren(juce::Graphics& g) override
    {
        // D59.4: mod cables run over the nodes, to the knob they move: dashed capDark, as on the board.
        for (const auto& m : mods)
        {
            const auto [from, to] = modEnds(m);
            if (from.isOrigin()) continue;
            const bool selected = editor.focused == rack.id && editor.modSelection && sameCable(*editor.modSelection, m);
            g.setColour(selected ? palette::text : palette::modulation.withAlpha(bypassed(m.source) ? 0.4f : 1.0f));
            strokeDashed(g, modCable(from, to), selected ? 2.5f : 1.5f);
        }
        for (auto& view : nodes)
        {
            for (size_t i = 0; i < view->node.inputs.size(); ++i) paintPin(g, view->pinCentre(false, static_cast<int>(i)), pinColourOf(view->node.inputs[i]), view->node.bypassed);
            for (size_t i = 0; i < view->node.outputs.size(); ++i) paintPin(g, view->pinCentre(true, static_cast<int>(i)), pinColourOf(view->node.outputs[i]), view->node.bypassed);
            if (view->node.modulator)
            {
                // The mod output: a hollow pin.
                const auto area = juce::Rectangle<float>(pinRadius * 2, pinRadius * 2).withCentre(view->modPin());
                g.setColour(palette::field);
                g.fillEllipse(area);
                g.setColour(palette::modulation.withAlpha(view->node.bypassed ? 0.45f : 1.0f));
                g.drawEllipse(area, 1.5f);
            }
        }
        if (pending)
        {
            g.setColour((pendingMod ? palette::modulation : pinColour(pendingMidi)).withAlpha(0.8f));
            const auto path = pendingMod ? modCable(pendingStart, pendingEnd) : pendingFromOutput ? cablePath(pendingStart, pendingEnd) : cablePath(pendingEnd, pendingStart);
            if (pendingMod) strokeDashed(g, path, 1.5f); else g.strokePath(path, juce::PathStrokeType(2.0f));
        }
        if (!marquee.isEmpty())
        {
            g.setColour(palette::accent.withAlpha(0.12f));
            g.fillRect(marquee);
            g.setColour(palette::accent.withAlpha(0.8f));
            g.drawRect(marquee, 1.0f);
        }
    }
    void mouseDown(const juce::MouseEvent& event) override
    {
        grabKeyboardFocus();
        const auto point = event.position;
        if (event.mods.isMiddleButtonDown() || event.mods.isAltDown())
        {
            // Middle button or Alt drags the canvas inside its viewport.
            panning = true;
            panOrigin = viewport() != nullptr ? viewport()->getViewPosition() : juce::Point<int>();
            return;
        }
        if (beginCable(point)) return;
        if (event.mods.isPopupMenu())
        {
            editor.select(rack.id, {}, {});
            editor.showAddNodeMenu(normalisedAt(point.toInt()));
            return;
        }
        if (const auto* m = modCableAt(point)) { editor.selectModulation(rack.id, *m); return; }
        for (const auto& cable : rack.cables)
        {
            const auto [from, to] = ends(cable);
            if (distanceToPath(cablePath(from, to), point) < 5.0f)
            {
                auto cables = event.mods.isShiftDown() && editor.focused == rack.id ? editor.cableSelection : std::vector<Cable> {};
                cables.push_back(cable);
                editor.select(rack.id, {}, cables);
                return;
            }
        }
        marqueeStart = point;
        marqueeBase = event.mods.isShiftDown() && editor.focused == rack.id ? editor.nodeSelection : juce::StringArray {};
        editor.select(rack.id, marqueeBase, {});
    }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (panning)
        {
            if (auto* scroller = viewport()) scroller->setViewPosition(panOrigin - event.getOffsetFromDragStart());
            return;
        }
        if (pending) { dragCable(event.position); return; }
        // A drag on empty canvas draws a marquee; every node it touches joins the selection.
        marquee = juce::Rectangle<float>(marqueeStart, event.position);
        auto selection = marqueeBase;
        for (auto& view : nodes)
            if (!isEnd(view->node) && marquee.intersects(view->getBounds().toFloat())) selection.addIfNotAlreadyThere(view->node.id);
        editor.select(rack.id, selection, {});
        repaint();
    }
    void mouseUp(const juce::MouseEvent& event) override
    {
        panning = false;
        marquee = {};
        repaint();
        endCable(event.position);
    }
    // D59.4: a double-click on a mod cable opens the callout of the control it moves.
    void mouseDoubleClick(const juce::MouseEvent& event) override
    {
        if (const auto* m = modCableAt(event.position))
            editor.editModulation(rack.id, m->node, m->parameter, juce::Rectangle<int>(10, 10).withCentre(localPointToGlobal(event.position).toInt()));
    }

    // Starts a cable from the pin under point (graph coordinates); a drag ends it on another pin.
    bool beginCable(juce::Point<float> point)
    {
        // D59.4: a drag from a modulator's hollow pin makes a mod cable.
        for (auto& view : nodes)
            if (view->node.modulator && view->modPin().getDistanceFrom(point) <= pinRadius + 4)
            {
                pending = pendingMod = true;
                pendingNode = view->node.id;
                pendingStart = pendingEnd = view->modPin();
                editor.select(rack.id, {}, {});
                editor.modDragSource = view->node.id;
                editor.repaintGraphs();
                return true;
            }
        for (auto& view : nodes)
            for (int output = 0; output < 2; ++output)
            {
                const auto& pins = output ? view->node.outputs : view->node.inputs;
                for (size_t i = 0; i < pins.size(); ++i)
                    if (view->pinCentre(output != 0, static_cast<int>(i)).getDistanceFrom(point) <= pinRadius + 4)
                    {
                        pending = true;
                        pendingFromOutput = output != 0;
                        pendingNode = view->node.id;
                        pendingPin = static_cast<int>(i);
                        pendingMidi = pins[i].midi;
                        pendingStart = pendingEnd = view->pinCentre(output != 0, static_cast<int>(i));
                        editor.select(rack.id, {}, {});
                        return true;
                    }
            }
        return false;
    }
    void dragCable(juce::Point<float> point)
    {
        if (!pending) return;
        pendingEnd = point;
        if (pendingMod)
        {
            // Holding a mod pin over a folded node opens it until the drop, so the cable lands on a knob.
            NodeView* over = nullptr;
            for (auto& view : nodes)
                if (!isEnd(view->node) && view->getBounds().toFloat().contains(point)) over = view.get();
            if (peeked != nullptr && peeked != over) { peeked->showFolded(true); peeked = nullptr; }
            if (over != nullptr && over->folded()) { over->showFolded(false); over->toFront(false); peeked = over; }
        }
        if (auto* scroller = viewport()) scroller->autoScroll(juce::roundToInt(point.x) - scroller->getViewPositionX(),
                                                              juce::roundToInt(point.y) - scroller->getViewPositionY(), 24, 12);
        repaint();
    }
    void endCable(juce::Point<float> point)
    {
        if (!pending) return;
        pending = false;
        repaint();
        if (pendingMod)
        {
            // Dropped on a control of a node, or on a macro in the strip; anything else does nothing.
            pendingMod = false;
            const auto source = editor.modDragSource;
            editor.modDragSource.clear();
            editor.repaintGraphs();
            auto& session = editor.session;
            // Only what is in view can take it: outside the viewport the pointer is over the strip.
            const auto* scroller = viewport();
            const bool inView = scroller == nullptr || scroller->getViewArea().contains(point.toInt());
            NodeView* target = nullptr;
            juce::String key;
            for (auto& view : nodes)
                if (inView && !isEnd(view->node) && view->getBounds().toFloat().contains(point))
                {
                    key = view->controlAt((point - view->getPosition().toFloat()).toInt());
                    // A dimmed control (Strum outside the chord modes, Hold outside AHDSR) takes no mod cable.
                    if (key.isNotEmpty() && view->controlEnabled(key)) target = view.get();
                    break;
                }
            const auto targetID = target != nullptr ? target->node.id : juce::String();
            if (peeked != nullptr) { peeked->showFolded(true); peeked = nullptr; }
            // The rebuild below deletes this graph: nothing of it is touched afterwards.
            if (targetID.isNotEmpty() && session.canModulate(rack.id, source, targetID, key))
                editor.changed(session.modulate(rack.id, source, targetID, key));
            return;
        }
        for (auto& view : nodes)
        {
            const auto& pins = pendingFromOutput ? view->node.inputs : view->node.outputs;
            for (size_t i = 0; i < pins.size(); ++i)
                if (view->pinCentre(!pendingFromOutput, static_cast<int>(i)).getDistanceFrom(point) <= pinRadius + 6)
                {
                    const Cable cable = pendingFromOutput ? Cable { pendingNode, pendingPin, view->node.id, static_cast<int>(i) }
                                                          : Cable { view->node.id, static_cast<int>(i), pendingNode, pendingPin };
                    // Dropping on an incompatible pin or one that would close a loop does nothing.
                    if (!editor.session.canConnectRack(rack.id, cable)) return;
                    const bool silentSidechain = !sidechainLinked && cable.source == ProjectSession::rackInput
                        && cable.sourcePin < static_cast<int>(nodes.front()->node.outputs.size()) && nodes.front()->node.outputs[(size_t) cable.sourcePin].sidechain;
                    // The rebuild below deletes this graph: nothing of it is touched afterwards.
                    auto& owner = editor;
                    const auto id = rack.id;
                    owner.changed(owner.session.connectRack(id, cable));
                    // An SC cable with no source yet is silent: offer the sources right away.
                    if (silentSidechain)
                        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<RackEditor>(&owner), id]
                        { if (safe != nullptr) safe->showSidechainSources(id); });
                    return;
                }
        }
    }
    // The stored position of a node whose view sits at its current bounds (inverse of resized).
    juce::Point<float> positionOf(const NodeView& view) const
    {
        const auto o = origin();
        const int spanX = std::max(1, canvasWidth - 2 * canvasMargin - nodeWidth(view.node));
        const int spanY = std::max(1, canvasHeight - 2 * canvasMargin - nodeHeight(view.node));
        return { juce::jlimit(0.0f, 1.0f, static_cast<float>(view.getX() - o.x - canvasMargin) / static_cast<float>(spanX)),
                 juce::jlimit(0.0f, 1.0f, static_cast<float>(view.getY() - o.y - canvasMargin) / static_cast<float>(spanY)) };
    }
    // The stored position that puts a typical node's centre at point (graph coordinates).
    juce::Point<float> normalisedAt(juce::Point<int> point) const
    {
        const auto local = point - origin();
        return { juce::jlimit(0.0f, 1.0f, static_cast<float>(local.x - canvasMargin - 80) / static_cast<float>(canvasWidth - 2 * canvasMargin - 160)),
                 juce::jlimit(0.0f, 1.0f, static_cast<float>(local.y - canvasMargin - 50) / static_cast<float>(canvasHeight - 2 * canvasMargin - 100)) };
    }
    juce::Point<float> visibleCentre() const
    {
        auto* scroller = viewport();
        return normalisedAt(scroller != nullptr ? scroller->getViewArea().getCentre() : getLocalBounds().getCentre());
    }
    juce::Viewport* viewport() const { return findParentComponentOfClass<juce::Viewport>(); }

    RackEditor& editor;
    ProjectSession::Rack rack;
    std::vector<std::unique_ptr<NodeView>> nodes;
    // D59.2: the rack's macros, read on every refresh, so mapped controls draw their range.
    std::vector<ProjectSession::Macro> macros;
    // D59.4: the rack's mod cables, read with the macros.
    std::vector<ProjectSession::Modulation> mods;
    bool sidechainLinked = false;
    static bool sameCable(const ProjectSession::Modulation& a, const ProjectSession::Modulation& b)
    { return a.source == b.source && a.node == b.node && a.parameter == b.parameter; }
    // A mod cable runs from its modulator's hollow pin to the control it moves (to the node's edge
    // when that control is not shown). Cables to macros are not drawn: the strip is outside the graph.
    std::pair<juce::Point<float>, juce::Point<float>> modEnds(const ProjectSession::Modulation& m) const
    {
        juce::Point<float> from, to;
        for (auto& view : nodes)
        {
            if (view->node.id == m.source) from = view->modPin();
            if (view->node.id == m.node && view->folded()) to = view->foldedCableEnd();
            else if (view->node.id == m.node)
            {
                const auto control = view->controlBounds(m.parameter);
                to = control.isEmpty() ? juce::Point<float>(static_cast<float>(view->getX()), static_cast<float>(view->getY() + 12))
                                       : (control.toFloat() + view->getPosition().toFloat()).getCentre().translated(0.0f, static_cast<float>(control.getHeight()) * 0.5f + 2.0f);
            }
        }
        return { from, to };
    }
    static juce::Path modCable(juce::Point<float> from, juce::Point<float> to)
    {
        juce::Path path;
        path.startNewSubPath(from);
        const auto pull = std::max(30.0f, std::abs(to.x - from.x) * 0.4f);
        path.cubicTo(from.translated(pull, 0.0f), to.translated(0.0f, 40.0f), to);
        return path;
    }
    static void strokeDashed(juce::Graphics& g, const juce::Path& path, float width)
    {
        juce::Path dashed;
        const float dashes[] { 5.0f, 4.0f };
        juce::PathStrokeType(width).createDashedStroke(dashed, path, dashes, 2);
        g.fillPath(dashed);
    }
    const ProjectSession::Modulation* modCableAt(juce::Point<float> point) const
    {
        for (auto& m : mods)
        {
            const auto [from, to] = modEnds(m);
            if (!from.isOrigin() && distanceToPath(modCable(from, to), point) < 5.0f) return &m;
        }
        return nullptr;
    }
    juce::Rectangle<int> shown { canvasWidth, canvasHeight };
    bool mapping() const { return editor.session.armedMacroRack() == rack.id && editor.session.armedMacro().isNotEmpty(); }
    std::pair<const ProjectSession::Macro*, const ProjectSession::MacroMapping*> mappingFor(const juce::String& node, const juce::String& parameter) const
    {
        for (auto& macro : macros)
            for (auto& entry : macro.mappings)
                if (entry.node == node && entry.parameter == parameter) return { &macro, &entry };
        return {};
    }

private:
    std::pair<juce::Point<float>, juce::Point<float>> ends(const Cable& cable) const
    {
        juce::Point<float> from, to;
        for (auto& view : nodes)
        {
            if (view->node.id == cable.source && cable.sourcePin < static_cast<int>(view->node.outputs.size()))
                from = view->pinCentre(true, cable.sourcePin);
            if (view->node.id == cable.dest && cable.destPin < static_cast<int>(view->node.inputs.size()))
                to = view->pinCentre(false, cable.destPin);
        }
        return { from, to };
    }
    bool bypassed(const juce::String& id) const
    {
        for (auto& view : nodes) if (view->node.id == id) return view->node.bypassed;
        return false;
    }
    juce::Colour pinColourOf(const ProjectSession::RackPin& pin) const
    {
        return pin.sidechain ? (pin.count > 0 && !sidechainLinked && isRailPin(pin) ? palette::disabled : palette::sidechain) : pinColour(pin.midi);
    }
    // Rack In's own SC pin (Tracktion pins 3-4), as against a Pump's Sidechain input.
    static bool isRailPin(const ProjectSession::RackPin& pin) { return pin.name == "SC"; }
    juce::Colour cableColour(const Cable& cable) const
    {
        for (auto& view : nodes)
            if (view->node.id == cable.source && cable.sourcePin < static_cast<int>(view->node.outputs.size()))
                return pinColourOf(view->node.outputs[(size_t) cable.sourcePin]);
        return pinColour(cable.midi);
    }
    static void paintPin(juce::Graphics& g, juce::Point<float> centre, juce::Colour colour, bool dim)
    {
        const auto area = juce::Rectangle<float>(pinRadius * 2, pinRadius * 2).withCentre(centre);
        g.setColour(colour.withAlpha(dim ? 0.45f : 1.0f));
        g.fillEllipse(area);
        g.setColour(palette::background);
        g.drawEllipse(area, 1.0f);
    }
    bool pending = false, pendingFromOutput = true, pendingMidi = false, panning = false, pendingMod = false;
    juce::String pendingNode;
    int pendingPin = 0;
    juce::Point<float> pendingStart, pendingEnd, marqueeStart;
    juce::Point<int> panOrigin;
    juce::Rectangle<float> marquee;
    juce::StringArray marqueeBase;
    NodeView* peeked = nullptr; // a folded node opened while a mod pin is held over it
    bool fillHover = false;
public:
    // D59.5: the Empty node a dragged plugin node would land on, and that plugin's name.
    juce::String dropEmpty, dropName;
    bool emptyRack() const { return rack.nodes.size() <= 2; }
    // A template or preset of the rack's kind dropped on an empty rack fills it. D94: a plugin from the
    // browser becomes a node where it is dropped, or takes an Empty node's place; instruments only in an
    // instrument rack.
    bool isInterestedInDragSource(const SourceDetails& details) override
    {
        if (const auto plugin = PluginList::pluginFor(details.description)) return !plugin->isInstrument || rack.instrument;
        return PresetList::isPresetDrag(details.description) && editor.session.rackIsEmpty(rack.id)
            && PresetList::dragIsInstrument(details.description) == rack.instrument;
    }
    void itemDragEnter(const SourceDetails& details) override
    {
        if (!PluginList::pluginFor(details.description)) { fillHover = true; repaint(); }
    }
    void itemDragMove(const SourceDetails& details) override
    {
        const auto plugin = PluginList::pluginFor(details.description);
        if (!plugin) return;
        juce::String over;
        for (auto& view : nodes)
            if (view->node.type == rackNode::emptyType && view->getBounds().contains(details.localPosition)) over = view->node.id;
        if (over == dropEmpty) return;
        dropEmpty = over;
        dropName = plugin->name;
        for (auto& view : nodes) if (view->node.type == rackNode::emptyType) view->repaint();
    }
    void itemDragExit(const SourceDetails&) override
    {
        fillHover = false;
        dropEmpty.clear();
        for (auto& view : nodes) if (view->node.type == rackNode::emptyType) view->repaint();
        repaint();
    }
    void itemDropped(const SourceDetails& details) override
    {
        fillHover = false;
        const auto empty = std::exchange(dropEmpty, {});
        repaint();
        if (const auto plugin = PluginList::pluginFor(details.description))
        {
            editor.changed(empty.isNotEmpty() ? editor.session.replaceRackNode(rack.id, empty, *plugin)
                                              : editor.session.addRackPlugin(rack.id, *plugin, normalisedAt(details.localPosition)));
            return;
        }
        juce::String name;
        const auto preset = PresetList::presetFor(details.description, &name);
        editor.insertPreset(preset, name, rack.id);
    }
};

//==============================================================================
RackEditor::NodeView::NodeView(Graph& owner, const Node& data) : node(data), graph(owner)
{
    setTitle(node.name);
    if (!isEnd(node))
    {
        power.setTitle(node.name + " power");
        power.setTooltip("Bypass or enable this node");
        power.setToggleState(!node.bypassed, juce::dontSendNotification);
        power.onClick = [this]
        { graph.editor.changed(graph.editor.session.setRackNodesBypassed(graph.rack.id, { node.id }, !node.bypassed)); };
        addAndMakeVisible(power);
    }
    setAlpha(node.bypassed ? 0.6f : 1.0f);
    auto& session = graph.editor.session;
    const auto value = [&](const juce::String& key) { return session.rackNodeValue(graph.rack.id, node.id, key); };
    if (node.type == rackNode::gainType)
    {
        auto& fader = knob("gain", "Gain", -60, 24, 0.0);
        fader.setSliderStyle(juce::Slider::LinearHorizontal);
        knob("pan", "Pan", -1, 1, 0.0);
        knob("width", "Width", 0, 2, 1.0);
        for (const auto& [key, title] : { std::pair { juce::String("invertLeft"), juce::String::fromUTF8("Ø L") },
                                          std::pair { juce::String("invertRight"), juce::String::fromUTF8("Ø R") } })
        {
            auto button = std::make_unique<juce::TextButton>(title);
            button->setTitle(key == "invertLeft" ? "Invert left phase" : "Invert right phase");
            button->setClickingTogglesState(false);
            button->setToggleState(value(key) != 0.0, juce::dontSendNotification);
            button->onClick = [this, key = key, raw = button.get()]
            { graph.editor.changed(graph.editor.session.setRackNodeValue(graph.rack.id, node.id, key, raw->getToggleState() ? 0.0 : 1.0)); };
            addAndMakeVisible(*button);
            controls.push_back(std::move(button));
        }
    }
    else if (node.type == rackNode::crossoverType)
    {
        display = std::make_unique<CrossoverDisplay>(graph.editor, session, graph.rack.id, node.id);
        display->onSplitMoved = [this] { sync(); };
        addAndMakeVisible(*display);
        const int bands = juce::roundToInt(value("bands"));
        for (const auto& [delta, label] : { std::pair { -1, "-" }, std::pair { 1, "+" } })
        {
            auto button = std::make_unique<juce::TextButton>(label);
            button->setTitle(delta < 0 ? "Fewer bands" : "More bands");
            button->setEnabled(bands + delta >= rackNode::minimumBands && bands + delta <= rackNode::maximumBands);
            button->onClick = [this, next = bands + delta]
            { graph.editor.changed(graph.editor.session.setRackNodeValue(graph.rack.id, node.id, "bands", next)); };
            addAndMakeVisible(*button);
            controls.push_back(std::move(button));
        }
        for (int split = 1; split < bands; ++split)
        {
            auto field = std::make_unique<juce::Label>();
            const auto key = "split" + juce::String(split);
            field->setTitle("Split " + juce::String(split));
            field->setTooltip("Split " + juce::String(split) + ": drag its line in the spectrum, or double-click to type (\"3.2k\")");
            field->setEditable(false, true, false);
            field->setJustificationType(juce::Justification::centred);
            field->setFont(style::font(style::metrics::small));
            field->setColour(juce::Label::backgroundColourId, palette::canvas);
            field->setText(hertzText(value(key)), juce::dontSendNotification);
            field->onTextChange = [this, key, raw = field.get()]
            { graph.editor.changed(graph.editor.session.setRackNodeValue(graph.rack.id, node.id, key, parseHertz(raw->getText()))); };
            addAndMakeVisible(*field);
            splitFields.push_back(std::move(field));
            fieldKeys.add(key);
        }
    }
    else if (node.type == rackNode::mixType)
        knob("wet", "Wet", 0, 1, 0.5);
    else if (node.type == rackNode::keySplitType || node.type == rackNode::velocitySplitType)
    {
        const bool keys = node.type == rackNode::keySplitType;
        auto display = std::make_unique<MidiSplitDisplay>(graph.editor, session, graph.rack.id, node.id, keys);
        display->onMoved = [this] { sync(); };
        addAndMakeVisible(*display);
        midiDisplay = std::move(display);
        if (keys)
        {
            const int zones = juce::roundToInt(value("zones"));
            for (const auto& [delta, label] : { std::pair { -1, "-" }, std::pair { 1, "+" } })
                action(label, [this, next = zones + delta]
                { graph.editor.changed(graph.editor.session.setRackNodeValue(graph.rack.id, node.id, "zones", next)); })
                    .setEnabled(zones + delta >= rackNode::minimumZones && zones + delta <= rackNode::maximumZones);
            controls[controls.size() - 2]->setTitle("Fewer zones");
            controls.back()->setTitle("More zones");
            for (int k = 1; k < zones; ++k)
                field("split" + juce::String(k), "Split " + juce::String(k), "Split " + juce::String(k) + ": drag its line on the keyboard, or double-click to type a note (\"C3\", \"F#2\")");
            knob("overlap", "Overlap", 0, 24, 0.0).setRange(0, 24, 1);
        }
        else
        {
            field("low", "Overlap low", "Lowest velocity of the overlap, where Loud starts; double-click to type");
            field("high", "Overlap high", "Highest velocity of the overlap, where Soft ends; double-click to type");
        }
        setting("law", "Crossfade law", { "Equal power", "Linear" }, "X-fade:");
    }
    else if (node.type == rackNode::velocityCurveType)
    {
        knob("curve", "Curve", -1, 1, 0.0);
        knob("min", "Min", 1, 127, 1.0).setRange(1, 127, 1);
        knob("max", "Max", 1, 127, 127.0).setRange(1, 127, 1);
        knob("random", "Random", 0, 1, 0.0);
    }
    else if (node.type == rackNode::midiFilterType)
    {
        setting("mode", "Filter mode", { "Pass", "Block" }, "Mode:");
        for (const auto& [key, title] : { std::pair { "notes", "Notes" }, std::pair { "pitchBend", "Pitch bend" },
                                          std::pair { "aftertouch", "Aftertouch" }, std::pair { "program", "Program" } })
            setting(key, title);
        for (const auto cc : session.rackNodeControllers(graph.rack.id, node.id))
            action("CC" + juce::String(cc) + juce::String::fromUTF8(" ×"), [this, cc]
            { graph.editor.changed(graph.editor.session.setRackNodeValue(graph.rack.id, node.id, "cc" + juce::String(cc), 0)); })
                .setTitle("Remove CC " + juce::String(cc));
        ccEntry = std::make_unique<juce::Label>("+ CC", "+ CC");
        ccEntry->setTitle("Add CC");
        ccEntry->setTooltip("Double-click and type a controller number (0-127) to add it to the list");
        ccEntry->setEditable(false, true, false);
        ccEntry->setJustificationType(juce::Justification::centred);
        ccEntry->setFont(style::font(style::metrics::small));
        ccEntry->setColour(juce::Label::backgroundColourId, palette::canvas);
        ccEntry->onTextChange = [this]
        {
            const auto text = ccEntry->getText().retainCharacters("0123456789");
            ccEntry->setText("+ CC", juce::dontSendNotification);
            if (text.isEmpty() || !juce::isPositiveAndBelow(text.getIntValue(), 128))
            {
                if (graph.editor.onResult) graph.editor.onResult(juce::Result::fail("Type a controller number from 0 to 127."));
                return;
            }
            graph.editor.changed(graph.editor.session.setRackNodeValue(graph.rack.id, node.id, "cc" + juce::String(text.getIntValue()), 1));
        };
        addAndMakeVisible(*ccEntry);
    }
    else if (node.type == rackNode::transposeType)
    {
        knob("semitones", "Shift", -48, 48, 0.0).setRange(-48, 48, 1);
        setting("lock", "Scale lock");
        juce::StringArray tonics;
        for (int n = 0; n < 12; ++n) tonics.add(juce::MidiMessage::getMidiNoteName(n, true, false, 3));
        setting("tonic", "Tonic", tonics, "Key:");
        setting("scale", "Scale", rackNode::TransposeNode::scaleNames(), "Scale:");
    }
    else if (node.type == rackNode::channelType)
    {
        juce::StringArray listen { "All" }, send { "Keep" };
        for (int c = 1; c <= 16; ++c) { listen.add("Ch " + juce::String(c)); send.add("Ch " + juce::String(c)); }
        setting("listen", "Listen", listen, "Listen:");
        setting("send", "Send on", send, "Send on:");
    }
    else if (node.type == rackNode::articulationType)
    {
        const int rows = juce::roundToInt(value("rows"));
        for (int r = 1; r <= rows; ++r)
        {
            const auto row = juce::String(r);
            textField("trigger" + row, "Row " + row + " trigger",
                      "The message that selects this articulation: a note (\"C0\"), a CC and its value (\"CC32 3\"), a program "
                      "(\"PC 5\", 1-128) or a channel (\"Ch 2\": that channel's notes only). Double-click to type");
            textField("out" + row, "Row " + row + " keyswitch out",
                      "Sends before the articulation's first note: F0,V50,CC1:23,CH1,PR0:0:1. Commas separate messages; "
                      "V1-V127 sets only generated keyswitch velocity (default 100), never musical-note velocity. "
                      "CH1 sets only the Sends channel (1-16). PR is Bank MSB:Bank LSB:Program (banks 0-127, programs 1-128). "
                      "Empty sends none; follows the trigger until typed. Double-click to type");
            textField("name" + row, "Row " + row + " name", "The articulation's name, also its output's; double-click to rename");
            auto colour = std::make_unique<ArticulationColourButton>();
            colour->setTitle("Row " + row + " colour");
            colour->onClick = [this, r]
            {
                auto& editor = graph.editor;
                editor.select(graph.rack.id, { node.id }, {});
                if (editor.invokeCommand) editor.invokeCommand(command::articulationColour1 + r - 1);
            };
            colour->onPopup = [this, r]
            {
                auto& editor = graph.editor;
                editor.select(graph.rack.id, { node.id }, {});
                const int id = command::articulationResetColour1 + r - 1;
                juce::PopupMenu menu;
                juce::PopupMenu::Item item("Use track colour");
                item.itemID = id;
                item.shortcutKeyDescription = editor.shortcutFor ? editor.shortcutFor(id) : juce::String();
                menu.addItem(std::move(item));
                juce::PopupMenu::Item random("Random colours for all rows");
                random.itemID = command::articulationRandomColours;
                random.shortcutKeyDescription = editor.shortcutFor ? editor.shortcutFor(command::articulationRandomColours) : juce::String();
                menu.addItem(std::move(random));
                const juce::Component::SafePointer<NodeView> safe(this);
                menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(colourButtons[(size_t) r - 1].get()), [safe, id](int result)
                {
                    if (!safe || (result != id && result != command::articulationRandomColours)) return;
                    auto& owner = safe->graph.editor;
                    owner.select(safe->graph.rack.id, { safe->node.id }, {});
                    if (owner.invokeCommand) owner.invokeCommand(result);
                });
            };
            addAndMakeVisible(*colour);
            colourButtons.push_back(std::move(colour));
            field("advance" + row, "Advance " + row,
                  "Plays this output early on clip playback and render (0-500 ms); live input never waits. Double-click to type");
            auto skip = std::make_unique<juce::ToggleButton>("Skip first note");
            skip->setTitle("Row " + row + " skip first note");
            skip->setClickingTogglesState(false);
            skip->onClick = [this, r]
            {
                auto& editor = graph.editor;
                editor.select(graph.rack.id, { node.id }, {});
                if (editor.invokeCommand) editor.invokeCommand(command::articulationSkipFirst1 + r - 1);
            };
            addAndMakeVisible(*skip);
            skipFirstButtons.push_back(std::move(skip));
        }
        for (int r = 0; r < rows; ++r)
        {
            auto& remove = action(juce::String::fromUTF8("×"), [this, r]
            { graph.editor.changed(graph.editor.session.removeArticulationRow(graph.rack.id, node.id, r)); });
            remove.setTitle("Remove row " + juce::String(r + 1));
            remove.setTooltip("Remove this articulation, its output and its cables");
            remove.setEnabled(rows > rackNode::minimumRows);
        }
        action("+ Row", [this, next = rows + 1]
        { graph.editor.changed(graph.editor.session.setRackNodeValue(graph.rack.id, node.id, "rows", next)); }).setEnabled(rows < rackNode::maximumRows);
        controls.back()->setTitle("More rows");
        activeButton = &action("Active", [this] { showArticulationMenu(); });
        activeButton->setTitle("Active articulation");
        activeButton->setTooltip("The articulation playing now; choose one to set it (automatable, so a macro can switch it)");
    }
    else if (node.type == rackNode::rangeGuardType)
    {
        midiDisplay = std::make_unique<RangeDisplay>(session, graph.rack.id, node.id);
        addAndMakeVisible(*midiDisplay);
        setting("preset", "Instrument", rackNode::RangeGuardNode::presetNames()).setTooltip("An instrument's real range; typing Low or High makes it Custom");
        field("low", "Low", "The lowest note kept; double-click to type a note (\"G2\")");
        field("high", "High", "The highest note kept; double-click to type a note (\"E6\")");
    }
    else if (node.type == rackNode::ccRemapType)
        buildCcRemap();
    else if (node.type == rackNode::arpeggiatorType)
    {
        // Board 9: the mode row with Latch; Order, Ends, octaves and direction; Rate with the knobs, Retrig at their end.
        const auto modes = rackNode::ArpeggiatorNode::modeNames();
        for (int i = 0; i < modes.size(); ++i) segment("mode", "Mode " + modes[i], modes[i], i);
        setting("latch", "Latch").setTooltip("Latch: the chord keeps playing after the keys go up, until a new chord");
        setting("order", "Order", rackNode::ArpeggiatorNode::orderNames(), "Order").setTooltip("Order: the order the held notes play in (Notes mode)");
        setting("ends", "Ends", { "Repeat", "Once" }, "Ends")
            .setTooltip("Ends: at a turn (up-down, down-up) the top and bottom notes strike twice (Repeat) or once (Once)");
        for (const auto& [delta, title] : { std::pair { -1, "Fewer octaves" }, std::pair { 1, "More octaves" } })
            action(delta < 0 ? juce::String::fromUTF8("−") : "+", [this, delta]
            {
                auto& session = graph.editor.session;
                const int next = juce::roundToInt(session.rackNodeValue(graph.rack.id, node.id, "octaves")) + delta;
                if (next >= 0 && next <= 3) graph.editor.changed(session.setRackNodeValue(graph.rack.id, node.id, "octaves", next));
                repaint();
            }).setTitle(title);
        setting("direction", "Octave direction", rackNode::ArpeggiatorNode::directionNames());
        feelKnob("Rate", rackNode::ArpeggiatorNode::rateNames(), [](int r) { return std::pow(2.0, -r); }, 4);
        knob("gate", "Gate", 0.05, 2.0, 0.7);
        knob("swing", "Swing", 0, 0.75, 0.0);
        knob("strum", "Strum", 0, 100, 0.0);
        setting("retrigger", "Retrigger", rackNode::ArpeggiatorNode::retriggerNames(), "Retrig").setTooltip("Restart the steps: never, on a fresh chord, or every bar");
        const int steps = juce::roundToInt(value("steps"));
        action(juce::String::fromUTF8("−"), [this, next = steps - 1]
        { graph.editor.changed(graph.editor.session.setRackNodeValue(graph.rack.id, node.id, "steps", next)); }).setEnabled(steps > 1);
        controls.back()->setTitle("Fewer steps");
        action("+", [this, next = steps + 1]
        { graph.editor.changed(graph.editor.session.setRackNodeValue(graph.rack.id, node.id, "steps", next)); })
            .setEnabled(steps < rackNode::ArpeggiatorNode::maximumSteps);
        controls.back()->setTitle("More steps");
        auto grid = std::make_unique<ArpStepGrid>(graph.editor, session, graph.rack.id, node.id);
        grid->onChanged = [this] { sync(); };
        addAndMakeVisible(*grid);
        midiDisplay = std::move(grid);
    }
    else if (node.type == rackNode::lfoType)
    {
        // Board 9: eight shape glyphs and Sync | Hz on one row, the shape box, Rate (one knob) Depth Phase, Retrig and Snap menus.
        const auto shapes = rackNode::LfoNode::shapeNames();
        for (int i = 0; i < shapes.size(); ++i) segment("shape", "Shape " + shapes[i], {}, i).setTooltip(shapes[i]);
        segment("sync", "Rate synced", "Sync", 1).setTooltip("Rate synced to the project grid");
        segment("sync", "Rate free", "Hz", 0).setTooltip("Rate free, in Hz");
        auto display = std::make_unique<LfoShapeDisplay>(session, graph.rack.id, node.id);
        display->onCommit = [this](const juce::Result& result) { graph.editor.changed(result); };
        lfoShape = display.get();
        addAndMakeVisible(*display);
        midiDisplay = std::move(display);
        feelKnob("Rate", rackNode::LfoNode::rateNames(), [](int r) { return std::pow(2.0, r); }, 5).setTitle("Synced rate");
        if (sliders.back().value != nullptr) sliders.back().value->setTitle("Synced rate value");
        knob("rate", "Rate", 0.01, 40.0, 1.0).setSkewFactor(0.3);
        knob("depth", "Depth", 0, 1, 1.0);
        knob("phase", "Phase", 0, 360, 0.0);
        setting("retrigger", "Retrigger", rackNode::LfoNode::retriggerNames(), "Retrig")
            .setTooltip("Retrig: Free runs on (locked to the bars when synced), On play restarts the cycle at play, On note at every note-on at the MIDI pin");
        setting("snap", "Snap", rackNode::LfoNode::snapNames(), "Snap").setTooltip("Snap custom points to a fraction of the cycle");
    }
    else if (node.type == rackNode::envelopeType)
    {
        const auto modes = rackNode::EnvelopeNode::modeNames();
        for (int i = 0; i < modes.size(); ++i) segment("mode", "Mode " + modes[i], modes[i], i);
        midiDisplay = std::make_unique<EnvelopeDisplay>(session, graph.rack.id, node.id);
        addAndMakeVisible(*midiDisplay);
        for (const auto& [key, title, high, fallback] : { std::tuple { "attack", "Attack", 5000.0, 12.0 }, std::tuple { "hold", "Hold", 5000.0, 0.0 },
                                                         std::tuple { "decay", "Decay", 5000.0, 240.0 }, std::tuple { "sustain", "Sustain", 1.0, 0.6 },
                                                         std::tuple { "release", "Release", 10000.0, 400.0 }, std::tuple { "depth", "Depth", 1.0, 0.8 } })
        {
            auto& k = knob(key, title, 0, high, fallback);
            if (high > 1.0) k.setSkewFactor(0.35);
        }
        knob("threshold", "Threshold", -60, 0, -24.0);
        segment("trigger", "Trigger Audio", "Audio", 0).setTooltip("Fire when the Audio pin crosses the threshold; release when it falls back under");
        segment("trigger", "Trigger MIDI", "MIDI", 1).setTooltip("Fire on note-on at the MIDI pin; release on the last note-off");
        setting("retrigger", "Retrigger").setTooltip("Retrigger: a new trigger restarts the attack while the envelope runs");
    }
    else if (node.type == rackNode::pumpType)
    {
        // Board 9: the trigger's own setting swaps in place on the trigger row; Lookahead is the fifth knob.
        const auto triggers = rackNode::PumpNode::triggerNames();
        for (int i = 0; i < triggers.size(); ++i)
            segment("trigger", "Trigger " + triggers[i], triggers[i], i)
                .setTooltip(i == 0 ? "Duck on the project grid, no input needed" : i == 1 ? "Duck on a hit at the Sidechain pin" : "Duck on note-ons at the MIDI pin");
        setting("rate", "Rate", rackNode::PumpNode::rateNames(), "Rate").setTooltip("The grid the pump ducks on");
        noteButton = &action("Note", [this] { showNoteMenu(); });
        noteButton->setTitle("Pump note");
        noteButton->setTooltip("The note that pumps: any note, or one");
        midiDisplay = std::make_unique<PumpDisplay>(session, graph.rack.id, node.id);
        addAndMakeVisible(*midiDisplay);
        knob("depth", "Depth", -48, 0, -12.0);
        knob("attack", "Attack", 0, 100, 2.0).setSkewFactor(0.5);
        knob("release", "Release", 10, 2000, 180.0).setSkewFactor(0.4);
        knob("curve", "Curve", -1, 1, -0.3);
        juce::StringArray tenths;
        for (int t = 0; t <= rackNode::PumpNode::maximumLookaheadTenths; ++t) tenths.add(juce::String(t / 10.0, 1) + " ms");
        // shortcut: each lookahead step restarts playback (it is the node's latency); fine for a setting moved rarely.
        stepKnob("Lookahead", tenths, 0,
                 [this] { return juce::roundToInt(graph.editor.session.rackNodeValue(graph.rack.id, node.id, "lookahead")); },
                 [this](int t) { return graph.editor.session.setRackNodeValue(graph.rack.id, node.id, "lookahead", t); })
            .setTooltip("Lookahead: delays the audio so a hit's duck starts early (0 to 10 ms); added to the track's latency");
    }
    else if (node.missing)
    {
        // D59.5: the node keeps its place, cables and state; Replace… picks an installed plugin of the same kind.
        action(juce::String::fromUTF8("Replace…"), [this]
        { graph.editor.choosePlugin(graph.rack.id, node.id, getScreenBounds()); })
            .setTooltip("Choose an installed plugin to take this missing one's place and cables; its state is dropped");
    }
    else if (node.plugin)
    {
        params.setTitle(node.name + " parameters");
        params.setTooltip("Choose the plugin parameters shown as knobs on this node, ready to map to a macro");
        params.onClick = [this] { showParamsMenu(); };
        addAndMakeVisible(params);
        const auto all = session.rackParameters(graph.rack.id, node.id);
        for (const auto& id : node.exposed)
            for (const auto& parameter : all)
                if (parameter.id == id) knob(id, parameter.name, 0, 1, 0, true);
    }
    buildModulationControls();
    sync(); // mode-dependent dimming and visibility hold from the first paint, not from the next value change
    if (isEnd(node)) return;
    // D59.4 review 3: ▾ folds the node to its header line, ▸ opens it; folding is view state, not an undo step.
    foldButton.onClick = [this] { graph.editor.changed(graph.editor.session.setRackNodesFolded(graph.rack.id, { node.id }, !foldedView)); };
    addAndMakeVisible(foldButton);
    juce::String modulatedKey;
    for (const auto& m : graph.mods) if (m.node == node.id) { modulatedKey = m.parameter; break; }
    modulatedChip.setTitle("Edit modulation of " + node.name);
    modulatedChip.setTooltip("Modulated: click to edit the modulation");
    modulatedChip.onClick = [this, modulatedKey]
    { graph.editor.editModulation(graph.rack.id, node.id, modulatedKey, modulatedChip.getScreenBounds()); };
    addChildComponent(modulatedChip);
    labelFoldButton();
    if (node.folded) showFolded(true);
}

void RackEditor::NodeView::labelFoldButton()
{
    foldButton.setButtonText(juce::String::fromUTF8(foldedView ? "▸" : "▾"));
    foldButton.setTitle(foldedView ? "Unfold node" : "Fold node");
    foldButton.setTooltip(foldedView ? "Open the node's controls" : "Fold the node to one line: power, name and its pins");
}

void RackEditor::NodeView::showFolded(bool fold)
{
    if (isEnd(node) || fold == foldedView) return;
    foldedView = fold;
    for (auto* child : getChildren())
        if (child != &power && child != &foldButton && child != &modulatedChip) child->setVisible(!fold);
    const bool modulated = std::any_of(graph.mods.begin(), graph.mods.end(), [this](const auto& m) { return m.node == node.id; });
    modulatedChip.setVisible(fold && modulated);
    labelFoldButton();
    // Opening again restores what the node's mode hides.
    if (!fold) sync();
    setSize(fold ? foldedWidth(node) : nodeWidth(node), fold ? foldedHeight(node) : nodeHeight(node));
    graph.repaint();
}

juce::String RackEditor::NodeView::getTooltip()
{
    // A folded node's pins carry no labels: the tooltip names the one under the pointer.
    if (!foldedView) return {};
    const auto mouse = getMouseXYRelative().toFloat() + getPosition().toFloat();
    for (int output = 0; output < 2; ++output)
    {
        const auto& pins = output ? node.outputs : node.inputs;
        for (size_t i = 0; i < pins.size(); ++i)
            if (pinCentre(output != 0, static_cast<int>(i)).getDistanceFrom(mouse) <= pinRadius + 4) return pins[i].name;
    }
    if (node.modulator && modPin().getDistanceFrom(mouse) <= pinRadius + 4) return "mod";
    return node.name + " (" + kindOf(node) + juce::String::fromUTF8("): double-click or ▸ to open");
}

juce::TextButton& RackEditor::NodeView::action(const juce::String& title, std::function<void()> onClick)
{
    auto button = std::make_unique<juce::TextButton>(title);
    button->setTitle(title);
    button->onClick = std::move(onClick);
    addAndMakeVisible(*button);
    auto& raw = *button;
    controls.push_back(std::move(button));
    return raw;
}

juce::TextButton& RackEditor::NodeView::setting(const juce::String& key, const juce::String& title, const juce::StringArray& options, const juce::String& prefix)
{
    auto& button = action(title, {});
    button.setTooltip(options.isEmpty() ? title + ": on or off" : title + ": click to choose");
    button.setClickingTogglesState(false);
    button.onClick = [this, key, options, raw = &button]
    {
        auto& session = graph.editor.session;
        const int current = juce::roundToInt(session.rackNodeValue(graph.rack.id, node.id, key));
        if (options.isEmpty())
        {
            graph.editor.changed(session.setRackNodeValue(graph.rack.id, node.id, key, current != 0 ? 0 : 1));
            return;
        }
        juce::PopupMenu menu;
        for (int i = 0; i < options.size(); ++i) menu.addItem(i + 1, options[i], true, i == current);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(raw),
            [safe = juce::Component::SafePointer<RackEditor>(&graph.editor), rack = graph.rack.id, id = node.id, key](int choice)
            {
                if (safe != nullptr && choice > 0) safe->changed(safe->session.setRackNodeValue(rack, id, key, choice - 1));
            });
    };
    settings.push_back({ &button, key, options, prefix });
    syncSettings();
    return button;
}

juce::TextButton& RackEditor::NodeView::segment(const juce::String& key, const juce::String& title, const juce::String& text, int option, bool flip)
{
    auto& button = action(text, {});
    button.setTitle(title);
    button.setTooltip(title);
    button.setClickingTogglesState(false);
    button.onClick = [this, key, option, flip]
    {
        auto& session = graph.editor.session;
        const int current = juce::roundToInt(session.rackNodeValue(graph.rack.id, node.id, key));
        graph.editor.changed(session.setRackNodeValue(graph.rack.id, node.id, key, flip && current == option ? 0 : option));
    };
    settings.push_back({ &button, key, {}, {}, option, flip });
    syncSettings();
    return button;
}

juce::TextButton* RackEditor::NodeView::titledControl(const juce::String& title) const
{
    for (auto& control : controls)
        if (auto* button = dynamic_cast<juce::TextButton*>(control.get()); button != nullptr && button->getTitle() == title) return button;
    return nullptr;
}

void RackEditor::NodeView::syncSettings()
{
    auto& session = graph.editor.session;
    for (auto& entry : settings)
    {
        const int value = juce::roundToInt(session.rackNodeValue(graph.rack.id, node.id, entry.key));
        if (entry.segment >= 0) entry.button->setToggleState(value == entry.segment, juce::dontSendNotification);
        else if (entry.options.isEmpty()) entry.button->setToggleState(value != 0, juce::dontSendNotification);
        else
        {
            const auto option = entry.options[juce::jlimit(0, entry.options.size() - 1, value)];
            // A menu with no name before its value shows it opens a list, as "Violin ▾" on the board.
            entry.button->setButtonText((entry.prefix.isEmpty() ? option : entry.prefix + " " + option) + juce::String::fromUTF8(" ▾"));
        }
    }
}

juce::Label& RackEditor::NodeView::field(const juce::String& key, const juce::String& title, const juce::String& tip)
{
    auto label = std::make_unique<juce::Label>();
    label->setTitle(title);
    label->setTooltip(tip);
    label->setEditable(false, true, false);
    label->setJustificationType(juce::Justification::centred);
    label->setFont(style::font(style::metrics::small));
    label->setColour(juce::Label::backgroundColourId, palette::canvas);
    auto& session = graph.editor.session;
    label->setText(session.rackValueText(graph.rack.id, node.id, key, session.rackNodeValue(graph.rack.id, node.id, key)), juce::dontSendNotification);
    label->onTextChange = [this, key, raw = label.get()]
    {
        auto& owner = graph.editor.session;
        const auto parsed = owner.parseRackParameter(graph.rack.id, node.id, key, raw->getText());
        graph.editor.changed(parsed ? owner.setRackParameterNormalised(graph.rack.id, node.id, key, *parsed)
                                    : juce::Result::fail("Type a value such as \"C3\" or \"64\"."));
    };
    addAndMakeVisible(*label);
    auto& raw = *label;
    splitFields.push_back(std::move(label));
    fieldKeys.add(key);
    return raw;
}

juce::Label& RackEditor::NodeView::textField(const juce::String& key, const juce::String& title, const juce::String& tip)
{
    auto label = std::make_unique<juce::Label>();
    label->setTitle(title);
    label->setTooltip(tip);
    label->setDescription(tip);
    label->setEditable(false, true, false);
    label->setJustificationType(juce::Justification::centredLeft);
    label->setFont(style::font(style::metrics::small));
    label->setColour(juce::Label::backgroundColourId, palette::canvas);
    label->setText(graph.editor.session.rackNodeText(graph.rack.id, node.id, key), juce::dontSendNotification);
    label->onTextChange = [this, key, raw = label.get()]
    {
        auto& session = graph.editor.session;
        const auto result = session.setRackNodeText(graph.rack.id, node.id, key, raw->getText());
        if (result.failed()) raw->setText(session.rackNodeText(graph.rack.id, node.id, key), juce::dontSendNotification);
        graph.editor.changed(result);
    };
    addAndMakeVisible(*label);
    auto& raw = *label;
    textFields.push_back(std::move(label));
    textKeys.add(key);
    return raw;
}

void RackEditor::NodeView::showArticulationMenu()
{
    auto& session = graph.editor.session;
    const int rows = juce::roundToInt(session.rackNodeValue(graph.rack.id, node.id, "rows"));
    const int playing = session.rackPlayingArticulation(graph.rack.id, node.id);
    juce::PopupMenu menu;
    for (int r = 0; r < rows; ++r) menu.addItem(r + 1, session.rackNodeText(graph.rack.id, node.id, "name" + juce::String(r + 1)), true, r == playing);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(activeButton),
        [safe = juce::Component::SafePointer<RackEditor>(&graph.editor), rack = graph.rack.id, id = node.id](int choice)
        {
            if (safe != nullptr && choice > 0) safe->changed(safe->session.setRackNodeValue(rack, id, "articulation", choice - 1));
        });
}

// One row per renamed controller: source CC, target CC, remove; "+ Row" adds the first free source.
void RackEditor::NodeView::buildCcRemap()
{
    auto& session = graph.editor.session;
    const auto rows = rackNode::CcRemapNode::parse(session.rackNodeText(graph.rack.id, node.id, "map")).value_or(std::vector<rackNode::CcRemapNode::Row> {});
    const auto commit = [this](std::vector<rackNode::CcRemapNode::Row> next)
    {
        graph.editor.changed(graph.editor.session.setRackNodeText(graph.rack.id, node.id, "map", rackNode::CcRemapNode::format(next)));
    };
    const auto ccLabel = [this](int cc, const juce::String& title, const juce::String& tip)
    {
        auto label = std::make_unique<juce::Label>();
        label->setTitle(title);
        label->setTooltip(tip);
        label->setEditable(false, true, false);
        label->setJustificationType(juce::Justification::centred);
        label->setFont(style::font(style::metrics::small));
        label->setColour(juce::Label::backgroundColourId, palette::canvas);
        label->setText("CC" + juce::String(cc), juce::dontSendNotification);
        addAndMakeVisible(*label);
        auto* raw = label.get();
        controls.push_back(std::move(label));
        return raw;
    };
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto row = juce::String(static_cast<int>(i) + 1);
        auto* from = ccLabel(rows[i].first, "Row " + row + " source", "The controller that arrives; double-click to type (0-127). A source appears in one row only");
        auto* to = ccLabel(rows[i].second, "Row " + row + " target", "The controller it becomes, value unchanged; double-click to type (0-127)");
        for (int side = 0; side < 2; ++side)
        {
            auto* label = side == 0 ? from : to;
            label->onTextChange = [this, rows, i, side, label, commit]
            {
                const auto digits = label->getText().retainCharacters("0123456789");
                if (digits.isEmpty() || digits.getIntValue() > 127)
                {
                    graph.editor.changed(juce::Result::fail("Type a controller number from 0 to 127."));
                    return;
                }
                auto next = rows;
                (side == 0 ? next[i].first : next[i].second) = digits.getIntValue();
                commit(next);
            };
        }
        action(juce::String::fromUTF8("×"), [rows, i, commit]
        {
            auto next = rows;
            next.erase(next.begin() + static_cast<std::ptrdiff_t>(i));
            commit(next);
        }).setTitle("Remove row " + row);
        remapRows.push_back({ from, to });
    }
    action("+ Row", [rows, commit]
    {
        auto next = rows;
        int free = 1;
        while (free < 128 && std::any_of(next.begin(), next.end(), [free](const auto& r) { return r.first == free; })) ++free;
        if (free < 128) next.push_back({ free, free });
        commit(next);
    }).setTitle("Add CC row");
}

void RackEditor::NodeView::showParamsMenu()
{
    auto& session = graph.editor.session;
    const auto all = session.rackParameters(graph.rack.id, node.id);
    juce::PopupMenu menu;
    menu.addSectionHeader("Show as knobs");
    // shortcut: the first 300 parameters only; a searchable list if plugins with more ever need it.
    for (int i = 0; i < static_cast<int>(std::min<size_t>(all.size(), 300)); ++i)
        menu.addItem(i + 1, all[(size_t) i].name, true, node.exposed.contains(all[(size_t) i].id));
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&params),
        [safe = juce::Component::SafePointer<RackEditor>(&graph.editor), rack = graph.rack.id, id = node.id, all, exposed = node.exposed](int choice)
        {
            if (safe == nullptr || choice <= 0) return;
            auto next = exposed;
            const auto& picked = all[(size_t) choice - 1].id;
            if (next.contains(picked)) next.removeString(picked); else next.add(picked);
            safe->changed(safe->session.setExposedParameters(rack, id, next));
        });
}

// In map mode every mappable control takes the click (the node maps it); outside it a mapped
// control ignores drags, since its value now comes from its macro.
void RackEditor::NodeView::applyMapState()
{
    const bool mapping = graph.mapping();
    for (auto& control : sliders)
    {
        const bool mapped = graph.mappingFor(node.id, control.key).first != nullptr;
        control.slider->setInterceptsMouseClicks(!mapping && !mapped, false);
    }
    for (size_t i = 0; i < splitFields.size(); ++i)
        splitFields[i]->setInterceptsMouseClicks(!mapping && graph.mappingFor(node.id, fieldKeys[(int) i]).first == nullptr, false);
    if (display) display->setInterceptsMouseClicks(!mapping, false);
    if (midiDisplay) midiDisplay->setInterceptsMouseClicks(!mapping, false);
    power.setInterceptsMouseClicks(!mapping && graph.mappingFor(node.id, ProjectSession::nodePower).first == nullptr, false);
}

juce::String RackEditor::NodeView::controlAt(juce::Point<int> point) const
{
    for (auto& control : sliders)
        if (control.key.isNotEmpty() && control.slider->isVisible() && control.slider->getBounds().expanded(3).contains(point)) return control.key;
    for (size_t i = 0; i < splitFields.size(); ++i)
        if (splitFields[i]->getBounds().contains(point)) return fieldKeys[(int) i];
    if (power.isVisible() && power.getBounds().expanded(2).contains(point)) return ProjectSession::nodePower;
    return {};
}

void RackEditor::NodeView::paintOverChildren(juce::Graphics& g)
{
    // Mapped: a solid accent edge and an arc spanning the mapped range. Mappable in map mode: dashed.
    const bool mapping = graph.mapping();
    const auto mark = [&](juce::Rectangle<float> area, const juce::String& key, bool rotary)
    {
        const auto [macro, entry] = graph.mappingFor(node.id, key);
        if (entry != nullptr)
        {
            g.setColour(palette::accent);
            g.drawRoundedRectangle(area.expanded(2.0f), 3.0f, 1.0f);
            if (rotary)
            {
                const auto start = juce::MathConstants<float>::pi * 1.2f, span = juce::MathConstants<float>::pi * 1.6f;
                const auto from = start + span * static_cast<float>(entry->at0), to = start + span * static_cast<float>(entry->at100);
                juce::Path arc;
                const auto radius = std::min(area.getWidth(), area.getHeight()) * 0.5f + 2.0f;
                arc.addCentredArc(area.getCentreX(), area.getCentreY(), radius, radius, 0.0f, std::min(from, to), std::max(from, to), true);
                g.strokePath(arc, juce::PathStrokeType(2.0f));
            }
            else
            {
                const auto x0 = area.getX() + area.getWidth() * static_cast<float>(std::min(entry->at0, entry->at100));
                const auto x1 = area.getX() + area.getWidth() * static_cast<float>(std::max(entry->at0, entry->at100));
                g.fillRect(juce::Rectangle<float>(x0, area.getBottom() + 1.0f, std::max(1.0f, x1 - x0), 2.0f));
            }
        }
        else if (mapping)
        {
            juce::Path edge;
            edge.addRoundedRectangle(area.expanded(2.0f), 3.0f);
            juce::Path dashed;
            const float dashes[] { 3.0f, 2.0f };
            juce::PathStrokeType(1.0f).createDashedStroke(dashed, edge, dashes, 2);
            g.setColour(palette::accent);
            g.fillPath(dashed);
        }
    };
    for (auto& control : sliders)
        if (control.key.isNotEmpty() && control.slider->isVisible())
            mark(control.slider->getBounds().toFloat(), control.key, control.slider->getSliderStyle() != juce::Slider::LinearHorizontal);
    for (size_t i = 0; i < splitFields.size(); ++i)
        mark(splitFields[i]->getBounds().toFloat(), fieldKeys[(int) i], false);
    if (power.isVisible()) mark(power.getBounds().toFloat(), ProjectSession::nodePower, false);
    // D59.4: modulated controls show their swing; while a mod pin is dragged, valid drops are dashed.
    auto& session = graph.editor.session;
    const auto source = graph.editor.modDragSource;
    for (auto& control : sliders)
    {
        const auto area = control.slider->getBounds().toFloat();
        if (const auto view = session.modulationView(graph.rack.id, node.id, control.key))
        {
            if (control.slider->getSliderStyle() == juce::Slider::LinearHorizontal)
            {
                g.setColour(palette::modulation);
                g.fillRect(juce::Rectangle<float>(area.getX() + area.getWidth() * static_cast<float>(view->low), area.getBottom() + 4.0f,
                                                  std::max(1.0f, area.getWidth() * static_cast<float>(view->high - view->low)), 2.0f));
                g.setColour(palette::text);
                g.fillEllipse(juce::Rectangle<float>(5.0f, 5.0f).withCentre({ area.getX() + area.getWidth() * static_cast<float>(view->live), area.getBottom() + 5.0f }));
            }
            else paintModulationRing(g, area, *view, graph.mappingFor(node.id, control.key).first != nullptr ? 6.0f : 3.0f);
        }
        if (source.isNotEmpty() && control.key.isNotEmpty() && control.slider->isVisible() && control.slider->isEnabled()
            && session.canModulate(graph.rack.id, source, node.id, control.key)) paintDropEdge(g, area);
    }
    if (source.isNotEmpty())
        for (size_t i = 0; i < splitFields.size(); ++i)
            if (splitFields[i]->isVisible() && splitFields[i]->isEnabled() && session.canModulate(graph.rack.id, source, node.id, fieldKeys[(int) i]))
                paintDropEdge(g, splitFields[i]->getBounds().toFloat());
    // Board 9: the LFO's shapes are glyphs (the name is the tooltip), drawn in an 18 x 12 box on each segment.
    if (node.type == rackNode::lfoType && !foldedView)
    {
        static const char* glyphs[] { "M1 6 C 4 -1, 6 -1, 9 6 S 14 13, 17 6", "M1 10 L5 2 L13 10 L17 2", "M1 10 L9 2 V10 L17 2",
                                      "M1 2 L9 10 V2 L17 10", "M1 10 V2 H9 V10 H17 V2", "M1 8 H5 V3 H9 V9 H13 V5 H17",
                                      "M1 8 C 4 8, 4 3, 7 3 S 11 9, 13 8 S 16 4, 17 4", "M2 10 L6 3 L10 7 L16 2" };
        for (auto& entry : settings)
            if (entry.key == "shape" && juce::isPositiveAndBelow(entry.segment, 8))
            {
                auto path = juce::Drawable::parseSVGPath(glyphs[entry.segment]);
                const auto box = entry.button->getBounds().toFloat().withSizeKeepingCentre(18.0f, 12.0f);
                path.applyTransform(juce::AffineTransform::translation(box.getX(), box.getY()));
                g.setColour(palette::text);
                g.strokePath(path, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
    }
}

void RackEditor::NodeView::syncActive()
{
    if (activeButton == nullptr) return;
    auto& session = graph.editor.session;
    const int playing = session.rackPlayingArticulation(graph.rack.id, node.id);
    const auto text = "Active: " + session.rackNodeText(graph.rack.id, node.id, "name" + juce::String(std::max(0, playing) + 1));
    if (activeButton->getButtonText() != text) activeButton->setButtonText(text);
}

void RackEditor::NodeView::sync()
{
    auto& session = graph.editor.session;
    for (auto& control : sliders)
    {
        if (!control.slider->isMouseButtonDown())
            control.slider->setValue(control.step ? control.step()
                                     : control.normalised ? session.rackParameterNormalised(graph.rack.id, node.id, control.key)
                                                          : session.rackNodeValue(graph.rack.id, node.id, control.key), juce::dontSendNotification);
        if (control.value != nullptr && !control.value->isBeingEdited())
            control.value->setText(control.slider->getTextFromValue(control.slider->getValue()), juce::dontSendNotification);
    }
    for (auto& row : targetRows)
        for (const auto& m : graph.mods)
            if (Graph::sameCable(m, row.modulation)) { row.modulation = m; row.amount->show(m.amount); }
    applyMapState();
    for (auto& control : controls)
        if (auto* button = dynamic_cast<juce::TextButton*>(control.get()); button != nullptr && button->getTitle().startsWith("Invert"))
            button->setToggleState(session.rackNodeValue(graph.rack.id, node.id,
                button->getTitle().contains("left") ? "invertLeft" : "invertRight") != 0.0, juce::dontSendNotification);
    for (size_t i = 0; i < splitFields.size(); ++i)
        if (!splitFields[i]->isBeingEdited())
        {
            const auto key = fieldKeys[(int) i];
            const auto value = session.rackNodeValue(graph.rack.id, node.id, key);
            splitFields[i]->setText(node.type == rackNode::crossoverType ? hertzText(value) : session.rackValueText(graph.rack.id, node.id, key, value),
                                    juce::dontSendNotification);
        }
    for (size_t i = 0; i < textFields.size(); ++i)
        if (!textFields[i]->isBeingEdited())
            textFields[i]->setText(session.rackNodeText(graph.rack.id, node.id, textKeys[(int) i]), juce::dontSendNotification);
    for (size_t r = 0; r < skipFirstButtons.size(); ++r)
    {
        auto& button = *skipFirstButtons[r];
        button.setToggleState(session.rackNodeValue(graph.rack.id, node.id, "skipFirst" + juce::String(static_cast<int>(r) + 1)) != 0,
                              juce::dontSendNotification);
        const auto binding = graph.editor.shortcutFor ? graph.editor.shortcutFor(command::articulationSkipFirst1 + static_cast<int>(r)) : juce::String();
        const auto tip = "Keep phrase starts on time; apply Advance only to overlapping notes on the same channel and articulation."
            + (binding.isEmpty() ? juce::String() : " (" + binding + ")");
        button.setTooltip(tip); button.setDescription(tip);
    }
    for (size_t r = 0; r < colourButtons.size(); ++r)
    {
        auto& button = *colourButtons[r];
        button.setColour(juce::TextButton::buttonColourId, session.articulationColour(graph.rack.id, node.id, node.outputs[r].via));
        const auto shortcut = [&](int id) { return graph.editor.shortcutFor ? graph.editor.shortcutFor(id) : juce::String(); };
        const auto choose = shortcut(command::articulationColour1 + static_cast<int>(r));
        const auto reset = shortcut(command::articulationResetColour1 + static_cast<int>(r));
        const auto tip = "Choose articulation colour" + (choose.isEmpty() ? juce::String() : " (" + choose + ")")
            + "; right-click: Use track colour" + (reset.isEmpty() ? juce::String() : " (" + reset + ")");
        button.setTooltip(tip); button.setDescription(tip);
    }
    syncActive();
    if (display) display->repaint();
    if (midiDisplay) midiDisplay->repaint();
    syncSettings();
    if (node.modulator) syncModulator();
    // D59.3b: strum spreads the notes of one stroke, so it only means something with chords.
    if (node.type == rackNode::arpeggiatorType)
    {
        const bool notes = juce::roundToInt(session.rackNodeValue(graph.rack.id, node.id, "mode")) == rackNode::ArpeggiatorNode::notes;
        for (auto& control : sliders)
            if (control.key == "strum") control.slider->setEnabled(!notes);
        // The order only shapes Notes mode.
        if (auto* order = titledControl("Order")) order->setEnabled(notes);
    }
    if (!isEnd(node))
    {
        const bool bypassed = session.rackParameterNormalised(graph.rack.id, node.id, ProjectSession::nodePower) < 0.5;
        if (bypassed != node.bypassed)
        {
            node.bypassed = bypassed;
            power.setToggleState(!bypassed, juce::dontSendNotification);
            setAlpha(bypassed ? 0.6f : 1.0f);
            graph.repaint();
        }
    }
    repaint();
}

juce::Slider& RackEditor::NodeView::knob(const juce::String& key, const juce::String& title, double low, double high, double fallback, bool normalised)
{
    auto slider = std::make_unique<juce::Slider>(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
    auto& session = graph.editor.session;
    slider->setTitle(title);
    slider->setRange(low, high, 0.0);
    // Every readout carries its unit and a sensible precision: dB to a tenth, pan and percent whole.
    if (normalised)
        slider->textFromValueFunction = [&session, rack = graph.rack.id, id = node.id, key](double v)
        { return session.rackParameterText(rack, id, key, v); };
    else if (rackNode::isMidiType(node.type) || node.modulator)
        slider->textFromValueFunction = [&session, rack = graph.rack.id, id = node.id, key](double v) { return session.rackValueText(rack, id, key, v); };
    else if (key == "gain") slider->textFromValueFunction = [](double v) { return juce::String(v, 1) + " dB"; };
    else if (key == "pan")
        slider->textFromValueFunction = [](double v)
        { const int amount = juce::roundToInt(std::abs(v) * 100.0); return amount == 0 ? juce::String("C") : (v < 0 ? "L " : "R ") + juce::String(amount); };
    else slider->textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v * 100.0)) + " %"; };
    slider->setValue(normalised ? session.rackParameterNormalised(graph.rack.id, node.id, key) : session.rackNodeValue(graph.rack.id, node.id, key),
                     juce::dontSendNotification);
    slider->setDoubleClickReturnValue(!normalised, fallback);
    slider->setColour(juce::Slider::rotarySliderFillColourId, palette::surface); // darker than the node, as on the boards
    // Caption and value are drawn under every node knob: no value popup or tooltip repeating them.
    slider->onDragStart = [this, title] { graph.editor.session.beginChannelGesture("Rack node " + title); };
    slider->onDragEnd = [this] { graph.editor.session.endChannelGesture(); graph.editor.changed(juce::Result::ok()); };
    slider->onValueChange = [this, key, normalised, raw = slider.get()]
    {
        auto& owner = graph.editor.session;
        const auto result = normalised ? owner.setRackParameterNormalised(graph.rack.id, node.id, key, raw->getValue())
                                       : owner.setRackNodeValue(graph.rack.id, node.id, key, raw->getValue());
        if (result.failed() && graph.editor.onResult) graph.editor.onResult(result);
        for (auto& control : sliders)
            if (control.slider == raw && control.value != nullptr) control.value->setText(raw->getTextFromValue(raw->getValue()), juce::dontSendNotification);
        repaint();
    };
    addAndMakeVisible(*slider);
    auto* raw = slider.get();
    controls.push_back(std::move(slider));
    juce::Label* line = nullptr;
    if (node.modulator)
        line = valueLine(*raw, title, [this, key](const juce::String& text)
        {
            auto& owner = graph.editor.session;
            const auto parsed = owner.parseRackParameter(graph.rack.id, node.id, key, text);
            graph.editor.changed(parsed ? owner.setRackParameterNormalised(graph.rack.id, node.id, key, *parsed)
                                        : juce::Result::fail("Type a value such as \"2.5 Hz\" or \"-18 dB\"."));
        });
    sliders.push_back({ raw, key, title, normalised, line });
    return *raw;
}

// D59.4: on a modulator a knob's one readout is the value under it, typed into on double-click; no popup beside it.
juce::Label* RackEditor::NodeView::valueLine(juce::Slider& slider, const juce::String& title, std::function<void(const juce::String&)> commit)
{
    slider.setPopupDisplayEnabled(false, false, nullptr);
    auto line = std::make_unique<juce::Label>();
    line->setTitle(title + " value");
    line->setTooltip(title + ": double-click to type a value");
    line->setEditable(false, true, false);
    line->setJustificationType(juce::Justification::centred);
    line->setFont(style::font(10.0f));
    line->setColour(juce::Label::textColourId, palette::text);
    line->setBorderSize({});
    line->setText(slider.getTextFromValue(slider.getValue()), juce::dontSendNotification);
    line->onTextChange = [commit, raw = line.get()] { commit(raw->getText()); };
    auto* result = line.get();
    addAndMakeVisible(*line);
    controls.push_back(std::move(line));
    return result;
}

// Board 9: a knob over a setting's options (Lookahead's tenths, a synced rate's note values); one undo step per drag.
juce::Slider& RackEditor::NodeView::stepKnob(const juce::String& title, const juce::StringArray& labels, int fallback,
                                             std::function<int()> read, std::function<juce::Result(int)> write)
{
    auto slider = std::make_unique<juce::Slider>(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
    auto* raw = slider.get();
    slider->setTitle(title);
    slider->setRange(0, std::max(1, labels.size() - 1), 1);
    slider->textFromValueFunction = [labels](double v) { return labels[juce::jlimit(0, labels.size() - 1, juce::roundToInt(v))]; };
    slider->setValue(read(), juce::dontSendNotification);
    slider->setDoubleClickReturnValue(true, fallback);
    slider->setColour(juce::Slider::rotarySliderFillColourId, palette::surface);
    // Caption and value are drawn under every node knob: no value popup or tooltip repeating them.
    slider->onDragStart = [this, title] { graph.editor.session.beginChannelGesture("Rack node " + title); };
    slider->onDragEnd = [this] { graph.editor.session.endChannelGesture(); graph.editor.changed(juce::Result::ok()); };
    slider->onValueChange = [this, title, read, write, raw]
    {
        const int index = juce::roundToInt(raw->getValue());
        if (index == read()) return;
        auto& owner = graph.editor.session;
        // A drag is already one gesture; a click, wheel or double-click is one of its own.
        const bool dragging = raw->isMouseButtonDown();
        if (!dragging) owner.beginChannelGesture("Rack node " + title);
        const auto result = write(index);
        if (!dragging) owner.endChannelGesture();
        if (result.failed() && graph.editor.onResult) graph.editor.onResult(result);
        for (auto& control : sliders)
            if (control.slider == raw && control.value != nullptr) control.value->setText(raw->getTextFromValue(raw->getValue()), juce::dontSendNotification);
        if (!dragging) graph.editor.changed(juce::Result::ok());
        else repaint();
    };
    addAndMakeVisible(*slider);
    controls.push_back(std::move(slider));
    juce::Label* line = nullptr;
    if (node.modulator)
        line = valueLine(*raw, title, [this, labels, raw](const juce::String& text)
        {
            // A typed value picks the option it names ("1/8 T", "2.5 ms", or "2.5" for a time).
            const auto squeeze = [](const juce::String& t) { return t.removeCharacters(" ").toLowerCase(); };
            const auto wanted = squeeze(text);
            int found = -1;
            for (int i = 0; i < labels.size() && found < 0; ++i)
                if (squeeze(labels[i]) == wanted) found = i;
            // A time typed as a number takes the nearest step ("4" is 4.0 ms).
            const auto number = wanted.upToFirstOccurrenceOf("ms", false, false);
            if (found < 0 && number.isNotEmpty() && number.containsOnly("0123456789."))
            {
                double nearest = 1.0e9;
                for (int i = 0; i < labels.size(); ++i)
                    if (squeeze(labels[i]).endsWith("ms") && std::abs(labels[i].getDoubleValue() - number.getDoubleValue()) < nearest)
                    { nearest = std::abs(labels[i].getDoubleValue() - number.getDoubleValue()); found = i; }
            }
            if (found < 0) { graph.editor.changed(juce::Result::fail("Type one of the values, such as \"" + labels[0] + "\".")); return; }
            raw->setValue(found, juce::sendNotificationSync);
        });
    sliders.push_back({ raw, {}, title, false, line, read });
    return *raw;
}

// Board 9: the synced rate as one knob over the note values and their triplet and dotted forms.
juce::Slider& RackEditor::NodeView::feelKnob(const juce::String& title, const juce::StringArray& names, double (*length)(int), int fallbackIndex)
{
    const auto steps = feelSteps(names.size(), length);
    int fallback = 0;
    for (size_t i = 0; i < steps.size(); ++i) if (steps[i] == std::pair { fallbackIndex, 0 }) fallback = static_cast<int>(i);
    const auto read = [this, steps]
    {
        auto& session = graph.editor.session;
        const std::pair current { juce::roundToInt(session.rackNodeValue(graph.rack.id, node.id, rateKey())),
                                  juce::roundToInt(session.rackNodeValue(graph.rack.id, node.id, "feel")) };
        for (size_t i = 0; i < steps.size(); ++i) if (steps[i] == current) return static_cast<int>(i);
        return 0;
    };
    return stepKnob(title, feelLabels(steps, names), fallback, read, [this, steps](int index)
    {
        auto& session = graph.editor.session;
        const auto [rate, feel] = steps[(size_t) juce::jlimit(0, static_cast<int>(steps.size()) - 1, index)];
        const auto result = session.setRackNodeValue(graph.rack.id, node.id, rateKey(), rate);
        return result.failed() ? result : session.setRackNodeValue(graph.rack.id, node.id, "feel", feel);
    });
}

void RackEditor::NodeView::resized()
{
    power.setBounds(4, 3, 16, 16);
    foldButton.setBounds(getWidth() - 20, 3, 16, 16);
    if (foldedView)
    {
        const int name = juce::roundToInt(juce::TextLayout::getStringWidth(style::font(12.0f).boldened(), node.name));
        modulatedChip.setBounds(std::min(24 + name + 4, getWidth() - 42), 5, 18, 12);
        return;
    }
    if (node.type == rackNode::gainType && sliders.size() == 3)
    {
        const auto body = getLocalBounds().withTrimmedTop(26).reduced(34, 4);
        sliders[0].slider->setBounds(body.getX(), body.getY(), body.getWidth(), 22);
        sliders[1].slider->setBounds(body.getX(), body.getY() + 36, nodeKnob, nodeKnob);
        sliders[2].slider->setBounds(body.getX() + 48, body.getY() + 36, nodeKnob, nodeKnob);
        for (auto& control : controls)
            if (auto* button = dynamic_cast<juce::TextButton*>(control.get()))
                button->setBounds(body.getRight() - (button->getTitle().contains("left") ? 64 : 30), body.getY() + 42, 28, 20);
    }
    else if (node.type == rackNode::crossoverType && display)
    {
        // The display keeps clear of the input label on the left and the band labels on the right.
        const auto body = getLocalBounds().withTrimmedTop(24).withTrimmedLeft(30).withTrimmedRight(60).withTrimmedBottom(6);
        display->setBounds(body.withHeight(body.getHeight() - 28));
        int x = body.getX();
        for (auto& control : controls)
            if (auto* button = dynamic_cast<juce::TextButton*>(control.get()))
            {
                button->setBounds(x, body.getBottom() - 22, 22, 20);
                x += 24;
            }
        x += 6;
        const int fieldWidth = splitFields.empty() ? 0 : std::min(62, (body.getRight() - x) / static_cast<int>(splitFields.size()) - 4);
        for (auto& field : splitFields)
        {
            field->setBounds(x, body.getBottom() - 22, fieldWidth, 20);
            x += fieldWidth + 4;
        }
    }
    else if (node.type == rackNode::mixType && !sliders.empty())
        sliders[0].slider->setBounds(getWidth() / 2 - nodeKnob / 2, 30, nodeKnob, nodeKnob);
    else if (rackNode::isMidiType(node.type))
        layoutMidi();
    else if (node.modulator)
        layoutModulator();
    // D59.4: value lines under a modulator's knobs, its target rows at the bottom, "~" chips on modulated controls.
    for (auto& control : sliders)
        if (control.value != nullptr)
            control.value->setBounds(control.slider->getX() - 12, control.slider->getBottom() + 12, control.slider->getWidth() + 24, 12);
    int rowY = getHeight() - 6 - static_cast<int>(targetRows.size()) * 18;
    for (auto& row : targetRows)
    {
        auto line = juce::Rectangle<int>(node.type == rackNode::lfoType ? 42 : 66, rowY, getWidth() - (node.type == rackNode::lfoType ? 42 : 66) - 46, 16);
        row.remove->setBounds(line.removeFromRight(18));
        row.edit->setBounds(line.removeFromRight(18));
        line.removeFromRight(4);
        row.amount->setBounds(line.removeFromRight(48));
        line.removeFromRight(6);
        row.name->setBounds(line);
        rowY += 18;
    }
    // The chip sits on the knob's bottom, in the gap of its sweep where no arc or pointer goes (a
    // fader's right end), so it never covers a caption or the arc's ends.
    for (auto& [chip, key] : modChips)
        for (auto& control : sliders)
            if (control.key == key)
            {
                const auto b = control.slider->getBounds();
                if (control.slider->getSliderStyle() == juce::Slider::LinearHorizontal)
                    chip->setBounds(b.getRight() + 2, b.getCentreY() - 7, 14, 14);
                else
                    chip->setBounds(b.getCentreX() - 7, b.getBottom() - 12, 14, 12);
                chip->setVisible(control.slider->isVisible());
            }
    if (node.missing && !controls.empty()) controls.front()->setBounds(8, getHeight() - 28, 76, 20);
    if (node.plugin)
    {
        params.setBounds(getWidth() - 84, 3, 60, 16);
        const int step = getWidth() / exposedPerRow;
        for (size_t i = 0; i < sliders.size(); ++i)
        {
            const int row = static_cast<int>(i) / exposedPerRow, column = static_cast<int>(i) % exposedPerRow;
            sliders[i].slider->setBounds(column * step + (step - nodeKnob) / 2, pluginBody + row * exposedRow, nodeKnob, nodeKnob);
        }
    }
}

// D59.3a: every MIDI node keeps its body between the pin label columns (MIDI in left, zones right).
void RackEditor::NodeView::layoutMidi()
{
    auto body = getLocalBounds().withTrimmedTop(26).withTrimmedBottom(6).withTrimmedLeft(42)
                    .withTrimmedRight(node.type == rackNode::articulationType ? 66 : rackNode::isSplitType(node.type) ? 52 : 42);
    const auto buttons = [&](juce::Rectangle<int> row, const std::vector<juce::Component*>& items, int gapX = 4)
    {
        if (items.empty()) return;
        const int width = (row.getWidth() - gapX * (static_cast<int>(items.size()) - 1)) / static_cast<int>(items.size());
        for (auto* item : items) { item->setBounds(row.removeFromLeft(width)); row.removeFromLeft(gapX); }
    };
    std::vector<juce::Component*> settingButtons;
    for (auto& entry : settings) settingButtons.push_back(entry.button);
    std::vector<juce::Component*> fieldViews;
    for (auto& f : splitFields) fieldViews.push_back(f.get());
    if (node.type == rackNode::keySplitType)
    {
        midiDisplay->setBounds(body.removeFromTop(64));
        body.removeFromTop(6);
        auto row = body.removeFromTop(20);
        row.removeFromLeft(38); // "Zones", painted
        for (int i = 0; i < 2 && i < static_cast<int>(controls.size()); ++i)
            if (auto* button = dynamic_cast<juce::TextButton*>(controls[(size_t) i].get())) { button->setBounds(row.removeFromLeft(22)); row.removeFromLeft(2); }
        row.removeFromLeft(36); // "Split", painted
        const int width = fieldViews.empty() ? 0 : std::min(44, (row.getWidth() - 4 * static_cast<int>(fieldViews.size())) / static_cast<int>(fieldViews.size()));
        for (auto* f : fieldViews) { f->setBounds(row.removeFromLeft(width)); row.removeFromLeft(4); }
        body.removeFromTop(6);
        auto lower = body.removeFromTop(nodeKnob);
        if (!sliders.empty()) sliders[0].slider->setBounds(lower.removeFromLeft(nodeKnob).translated(12, 0));
        lower.removeFromLeft(40);
        buttons(lower.withSizeKeepingCentre(std::min(lower.getWidth(), 140), 20), settingButtons);
    }
    else if (node.type == rackNode::velocitySplitType)
    {
        midiDisplay->setBounds(body.removeFromTop(36));
        body.removeFromTop(8);
        auto row = body.removeFromTop(20);
        row.removeFromLeft(52); // "Overlap", painted
        for (auto* f : fieldViews) { f->setBounds(row.removeFromLeft(44)); row.removeFromLeft(4); }
        body.removeFromTop(6);
        buttons(body.removeFromTop(20).withWidth(150), settingButtons);
    }
    else if (node.type == rackNode::velocityCurveType || node.type == rackNode::transposeType)
    {
        auto row = body.removeFromTop(nodeKnob + 4).withTrimmedTop(4);
        const int step = node.type == rackNode::velocityCurveType ? row.getWidth() / std::max(1, static_cast<int>(sliders.size())) : nodeKnob + 24;
        for (size_t i = 0; i < sliders.size(); ++i)
            sliders[i].slider->setBounds(row.getX() + static_cast<int>(i) * step + (step - nodeKnob) / 2, row.getY(), nodeKnob, nodeKnob);
        if (node.type == rackNode::transposeType)
        {
            auto side = getLocalBounds().withTrimmedTop(30).withTrimmedRight(42).withTrimmedLeft(42 + step + 8).withHeight(70);
            for (auto* button : settingButtons) { button->setBounds(side.removeFromTop(20)); side.removeFromTop(3); }
        }
    }
    else if (node.type == rackNode::midiFilterType)
    {
        std::vector<juce::Component*> kinds(settingButtons.begin() + 1, settingButtons.end());
        settingButtons.front()->setBounds(body.removeFromTop(20).withWidth(110));
        body.removeFromTop(4);
        buttons(body.removeFromTop(20), { kinds[0], kinds[1] });
        body.removeFromTop(3);
        buttons(body.removeFromTop(20), { kinds[2], kinds[3] });
        body.removeFromTop(6);
        // CC chips, then the "+ CC" field, wrapping as wide as the body.
        std::vector<juce::Component*> chips;
        for (auto& control : controls)
            if (control->getTitle().startsWith("Remove CC")) chips.push_back(control.get());
        if (ccEntry) chips.push_back(ccEntry.get());
        int x = body.getX(), y = body.getY();
        for (auto* chip : chips)
        {
            if (x + 52 > body.getRight()) { x = body.getX(); y += 23; }
            chip->setBounds(x, y, 52, 20);
            x += 56;
        }
    }
    else if (node.type == rackNode::channelType)
        for (auto* button : settingButtons) { button->setBounds(body.removeFromTop(20)); body.removeFromTop(4); }
    else if (node.type == rackNode::articulationType)
    {
        // Each row beside its output pin: trigger, keyswitch out, name, advance, remove.
        for (size_t r = 0; r < splitFields.size(); ++r)
        {
            auto row = juce::Rectangle<int>(body.getX(), pinsTop(true) + static_cast<int>(r) * pinStep - 4, body.getWidth(), pinStep - 2);
            controls[r]->setBounds(row.removeFromRight(18));
            row.removeFromRight(2);
            textFields[r * 3]->setBounds(row.removeFromLeft(58));
            row.removeFromLeft(4);
            textFields[r * 3 + 1]->setBounds(row.removeFromLeft(sendsWidth(node)));
            row.removeFromLeft(4);
            skipFirstButtons[r]->setBounds(row.removeFromRight(130));
            row.removeFromRight(4);
            splitFields[r]->setBounds(row.removeFromRight(56));
            row.removeFromRight(4);
            colourButtons[r]->setBounds(row.removeFromLeft(24));
            row.removeFromLeft(4);
            textFields[r * 3 + 2]->setBounds(row);
        }
        auto lower = juce::Rectangle<int>(body.getX(), pinsTop(true) + static_cast<int>(splitFields.size()) * pinStep + 4, body.getWidth(), 20);
        controls[splitFields.size()]->setBounds(lower.removeFromLeft(56));
        lower.removeFromLeft(12);
        if (activeButton) activeButton->setBounds(lower);
    }
    else if (node.type == rackNode::rangeGuardType)
    {
        midiDisplay->setBounds(body.removeFromTop(34));
        body.removeFromTop(8);
        auto row = body.removeFromTop(20);
        if (!settingButtons.empty()) settingButtons.front()->setBounds(row.removeFromLeft(92));
        row.removeFromLeft(34);
        if (fieldViews.size() == 2)
        {
            fieldViews[0]->setBounds(row.removeFromLeft(40));
            row.removeFromLeft(34);
            fieldViews[1]->setBounds(row.removeFromLeft(40));
        }
    }
    else if (node.type == rackNode::ccRemapType)
    {
        // Rows: source ▸ target ×, then "+ Row".
        int y = body.getY() + 2;
        size_t button = 0;
        std::vector<juce::Component*> buttonsInOrder;
        for (auto& control : controls)
            if (dynamic_cast<juce::TextButton*>(control.get()) != nullptr) buttonsInOrder.push_back(control.get());
        for (auto& [from, to] : remapRows)
        {
            auto row = juce::Rectangle<int>(body.getX(), y, body.getWidth(), 20);
            from->setBounds(row.removeFromLeft(56));
            row.removeFromLeft(18);
            to->setBounds(row.removeFromLeft(56));
            row.removeFromLeft(6);
            if (button < buttonsInOrder.size()) buttonsInOrder[button++]->setBounds(row.removeFromLeft(20));
            y += 22;
        }
        if (button < buttonsInOrder.size()) buttonsInOrder[button]->setBounds(body.getX(), y + 4, 60, 20);
    }
    else if (node.type == rackNode::arpeggiatorType)
    {
        // Board 9: two rows of settings, the knob row, then the steps.
        const auto widthOf = [](juce::TextButton* b)
        { return std::max(22, juce::roundToInt(juce::TextLayout::getStringWidth(style::font(style::metrics::small), b->getButtonText())) + 16); };
        const auto modes = rackNode::ArpeggiatorNode::modeNames();
        auto row = body.removeFromTop(20);
        if (auto* latch = titledControl("Latch")) latch->setBounds(row.removeFromRight(56));
        for (const auto& mode : modes)
            if (auto* b = titledControl("Mode " + mode)) { b->setBounds(row.removeFromLeft(widthOf(b))); row.removeFromLeft(3); }
        body.removeFromTop(8);
        row = body.removeFromTop(20);
        if (auto* order = titledControl("Order")) order->setBounds(row.removeFromLeft(118));
        row.removeFromLeft(4);
        if (auto* ends = titledControl("Ends")) ends->setBounds(row.removeFromLeft(94));
        if (auto* direction = titledControl("Octave direction")) direction->setBounds(row.removeFromRight(58));
        row.removeFromRight(6);
        if (auto* more = titledControl("More octaves")) more->setBounds(row.removeFromRight(22));
        row.removeFromRight(20); // the octave count, painted
        if (auto* fewer = titledControl("Fewer octaves")) fewer->setBounds(row.removeFromRight(22));
        body.removeFromTop(8);
        auto knobs = body.removeFromTop(nodeKnob + 26);
        if (auto* retrigger = titledControl("Retrigger")) retrigger->setBounds(knobs.getRight() - 100, knobs.getY() + 7, 100, 20);
        for (auto& control : sliders) control.slider->setBounds(knobs.removeFromLeft(52).withSizeKeepingCentre(nodeKnob, nodeKnob).withY(knobs.getY()));
        body.removeFromTop(8);
        // Steps − n + over the grid, its key on the right of the same line.
        auto stepsRow = body.removeFromTop(20);
        stepsRow.removeFromLeft(38); // "Steps", painted
        if (auto* fewer = titledControl("Fewer steps")) fewer->setBounds(stepsRow.removeFromLeft(22));
        stepsRow.removeFromLeft(20); // the count, painted
        if (auto* more = titledControl("More steps")) more->setBounds(stepsRow.removeFromLeft(22));
        body.removeFromTop(4);
        if (midiDisplay) midiDisplay->setBounds(body);
    }
}

// D59.4: the modulators' rows, as the "D59.4 · Modulators" board. Pin labels keep their column on the
// left (MIDI, Audio, Sidechain) and on the right (Out, mod); the controls fill the body between.
void RackEditor::NodeView::layoutModulator()
{
    const bool lfo = node.type == rackNode::lfoType, envelope = node.type == rackNode::envelopeType;
    auto body = getLocalBounds().withTrimmedTop(26).withTrimmedBottom(6).withTrimmedLeft(lfo ? 42 : 66).withTrimmedRight(node.outputs.empty() ? 46 : 60);
    const auto font = style::font(style::metrics::small);
    const auto widthOf = [&](juce::TextButton* b) { return std::max(22, juce::roundToInt(juce::TextLayout::getStringWidth(font, b->getButtonText())) + 14); };
    // Buttons sized to their text, wrapping onto new rows; the area loses the rows used.
    const auto chips = [&](juce::Rectangle<int>& area, const std::vector<juce::TextButton*>& items, int indent = 0)
    {
        auto row = area.removeFromTop(20).withTrimmedLeft(indent);
        for (auto* item : items)
        {
            if (item == nullptr) continue;
            const int w = widthOf(item);
            if (w > row.getWidth() && row.getX() > area.getX() + indent) { area.removeFromTop(4); row = area.removeFromTop(20).withTrimmedLeft(indent); }
            item->setBounds(row.removeFromLeft(w));
            row.removeFromLeft(3);
        }
        return row;
    };
    const auto titled = [this](const juce::String& prefix)
    {
        std::vector<juce::TextButton*> found;
        for (auto& entry : settings) if (entry.button->getTitle().startsWith(prefix)) found.push_back(entry.button);
        return found;
    };
    const auto knobs = [&](juce::Rectangle<int> row, int column)
    {
        for (auto& control : sliders)
            control.slider->setBounds(row.removeFromLeft(column).withSizeKeepingCentre(nodeKnob, nodeKnob).withY(row.getY()));
    };
    if (lfo)
    {
        // Board 9: the shape glyphs on the left, Sync | Hz on the right of the same row.
        auto row = body.removeFromTop(20);
        for (auto* sync : { titledControl("Rate free"), titledControl("Rate synced") })
            if (sync != nullptr) { sync->setBounds(row.removeFromRight(widthOf(sync))); row.removeFromRight(3); }
        for (auto* shape : titled("Shape ")) { shape->setBounds(row.removeFromLeft(24)); row.removeFromLeft(2); }
        body.removeFromTop(8);
        if (midiDisplay) midiDisplay->setBounds(body.removeFromTop(64));
        body.removeFromTop(8);
        auto knobRow = body.removeFromTop(nodeKnob + 26);
        auto side = knobRow.removeFromRight(110);
        if (auto* retrigger = titledControl("Retrigger")) retrigger->setBounds(side.removeFromTop(20));
        side.removeFromTop(4);
        if (auto* snap = titledControl("Snap")) snap->setBounds(side.removeFromTop(20));
        // The synced and the free Rate share the first place; the mode shows one of them.
        const auto first = knobRow.removeFromLeft(52).withSizeKeepingCentre(nodeKnob, nodeKnob).withY(knobRow.getY());
        for (auto& control : sliders)
            if (control.step || control.key == "rate") control.slider->setBounds(first);
            else control.slider->setBounds(knobRow.removeFromLeft(52).withSizeKeepingCentre(nodeKnob, nodeKnob).withY(knobRow.getY()));
    }
    else if (envelope)
    {
        auto top = chips(body, titled("Mode "));
        juce::ignoreUnused(top);
        body.removeFromTop(4);
        if (midiDisplay) midiDisplay->setBounds(body.removeFromTop(64));
        body.removeFromTop(6);
        knobs(body.removeFromTop(58), body.getWidth() / std::max(1, static_cast<int>(sliders.size())));
        body.removeFromTop(4);
        auto row = chips(body, titled("Trigger "), 46); // "Trigger", painted
        row.removeFromLeft(5);
        if (auto* retrigger = titledControl("Retrigger")) retrigger->setBounds(row.removeFromRight(70));
    }
    else
    {
        // Board 9: the trigger's own setting on the right of the trigger row, swapped in place.
        auto row = chips(body, titled("Trigger "));
        for (auto* own : { titledControl("Rate"), noteButton })
            if (own != nullptr) own->setBounds(row.withTrimmedLeft(row.getWidth() - widthOf(own) - 10));
        body.removeFromTop(8);
        if (midiDisplay) midiDisplay->setBounds(body.removeFromTop(64));
        body.removeFromTop(8);
        knobs(body.removeFromTop(nodeKnob + 26), 56);
    }
}

void RackEditor::NodeView::syncModulator()
{
    auto& session = graph.editor.session;
    const auto value = [&](const char* key) { return juce::roundToInt(session.rackNodeValue(graph.rack.id, node.id, key)); };
    const auto enable = [this](const juce::String& key, bool on)
    {
        for (auto& control : sliders)
            if (control.key == key)
            {
                control.slider->setEnabled(on);
                if (control.value != nullptr) control.value->setEnabled(on);
            }
        for (size_t i = 0; i < splitFields.size(); ++i) if (fieldKeys[(int) i] == key) splitFields[i]->setEnabled(on);
    };
    if (node.type == rackNode::lfoType)
    {
        const bool synced = value("sync") != 0, custom = value("shape") == rackNode::LfoNode::custom;
        // One Rate knob: the note values when synced, Hz when free. A folded node shows none of them.
        for (auto& control : sliders)
            if (control.step || control.key == "rate")
            {
                const bool shown = !foldedView && (control.step ? synced : !synced);
                control.slider->setVisible(shown);
                if (control.value != nullptr) control.value->setVisible(shown);
            }
        if (auto* snap = titledControl("Snap")) snap->setEnabled(custom);
        if (lfoShape != nullptr) lfoShape->reload();
    }
    else if (node.type == rackNode::envelopeType)
    {
        const int mode = value("mode");
        const bool follow = mode == rackNode::EnvelopeNode::follow;
        enable("hold", mode == rackNode::EnvelopeNode::ahdsr);
        enable("decay", !follow);
        enable("sustain", mode >= rackNode::EnvelopeNode::ads);
        enable("release", follow || mode >= rackNode::EnvelopeNode::adsr);
        enable("threshold", !follow && value("trigger") == rackNode::EnvelopeNode::audio);
        for (auto& entry : settings) if (entry.key == "trigger" || entry.key == "retrigger") entry.button->setEnabled(!follow);

    }
    else if (node.type == rackNode::pumpType)
    {
        // The trigger's own setting swaps in place: Rate on the grid, Note for MIDI, nothing for the sidechain.
        const int trigger = value("trigger"), note = value("note");
        if (auto* rate = titledControl("Rate")) rate->setVisible(!foldedView && trigger == rackNode::PumpNode::grid);
        if (noteButton != nullptr)
        {
            noteButton->setVisible(!foldedView && trigger == rackNode::PumpNode::midiNote);
            noteButton->setButtonText((note < 0 ? juce::String("Note Any") : "Note " + rackNode::noteName(note)) + juce::String::fromUTF8(" ▾"));
        }
    }
}

void RackEditor::NodeView::showNoteMenu()
{
    juce::PopupMenu menu;
    const int current = juce::roundToInt(graph.editor.session.rackNodeValue(graph.rack.id, node.id, "note"));
    menu.addItem(1, "Any note", true, current < 0);
    for (int octave = 0; octave < 11; ++octave)
    {
        juce::PopupMenu notes;
        for (int n = octave * 12; n < std::min(128, octave * 12 + 12); ++n) notes.addItem(n + 2, rackNode::noteName(n), true, n == current);
        menu.addSubMenu(rackNode::noteName(octave * 12) + juce::String::fromUTF8(" – ") + rackNode::noteName(std::min(127, octave * 12 + 11)), notes);
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(noteButton),
        [safe = juce::Component::SafePointer<RackEditor>(&graph.editor), rack = graph.rack.id, id = node.id](int choice)
        {
            if (safe != nullptr && choice > 0) safe->changed(safe->session.setRackNodeValue(rack, id, "note", choice - 2));
        });
}

juce::Rectangle<int> RackEditor::NodeView::controlBounds(const juce::String& key) const
{
    for (auto& control : sliders) if (control.key == key && control.slider->isVisible()) return control.slider->getBounds();
    for (size_t i = 0; i < splitFields.size(); ++i) if (fieldKeys[(int) i] == key && splitFields[i]->isVisible()) return splitFields[i]->getBounds();
    return {};
}

void RackEditor::NodeView::paint(juce::Graphics& g)
{
    const bool selected = graph.editor.focused == graph.rack.id && graph.editor.nodeSelection.contains(node.id);
    const auto area = getLocalBounds().toFloat();
    if (isEnd(node))
    {
        // A rail on the visible edge: a faint band, a divider toward the graph and the pin labels.
        const bool input = node.id == ProjectSession::rackInput;
        g.setColour(palette::canvas.withAlpha(0.85f));
        g.fillRect(area);
        g.setColour(palette::divider);
        g.fillRect(input ? area.getRight() - 1.0f : 0.0f, 0.0f, 1.0f, area.getHeight());
        g.setFont(style::font(10.0f));
        g.setColour(palette::secondary);
        const auto& pins = input ? node.outputs : node.inputs;
        for (size_t i = 0; i < pins.size(); ++i)
        {
            g.setColour(pins[i].sidechain && !graph.sidechainLinked ? palette::disabled : palette::secondary);
            g.drawText(pins[i].sidechain ? pins[i].name + juce::String::fromUTF8(" ▾") : pins[i].name, input ? 2 : 10,
                       pinsTop(input) + static_cast<int>(i) * pinStep - 3, getWidth() - 12, 14,
                       input ? juce::Justification::centredRight : juce::Justification::centredLeft, true);
        }
        g.setFont(style::font(9.0f).boldened());
        g.drawText(input ? "IN" : "OUT", 0, 6, getWidth(), 12, juce::Justification::centred, false);
        return;
    }
    g.setColour(palette::field);
    g.fillRoundedRectangle(area, 2.0f);
    const bool empty = node.type == rackNode::emptyType, target = empty && graph.dropEmpty == node.id;
    if (empty)
    {
        // D59.5: a dashed edge says "nothing here yet"; accent while a plugin node is held over it.
        juce::Path edge;
        edge.addRoundedRectangle(area.reduced(0.5f), 2.0f);
        const float dashes[] { 4.0f, 3.0f };
        juce::PathStrokeType(1.0f).createDashedStroke(edge, edge, dashes, 2);
        g.setColour(target ? palette::accent : palette::barLine);
        g.fillPath(edge);
    }
    else
    {
        g.setColour(node.missing ? palette::danger : palette::divider);
        g.drawRoundedRectangle(area.reduced(0.5f), 2.0f, 1.0f);
    }
    if (selected)
    {
        // The shared selection cue: a 1.5 px accent edge at 80 % inside the bounds.
        g.setColour(palette::accent.withAlpha(0.8f));
        g.drawRoundedRectangle(area.reduced(0.75f), 2.0f, 1.5f);
    }
    if (foldedView)
    {
        // One line: power, name (and the "~" chip), ▸; the pins sit on the edges, unlabelled.
        g.setColour(node.bypassed ? palette::secondary : palette::text);
        g.setFont(style::font(12.0f).boldened());
        const int right = modulatedChip.isVisible() ? modulatedChip.getX() - 4 : getWidth() - 22;
        g.drawText(node.name, 24, 3, right - 24, 16, juce::Justification::centredLeft, true);
        return;
    }
    // The kind on the right takes the room its text needs ("FX · modulator"), the name the rest.
    const auto kind = kindOf(node);
    const int kindWidth = std::max(56, juce::roundToInt(juce::TextLayout::getStringWidth(style::font(10.0f), kind)) + 4);
    g.setColour(node.bypassed ? palette::secondary : palette::text);
    g.setFont(style::font(12.0f).boldened());
    g.drawText(node.name, 24, 3, getWidth() - kindWidth - 46, 16, juce::Justification::centredLeft, true);
    g.setFont(style::font(10.0f));
    g.setColour(node.missing ? palette::danger : palette::secondary);
    if (!params.isVisible()) g.drawText(kind, getWidth() - kindWidth - 24, 3, kindWidth, 16, juce::Justification::centredRight, true);
    // Pin labels stay inside their own column, clear of the body, so they never overlap a control.
    constexpr int labelWidth = 56;
    for (size_t i = 0; i < node.inputs.size(); ++i)
        g.drawText(node.inputs[i].name, 7, pinsTop(false) + static_cast<int>(i) * pinStep - 3, labelWidth, 14, juce::Justification::centredLeft, true);
    for (size_t i = 0; i < node.outputs.size(); ++i)
        g.drawText(node.outputs[i].name, getWidth() - labelWidth - 7, pinsTop(true) + static_cast<int>(i) * pinStep - 3, labelWidth, 14,
                   juce::Justification::centredRight, true);
    if (empty && !foldedView)
    {
        const auto body = getLocalBounds().withTrimmedTop(pinTop - 4).reduced(44, 0);
        g.setFont(style::font(11.0f));
        if (target)
        {
            g.setColour(palette::accent);
            g.drawFittedText("Release to place " + graph.dropName, body, juce::Justification::centred, 2);
        }
        else
        {
            g.setColour(palette::secondary);
            g.drawText("Drop a plugin", body.withHeight(body.getHeight() / 2), juce::Justification::centredBottom, false);
            g.setFont(style::font(10.0f));
            g.drawText("or click to choose", body.withTrimmedTop(body.getHeight() / 2 + 1), juce::Justification::centredTop, false);
        }
    }
    if (node.missing)
    {
        g.setColour(palette::danger);
        g.setFont(style::font(10.0f));
        g.drawText(juce::String::fromUTF8("Missing · audio passes · state kept"), 8, getHeight() - 46, getWidth() - 16, 14, juce::Justification::centredLeft, true);
    }
    else if (node.plugin)
    {
        // The plugin's format as a large centred badge: VST3 or AU at a glance.
        const auto badge = juce::Rectangle<float>(54, 26).withCentre({ area.getCentreX(), (pinTop + pluginBody) / 2.0f + 2.0f });
        g.setColour(node.missing ? palette::danger.withAlpha(0.18f) : palette::canvas);
        g.fillRoundedRectangle(badge, 2.0f);
        g.setColour(node.missing ? palette::danger : palette::secondary);
        g.drawRoundedRectangle(badge, 2.0f, 1.0f);
        g.setFont(style::font(14.0f).boldened());
        g.drawText(node.missing ? "?" : formatBadge(node.format), badge, juce::Justification::centred, false);
    }
    if (node.type == rackNode::gainType && !sliders.empty())
    {
        g.setColour(palette::secondary);
        g.setFont(style::font(10.0f));
        g.drawText(sliders[0].slider->getTextFromValue(sliders[0].slider->getValue()), sliders[0].slider->getBounds().translated(0, 18).withHeight(12),
                   juce::Justification::centred, false);
    }
    g.setColour(palette::secondary);
    g.setFont(style::font(10.0f));
    // D59.3b captions the controls need beside them.
    if (node.type == rackNode::articulationType && textFields.size() >= 3 && !splitFields.empty())
    {
        const auto caption = [&](const juce::Component& under, const juce::String& text)
        { g.drawText(text, under.getX() + 2, pinTop - 3, under.getWidth(), 14, juce::Justification::centredLeft, false); };
        caption(*textFields[0], "Trigger");
        caption(*textFields[1], "Sends");
        const auto& swatch = *colourButtons[0];
        g.drawText("Colour", swatch.getX(), pinTop - 3, 36, 14, juce::Justification::centredLeft, false);
        const auto name = textFields[2]->getBounds();
        g.drawText("Articulation", name.getX() + 12, pinTop - 3, name.getWidth() - 12, 14, juce::Justification::centredLeft, false);
        caption(*splitFields[0], "Advance");
    }
    const auto captionLeft = [&](const juce::Component& c, const juce::String& text, int width)
    { g.drawText(text, c.getX() - width - 4, c.getY(), width, c.getHeight(), juce::Justification::centredRight, false); };
    if (node.type == rackNode::keySplitType && controls.size() >= 2)
    {
        captionLeft(*controls[0], "Zones", 34);
        if (!splitFields.empty()) captionLeft(*splitFields[0], "Split", 32);
    }
    if (node.type == rackNode::velocitySplitType && !splitFields.empty()) captionLeft(*splitFields[0], "Overlap", 48);
    if (node.type == rackNode::arpeggiatorType)
    {
        if (auto* fewer = titledControl("Fewer octaves"))
        {
            captionLeft(*fewer, "Oct", 26);
            g.drawText(juce::String(juce::roundToInt(graph.editor.session.rackNodeValue(graph.rack.id, node.id, "octaves")) + 1),
                       fewer->getRight(), fewer->getY(), 20, fewer->getHeight(), juce::Justification::centred, false);
        }
    }
    if (node.type == rackNode::rangeGuardType && splitFields.size() == 2)
        for (size_t i = 0; i < 2; ++i)
            g.drawText(i == 0 ? "Low" : "High", splitFields[i]->getBounds().translated(-34, 0).withWidth(30), juce::Justification::centredRight, false);
    if (node.type == rackNode::ccRemapType)
        for (const auto& [from, to] : remapRows)
            g.drawText(juce::String::fromUTF8("▸"), juce::Rectangle<int>(from->getRight(), from->getY(), to->getX() - from->getRight(), from->getHeight()),
                       juce::Justification::centred, false);
    if (node.type == rackNode::arpeggiatorType)
        for (auto& control : controls)
            if (auto* b = dynamic_cast<juce::TextButton*>(control.get()); b != nullptr && b->getTitle() == "Fewer steps")
            {
                captionLeft(*b, "Steps", 34);
                g.drawText(juce::String(juce::roundToInt(graph.editor.session.rackNodeValue(graph.rack.id, node.id, "steps"))),
                           b->getBounds().translated(b->getWidth(), 0).withWidth(20), juce::Justification::centred, false);
                // The grid's key on the same line: bar height is velocity, r rests, t ties.
                g.drawText(juce::String::fromUTF8("bar = velocity · r rest · t tie"), b->getX(), b->getY(), getWidth() - b->getX() - 46, b->getHeight(),
                           juce::Justification::centredRight, false);
            }
    if (node.modulator)
    {
        // D59.4: name and value on their own lines under each knob; captions beside their rows; the mod output's label.
        for (auto& control : sliders)
        {
            g.setColour(control.slider->isEnabled() ? palette::secondary : palette::disabled);
            const auto under = juce::Rectangle<int>(control.slider->getX() - 12, control.slider->getBottom() + 1, control.slider->getWidth() + 24, 12);
            if (control.slider->isVisible()) g.drawText(control.title, under, juce::Justification::centred, false);
        }
        g.setColour(palette::secondary);
        const auto firstOf = [this](const juce::String& prefix) -> juce::Component*
        {
            for (auto& entry : settings) if (entry.button->getTitle().startsWith(prefix)) return entry.button;
            return nullptr;
        };
        if (auto* trigger = node.type == rackNode::envelopeType ? firstOf("Trigger ") : nullptr) captionLeft(*trigger, "Trigger", 42);
        g.drawText("mod", getWidth() - labelWidth - 7, pinsTop(true) + static_cast<int>(node.outputs.size()) * pinStep - 3, labelWidth, 14,
                   juce::Justification::centredRight, false);
        return;
    }
    // Board 9: every knob's caption, then its value, on two lines under it.
    for (auto& control : sliders)
        if (control.slider->getSliderStyle() != juce::Slider::LinearHorizontal && control.slider->isVisible())
        {
            const auto under = juce::Rectangle<int>(control.slider->getX() - 12, control.slider->getBottom() + 1, control.slider->getWidth() + 24, 12);
            g.setColour(control.slider->isEnabled() ? palette::secondary : palette::disabled);
            g.drawText(control.title, under, juce::Justification::centred, false);
            g.setColour(control.slider->isEnabled() ? palette::text : palette::disabled);
            g.drawText(control.slider->getTextFromValue(control.slider->getValue()), under.translated(0, 12), juce::Justification::centred, false);
        }
}

void RackEditor::NodeView::showMenu()
{
    juce::PopupMenu menu;
    const bool several = graph.editor.nodeSelection.size() > 1;
    const auto binding = [this](int id)
    {
        const auto key = graph.editor.shortcutFor ? graph.editor.shortcutFor(id) : juce::String();
        return key == "Unassigned" ? juce::String() : key;
    };
    menu.addItem(1, node.bypassed ? "Enable node" : "Bypass node");
    menu.addItem(2, "Open plugin window", node.plugin && !node.missing);
    if (node.missing || node.type == rackNode::emptyType)
    {
        juce::PopupMenu::Item replace(node.missing ? juce::String::fromUTF8("Replace…") : juce::String::fromUTF8("Choose a plugin…"));
        replace.itemID = 5;
        if (node.missing) replace.shortcutKeyDescription = binding(command::rackReplaceMissing);
        menu.addItem(std::move(replace));
    }
    juce::PopupMenu::Item duplicate(several ? "Duplicate nodes" : "Duplicate node");
    duplicate.itemID = 4;
    duplicate.shortcutKeyDescription = binding(command::duplicate);
    menu.addItem(std::move(duplicate));
    juce::PopupMenu::Item remove(several ? "Delete nodes" : "Delete node");
    remove.itemID = 3;
    remove.shortcutKeyDescription = binding(command::deleteSelection);
    menu.addItem(std::move(remove));
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
        [safe = juce::Component::SafePointer<RackEditor>(&graph.editor), self = juce::Component::SafePointer<NodeView>(this), rack = graph.rack.id, id = node.id,
         bypassed = node.bypassed](int choice)
        {
            if (safe == nullptr || choice == 0) return;
            auto& session = safe->session;
            if (choice == 1) safe->changed(session.setRackNodesBypassed(rack, safe->nodeSelection.isEmpty() ? juce::StringArray { id } : safe->nodeSelection, !bypassed));
            else if (choice == 2) safe->changed(session.showRackNodeEditor(rack, id));
            else if (choice == 3) safe->deleteSelection();
            else if (choice == 4) safe->duplicateSelection();
            else if (choice == 5) safe->choosePlugin(rack, id, self != nullptr ? self->getScreenBounds() : safe->getScreenBounds());
        });
}

void RackEditor::NodeView::mouseDown(const juce::MouseEvent& event)
{
    graph.grabKeyboardFocus();
    const auto inGraph = event.getEventRelativeTo(&graph).position;
    cableDrag = graph.beginCable(inGraph);
    if (cableDrag) return;
    auto& editor = graph.editor;
    // A rail is not a node: a click on it beside its pins only clears the selection; Rack In's SC
    // label opens its sidechain sources (D59.4).
    if (isEnd(node))
    {
        editor.select(graph.rack.id, {}, {});
        if (node.id == ProjectSession::rackInput)
            for (size_t i = 0; i < node.outputs.size(); ++i)
                if (node.outputs[i].sidechain && std::abs(event.y - (pinsTop(true) + static_cast<int>(i) * pinStep + 4)) <= 9) showSidechainMenu();
        return;
    }
    // D59.4: the end of a modulated knob's arc drags its one source's amount.
    for (auto& control : sliders)
    {
        const auto view = editor.session.modulationView(graph.rack.id, node.id, control.key);
        if (!view || control.slider->getSliderStyle() == juce::Slider::LinearHorizontal) continue;
        std::vector<const ProjectSession::Modulation*> sources;
        for (auto& m : graph.mods) if (m.node == node.id && m.parameter == control.key) sources.push_back(&m);
        if (sources.size() != 1) continue;
        const auto area = control.slider->getBounds().toFloat();
        const auto radius = std::min(area.getWidth(), area.getHeight()) * 0.5f + (graph.mappingFor(node.id, control.key).first != nullptr ? 6.0f : 3.0f);
        const auto end = sources.front()->amount >= 0 ? view->high : view->low;
        if (onSweep(area, radius, end).getDistanceFrom(event.position) <= 6.0f)
        {
            arcDrag = { control.key, *sources.front(), view->base, true };
            editor.session.beginChannelGesture("Modulation amount");
            return;
        }
    }
    // D59.2: in map mode a click on a control maps it; outside it a mapped control selects its macro.
    if (const auto key = controlAt(event.getPosition()); key.isNotEmpty() && !event.mods.isPopupMenu())
    {
        if (graph.mapping())
        {
            editor.changed(editor.session.mapMacro(graph.rack.id, editor.session.armedMacro(), node.id, key));
            return;
        }
        if (const auto [macro, entry] = graph.mappingFor(node.id, key); macro != nullptr)
        {
            editor.selectMacro(graph.rack.id, macro->id);
            return;
        }
    }
    const bool inSelection = editor.focused == graph.rack.id && editor.nodeSelection.contains(node.id);
    // D61: a right click on a node control opens its automation menu.
    if (event.mods.isPopupMenu())
        if (const auto key = controlAt(event.getPosition()); key.isNotEmpty())
            if (const auto automationKey = ProjectSession::nodeAutomationKey(node.id, key);
                editor.session.automationTarget(editor.track, automationKey))
            {
                automationMenu::show(editor.session, editor.track, automationKey, *this,
                                     [safe = juce::Component::SafePointer<RackEditor>(&editor)] { if (safe) safe->changed(juce::Result::ok()); },
                                     [safe = juce::Component::SafePointer<RackEditor>(&editor)](const juce::Result& r) { if (safe) safe->changed(r); },
                                     editor.shortcutFor);
                return;
            }
    if (event.mods.isPopupMenu())
    {
        if (!inSelection) editor.select(graph.rack.id, { node.id }, {});
        showMenu();
        return;
    }
    if (event.mods.isShiftDown() && editor.focused == graph.rack.id)
    {
        auto nodes = editor.nodeSelection;
        if (inSelection) nodes.removeString(node.id); else nodes.add(node.id);
        editor.select(graph.rack.id, nodes, {});
    }
    else if (!inSelection) editor.select(graph.rack.id, { node.id }, {});
    // Dragging a selected node moves the whole selection together.
    moving.clear();
    for (auto& view : graph.nodes)
        if (editor.nodeSelection.contains(view->node.id)) moving.push_back({ view.get(), view->getPosition() });
}

void RackEditor::NodeView::mouseDrag(const juce::MouseEvent& event)
{
    if (cableDrag) { graph.dragCable(event.getEventRelativeTo(&graph).position); return; }
    if (arcDrag.active)
    {
        // The pointer's angle on the knob's sweep sets where the arc ends; the amount is that minus the base.
        const auto area = controlBounds(arcDrag.key).toFloat();
        auto angle = area.getCentre().getAngleToPoint(event.position);
        if (angle < 0) angle += juce::MathConstants<float>::twoPi;
        if (angle < sweepStart - juce::MathConstants<float>::twoPi + sweepSpan) angle += juce::MathConstants<float>::twoPi;
        const auto at = juce::jlimit(0.0, 1.0, static_cast<double>((angle - sweepStart) / sweepSpan));
        auto change = arcDrag.modulation;
        change.amount = juce::jlimit(-1.0, 1.0, at - arcDrag.base);
        graph.editor.session.setModulation(graph.rack.id, change);
        repaint();
        return;
    }
    if (moving.empty()) return;
    const auto offset = event.getOffsetFromDragStart();
    const auto canvas = juce::Rectangle<int>(canvasWidth, canvasHeight).withPosition(graph.origin()).reduced(canvasMargin)
                            .getIntersection(graph.getLocalBounds());
    for (auto& [view, origin] : moving)
        view->setTopLeftPosition(juce::jlimit(canvas.getX(), canvas.getRight() - view->getWidth(), origin.x + offset.x),
                                 juce::jlimit(canvas.getY(), canvas.getBottom() - view->getHeight(), origin.y + offset.y));
    // D59.5: one plugin node held over an Empty node lights it; the release puts the plugin there.
    juce::String over;
    if (moving.size() == 1 && node.plugin && !node.missing)
    {
        const auto point = event.getEventRelativeTo(&graph).getPosition();
        for (auto& view : graph.nodes)
            if (view.get() != this && view->node.type == rackNode::emptyType && view->getBounds().contains(point)) over = view->node.id;
    }
    if (over != graph.dropEmpty)
    {
        graph.dropEmpty = over;
        graph.dropName = node.name;
        for (auto& view : graph.nodes) if (view->node.type == rackNode::emptyType) view->repaint();
    }
    graph.repaint();
}

void RackEditor::NodeView::mouseUp(const juce::MouseEvent& event)
{
    if (cableDrag) { cableDrag = false; graph.endCable(event.getEventRelativeTo(&graph).position); return; }
    if (arcDrag.active)
    {
        arcDrag.active = false;
        graph.editor.session.endChannelGesture();
        graph.editor.changed(juce::Result::ok());
        return;
    }
    if (graph.dropEmpty.isNotEmpty())
    {
        const auto empty = graph.dropEmpty;
        graph.dropEmpty.clear();
        for (auto& [view, origin] : moving) view->setTopLeftPosition(origin);
        moving.clear();
        graph.editor.changed(graph.editor.session.placeOnEmptyNode(graph.rack.id, empty, node.id));
        return;
    }
    const auto moved = std::any_of(moving.begin(), moving.end(), [](const auto& entry) { return entry.first->getPosition() != entry.second; });
    // D59.5: a click on an Empty node picks the plugin for it.
    if (!moved && node.type == rackNode::emptyType && !event.mods.isPopupMenu() && !event.mods.isShiftDown() && event.getNumberOfClicks() == 1)
    {
        moving.clear();
        graph.editor.choosePlugin(graph.rack.id, node.id, getScreenBounds());
        return;
    }
    if (moved)
    {
        // One undo step for the whole group: every position is written inside one gesture.
        auto& session = graph.editor.session;
        session.beginChannelGesture(moving.size() == 1 ? "Move rack node" : "Move rack nodes");
        auto result = juce::Result::ok();
        for (auto& [view, origin] : moving)
            if (const auto step = session.moveRackNode(graph.rack.id, view->node.id, graph.positionOf(*view)); step.failed()) result = step;
        session.endChannelGesture();
        moving.clear();
        graph.editor.changed(result);
        return;
    }
    moving.clear();
}

void RackEditor::NodeView::mouseDoubleClick(const juce::MouseEvent&)
{
    if (foldedView) graph.editor.changed(graph.editor.session.setRackNodesFolded(graph.rack.id, { node.id }, false));
    else if (node.plugin) graph.editor.changed(graph.editor.session.showRackNodeEditor(graph.rack.id, node.id));
}

//==============================================================================
// D59.2: one macro in the strip: a knob, a toggle or a momentary button, its name and value.
// A click selects it (the target of the macro commands); right-click opens its menu; a double
// click on the name opens the mapping editor, on the knob resets it to its default.
class RackEditor::MacroCell final : public juce::Component, public juce::SettableTooltipClient
{
public:
    MacroCell(RackEditor& owner, const juce::String& rackID, const ProjectSession::Macro& data) : editor(owner), rack(rackID), macro(data)
    {
        setTitle(macro.name);
        auto& session = editor.session;
        if (macro.kind == ProjectSession::MacroKind::knob)
        {
            knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            knob.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            knob.setRange(0.0, 1.0, 0.0);
            knob.setTitle(macro.name);
            knob.setValue(macro.value, juce::dontSendNotification);
            knob.setDoubleClickReturnValue(true, macro.defaultValue);
            knob.onDragStart = [this] { editor.session.beginChannelGesture("Macro " + macro.name); };
            knob.onDragEnd = [this] { editor.session.endChannelGesture(); editor.changed(juce::Result::ok()); };
            knob.onValueChange = [this, &session]
            {
                const auto result = session.setMacroValue(rack, macro.id, knob.getValue());
                if (result.failed() && editor.onResult) editor.onResult(result);
                editor.syncValues();
            };
            knob.addMouseListener(this, false);
            addAndMakeVisible(knob);
        }
        else
        {
            const bool toggle = macro.kind == ProjectSession::MacroKind::toggle;
            button.setButtonText(toggle ? (macro.value >= 0.5 ? "On" : "Off") : "Hold");
            button.setTitle(macro.name);
            button.setToggleState(macro.value >= 0.5, juce::dontSendNotification);
            if (toggle)
                button.onClick = [this, &session] { editor.changed(session.setMacroValue(rack, macro.id, macro.value >= 0.5 ? 0.0 : 1.0)); };
            else
                button.onStateChange = [this, &session]
                {
                    // 100 % while held: no undo step for a performance gesture.
                    const bool down = button.isDown();
                    if (down == (macro.value >= 0.5)) return;
                    macro.value = down ? 1.0 : 0.0;
                    session.beginChannelGesture("Macro " + macro.name);
                    session.setMacroValue(rack, macro.id, macro.value);
                    session.endChannelGesture();
                    editor.syncValues();
                };
            button.addMouseListener(this, false);
            addAndMakeVisible(button);
        }
        name.setText(macro.name, juce::dontSendNotification);
        name.setTitle(macro.name + " name");
        name.setJustificationType(juce::Justification::centred);
        name.setFont(style::font(11.0f));
        name.setEditable(false, false, false);
        name.setInterceptsMouseClicks(false, false);
        name.onTextChange = [this] { editor.changed(editor.session.renameMacro(rack, macro.id, name.getText())); };
        addAndMakeVisible(name);
        updateTooltip();
    }
    void sync(const ProjectSession::Macro& fresh)
    {
        macro = fresh;
        if (!knob.isMouseButtonDown()) knob.setValue(macro.value, juce::dontSendNotification);
        if (macro.kind == ProjectSession::MacroKind::toggle) button.setButtonText(macro.value >= 0.5 ? "On" : "Off");
        button.setToggleState(macro.value >= 0.5, juce::dontSendNotification);
        updateTooltip();
        repaint();
    }
    void rename() { name.showEditor(); }
    void paint(juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced(1.0f);
        const bool armed = editor.session.armedMacro() == macro.id;
        if (armed)
        {
            g.setColour(palette::accent.withAlpha(0.16f));
            g.fillRoundedRectangle(area, 2.0f);
        }
        if (editor.macroSelection == macro.id)
        {
            g.setColour(palette::accent.withAlpha(0.8f));
            g.drawRoundedRectangle(area.reduced(0.75f), 2.0f, 1.5f);
        }
        g.setFont(style::font(10.0f));
        g.setColour(palette::secondary);
        const auto learning = editor.session.learningMacro() == macro.id;
        auto value = learning ? juce::String::fromUTF8("learn…") : armed ? juce::String("MAP")
                   : editor.session.macroValueText(rack, macro);

        g.drawText(value, 1, 53, getWidth() - 2, 12, juce::Justification::centred, true);
        if (macro.pinned)
        {
            g.setColour(palette::accent);
            g.fillEllipse(static_cast<float>(getWidth()) - 7.0f, 3.0f, 4.0f, 4.0f);
        }
    }
    void resized() override
    {
        // The channel strip's knob size; name and value each keep their own line.
        const int size = 34;
        knob.setBounds((getWidth() - size) / 2, 3, size, size);
        button.setBounds(getWidth() / 2 - 24, 9, 48, 22);
        name.setBounds(0, 39, getWidth(), 14);
    }
    void mouseDown(const juce::MouseEvent& event) override
    {
        editor.selectMacro(rack, macro.id);
        if (event.mods.isPopupMenu()) showMenu();
    }
    void mouseDoubleClick(const juce::MouseEvent& event) override
    {
        if (event.eventComponent == this) editor.editSelectedMacro();
    }
    void showMenu();
    RackEditor& editor;
    juce::String rack;
    ProjectSession::Macro macro;

private:
    void updateTooltip()
    {
        juce::String text = macro.name + ": " + juce::String(macro.mappings.size()) + (macro.mappings.size() == 1 ? " mapping" : " mappings");
        if (macro.cc >= 0) text << ", CC " << macro.cc << " ch " << macro.channel;
        text << ". Double-click the name to edit its mappings.";
        setTooltip(text);
        knob.setTooltip(text);
        button.setTooltip(text);
    }
    juce::Slider knob;
    juce::TextButton button;
    juce::Label name;
};

void RackEditor::MacroCell::showMenu()
{
    juce::PopupMenu menu, kind;
    const auto binding = [this](int id)
    {
        const auto key = editor.shortcutFor ? editor.shortcutFor(id) : juce::String();
        return key == "Unassigned" ? juce::String() : key;
    };
    const auto item = [&](int id, const juce::String& text, int command, bool ticked = false)
    {
        juce::PopupMenu::Item entry(text);
        entry.itemID = id;
        entry.isTicked = ticked;
        entry.shortcutKeyDescription = binding(command);
        menu.addItem(std::move(entry));
    };
    item(1, juce::String::fromUTF8("Edit mappings…"), command::rackMacroEdit);
    item(2, editor.session.armedMacro() == macro.id ? "Leave map mode" : "Map", command::rackMacroMap);
    item(3, "MIDI learn", command::rackMacroLearn);
    if (macro.cc >= 0) menu.addItem(4, "Clear MIDI (CC " + juce::String(macro.cc) + ")");
    item(5, macro.pinned ? "Unpin from track" : "Pin in track", command::rackMacroPin);
    menu.addSeparator();
    item(6, "Rename", command::rackMacroRename);
    item(7, "Reset to default", command::rackMacroReset);

    kind.addItem(10, "Knob", true, macro.kind == ProjectSession::MacroKind::knob);
    kind.addItem(11, "Toggle", true, macro.kind == ProjectSession::MacroKind::toggle);
    kind.addItem(12, "Momentary", true, macro.kind == ProjectSession::MacroKind::momentary);
    menu.addSubMenu("Type", kind);
    // D61: the macro's automation lane on its track.
    const auto automationKey = editor.session.macroAutomationKey(rack, macro.id);
    if (automationKey.isNotEmpty() && editor.track.isValid())
    {
        bool hasLane = false;
        for (const auto& lane : editor.session.automationLanes(editor.track)) hasLane |= lane.key == automationKey;
        menu.addSeparator();
        menu.addItem(20, hasLane ? "Automation: show " + macro.name + " lane" : "Automation: add " + macro.name,
                     !(hasLane && editor.session.automationLanesShown(editor.track)));
        menu.addItem(21, "Delete " + macro.name + " automation", !editor.session.automationPoints(editor.track, automationKey).empty());
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
        [safe = juce::Component::SafePointer<RackEditor>(&editor), rack = rack, id = macro.id](int choice)
        {
            if (safe == nullptr || choice == 0) return;
            safe->selectMacro(rack, id);
            auto& session = safe->session;
            if (choice == 1) safe->editSelectedMacro();
            else if (choice == 2) safe->toggleMapMode();
            else if (choice == 3) safe->learnSelectedMacro();
            else if (choice == 4) safe->changed(session.clearMacroMidi(rack, id));
            else if (choice == 5) safe->pinSelectedMacro();
            else if (choice == 6) safe->renameSelectedMacro();
            else if (choice == 7) safe->resetSelectedMacro();
            else if (choice == 20 || choice == 21)
            {
                const auto key = session.macroAutomationKey(rack, id);
                safe->changed(choice == 20 ? session.addAutomationLane(safe->track, key) : session.deleteAutomation(safe->track, key));
            }

            else if (choice >= 10) safe->changed(session.setMacroKind(rack, id, static_cast<ProjectSession::MacroKind>(choice - 10)));
        });
}

//==============================================================================
// D59.2: the box's macro strip: the count menu and Map on the left, the macros in rows of eight.
class RackEditor::MacroStrip final : public juce::Component
{
public:
    static constexpr int perRow = 8, rowHeight = 66, side = 76, snapshotRow = 28;
    static int heightFor(int count) { return std::max(1, (count + perRow - 1) / perRow) * rowHeight + 4 + snapshotRow; }
    MacroStrip(RackEditor& owner, const juce::String& rackID) : editor(owner), rack(rackID)
    {
        setTitle("Macros");
        const auto all = editor.session.macros(rack);
        count.setButtonText("Macros " + juce::String(all.size()) + juce::String::fromUTF8(" ▾"));
        count.setTitle("Macro count");
        count.setTooltip("Set how many macros this rack has (1 to 16)");
        count.onClick = [this, size = static_cast<int>(all.size())]
        {
            juce::PopupMenu menu;
            for (int n = 1; n <= ProjectSession::maximumMacros; ++n) menu.addItem(n, juce::String(n), true, n == size);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&count),
                [safe = juce::Component::SafePointer<RackEditor>(&editor), id = rack](int choice)
                { if (safe != nullptr && choice > 0) safe->setMacroCount(id, choice); });
        };
        addAndMakeVisible(count);
        map.setButtonText("Map");
        map.setTitle("Map");
        map.setClickingTogglesState(false);
        map.setTooltip("Map the selected macro: click or move the parameters it should drive; Esc leaves");
        map.setToggleState(editor.session.armedMacroRack() == rack, juce::dontSendNotification);
        map.onClick = [this]
        {
            if (editor.macroRack != rack || editor.macroSelection.isEmpty())
            {
                const auto all = editor.session.macros(rack);
                if (!all.empty()) editor.selectMacro(rack, all.front().id);
            }
            editor.toggleMapMode();
        };
        addAndMakeVisible(map);
        for (const auto& macro : all)
        {
            auto cell = std::make_unique<MacroCell>(editor, rack, macro);
            addAndMakeVisible(*cell);
            cells.push_back(std::move(cell));
        }
        // D59.4: snapshots A and B of the macros, and the morph fader between them.
        const auto binding = [this](int id)
        {
            const auto key = editor.shortcutFor ? editor.shortcutFor(id) : juce::String();
            return key.isEmpty() || key == "Unassigned" ? juce::String() : " (" + key + ")";
        };
        for (const auto& [button, b, store] : { std::tuple { &storeA, false, true }, std::tuple { &storeB, true, true },
                                          std::tuple { &toA, false, false }, std::tuple { &toB, true, false } })
        {
            const juce::String side = b ? "B" : "A";
            button->setButtonText(store ? "Store " + side : side);
            button->setTitle(store ? "Store snapshot " + side : "Morph to " + side);
            button->setClickingTogglesState(false);
            button->setTooltip((store ? "Keep every macro as snapshot " + side : "Morph to snapshot " + side)
                               + binding(store ? (b ? command::rackStoreSnapshotB : command::rackStoreSnapshotA) : (b ? command::rackMorphToB : command::rackMorphToA)));
            button->onClick = [this, b = b, store = store]
            { editor.changed(store ? editor.session.storeSnapshot(rack, b) : editor.session.setMorph(rack, b ? 1.0 : 0.0)); };
            addAndMakeVisible(*button);
        }
        morph.setSliderStyle(juce::Slider::LinearHorizontal);
        morph.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        morph.setRange(0.0, 1.0, 0.0);
        morph.setTitle("Morph");
        morph.setTooltip("Morph between snapshot A and B: knobs move between them, toggles switch half way. Right-click to pin it in the track");
        morph.setDoubleClickReturnValue(true, 0.0);
        morph.onDragStart = [this] { editor.session.beginChannelGesture("Morph"); };
        morph.onDragEnd = [this] { editor.session.endChannelGesture(); editor.changed(juce::Result::ok()); };
        morph.onValueChange = [this]
        {
            const auto result = editor.session.setMorph(rack, morph.getValue());
            if (result.failed() && editor.onResult) editor.onResult(result);
            editor.syncValues();
        };
        morph.addMouseListener(this, false);
        addAndMakeVisible(morph);
        syncSnapshots();
    }
    void mouseDown(const juce::MouseEvent& event) override
    {
        if (event.eventComponent != &morph || !event.mods.isPopupMenu()) return;
        const auto s = editor.session.snapshots(rack);
        if (s.node.isEmpty()) return;
        juce::PopupMenu menu;
        menu.addItem(1, s.pinned ? "Unpin morph from track" : "Pin morph in track");
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&morph),
            [safe = juce::Component::SafePointer<RackEditor>(&editor), id = rack, pinned = s.pinned](int choice)
            { if (safe != nullptr && choice == 1) safe->changed(safe->session.setMorphPinned(id, !pinned)); });
    }
    void syncSnapshots()
    {
        const auto s = editor.session.snapshots(rack);
        const bool any = s.storedA || s.storedB;
        if (!morph.isMouseButtonDown()) morph.setValue(s.morph, juce::dontSendNotification);
        morph.setEnabled(any);
        toA.setEnabled(any);
        toB.setEnabled(any);
        toA.setToggleState(s.storedA && s.morph <= 0.0, juce::dontSendNotification);
        toB.setToggleState(s.storedB && s.morph >= 1.0, juce::dontSendNotification);
        morphText = "Morph " + juce::String(juce::roundToInt(s.morph * 100.0)) + " %";
        repaint();
    }
    void paint(juce::Graphics& g) override
    {
        g.setColour(palette::canvas.withAlpha(0.6f));
        g.fillRect(getLocalBounds());
        g.setFont(style::font(style::metrics::small));
        g.setColour(morph.isEnabled() ? palette::text : palette::disabled);
        g.drawText(morphText, getWidth() - 76, getHeight() - snapshotRow + 2, 72, 22, juce::Justification::centredRight, false);
    }
    void resized() override
    {
        count.setBounds(4, 4, side - 8, 20);
        map.setBounds(4, 28, side - 8, 18);
        // The snapshot row under the macros: Store A, A, the morph, B, Store B and its value.
        auto row = juce::Rectangle<int>(side, getHeight() - snapshotRow + 2, getWidth() - side - 80, 22);
        storeA.setBounds(row.removeFromLeft(64));
        row.removeFromLeft(6);
        toA.setBounds(row.removeFromLeft(28));
        storeB.setBounds(row.removeFromRight(64));
        row.removeFromRight(6);
        toB.setBounds(row.removeFromRight(28));
        morph.setBounds(row.reduced(6, 0));
        const int width = std::max(1, (getWidth() - side) / perRow);
        for (size_t i = 0; i < cells.size(); ++i)
        {
            const int row = static_cast<int>(i) / perRow, column = static_cast<int>(i) % perRow;
            cells[i]->setBounds(side + column * width, 2 + row * rowHeight, width, rowHeight);
        }
    }
    void sync()
    {
        const auto all = editor.session.macros(rack);
        for (size_t i = 0; i < cells.size() && i < all.size(); ++i) cells[i]->sync(all[i]);
        map.setToggleState(editor.session.armedMacroRack() == rack, juce::dontSendNotification);
        syncSnapshots();
    }
    RackEditor& editor;
    juce::String rack;
    juce::TextButton count, map;
    juce::TextButton storeA, storeB, toA, toB;
    juce::Slider morph;
    juce::String morphText;
    std::vector<std::unique_ptr<MacroCell>> cells;
};

//==============================================================================
// D59.2: the mapping editor, a callout on the macro. Type, name, default and MIDI on top, one row
// per mapping below. It rebuilds on the next message after any change, never inside a callback.
class RackEditor::MappingEditor final : public juce::Component, private juce::AsyncUpdater
{
public:
    MappingEditor(RackEditor& owner, const juce::String& rackID, const juce::String& macroID) : editor(owner), rack(rackID), id(macroID)
    {
        setTitle("Macro mappings");
        build();
    }
    ~MappingEditor() override { cancelPendingUpdate(); }
    void sync() { if (!orphaned) triggerAsyncUpdate(); }
    // Its editor is going: no more rebuilds or edits; the callout closes.
    void orphan()
    {
        orphaned = true;
        cancelPendingUpdate();
        setEnabled(false);
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key != juce::KeyPress::escapeKey) return false;
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        return true;
    }
    void paint(juce::Graphics& g) override
    {
        g.setFont(style::font(10.0f));
        g.setColour(palette::secondary);
        for (const auto& [text, x] : headers) g.drawText(text, x, 62, 120, 14, juce::Justification::centredLeft, false);
        if (rows == 0)
            g.drawText("No mappings yet: press Map, then click or move the parameters this macro should drive.",
                       10, 80, getWidth() - 20, 22, juce::Justification::centredLeft, true);
    }
    static constexpr int width = 600, rowHeight = 26;

private:
    void handleAsyncUpdate() override
    {
        if (orphaned) return;
        for (auto& child : parts)
            if (auto* label = dynamic_cast<juce::Label*>(child.get()); label != nullptr && label->isBeingEdited()) return;
        build();
    }
    bool orphaned = false;
    template <typename T> T& part(std::unique_ptr<T> created)
    {
        auto& raw = *created;
        addAndMakeVisible(raw);
        parts.push_back(std::move(created));
        return raw;
    }
    juce::Label& field(const juce::String& text, const juce::String& title, juce::Rectangle<int> bounds, std::function<void(const juce::String&)> commit)
    {
        auto& label = part(std::make_unique<juce::Label>());
        label.setText(text, juce::dontSendNotification);
        label.setTitle(title);
        label.setEditable(false, true, false);
        label.setFont(style::font(style::metrics::small));
        label.setColour(juce::Label::backgroundColourId, palette::canvas);
        label.setBounds(bounds);
        label.onTextChange = [&label, commit] { commit(label.getText()); };
        return label;
    }
    juce::TextButton& button(const juce::String& text, const juce::String& title, juce::Rectangle<int> bounds, bool on, std::function<void()> click)
    {
        auto& b = part(std::make_unique<juce::TextButton>(text));
        b.setTitle(title);
        b.setToggleState(on, juce::dontSendNotification);
        b.setBounds(bounds);
        b.onClick = std::move(click);
        return b;
    }
    void apply(const juce::Result& result)
    {
        if (result.failed() && editor.onResult) editor.onResult(result);
        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<RackEditor>(&editor)] { if (safe != nullptr) safe->changed(juce::Result::ok()); });
    }
    void build()
    {
        parts.clear();
        headers.clear();
        auto& session = editor.session;
        const auto found = session.macro(rack, id);
        if (!found) { setSize(width, 60); return; }
        const auto& macro = *found;
        // Row 1: name, type, default.
        field(macro.name, "Macro name", { 10, 8, 130, 22 }, [this](const juce::String& text) { apply(editor.session.renameMacro(rack, id, text)); });
        const char* kinds[] { "Knob", "Toggle", "Momentary" };
        for (int k = 0; k < 3; ++k)
            button(kinds[k], juce::String(kinds[k]) + " type", { 150 + k * 74, 8, 70, 22 }, static_cast<int>(macro.kind) == k,
                   [this, k] { apply(editor.session.setMacroKind(rack, id, static_cast<ProjectSession::MacroKind>(k))); });
        field(juce::String(juce::roundToInt(macro.defaultValue * 100.0)) + " %", "Default", { 440, 8, 60, 22 }, [this](const juce::String& text)
        { apply(editor.session.setMacroDefault(rack, id, text.retainCharacters("0123456789.").getDoubleValue() / 100.0)); });
        // Row 2: MIDI.
        const bool learning = session.learningMacro() == id;
        const auto midi = learning ? juce::String::fromUTF8("Move a controller…")
                        : macro.cc >= 0 ? "CC " + juce::String(macro.cc) + " ch " + juce::String(macro.channel) + (macro.device.isNotEmpty() ? " · " + macro.device : juce::String())
                                        : juce::String::fromUTF8("No MIDI controller");
        auto& midiText = part(std::make_unique<juce::Label>());
        midiText.setText(midi, juce::dontSendNotification);
        midiText.setTitle("MIDI controller");
        midiText.setFont(style::font(style::metrics::small));
        midiText.setBounds(10, 34, 300, 22);
        button("Learn", "MIDI learn", { 320, 34, 70, 22 }, learning, [this] { editor.selectMacro(rack, id); editor.learnSelectedMacro(); sync(); });
        button("Clear", "Clear MIDI", { 396, 34, 70, 22 }, false, [this] { apply(editor.session.clearMacroMidi(rack, id)); });
        headers = { { "TARGET", 10 }, { "AT 0 %", 196 }, { "AT 100 %", 280 }, { "CURVE", 364 }, { "INVERT", 478 } };
        rows = static_cast<int>(macro.mappings.size());
        for (int i = 0; i < rows; ++i)
        {
            const auto mapping = macro.mappings[(size_t) i];
            const int y = 80 + i * rowHeight;
            auto& target = part(std::make_unique<juce::Label>());
            target.setText(mapping.label, juce::dontSendNotification);
            target.setFont(style::font(style::metrics::small));
            target.setBounds(10, y, 180, 22);
            const auto end = [this, i, mapping](bool high)
            {
                return [this, i, mapping, high](const juce::String& text)
                {
                    const auto value = editor.session.parseRackParameter(rack, mapping.node, mapping.parameter, text);
                    if (!value) { apply(juce::Result::fail("Type a value in the parameter's units.")); return; }
                    auto next = mapping;
                    (high ? next.at100 : next.at0) = *value;
                    apply(editor.session.setMacroMapping(rack, id, i, next));
                };
            };
            field(session.rackParameterText(rack, mapping.node, mapping.parameter, mapping.at0), "Value at 0 %", { 196, y, 78, 22 }, end(false));
            field(session.rackParameterText(rack, mapping.node, mapping.parameter, mapping.at100), "Value at 100 %", { 280, y, 78, 22 }, end(true));
            auto& curve = part(std::make_unique<juce::ComboBox>());
            curve.setTitle("Curve");
            curve.addItemList({ "Linear", "Equal power", "Exponential", "Logarithmic", "Step" }, 1);
            curve.setSelectedItemIndex(static_cast<int>(mapping.curve), juce::dontSendNotification);
            curve.setBounds(364, y, 108, 22);
            curve.onChange = [this, i, mapping, raw = &curve]
            {
                auto next = mapping;
                next.curve = static_cast<ProjectSession::MacroCurve>(raw->getSelectedItemIndex());
                apply(editor.session.setMacroMapping(rack, id, i, next));
            };
            button(mapping.invert ? "On" : "Off", "Invert", { 478, y, 50, 22 }, mapping.invert, [this, i, mapping]
            {
                auto next = mapping;
                next.invert = !mapping.invert;
                apply(editor.session.setMacroMapping(rack, id, i, next));
            });
            button(juce::String::fromUTF8("✕"), "Remove mapping", { 536, y, 24, 22 }, false, [this, i] { apply(editor.session.unmapMacro(rack, id, i)); });
        }
        setSize(width, 80 + std::max(1, rows) * rowHeight + 10);
        repaint();
    }
    RackEditor& editor;
    juce::String rack, id;
    std::vector<std::unique_ptr<juce::Component>> parts;
    std::vector<std::pair<juce::String, int>> headers;
    int rows = 0;
};

//==============================================================================
class RackEditor::Box final : public juce::Component
{
public:
    Box(RackEditor& owner, const ProjectSession::Rack& data, bool inWindow)
        : editor(owner), rack(data), graph(owner, data), strip(owner, data.id), windowed(inWindow), memoryKey(rack.id + (inWindow ? "#window" : ""))
    {
        addAndMakeVisible(strip);
        setTitle(rack.name);
        power.setTitle(rack.name + " power");
        power.setTooltip("Bypass or enable the whole rack");
        power.setToggleState(!rack.bypassed, juce::dontSendNotification);
        // The instrument rack's power is the Plugin slot's bypass; an insert's is its slot's.
        power.onClick = [this]
        {
            editor.changed(rack.slot < 0 ? editor.session.setInstrumentBypassed(editor.track, !rack.bypassed)
                                         : editor.session.setEffectBypassed(rack.slot, editor.track, !rack.bypassed));
        };
        addAndMakeVisible(power);
        name.setText(rack.name, juce::dontSendNotification);
        name.setTitle("Rack name");
        name.setFont(style::font().boldened());
        name.setEditable(false, true, false);
        name.setTooltip("Double-click to rename the rack");
        name.onTextChange = [this] { editor.changed(editor.session.renameRack(rack.id, name.getText())); };
        addAndMakeVisible(name);
        // D59.5: the rack's menu: Save rack as preset….
        more.setTitle("Rack menu");
        more.setTooltip(juce::String::fromUTF8("Rack menu: Save rack as preset…, Delete rack"));
        more.onClick = [this]
        {
            juce::PopupMenu menu;
            juce::PopupMenu::Item save(juce::String::fromUTF8("Save rack as preset…"));
            save.itemID = 1;
            const auto key = editor.shortcutFor ? editor.shortcutFor(command::rackSavePreset) : juce::String();
            save.shortcutKeyDescription = key == "Unassigned" ? juce::String() : key;
            menu.addItem(std::move(save));
            juce::PopupMenu::Item remove("Delete rack");
            remove.itemID = 2;
            const auto removeKey = editor.shortcutFor ? editor.shortcutFor(command::rackDelete) : juce::String();
            remove.shortcutKeyDescription = removeKey == "Unassigned" ? juce::String() : removeKey;
            menu.addItem(std::move(remove));
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&more),
                [safe = juce::Component::SafePointer<RackEditor>(&editor), id = rack.id](int choice)
                {
                    if (safe == nullptr) return;
                    if (choice == 1) safe->savePreset(id);
                    if (choice == 2) safe->deleteRack(id);
                });
        };
        addAndMakeVisible(more);
        if (!windowed)
        {
            detach.setTooltip(editor.isDetached(rack.id) ? "Bring the rack's window to the front" : "Open the rack in its own resizable window");
            detach.onClick = [this] { editor.detach(rack.id); };
            addAndMakeVisible(detach);
        }
        scroller.setViewedComponent(&graph, false);
        scroller.setScrollBarsShown(true, true);
        scroller.setScrollBarThickness(10);
        scroller.onMoved = [this](juce::Point<int> position)
        {
            graph.placeEnds();
            graph.repaint();
            // Remembered in canvas coordinates: the graph's origin moves as its extent changes.
            if (placed) editor.scrollMemory[memoryKey] = position - graph.origin();
        };
        addAndMakeVisible(scroller);
    }
    void paint(juce::Graphics& g) override
    {
        g.setColour(palette::surface);
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 2.0f);
        if (editor.focused == rack.id && !windowed)
        {
            g.setColour(palette::accent.withAlpha(0.8f));
            g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.75f), 2.0f, 1.5f);
        }
        g.setFont(style::font(style::metrics::small));
        g.setColour(palette::secondary);
        g.drawText(rack.slotName, 28, 0, 70, headerHeight, juce::Justification::centredLeft, true);
        if (rack.latencySamples > 0)
            g.drawText(juce::String(rack.latencySamples) + " smp", getWidth() - 166, 0, 100, headerHeight, juce::Justification::centredRight, true);
    }
    void resized() override
    {
        power.setBounds(8, (headerHeight - 16) / 2, 16, 16);
        name.setBounds(96, 4, std::max(0, getWidth() - 250), headerHeight - 8);
        detach.setBounds(getWidth() - 30, (headerHeight - 20) / 2, 20, 20);
        more.setBounds(getWidth() - (windowed ? 30 : 56), (headerHeight - 20) / 2, 22, 20);
        const int stripHeight = MacroStrip::heightFor(static_cast<int>(strip.cells.size()));
        strip.setBounds(4, headerHeight, getWidth() - 8, stripHeight);
        scroller.setBounds(getLocalBounds().withTrimmedTop(headerHeight + stripHeight + 2).reduced(4, 0).withTrimmedBottom(4));
        // The graph fills a viewport larger than its extent; a scroll bar is only paid for on the axis
        // that scrolls. The view stays on the same canvas spot while the extent changes.
        const int bar = scroller.getScrollBarThickness();
        const auto extent = graph.extent();
        const bool scrollsX = scroller.getWidth() < extent.getWidth(), scrollsY = scroller.getHeight() < extent.getHeight();
        const auto before = graph.origin();
        const auto view = scroller.getViewPosition();
        graph.fit(scroller.getWidth() - (scrollsY ? bar : 0), scroller.getHeight() - (scrollsX ? bar : 0));
        if (placed) scroller.setViewPosition(view + graph.origin() - before);
        graph.placeEnds();
        if (!placed && scroller.getWidth() > 0)
        {
            // The first layout restores where this graph was scrolled, or centres its nodes.
            const auto remembered = editor.scrollMemory.find(memoryKey);
            const auto content = graph.contentBounds();
            const auto start = remembered != editor.scrollMemory.end() ? remembered->second + graph.origin()
                             : content.getCentre() - juce::Point<int>(scroller.getMaximumVisibleWidth() / 2, scroller.getMaximumVisibleHeight() / 2);
            scroller.setViewPosition(start);
            placed = true;
        }
    }
    void mouseDown(const juce::MouseEvent&) override { editor.select(rack.id, {}, {}); }
    // Esc leaves map mode wherever focus sits inside the box.
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key != juce::KeyPress::escapeKey || !editor.mapModeOn()) return false;
        editor.toggleMapMode();
        return true;
    }

    struct Scroller final : juce::Viewport
    {
        std::function<void(juce::Point<int>)> onMoved;
        void visibleAreaChanged(const juce::Rectangle<int>& area) override { if (onMoved) onMoved(area.getPosition()); }
    };
    RackEditor& editor;
    ProjectSession::Rack rack;
    Graph graph;
    MacroStrip strip;
    bool windowed;
    juce::String memoryKey;
    Scroller scroller;
    ChannelStrip::PowerButton power { "Rack power" };
    juce::Label name;
    DetachButton detach;
    juce::TextButton more { juce::String::fromUTF8("⋯") };
    bool placed = false;
};

//==============================================================================
// A detached rack: its box in a resizable window that stays in front of the project and passes
// the keys it does not use to the project, like a plugin window.
class RackEditor::Window final : public PluginWindow
{
public:
    Window(RackEditor& owner, const juce::String& rackID)
        : PluginWindow("Rack", palette::background, [&owner](const juce::KeyPress& key) { return owner.onWindowKey && owner.onWindowKey(key); }),
          editor(owner), id(rackID)
    {
        // A top-level window does not inherit the app's look and feel; without it the scroll bars fall back to JUCE blue.
        setLookAndFeel(&owner.getLookAndFeel());
        setResizable(true, false);
        setResizeLimits(520, 320, 4000, 3000);
        rebuild();
        centreWithSize(1100, 680);
        setVisible(true);
    }
    ~Window() override { setLookAndFeel(nullptr); }
    void rebuild()
    {
        const auto rack = editor.session.rack(id);
        if (!rack) return;
        setName(rack->name + juce::String::fromUTF8(" — ") + editor.session.trackName(editor.track));
        const auto size = box != nullptr ? box->getBounds() : juce::Rectangle<int>(0, 0, 1100, 680);
        auto next = std::make_unique<Box>(editor, *rack, true);
        next->setSize(std::max(520, size.getWidth()), std::max(320, size.getHeight()));
        setContentNonOwned(next.get(), true);
        box = std::move(next);
    }
    void closeButtonPressed() override
    {
        // Deleting the window inside its own callback is unsafe; the editor drops it on the next turn.
        setVisible(false);
        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<RackEditor>(&editor), rack = id]
        {
            if (safe == nullptr) return;
            safe->windows.erase(rack);
            safe->built.clear();
            safe->refresh();
        });
    }
    RackEditor& editor;
    juce::String id;
    std::unique_ptr<Box> box;
};

//==============================================================================
// D59.4 review 3: a folded rack in the tab: power, name and slot on a 32 px spine. A click opens it in
// place of the others; Shift-click opens it beside them.
class RackEditor::Spine final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Spine(RackEditor& owner, const ProjectSession::Rack& data) : editor(owner), rack(data)
    {
        setTitle(rack.name + " (folded rack)");
        setTooltip(rack.name + " (" + rack.slotName + "): click to open this rack; Shift-click opens it beside the open ones");
        power.setTitle(rack.name + " power");
        power.setTooltip("Bypass or enable the whole rack");
        power.setToggleState(!rack.bypassed, juce::dontSendNotification);
        power.onClick = [this]
        {
            editor.changed(rack.slot < 0 ? editor.session.setInstrumentBypassed(editor.track, !rack.bypassed)
                                         : editor.session.setEffectBypassed(rack.slot, editor.track, !rack.bypassed));
        };
        addAndMakeVisible(power);
    }
    void paint(juce::Graphics& g) override
    {
        g.setColour(palette::surface);
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 2.0f);
        if (editor.focused == rack.id)
        {
            g.setColour(palette::accent.withAlpha(0.8f));
            g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.75f), 2.0f, 1.5f);
        }
        // Name, then slot, reading upward from under the power glyph.
        const auto bold = style::font(12.0f).boldened(), small = style::font(10.0f);
        const int nameLength = juce::roundToInt(juce::TextLayout::getStringWidth(bold, rack.name)) + 2;
        const int slotLength = juce::roundToInt(juce::TextLayout::getStringWidth(small, rack.slotName)) + 2;
        const auto upward = [&](const juce::String& text, const juce::Font& font, juce::Colour colour, int top, int length)
        {
            juce::Graphics::ScopedSaveState state(g);
            g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi).translated(0.0f, static_cast<float>(top + length)));
            g.setFont(font);
            g.setColour(colour);
            g.drawText(text, 0, (getWidth() - 16) / 2, length, 16, juce::Justification::centredLeft, false);
        };
        upward(rack.name, bold, rack.bypassed ? palette::secondary : palette::text, 30, std::min(nameLength, std::max(0, getHeight() - 30 - slotLength - 16)));
        upward(rack.slotName, small, palette::secondary, 30 + std::min(nameLength, std::max(0, getHeight() - 30 - slotLength - 16)) + 8, slotLength);
    }
    void resized() override { power.setBounds((getWidth() - 16) / 2, 8, 16, 16); }
    void mouseDown(const juce::MouseEvent& event) override
    {
        if (event.mods.isShiftDown()) editor.changed(editor.session.setRackFolded(rack.id, false));
        else editor.focusRack(rack.id);
    }
    RackEditor& editor;
    ProjectSession::Rack rack;
    ChannelStrip::PowerButton power { "Rack power" };
};

// D59.4: the ways to a modulation: a "~" chip beside every modulated control's caption, and on a
// modulator one row per target (its amount dragged or typed, ▸ for the callout, ✕ to remove).
void RackEditor::NodeView::buildModulationControls()
{
    for (auto& control : sliders)
    {
        juce::StringArray sources;
        for (const auto& m : graph.mods) if (m.node == node.id && m.parameter == control.key) sources.add(m.sourceName);
        if (sources.isEmpty()) continue;
        auto owned = std::make_unique<ModChip>();
        auto& chip = *owned;
        addAndMakeVisible(chip);
        controls.push_back(std::move(owned));
        chip.setTitle("Edit modulation of " + control.title);
        chip.setTooltip("Modulated by " + sources.joinIntoString(", ") + ": click to edit; drag the arc's end to set the amount");
        chip.onClick = [this, key = control.key, raw = &chip] { graph.editor.editModulation(graph.rack.id, node.id, key, raw->getScreenBounds()); };
        modChips.push_back({ &chip, control.key });
    }
    if (!node.modulator) return;
    for (const auto& m : graph.mods)
    {
        if (m.source != node.id) continue;
        auto label = std::make_unique<juce::Label>();
        label->setText(juce::String::fromUTF8("→ ") + m.label, juce::dontSendNotification);
        label->setTitle("Target " + m.label);
        label->setFont(style::font(10.0f));
        label->setColour(juce::Label::textColourId, palette::secondary);
        label->setBorderSize({});
        label->setInterceptsMouseClicks(false, false);
        auto amount = std::make_unique<AmountField>();
        amount->setTitle("Amount to " + m.label);
        amount->setTooltip("The amount, -100 % to +100 %: drag up or down, or double-click to type");
        amount->setEditable(false, true, false);
        amount->setJustificationType(juce::Justification::centredRight);
        amount->setFont(style::font(10.0f));
        amount->setColour(juce::Label::backgroundColourId, palette::canvas);
        amount->show(m.amount);
        amount->onDragStart = [this] { graph.editor.session.beginChannelGesture("Modulation amount"); };
        amount->onDragged = [this, m](double value)
        { auto next = m; next.amount = value; graph.editor.session.setModulation(graph.rack.id, next); graph.repaint(); };
        amount->onDragEnd = [this] { graph.editor.session.endChannelGesture(); graph.editor.changed(juce::Result::ok()); };
        amount->onTextChange = [this, m, raw = amount.get()]
        {
            auto next = m;
            next.amount = raw->getText().retainCharacters("0123456789.-").getDoubleValue() / 100.0;
            graph.editor.changed(graph.editor.session.setModulation(graph.rack.id, next));
        };
        auto& edit = action(juce::String::fromUTF8("▸"), [this, m] { graph.editor.editModulation(graph.rack.id, m.node, m.parameter, getScreenBounds()); });
        edit.setTitle("Edit modulation to " + m.label);
        edit.setTooltip("Curve, invert and amount of this mod cable");
        auto& remove = action(juce::String::fromUTF8("✕"), [this, m] { graph.editor.changed(graph.editor.session.unmodulate(graph.rack.id, m.source, m.node, m.parameter)); });
        remove.setTitle("Remove modulation to " + m.label);
        remove.setTooltip("Remove this mod cable");
        addAndMakeVisible(*label);
        addAndMakeVisible(*amount);
        targetRows.push_back({ label.get(), amount.get(), &edit, &remove, m });
        controls.push_back(std::move(label));
        controls.push_back(std::move(amount));
    }
}

// D59.4: Rack In's SC pin hears the rack's sidechain: the D58 sources, linked from this menu.
void RackEditor::NodeView::showSidechainMenu()
{
    auto& session = graph.editor.session;
    const auto plugin = session.rackPluginState(graph.rack.id);
    if (!plugin.isValid()) return;
    const auto sources = session.sidechainSources(plugin);
    juce::PopupMenu menu;
    menu.addSectionHeader("Sidechain sources");
    for (int i = 0; i < static_cast<int>(sources.size()); ++i)
        menu.addItem(i + 1, sources[(size_t) i].name, sources[(size_t) i].available, sources[(size_t) i].linked);
    if (sources.empty()) menu.addItem(-1, "No other channels", false);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
        [safe = juce::Component::SafePointer<RackEditor>(&graph.editor), plugin, sources](int choice)
        {
            if (safe == nullptr || choice <= 0) return;
            const auto& source = sources[(size_t) choice - 1];
            safe->changed(safe->session.setSidechainSource(plugin, source.track, !source.linked));
        });
}

//==============================================================================
// D59.4: every mod cable on one control: source, amount (-100 % to +100 %), curve, invert, remove;
// the base and the resulting swing under them. A callout like the mapping editor; each edit is one undo step.
class RackEditor::ModulationEditor final : public juce::Component, private juce::AsyncUpdater
{
public:
    ModulationEditor(RackEditor& owner, juce::String rackID, juce::String nodeID, juce::String parameterID)
        : editor(owner), rack(std::move(rackID)), node(std::move(nodeID)), parameter(std::move(parameterID))
    {
        setTitle("Modulation");
        build();
    }
    ~ModulationEditor() override { cancelPendingUpdate(); }
    void sync() { if (!orphaned) triggerAsyncUpdate(); }
    void orphan()
    {
        orphaned = true;
        cancelPendingUpdate();
        setEnabled(false);
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key != juce::KeyPress::escapeKey) return false;
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        return true;
    }
    void paint(juce::Graphics& g) override
    {
        g.setFont(style::font(10.0f));
        g.setColour(palette::secondary);
        g.drawText(title, 10, 6, width - 20, 16, juce::Justification::centredLeft, true);
        for (const auto& [text, x] : std::initializer_list<std::pair<const char*, int>> { { "SOURCE", 10 }, { "AMOUNT", 130 }, { "CURVE", 290 }, { "INVERT", 404 } })
            g.drawText(text, x, 26, 100, 14, juce::Justification::centredLeft, false);
        g.drawText(footer, 10, getHeight() - 24, width - 20, 16, juce::Justification::centredLeft, true);
    }
    static constexpr int width = 480, rowHeight = 26;

private:
    void handleAsyncUpdate() override
    {
        if (orphaned) return;
        for (auto& child : parts)
            if (auto* label = dynamic_cast<juce::Label*>(child.get()); label != nullptr && label->isBeingEdited()) return;
        build();
    }
    bool orphaned = false;
    template <typename T> T& part(std::unique_ptr<T> created)
    {
        auto& raw = *created;
        addAndMakeVisible(raw);
        parts.push_back(std::move(created));
        return raw;
    }
    void apply(const juce::Result& result)
    {
        if (result.failed() && editor.onResult) editor.onResult(result);
        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<RackEditor>(&editor)] { if (safe != nullptr) safe->changed(juce::Result::ok()); });
    }
    static juce::String percentText(double amount) { return (amount > 0 ? "+" : "") + juce::String(juce::roundToInt(amount * 100.0)) + " %"; }
    void build()
    {
        parts.clear();
        auto& session = editor.session;
        std::vector<ProjectSession::Modulation> rows;
        for (const auto& m : session.modulations(rack)) if (m.node == node && m.parameter == parameter) rows.push_back(m);
        title = rows.empty() ? juce::String("Modulation") : rows.front().label + juce::String::fromUTF8(" · modulation");
        int y = 42;
        for (const auto& m : rows)
        {
            auto& source = part(std::make_unique<juce::Label>());
            source.setText(m.sourceName, juce::dontSendNotification);
            source.setTitle("Source");
            source.setFont(style::font(style::metrics::small));
            source.setColour(juce::Label::backgroundColourId, palette::field);
            source.setBounds(10, y, 112, 22);
            auto& amount = part(std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::NoTextBox));
            amount.setTitle("Amount");
            amount.setRange(-1.0, 1.0, 0.0);
            amount.setValue(m.amount, juce::dontSendNotification);
            amount.setDoubleClickReturnValue(true, 0.0);
            amount.setTooltip("The amount, -100 % to +100 % of the control's range; double-click for 0");
            amount.setBounds(130, y, 100, 22);
            auto& typed = part(std::make_unique<juce::Label>());
            typed.setText(percentText(m.amount), juce::dontSendNotification);
            typed.setTitle("Amount value");
            typed.setEditable(false, true, false);
            typed.setFont(style::font(style::metrics::small));
            typed.setColour(juce::Label::backgroundColourId, palette::canvas);
            typed.setBounds(234, y, 50, 22);
            amount.onDragStart = [this] { editor.session.beginChannelGesture("Modulation amount"); };
            amount.onDragEnd = [this] { editor.session.endChannelGesture(); apply(juce::Result::ok()); };
            amount.onValueChange = [this, m, raw = &amount, text = &typed]
            {
                auto next = m;
                next.amount = raw->getValue();
                text->setText(percentText(next.amount), juce::dontSendNotification);
                const auto result = editor.session.setModulation(rack, next);
                if (result.failed() && editor.onResult) editor.onResult(result);
            };
            typed.onTextChange = [this, m, raw = &typed]
            {
                auto next = m;
                next.amount = raw->getText().retainCharacters("0123456789.-").getDoubleValue() / 100.0;
                apply(editor.session.setModulation(rack, next));
            };
            auto& curve = part(std::make_unique<juce::ComboBox>());
            curve.setTitle("Curve");
            curve.addItemList({ "Linear", "Equal power", "Exponential", "Logarithmic", "Step" }, 1);
            curve.setSelectedItemIndex(static_cast<int>(m.curve), juce::dontSendNotification);
            curve.setBounds(290, y, 108, 22);
            curve.onChange = [this, m, raw = &curve]
            {
                auto next = m;
                next.curve = static_cast<ProjectSession::MacroCurve>(raw->getSelectedItemIndex());
                apply(editor.session.setModulation(rack, next));
            };
            auto& invert = part(std::make_unique<juce::TextButton>(m.invert ? "On" : "Off"));
            invert.setTitle("Invert");
            invert.setToggleState(m.invert, juce::dontSendNotification);
            invert.setBounds(404, y, 40, 22);
            invert.onClick = [this, m] { auto next = m; next.invert = !m.invert; apply(editor.session.setModulation(rack, next)); };
            auto& remove = part(std::make_unique<juce::TextButton>(juce::String::fromUTF8("✕")));
            remove.setTitle("Remove modulation");
            remove.setTooltip("Remove this mod cable");
            remove.setBounds(450, y, 22, 22);
            remove.onClick = [this, m] { apply(editor.session.unmodulate(rack, m.source, m.node, m.parameter)); };
            y += rowHeight;
        }
        footer.clear();
        if (const auto view = session.modulationView(rack, node, parameter))
        {
            const auto text = [&](double normalised) { return session.rackParameterText(rack, node, parameter, normalised); };
            footer << "Base " << text(view->base) << "    Swing " << text(view->low) << juce::String::fromUTF8(" – ") << text(view->high);
        }
        setSize(width, y + 34);
        repaint();
    }
    RackEditor& editor;
    juce::String rack, node, parameter, title, footer;
    std::vector<std::unique_ptr<juce::Component>> parts;
};

void RackEditor::selectModulation(const juce::String& rack, const ProjectSession::Modulation& m)
{
    select(rack, {}, {});
    modSelection = m;
    repaintGraphs();
}

void RackEditor::editModulation(const juce::String& rack, const juce::String& node, const juce::String& parameter, juce::Rectangle<int> screenArea)
{
    if (modulationEditor != nullptr)
        if (auto* box = modulationEditor->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    auto content = std::make_unique<ModulationEditor>(*this, rack, node, parameter);
    modulationEditor = content.get();
    auto& callout = juce::CallOutBox::launchAsynchronously(std::move(content), screenArea, nullptr);
    callout.setLookAndFeel(&getLookAndFeel());
}

void RackEditor::showSidechainSources(const juce::String& rack)
{
    NodeView* rail = nullptr;
    forEachBox([&](Box& box)
    {
        if (box.rack.id != rack || (rail != nullptr && !box.windowed)) return;
        for (auto& view : box.graph.nodes) if (view->node.id == ProjectSession::rackInput) rail = view.get();
    });
    if (rail != nullptr && rail->isShowing()) rail->showSidechainMenu();
}


//==============================================================================
//==============================================================================
// D59.5: the installed plugins of one kind with a search, in a callout beside the node it replaces
// (an Empty node or a missing plugin). Return or a double-click chooses; the node keeps its cables.
RackEditor::RackEditor(ProjectSession& owner) : session(owner)
{
    setTitle("FX Racks");
    view.setViewedComponent(&content, false);
    view.setScrollBarsShown(false, true);
    addAndMakeVisible(view);
    empty.setJustificationType(juce::Justification::centred);
    empty.setColour(juce::Label::textColourId, palette::secondary);
    addChildComponent(empty);
    saver.onResult = [this](const juce::Result& result) { if (onResult) onResult(result); };
    saver.onSaved = [this] { if (onPresetSaved) onPresetSaved(); };
    startTimerHz(30);
}

RackEditor::~RackEditor()
{
    stopTimer();
    // An open callout refers to this editor: it stops listening now and closes on the next message.
    if (auto* open = dynamic_cast<MappingEditor*>(mappingEditor.getComponent())) open->orphan();
    if (auto* open = dynamic_cast<ModulationEditor*>(modulationEditor.getComponent())) open->orphan();
    windows.clear();
}

void RackEditor::paint(juce::Graphics& g) { g.fillAll(palette::canvas); }

void RackEditor::resized()
{
    view.setBounds(getLocalBounds());
    empty.setBounds(view.getBounds());
    // Spines and New rack keep their width; the open racks share the rest, never under a usable minimum
    // (the row scrolls then).
    const int open = static_cast<int>(boxes.size());
    const int fixed = gap + static_cast<int>(spines.size()) * (spineWidth + gap) + (newRack ? newRackWidth + gap : 0);
    const int boxWidth = open > 0 ? std::max(minimumBoxWidth, (view.getWidth() - fixed) / open - gap) : 0;
    const int width = fixed + open * (boxWidth + gap);
    const int height = std::max(0, getHeight() - (width > view.getWidth() ? view.getScrollBarThickness() : 0));
    int x = gap;
    for (auto* item : row)
    {
        const int w = dynamic_cast<Spine*>(item) != nullptr ? spineWidth : boxWidth;
        item->setBounds(x, gap, w, std::max(0, height - gap * 2));
        x += w + gap;
    }
    if (newRack) newRack->setBounds(x, gap, newRackWidth, std::max(0, height - gap * 2));
    content.setSize(std::max(width, view.getWidth()), height);
}

void RackEditor::paintOverChildren(juce::Graphics& g)
{
    // D59.5: where a dropped preset lands: the end of the chain, before New rack; an instrument preset
    // in the Plugin slot, first in the row.
    if (!dropHover || newRack == nullptr) return;
    const auto at = getLocalArea(&content, dropInstrument && !boxes.empty() ? boxes.front()->getBounds() : newRack->getBounds());
    g.setColour(palette::accent);
    g.fillRoundedRectangle(static_cast<float>(at.getX() - gap / 2 - 1), static_cast<float>(at.getY()), 2.0f, static_cast<float>(at.getHeight()), 1.0f);
}

void RackEditor::insertPreset(const juce::ValueTree& preset, const juce::String& name, const juce::String& fill)
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid()) return;
    if (!preset.hasType(ProjectSession::rackPresetType)) { changed(juce::Result::fail(name + " could not be read as a rack preset.")); return; }
    juce::Component::SafePointer<RackEditor> safe(this);
    const auto load = [safe, target, preset, fill](bool replace)
    {
        if (safe == nullptr) return;
        juce::String created;
        const auto result = safe->session.loadRackPreset(target, preset, fill, replace, &created);
        safe->changed(result);
        if (result.wasOk()) safe->focusRack(created);
    };
    if (fill.isEmpty() && ProjectSession::presetIsInstrument(preset) && session.instrumentName(target) != "None")
    {
        questionOpen = true;
        presetQuestion = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::QuestionIcon)
            .withTitle("Replace the instrument " + session.instrumentName(target) + " on " + session.trackName(target) + "?")
            .withMessage(name + " takes the Plugin slot. One undo step.")
            .withAssociatedComponent(this).withButton("Cancel", 0).withButton("Replace", 1),
            [safe, load](int answer)
            {
                if (safe == nullptr) return;
                safe->questionOpen = false;
                if (answer == 1) load(true);
            });
        return;
    }
    load(false);
}

void RackEditor::deleteRack(const juce::String& rackID)
{
    const auto id = rackID.isNotEmpty() ? rackID : focused;
    if (!session.rack(id)) return;
    const auto result = session.deleteRack(id);
    if (id == focused) select({}, {}, {});
    changed(result);
}

void RackEditor::savePreset(const juce::String& rackID)
{
    const auto id = rackID.isNotEmpty() ? rackID : focused;
    const auto rack = session.rack(id);
    if (!rack) return;
    saver.open(*this, { session.rackLibraryRoot(), presetLibrary::rackExtension, juce::String::fromUTF8("Save rack as preset"),
                        "Saves the graph, plugin states, macros, mappings, modulators, snapshots and pinned macros.", rack->name,
                        [this, id] { return session.rackPreset(id); } });
}

bool RackEditor::canReplaceMissing() const
{
    if (focused.isEmpty() || nodeSelection.size() != 1) return false;
    const auto rack = session.rack(focused);
    if (!rack) return false;
    for (const auto& node : rack->nodes) if (node.id == nodeSelection[0]) return node.missing;
    return false;
}

void RackEditor::replaceMissing()
{
    if (!canReplaceMissing()) return;
    juce::Rectangle<int> area = getScreenBounds().withSizeKeepingCentre(10, 10);
    forEachBox([&](Box& box)
    {
        if (box.rack.id != focused) return;
        for (auto& view : box.graph.nodes) if (view->node.id == nodeSelection[0] && view->isShowing()) area = view->getScreenBounds();
    });
    choosePlugin(focused, nodeSelection[0], area);
}

void RackEditor::choosePlugin(const juce::String& rackID, const juce::String& nodeID, juce::Rectangle<int> screenArea)
{
    const auto rack = session.rack(rackID);
    if (!rack) return;
    const Node* target = nullptr;
    for (const auto& node : rack->nodes) if (node.id == nodeID) target = &node;
    if (target == nullptr || !(target->missing || target->type == rackNode::emptyType)) return;
    // A missing plugin is replaced by one of its kind (an instrument keeps its MIDI pin); an Empty node in an
    // instrument rack takes an instrument or an effect, elsewhere an effect.
    const bool missingInstrument = target->missing && !target->inputs.empty() && target->inputs.front().midi;
    juce::Array<juce::PluginDescription> plugins;
    juce::String kind = "Audio effects";
    if (target->missing ? missingInstrument : rack->instrument) { plugins = session.instruments(); kind = "Instruments"; }
    if (!target->missing && rack->instrument) { plugins.addArray(session.effects()); kind = "Plugins"; }
    if (plugins.isEmpty() && kind == "Audio effects") plugins = session.effects();
    const auto title = target->missing ? "Replace " + target->name : juce::String("Choose a plugin");
    const auto note = target->missing ? juce::String::fromUTF8("Keeps position and cables · ") + target->name + juce::String::fromUTF8("'s state is dropped · one undo step")
                                      : juce::String::fromUTF8("Takes the Empty node's place and cables · one undo step");
    juce::Component::SafePointer<RackEditor> safe(this);
    picker = PluginPicker::launch(std::make_unique<PluginPicker>(title, plugins, kind, note, target->missing ? "Replace" : "Choose",
        [safe, rackID, nodeID](const juce::PluginDescription& plugin)
        { if (safe != nullptr) safe->changed(safe->session.replaceRackNode(rackID, nodeID, plugin)); }), screenArea);
}

bool RackEditor::isInterestedInDragSource(const SourceDetails& details)
{
    // JUCE asks with the drag's start position (inside the browser), so where it hovers is checked on move and drop.
    return (PresetList::isPresetDrag(details.description) || PluginList::pluginFor(details.description)) && track.isValid();
}

void RackEditor::itemDragEnter(const SourceDetails& details) { itemDragMove(details); }

void RackEditor::itemDragMove(const SourceDetails& details)
{
    const auto plugin = PluginList::pluginFor(details.description);
    dropInstrument = plugin ? plugin->isInstrument : PresetList::dragIsInstrument(details.description);
    if (!dropHover) { dropHover = true; repaint(); }
}

void RackEditor::itemDragExit(const SourceDetails&)
{
    dropHover = false;
    repaint();
}

void RackEditor::itemDropped(const SourceDetails& details)
{
    const bool over = dropHover;
    dropHover = false;
    repaint();
    if (!over) return;
    // D94: a plugin on the row: an effect is a normal insert at the end of the chain, an instrument takes the Plugin slot.
    if (const auto plugin = PluginList::pluginFor(details.description))
    {
        if (plugin->isInstrument) { if (onInstrumentDropped) onInstrumentDropped(track, *plugin); return; }
        changed(session.loadEffect(*plugin, track));
        return;
    }
    juce::String name;
    const auto preset = PresetList::presetFor(details.description, &name);
    insertPreset(preset, name);
}

void RackEditor::forEachBox(const std::function<void(Box&)>& visit) const
{
    for (auto& box : boxes) visit(*box);
    for (auto& [id, window] : windows) if (window->box) visit(*window->box);
}

void RackEditor::repaintGraphs()
{
    forEachBox([](Box& box) { box.graph.repaint(); });
}

void RackEditor::timerCallback()
{
    // The flow animation runs while the transport plays or the track sounds (an instrument played
    // live), held half a second past the last signal so it does not flicker; only with a graph on screen.
    // shortcut: the signal is the selected track's meter, so a window kept for another track's rack
    // animates with the selected track; read the rack's own track if that ever matters.
    const bool visible = isShowing() || !windows.empty();
    // Macro values moved anywhere (a lane, the mixer, a controller) follow here at the timer rate.
    if (visible && session.macroValueRevision() != seenMacroRevision)
    {
        seenMacroRevision = session.macroValueRevision();
        syncValues();
    }
    if (visible) forEachBox([](Box& box) { for (auto& node : box.graph.nodes) node->syncActive(); });
    // D59.4: modulators and the controls they move show their live values at this rate.
    if (visible)
        forEachBox([](Box& box)
        {
            const bool live = std::any_of(box.graph.nodes.begin(), box.graph.nodes.end(), [](auto& view) { return view->node.modulator; });
            if (!live) return;
            for (auto& view : box.graph.nodes) view->repaint();
            box.strip.repaint();
        });
    const auto level = visible && track.isValid() ? session.trackMeter(track, 2) : ProjectSession::MeterReading {};
    quietTicks = std::max(level.leftDb, level.rightDb) > -70.0 ? 15 : std::max(0, quietTicks - 1);
    flowing = visible && (session.isPlaying() || quietTicks > 0);
    if (flowing) { phase = std::fmod(phase + 1.1f, flowSpacing * 1000.0f); repaintGraphs(); }
    else if (phase != 0.0f) { phase = 0.0f; repaintGraphs(); }
}

// D59.2: what about macros needs new views (not their values): count, names, kinds, pins, MIDI and mapping targets.
juce::String RackEditor::macroSignature(const juce::String& rackID) const
{
    juce::String text;
    for (const auto& macro : session.macros(rackID))
    {
        text << "^" << macro.id << macro.name << int(macro.kind) << int(macro.pinned) << macro.cc;
        for (const auto& mapping : macro.mappings) text << "@" << mapping.node << mapping.parameter;
    }
    return text << "!" << session.armedMacro() << session.learningMacro();
}

juce::String RackEditor::signature() const
{
    juce::String text = track.isValid() ? session.trackName(track) : juce::String();
    for (const auto& rack : racks)
    {
        text << "|" << rack.id << rack.name << rack.slot << int(rack.bypassed) << rack.latencySamples << int(isDetached(rack.id)) << int(rack.folded);
        for (const auto& node : rack.nodes)
        {
            text << ";" << node.id << node.name << node.position.toString() << int(node.bypassed) << int(node.outputs.size()) << int(node.inputs.size())
                 << int(node.folded) << (node.type == rackNode::articulationType ? sendsWidth(node) : 0);
            // D59.3b: articulation names label the output pins; CC Remap rows are views of their own.
            for (const auto& pin : node.outputs) text << pin.name;
            text << node.listRows << session.rackNodeText(rack.id, node.id, "map");
            // D59.3a: a MIDI Filter shows one chip per listed CC.
            for (const auto cc : session.rackNodeControllers(rack.id, node.id)) text << "c" << cc;
        }
        for (const auto& cable : rack.cables) text << "," << cable.source << cable.sourcePin << cable.dest << cable.destPin;
        for (const auto& node : rack.nodes) text << "~" << node.exposed.joinIntoString(",");
        text << macroSignature(rack.id);
        // D59.4: mod cables (not their amounts, which sync in place) and the snapshots' existence.
        for (const auto& m : session.modulations(rack.id)) text << "%" << m.source << m.node << m.parameter;
        const auto snapshots = session.snapshots(rack.id);
        text << "s" << int(snapshots.storedA) << int(snapshots.storedB) << int(snapshots.pinned);
        // Linking a sidechain source lights Rack In's SC pin and its cables.
        if (const auto plugin = session.rackPluginState(rack.id); plugin.isValid())
            for (const auto& source : session.sidechainSources(plugin)) text << "c" << int(source.linked);
    }
    return text;
}

void RackEditor::refresh()
{
    track = session.selectedTrackIdentity();
    racks = track.isValid() ? session.racks(track) : std::vector<ProjectSession::Rack> {};
    // A window outlives a track change, but not its rack.
    for (auto it = windows.begin(); it != windows.end();)
        it = session.rack(it->first) ? std::next(it) : windows.erase(it);
    if (focused.isNotEmpty() && !session.rack(focused)) select({}, {}, {});
    juce::String now = signature() + "#" + juce::String(int(track.isValid()));
    for (auto& [id, window] : windows)
        if (const auto rack = session.rack(id))
        {
            now << "#w" << id << rack->name << int(rack->bypassed);
            for (const auto& node : rack->nodes)
            {
                now << node.id << node.position.toString() << int(node.bypassed) << int(node.outputs.size()) << int(node.inputs.size()) << int(node.folded)
                    << (node.type == rackNode::articulationType ? sendsWidth(node) : 0);
                for (const auto cc : session.rackNodeControllers(id, node.id)) now << "c" << cc;
            }
            for (const auto& cable : rack->cables) now << cable.source << cable.sourcePin << cable.dest << cable.destPin;
            for (const auto& node : rack->nodes) now << "~" << node.exposed.joinIntoString(",");
            now << macroSignature(id);
        }
    if (now != built)
    {
        rebuild();
        for (auto& [id, window] : windows) window->rebuild();
    }
    else syncValues();
    built = now;
    // Map mode and learning end when their rack is gone.
    if (session.armedMacroRack().isNotEmpty() && !session.rack(session.armedMacroRack())) session.armMacroMap({}, {});
    if (macroRack.isNotEmpty() && !session.macro(macroRack, macroSelection)) { macroRack.clear(); macroSelection.clear(); }
    if (auto* open = dynamic_cast<MappingEditor*>(mappingEditor.getComponent())) open->sync();
    if (auto* open = dynamic_cast<ModulationEditor*>(modulationEditor.getComponent())) open->sync();
    repaint();
}

void RackEditor::syncValues()
{
    forEachBox([this](Box& box)
    {
        box.graph.macros = session.macros(box.rack.id);
        box.graph.mods = session.modulations(box.rack.id);
        box.strip.sync();
        for (auto& node : box.graph.nodes) node->sync();
    });
}

RackEditor::MacroCell* RackEditor::cellOf(const juce::String& rack, const juce::String& macro) const
{
    MacroCell* found = nullptr;
    forEachBox([&](Box& box)
    {
        if (box.rack.id != rack) return;
        for (auto& cell : box.strip.cells)
            if (cell->macro.id == macro && (found == nullptr || box.windowed)) found = cell.get();
    });
    return found;
}

void RackEditor::selectMacro(const juce::String& rack, const juce::String& macro)
{
    macroRack = rack;
    macroSelection = macro;
    if (focused != rack) select(rack, {}, {});
    // Map mode stays on while macros change: the macro clicked is the one the next touches map.
    if (mapModeOn() && session.armedMacro() != macro)
    {
        session.armMacroMap(rack, macro);
        built.clear();
        refresh();
        return;
    }
    forEachBox([](Box& box) { for (auto& cell : box.strip.cells) cell->repaint(); });
}

bool RackEditor::hasSelectedMacro() const { return macroRack.isNotEmpty() && session.macro(macroRack, macroSelection).has_value(); }

void RackEditor::toggleMapMode()
{
    if (session.armedMacro().isNotEmpty() && (session.armedMacro() == macroSelection || !hasSelectedMacro())) session.armMacroMap({}, {});
    else if (hasSelectedMacro()) session.armMacroMap(macroRack, macroSelection);
    built.clear(); // controls change how they take clicks
    refresh();
}

juce::String RackEditor::macroCountLoss(const juce::String& rack, int count) const
{
    const auto all = session.macros(rack);
    int mappings = 0, controllers = 0, pins = 0;
    for (size_t i = static_cast<size_t>(std::max(0, count)); i < all.size(); ++i)
    {
        mappings += static_cast<int>(all[i].mappings.size());
        controllers += all[i].cc >= 0 ? 1 : 0;
        pins += all[i].pinned ? 1 : 0;
    }
    if (mappings + controllers + pins == 0) return {};
    juce::StringArray parts;
    const auto counted = [&](int n, const char* one, const char* many) { if (n > 0) parts.add(juce::String(n) + " " + (n == 1 ? one : many)); };
    counted(mappings, "mapping", "mappings");
    counted(controllers, "learned MIDI controller", "learned MIDI controllers");
    counted(pins, "pin", "pins");
    const auto first = count + 1, last = static_cast<int>(all.size());
    return (first == last ? "Macro " + juce::String(first) + " has " : "Macros " + juce::String(first) + juce::String::fromUTF8("–") + juce::String(last) + " have ")
         + parts.joinIntoString(", ") + ".";
}

void RackEditor::setMacroCount(const juce::String& rack, int count)
{
    const auto loss = macroCountLoss(rack, count);
    if (loss.isEmpty()) { changed(session.setMacroCount(rack, count)); return; }
    juce::Component::SafePointer<RackEditor> safe(this);
    countConfirmation = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Remove macros?")
        .withMessage(loss + " Remove them with their mappings? This can be undone.")
        .withAssociatedComponent(this).withButton("Cancel", 0).withButton("Remove", 1),
        [safe, rack, count](int result)
        {
            // The box owns this callback: it must not be destroyed from inside it.
            if (safe == nullptr) return;
            safe->countQuestionOpen = false;
            if (result == 1) safe->changed(safe->session.setMacroCount(rack, count));
        });
    countQuestionOpen = true;
}

void RackEditor::learnSelectedMacro()
{
    if (!hasSelectedMacro()) return;
    session.learnMacroMidi(macroRack, macroSelection);
    built.clear();
    refresh();
}

void RackEditor::pinSelectedMacro()
{
    if (const auto macro = hasSelectedMacro() ? session.macro(macroRack, macroSelection) : std::nullopt)
        changed(session.setMacroPinned(macroRack, macroSelection, !macro->pinned));
}

void RackEditor::resetSelectedMacro()
{
    if (hasSelectedMacro()) changed(session.resetMacro(macroRack, macroSelection));
}

void RackEditor::renameSelectedMacro()
{
    if (auto* cell = hasSelectedMacro() ? cellOf(macroRack, macroSelection) : nullptr) cell->rename();
}

void RackEditor::editSelectedMacro()
{
    auto* cell = hasSelectedMacro() ? cellOf(macroRack, macroSelection) : nullptr;
    if (cell == nullptr || !cell->isShowing()) return;
    if (mappingEditor != nullptr)
        if (auto* box = mappingEditor->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    auto content = std::make_unique<MappingEditor>(*this, macroRack, macroSelection);
    mappingEditor = content.get();
    auto& callout = juce::CallOutBox::launchAsynchronously(std::move(content), cell->getScreenBounds(), nullptr);
    callout.setLookAndFeel(&getLookAndFeel());
}

void RackEditor::rebuild()
{
    row.clear();
    boxes.clear();
    spines.clear();
    newRack.reset();
    empty.setVisible(!track.isValid());
    empty.setText("Select a track to see its racks.", juce::dontSendNotification);
    if (track.isValid())
    {
        for (const auto& rack : racks)
        {
            if (rack.folded)
            {
                spines.push_back(std::make_unique<Spine>(*this, rack));
                row.push_back(spines.back().get());
            }
            else
            {
                boxes.push_back(std::make_unique<Box>(*this, rack, false));
                row.push_back(boxes.back().get());
            }
            content.addAndMakeVisible(*row.back());
        }
        newRack = std::make_unique<juce::TextButton>("+ New rack");
        newRack->setTitle("New rack");
        newRack->setTooltip("Add an empty rack as the last insert of " + session.trackName(track));
        newRack->onClick = [this] { addRack(); };
        content.addAndMakeVisible(*newRack);
    }
    resized();
}

void RackEditor::focusRack(juce::String rackID)
{
    refresh();
    // Swaps the rack in: it opens and the track's other racks fold to spines.
    for (const auto& rack : racks) session.setRackFolded(rack.id, rack.id != rackID);
    refresh();
    select(rackID, {}, {});
    for (auto& box : boxes)
        if (box->rack.id == rackID) view.setViewPosition(std::max(0, box->getX() - gap), 0);
}

juce::Component* RackEditor::spineOf(int index) const
{
    return juce::isPositiveAndBelow(index, spineCount()) ? spines[static_cast<size_t>(index)].get() : nullptr;
}

void RackEditor::foldSelection()
{
    const auto rack = focused.isNotEmpty() ? session.rack(focused) : std::nullopt;
    if (!rack || nodeSelection.isEmpty()) return;
    // Mixed selection: one press folds all; when every node is already folded it opens them.
    bool allFolded = true;
    for (const auto& node : rack->nodes)
        if (nodeSelection.contains(node.id) && !node.folded) allFolded = false;
    changed(session.setRackNodesFolded(focused, nodeSelection, !allFolded));
}

void RackEditor::foldAll(bool folded)
{
    const auto rack = focused.isNotEmpty() ? session.rack(focused) : std::nullopt;
    if (!rack) return;
    juce::StringArray all;
    for (const auto& node : rack->nodes) if (!isEnd(node)) all.add(node.id);
    changed(session.setRackNodesFolded(focused, all, folded));
}

void RackEditor::foldFocusedRack()
{
    const auto rack = focused.isNotEmpty() ? session.rack(focused) : std::nullopt;
    if (!rack) return;
    bool folded = false;
    for (const auto& shown : racks) if (shown.id == focused) folded = shown.folded;
    changed(session.setRackFolded(focused, !folded));
}

bool RackEditor::canFocusAdjacentRack() const
{
    const auto target = session.selectedTrackIdentity();
    return target.isValid() && session.racks(target).size() > 1;
}

void RackEditor::focusAdjacentRack(int step)
{
    refresh();
    if (racks.empty()) return;
    int at = -1;
    for (size_t i = 0; i < racks.size(); ++i) if (racks[i].id == focused) at = static_cast<int>(i);
    if (at < 0) for (size_t i = 0; i < racks.size(); ++i) if (!racks[i].folded) { at = static_cast<int>(i); break; }
    const int count = static_cast<int>(racks.size());
    const int next = at < 0 ? (step > 0 ? 0 : count - 1) : ((at + step) % count + count) % count;
    focusRack(racks[(size_t) next].id);
}


void RackEditor::select(const juce::String& rack, const juce::StringArray& nodes, const std::vector<ProjectSession::RackCable>& cables)
{
    focused = rack;
    modSelection.reset();
    nodeSelection = nodes;
    nodeSelection.removeString(ProjectSession::rackInput);
    nodeSelection.removeString(ProjectSession::rackOutput);
    cableSelection = cables;
    forEachBox([](Box& box)
    {
        box.repaint();
        box.graph.repaint();
        for (auto& node : box.graph.nodes) node->repaint();
    });
}

bool RackEditor::canEditArticulationRow(int row) const
{
    if (nodeSelection.size() != 1 || row < 0) return false;
    const auto rack = session.rack(focused);
    if (!rack) return false;
    for (const auto& node : rack->nodes)
        if (node.id == nodeSelection[0]) return node.type == rackNode::articulationType && row < static_cast<int>(node.outputs.size());
    return false;
}

void RackEditor::toggleArticulationFirst(int row)
{
    if (!canEditArticulationRow(row)) return;
    const auto rack = focused, id = nodeSelection[0], key = "skipFirst" + juce::String(row + 1);
    changed(session.setRackNodeValue(rack, id, key, session.rackNodeValue(rack, id, key) == 0 ? 1 : 0));
}

void RackEditor::chooseArticulationColour(int row)
{
    if (!canEditArticulationRow(row) || !onChooseColour) return;
    const auto rack = focused, node = nodeSelection[0];
    const auto model = session.rack(rack);
    for (const auto& n : model->nodes) if (n.id == node)
    {
        const auto output = n.outputs[(size_t) row];
        const juce::Component::SafePointer<RackEditor> safe(this);
        onChooseColour(output.name, session.articulationColour(rack, node, output.via), [safe, rack, node, id = output.via](juce::Colour colour)
        { if (safe) safe->changed(safe->session.setArticulationColour(rack, node, id, colour)); });
        return;
    }
}

void RackEditor::randomiseArticulationColours()
{
    if (canEditArticulationRow(0)) changed(session.randomiseArticulationColours(focused, nodeSelection[0]));
}

void RackEditor::resetArticulationColour(int row)
{
    if (!canEditArticulationRow(row)) return;
    const auto model = session.rack(focused);
    for (const auto& node : model->nodes) if (node.id == nodeSelection[0])
    { changed(session.setArticulationColour(focused, node.id, node.outputs[(size_t) row].via, {})); return; }
}

void RackEditor::changed(const juce::Result& result)
{
    if (result.failed() && onResult) onResult(result);
    if (onChanged) onChanged();
    else refresh();
}

void RackEditor::detach(const juce::String& rackID)
{
    if (!session.rack(rackID)) return;
    auto& window = windows[rackID];
    if (window == nullptr) window = std::make_unique<Window>(*this, rackID);
    window->setVisible(true);
    window->toFront(true);
    select(rackID, {}, {});
    built.clear(); // the tab's box reflects the window in its tooltip
    refresh();
}

bool RackEditor::isDetached(const juce::String& rackID) const { return windows.count(rackID) != 0; }

juce::Component* RackEditor::windowOf(const juce::String& rackID) const
{
    const auto found = windows.find(rackID);
    return found != windows.end() ? found->second.get() : nullptr;
}

void RackEditor::closeWindows()
{
    windows.clear();
    built.clear();
    refresh();
}

bool RackEditor::owns(const juce::Component* component) const
{
    if (component == nullptr) return false;
    if (component == this || isParentOf(component)) return true;
    for (auto& [id, window] : windows)
        if (component == window.get() || window->isParentOf(component)) return true;
    return false;
}

juce::Component* RackEditor::graphOf(int box) const
{
    return juce::isPositiveAndBelow(box, boxCount()) ? &boxes[static_cast<size_t>(box)]->graph : nullptr;
}

std::vector<juce::Component*> RackEditor::nodeViews(int box) const
{
    std::vector<juce::Component*> views;
    if (juce::isPositiveAndBelow(box, boxCount()))
        for (auto& view : boxes[static_cast<size_t>(box)]->graph.nodes) views.push_back(view.get());
    return views;
}

juce::String RackEditor::boxRack(int box) const
{
    return juce::isPositiveAndBelow(box, boxCount()) ? boxes[static_cast<size_t>(box)]->rack.id : juce::String();
}

bool RackEditor::viewFolded(const juce::Component* nodeView) const
{
    auto* view = dynamic_cast<const NodeView*>(nodeView);
    return view != nullptr && view->folded();
}

juce::Point<float> RackEditor::viewPin(const juce::Component* nodeView, bool output, int pin) const
{
    auto* view = dynamic_cast<const NodeView*>(nodeView);
    return view != nullptr ? view->pinCentre(output, pin) : juce::Point<float>();
}

juce::Point<float> RackEditor::viewModPin(const juce::Component* nodeView) const
{
    auto* view = dynamic_cast<const NodeView*>(nodeView);
    return view != nullptr ? view->modPin() : juce::Point<float>();
}

int RackEditor::macroCellCount(int box) const
{
    return juce::isPositiveAndBelow(box, boxCount()) ? static_cast<int>(boxes[static_cast<size_t>(box)]->strip.cells.size()) : 0;
}

juce::Viewport* RackEditor::viewportOf(int box) const
{
    return juce::isPositiveAndBelow(box, boxCount()) ? &boxes[static_cast<size_t>(box)]->scroller : nullptr;
}

bool RackEditor::canAddRack() const { return session.selectedTrackIdentity().isValid(); }

void RackEditor::addRack()
{
    const auto target = session.selectedTrackIdentity();
    if (!target.isValid()) return;
    const auto result = session.addRack(target);
    changed(result);
    if (result.wasOk())
    {
        const auto all = session.racks(target);
        if (!all.empty()) focusRack(all.back().id);
    }
}

// With nothing selected in the focused rack, Delete deletes the rack itself.
bool RackEditor::canDeleteSelection() const { return focused.isNotEmpty() && (!nodeSelection.isEmpty() || !cableSelection.empty() || modSelection.has_value() || canDeleteRack()); }

void RackEditor::deleteSelection()
{
    if (!canDeleteSelection()) return;
    if (nodeSelection.isEmpty() && cableSelection.empty() && !modSelection) { deleteRack(); return; }
    const auto rack = focused;
    const auto result = modSelection ? session.unmodulate(rack, modSelection->source, modSelection->node, modSelection->parameter)
                      : !nodeSelection.isEmpty() ? session.removeRackNodes(rack, nodeSelection) : session.disconnectRack(rack, cableSelection);
    select(rack, {}, {});
    changed(result);
}

void RackEditor::duplicateSelection()
{
    if (!canDuplicateSelection()) return;
    const auto rack = focused;
    juce::StringArray created;
    const auto result = session.duplicateRackNodes(rack, nodeSelection, &created);
    changed(result);
    // The copies become the selection, ready to be dragged into place.
    if (result.wasOk()) select(rack, created, {});
}

bool RackEditor::canBypassSelection() const { return focused.isNotEmpty() && !nodeSelection.isEmpty(); }

void RackEditor::bypassSelection()
{
    if (!canBypassSelection()) return;
    const auto rack = session.rack(focused);
    if (!rack) return;
    // Mixed selection: one press bypasses all; when every node is already off it enables them.
    bool allOff = true;
    for (const auto& node : rack->nodes)
        if (nodeSelection.contains(node.id) && !node.bypassed) allOff = false;
    changed(session.setRackNodesBypassed(focused, nodeSelection, !allOff));
}

void RackEditor::showAddNodeMenu(juce::Point<float> position)
{
    if (focused.isEmpty()) return;
    Graph* graph = nullptr;
    forEachBox([&](Box& box) { if (box.rack.id == focused && (graph == nullptr || box.windowed)) graph = &box.graph; });
    if (position.x < 0 && graph != nullptr) position = graph->visibleCentre();
    if (position.x < 0) position = { 0.5f, 0.5f };
    // D59.3a: an instrument rack also takes instruments (cabled on arrival) and the MIDI nodes.
    const bool instrumentRack = session.rack(focused).has_value() && session.rack(focused)->instrument;
    auto plugins = session.effects();
    const int effectCount = plugins.size();
    if (instrumentRack) plugins.addArray(session.instruments());
    juce::PopupMenu menu, pluginMenu;
    pluginMenu.addItem(4, "Search plugins...", !plugins.isEmpty());
    if (instrumentRack && plugins.size() > effectCount) pluginMenu.addSectionHeader("Instruments");
    for (int i = effectCount; i < plugins.size(); ++i) pluginMenu.addItem(100 + i, plugins[i].name);
    if (instrumentRack) pluginMenu.addSectionHeader("Effects");
    for (int i = 0; i < effectCount; ++i) pluginMenu.addItem(100 + i, plugins[i].name);
    if (plugins.isEmpty()) pluginMenu.addItem(2, instrumentRack ? "No plugins discovered" : "No audio effects discovered", false);
    pluginMenu.addSeparator();
    pluginMenu.addItem(3, "Discover plugins...");
    menu.addSectionHeader("Add node");
    menu.addSubMenu("Plugin", pluginMenu);
    static const char* types[] { rackNode::gainType, rackNode::msEncodeType, rackNode::msDecodeType, rackNode::crossoverType, rackNode::mixType,
                                 rackNode::keySplitType, rackNode::velocitySplitType, rackNode::velocityCurveType, rackNode::midiFilterType,
                                 rackNode::transposeType, rackNode::channelType, rackNode::midiMergeType,
                                 rackNode::articulationType, rackNode::rangeGuardType, rackNode::ccRemapType, rackNode::arpeggiatorType,
                                 rackNode::lfoType, rackNode::envelopeType, rackNode::pumpType };
    const char* names[] { "Gain", "M/S Encode", "M/S Decode", "Crossover", "Mix",
                          "Key Split", "Velocity Split", "Velocity Curve", "MIDI Filter", "Transpose", "Channel", "MIDI Merge",
                          "Articulation Split", "Range Guard", "CC Remap", "Arpeggiator", "LFO", "Envelope", "Pump" };
    constexpr int audioTypes = 5, midiEnd = 16, allTypes = 19;
    for (int i = 0; i < audioTypes; ++i) menu.addItem(10 + i, names[i]);
    // D59.4: modulators go in any rack.
    menu.addSectionHeader("Modulators");
    for (int i = midiEnd; i < allTypes; ++i) menu.addItem(10 + i, names[i]);
    if (instrumentRack)
    {
        menu.addSectionHeader("MIDI");
        for (int i = audioTypes; i < midiEnd; ++i)
            menu.addItem(10 + i, names[i], types[i] != rackNode::articulationType || session.canAddArticulationSplit(focused));
    }
    juce::Component* anchor = graph != nullptr ? static_cast<juce::Component*>(graph) : this;
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(anchor).withMousePosition(),
        [safe = juce::Component::SafePointer<RackEditor>(this), rack = focused, position, plugins](int choice)
        {
            if (safe == nullptr || choice == 0) return;
            if (choice == 3) { if (safe->onDiscoverPlugins) safe->onDiscoverPlugins(); return; }
            if (choice == 4)
            {
                safe->picker = PluginPicker::launch(std::make_unique<PluginPicker>("Add a plugin", plugins, "Plugins",
                    juce::String::fromUTF8("Adds a node to the rack · one undo step"), "Add",
                    [safe, rack, position](const juce::PluginDescription& plugin)
                    { if (safe != nullptr) safe->changed(safe->session.addRackPlugin(rack, plugin, position)); }),
                    PluginPicker::atPointer());
                return;
            }
            if (choice >= 10 && choice < 10 + allTypes) safe->changed(safe->session.addRackNode(rack, types[choice - 10], position));
            else if (choice >= 100 && choice - 100 < plugins.size()) safe->changed(safe->session.addRackPlugin(rack, plugins[choice - 100], position));
        });
}
}
