#pragma once
#include "ProjectSession.h"
#include "ComposerTheme.h"
#include <ComposerStyle.h>

// D72 boards 2 and 3: the Normalise and Strip Silence call-outs, hung from the first selected audio part. Each one
// measures the parts' visible regions in an audioAnalysis::Job as it opens (Analysing…, the primary disabled), then
// computes its result live from the measurements as the composer changes a value. Every number is a kit value
// slider (composer, 2026-11-13): drag, ⇧-drag fine, double-click the value to type it, double-click the travel to
// reset. Return commits through onApply, Escape or Cancel closes; closing a call-out cancels its analysis.
namespace composer
{
class AudioProcessView : public juce::Component, private juce::Timer
{
public:
    using Regions = std::vector<std::pair<juce::ValueTree, audioAnalysis::Region>>;
    AudioProcessView(Regions r, std::vector<juce::String> partNames, const juce::String& primaryText)
        : regions(std::move(r)), names(std::move(partNames))
    {
        std::vector<audioAnalysis::Region> inputs;
        for (const auto& entry : regions) inputs.push_back(entry.second);
        job = std::make_unique<audioAnalysis::Job>(std::move(inputs));
        cancel.setButtonText("Cancel");
        cancel.onClick = [this] { close(); };
        primary.setButtonText(primaryText + juce::String::fromUTF8(" ↩"));
        primary.setTitle(primaryText);
        primary.onClick = [this] { commit(); };
        primary.setEnabled(false);
        addAndMakeVisible(cancel);
        addAndMakeVisible(primary);
        setWantsKeyboardFocus(true);
        startTimerHz(25);
    }
    ~AudioProcessView() override { stopTimer(); job.reset(); }
    bool analysed() const { return job != nullptr && job->done(); }
    // Tests and the UI checks: wait for the analysis on the message thread.
    bool waitForAnalysis(double milliseconds)
    {
        const auto until = juce::Time::getMillisecondCounterHiRes() + milliseconds;
        while (!analysed() && juce::Time::getMillisecondCounterHiRes() < until) juce::Thread::sleep(2);
        timerCallback();
        return analysed();
    }
    juce::TextButton& primaryButton() { return primary; }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::returnKey) { commit(); return true; }
        if (key == juce::KeyPress::escapeKey) { close(); return true; }
        return false;
    }

protected:
    static constexpr int pad = 12, row = 24, gap = 8;
    Regions regions;
    std::vector<juce::String> names;
    std::unique_ptr<audioAnalysis::Job> job;
    juce::TextButton cancel, primary;
    bool ready = false;

    virtual void analysisReady() = 0;
    virtual void apply() = 0;
    void commit()
    {
        if (!ready || !primary.isEnabled()) return;
        apply();
        close();
    }
    void close()
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }
    // Lit choices are raised text buttons side by side, the chosen one peacock (never the recessed well).
    static void lightChoice(std::initializer_list<juce::TextButton*> buttons, int chosen)
    {
        int i = 0;
        for (auto* b : buttons) b->setToggleState(i++ == chosen, juce::dontSendNotification);
    }
    static juce::String minus(const juce::String& text) { return text.replace("-", juce::String::fromUTF8("−")); }
    static double parse(const juce::String& text) { return text.replace(juce::String::fromUTF8("−"), "-").retainCharacters("-+0123456789.").getDoubleValue(); }
    void slider(juce::Slider& s, const juce::String& name, double low, double high, double fallback, int textWidth, std::function<void()> changed)
    {
        s.setRange(low, high, 0.0);
        style::makeValueSlider(s, fallback);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, textWidth, 22);
        s.setTitle(name);
        s.onValueChange = std::move(changed);
        addAndMakeVisible(s);
    }
    // The analysis groove of the import call-out (D05): a recessed track with the accent fill.
    void paintProgress(juce::Graphics& g, juce::Rectangle<int> area) const
    {
        const auto fraction = job ? juce::jlimit(0.0f, 1.0f, job->progress()) : 0.0f;
        g.setColour(palette::secondary);
        g.setFont(style::font(11.0f));
        g.drawText(juce::String::fromUTF8("Analysing… ") + juce::String(juce::roundToInt(fraction * 100.0f)) + " %", area.removeFromTop(15),
                   juce::Justification::centredLeft, false);
        area.removeFromTop(4);
        const auto groove = area.removeFromTop(6).toFloat();
        g.setColour(palette::field);
        g.fillRoundedRectangle(groove, 3.0f);
        g.setColour(palette::divider);
        g.drawRoundedRectangle(groove.reduced(0.5f), 3.0f, 1.0f);
        g.setColour(palette::accent);
        g.fillRoundedRectangle(groove.withWidth(groove.getWidth() * fraction), 3.0f);
    }
    void paintTitle(juce::Graphics& g, const juce::String& title) const
    {
        auto line = getLocalBounds().reduced(pad).removeFromTop(16);
        g.setColour(palette::text);
        g.setFont(style::font(13.0f).boldened());
        const auto width = juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), title)) + 2;
        g.drawText(title, line.removeFromLeft(width), juce::Justification::centredLeft, false);
        if (regions.size() > 1)
        {
            g.setColour(palette::secondary);
            g.setFont(style::font(11.0f));
            g.drawText(juce::String::fromUTF8("  · ") + juce::String(static_cast<int>(regions.size())) + " audio parts", line, juce::Justification::centredLeft, false);
        }
    }
    void captionAt(juce::Graphics& g, const juce::Slider& s, const juce::String& caption) const
    {
        g.setColour(palette::secondary);
        g.setFont(style::font(11.0f));
        g.drawText(caption, pad, s.getY(), s.getX() - pad - 4, s.getHeight(), juce::Justification::centredLeft, false);
    }
    void layoutButtons(int y)
    {
        const int w = 92;
        primary.setBounds(getWidth() - pad - w, y, w, row);
        cancel.setBounds(primary.getX() - 6 - 72, y, 72, row);
    }

private:
    void timerCallback() override
    {
        if (!ready && analysed())
        {
            ready = true;
            analysisReady();
        }
        if (!ready) repaint();
    }
};

class NormaliseView final : public AudioProcessView
{
public:
    static constexpr int width = 248;
    NormaliseView(Regions r, std::vector<juce::String> partNames, audioAnalysis::NormaliseSettings initial)
        : AudioProcessView(std::move(r), std::move(partNames), "Normalise"), settings(initial)
    {
        setTitle("Normalise");
        for (auto* b : { &peak, &loudness, &each, &together })
        {
            b->setClickingTogglesState(false);
            addChildComponent(b);
        }
        peak.setButtonText("Peak");
        loudness.setButtonText("Loudness");
        each.setButtonText("Each part");
        together.setButtonText("Together");
        peak.onClick = [this] { setMode(audioAnalysis::Mode::peak); };
        loudness.onClick = [this] { setMode(audioAnalysis::Mode::loudness); };
        each.onClick = [this] { settings.scope = audioAnalysis::Scope::each; refresh(); };
        together.onClick = [this] { settings.scope = audioAnalysis::Scope::together; refresh(); };
        peak.setVisible(true);
        loudness.setVisible(true);
        each.setVisible(regions.size() > 1);
        together.setVisible(regions.size() > 1);
        slider(target, "Target", -30, 0, -1, 64, [this]
        {
            (settings.mode == audioAnalysis::Mode::peak ? settings.peakTarget : settings.loudnessTarget) = target.getValue();
            refresh();
        });
        setMode(settings.mode);
        refresh();
    }
    ~NormaliseView() override
    {
        if (onSettings) onSettings(settings);
    }
    std::function<void(std::vector<std::pair<juce::ValueTree, double>>)> onApply;
    std::function<void(const audioAnalysis::NormaliseSettings&)> onSettings;
    const audioAnalysis::NormaliseSettings& current() const { return settings; }
    juce::Slider& targetSlider() { return target; }
    juce::TextButton& choice(int i) { return *std::array<juce::TextButton*, 4> { &peak, &loudness, &each, &together }[static_cast<size_t>(i)]; }
    const juce::StringArray& resultLines() const { return lines; }
    const juce::String& warningLine() const { return warning; }
    const std::vector<audioAnalysis::Gain>& gains() const { return result; }

    void paint(juce::Graphics& g) override
    {
        paintTitle(g, "Normalise");
        captionAt(g, target, "Target");
        auto area = juce::Rectangle<int>(pad, resultTop, getWidth() - 2 * pad, resultHeight);
        if (!ready) { paintProgress(g, area); return; }
        for (int i = 0; i < lines.size(); ++i)
        {
            const bool main = i == mainLine;
            g.setColour(main ? palette::text : palette::secondary);
            g.setFont(style::font(main ? 13.0f : 11.0f));
            g.drawText(lines[i], area.removeFromTop(main ? 17 : 15), juce::Justification::centredLeft, true);
        }
        if (warning.isNotEmpty())
        {
            area.removeFromTop(4);
            auto line = area.removeFromTop(15);
            style::drawIcon(g, style::Icon::warning, line.removeFromLeft(11).toFloat().withSizeKeepingCentre(11, 11), palette::danger);
            line.removeFromLeft(5);
            g.setColour(palette::danger);
            g.setFont(style::font(11.0f));
            g.drawText(warning, line, juce::Justification::centredLeft, true);
        }
    }
    void resized() override
    {
        int y = pad + 16 + gap + 2;
        const int half = (getWidth() - 2 * pad - 6) / 2;
        peak.setBounds(pad, y, half, row);
        loudness.setBounds(pad + half + 6, y, half, row);
        y += row + gap;
        target.setBounds(pad + 48, y, getWidth() - 2 * pad - 48, row);
        y += row + gap;
        if (each.isVisible())
        {
            each.setBounds(pad, y, half, row);
            together.setBounds(pad + half + 6, y, half, row);
            y += row + gap;
        }
        resultTop = y + 2;
        layoutButtons(resultTop + resultHeight + gap);
    }

private:
    juce::TextButton peak, loudness, each, together;
    juce::Slider target;
    audioAnalysis::NormaliseSettings settings;
    std::vector<audioAnalysis::Gain> result;
    juce::StringArray lines;
    juce::String warning;
    int mainLine = 0, resultTop = 0, resultHeight = 32;

    void setMode(audioAnalysis::Mode mode)
    {
        settings.mode = mode;
        const bool peakMode = mode == audioAnalysis::Mode::peak;
        target.setRange(peakMode ? -30.0 : -40.0, peakMode ? 0.0 : -5.0, 0.1);
        target.setDoubleClickReturnValue(true, peakMode ? -1.0 : -23.0);
        const juce::String unit = peakMode ? " dBFS" : " LUFS";
        target.textFromValueFunction = [unit](double v) { return minus(juce::String(v, 1)) + unit; };
        target.valueFromTextFunction = [](const juce::String& text) { return parse(text); };
        target.setValue(peakMode ? settings.peakTarget : settings.loudnessTarget, juce::dontSendNotification);
        target.updateText();
        target.setDescription(peakMode ? "The sample peak each part reaches, in dBFS" : "The EBU R128 integrated loudness each part reaches, in LUFS");
        refresh();
    }
    static juce::String db(double value, const juce::String& unit = " dB")
    {
        return (value > 0.04 ? "+" : "") + minus(juce::String(value, 1)) + unit;
    }
    void analysisReady() override { refresh(); }
    void refresh()
    {
        lightChoice({ &peak, &loudness }, settings.mode == audioAnalysis::Mode::peak ? 0 : 1);
        lightChoice({ &each, &together }, settings.scope == audioAnalysis::Scope::each ? 0 : 1);
        lines.clear();
        warning.clear();
        mainLine = 0;
        if (ready)
        {
            const auto& measured = job->results();
            const bool peakMode = settings.mode == audioAnalysis::Mode::peak;
            const bool joint = settings.scope == audioAnalysis::Scope::together && regions.size() > 1;
            result = audioAnalysis::normaliseGains(measured, settings);
            std::vector<double> applied;
            for (const auto& gain : result) if (!gain.silent) applied.push_back(gain.db);
            if (regions.size() == 1 || joint)
            {
                // What was measured, then the one gain.
                if (!applied.empty())
                {
                    // The level the gain answers to: the target minus the (unclamped) gain.
                    size_t first = 0;
                    while (result[first].silent) ++first;
                    const auto targetLevel = peakMode ? settings.peakTarget : settings.loudnessTarget;
                    const auto shown = result[first].clamped ? (peakMode ? audioAnalysis::gainToDb(measured[first].peak) : static_cast<double>(measured[first].lufs))
                                                             : targetLevel - result[first].db;
                    lines.add(peakMode ? "Measured peak " + db(shown, " dBFS").trimCharactersAtStart("+") + (joint ? " (loudest)" : "")
                                       : "Measured " + db(shown, " LUFS").trimCharactersAtStart("+") + (joint ? " together" : ""));
                    mainLine = 1;
                    lines.add("Gain " + db(applied.front()) + (joint ? " on every part" : ""));
                }
                else lines.add(regions.size() == 1 ? "The part is silent and stays unchanged" : "The parts are silent and stay unchanged");
            }
            else if (!applied.empty())
            {
                const auto [low, high] = std::minmax_element(applied.begin(), applied.end());
                lines.add("Gain " + (std::abs(*high - *low) < 0.05 ? db(*low) : db(*low) + juce::String::fromUTF8(" … ") + db(*high)));
            }
            for (size_t i = 0; i < result.size(); ++i)
            {
                if (result[i].silent && regions.size() > 1 && !applied.empty()) lines.add(names[i] + " is silent and stays unchanged");
                else if (result[i].clamped) lines.add(names[i] + " limited to " + db(result[i].db));
            }
            int over = 0;
            double loudest = -100;
            for (const auto& gain : result)
                if (!gain.silent && gain.peakAfter > 0.0) { ++over; loudest = std::max(loudest, gain.peakAfter); }
            if (over > 0)
                warning = "Peaks over 0 dBFS on " + (regions.size() == 1 ? juce::String("the part") : juce::String(over) + (over == 1 ? " part" : " parts"))
                        + " (max " + db(loudest, " dBFS") + ")";
            primary.setEnabled(!applied.empty());
            primary.setToggleState(!applied.empty(), juce::dontSendNotification);
        }
        const int height = ready ? std::max(32, lines.size() * 15 + 2 + (warning.isNotEmpty() ? 19 : 0)) : 32;
        resultHeight = height;
        int top = pad + 16 + gap + 2 + (row + gap) * (each.isVisible() ? 3 : 2) + 2;
        setSize(width, top + resultHeight + gap + row + pad);
        resized();
        repaint();
    }
    void apply() override
    {
        if (!onApply) return;
        std::vector<std::pair<juce::ValueTree, double>> gains;
        for (size_t i = 0; i < result.size() && i < regions.size(); ++i)
            if (!result[i].silent) gains.emplace_back(regions[i].first, result[i].db);
        onApply(std::move(gains));
    }
};

class StripSilenceView final : public AudioProcessView
{
public:
    static constexpr int width = 272;
    StripSilenceView(Regions r, std::vector<juce::String> partNames, audioAnalysis::StripSettings initial)
        : AudioProcessView(std::move(r), std::move(partNames), "Strip"), settings(initial)
    {
        setTitle("Strip Silence");
        const auto seconds = [](double v)
        {
            return v < 0.9995 ? juce::String(juce::roundToInt(v * 1000.0)) + " ms" : juce::String(v, 2) + " s";
        };
        // A plain number is milliseconds; "s" (without "ms") reads seconds.
        const auto readSeconds = [](const juce::String& text)
        {
            const auto value = parse(text);
            const auto t = text.trim().toLowerCase();
            return t.endsWith("s") && !t.endsWith("ms") ? value : value / 1000.0;
        };
        slider(threshold, "Threshold", -90, -10, -50, 54, [this] { settings.thresholdDb = threshold.getValue(); refresh(); });
        threshold.setRange(-90, -10, 0.1);
        threshold.textFromValueFunction = [](double v) { return minus(juce::String(v, 1)) + " dB"; };
        threshold.valueFromTextFunction = [](const juce::String& text) { return parse(text); };
        const auto time = [&](juce::Slider& s, const char* name, double low, double high, double middle, double fallback, double* value)
        {
            slider(s, name, low, high, fallback, 54, [this, &s, value] { *value = s.getValue(); refresh(); });
            // Times use a logarithmic travel, so 5 ms and 5 s both sit under the cap.
            s.setSkewFactorFromMidPoint(middle);
            s.textFromValueFunction = seconds;
            s.valueFromTextFunction = readSeconds;
        };
        time(minimum, "Minimum silence", 0.01, 5.0, 0.3, 0.2, &settings.minimumSilence);
        time(preRoll, "Pre-roll", 0.0, 1.0, 0.05, 0.01, &settings.preRoll);
        time(postRoll, "Post-roll", 0.0, 2.0, 0.1, 0.05, &settings.postRoll);
        time(fadeIn, "Fade in", 0.0, 0.5, 0.02, 0.005, &settings.fadeIn);
        time(fadeOut, "Fade out", 0.0, 0.5, 0.02, 0.005, &settings.fadeOut);
        threshold.setValue(settings.thresholdDb, juce::dontSendNotification);
        minimum.setValue(settings.minimumSilence, juce::dontSendNotification);
        preRoll.setValue(settings.preRoll, juce::dontSendNotification);
        postRoll.setValue(settings.postRoll, juce::dontSendNotification);
        fadeIn.setValue(settings.fadeIn, juce::dontSendNotification);
        fadeOut.setValue(settings.fadeOut, juce::dontSendNotification);
        for (auto* s : sliders()) s->updateText();
        setSize(width, pad + 16 + gap + 6 * (row + 4) + gap + 34 + gap + row + pad);
    }
    ~StripSilenceView() override
    {
        if (onPreview) onPreview(std::nullopt);
        if (onSettings) onSettings(settings);
    }
    // Every selected audio part's kept pieces (part-local seconds) and the threshold, for the arrangement's preview.
    std::function<void(std::optional<std::pair<std::vector<ProjectSession::StripPlan>, double>>)> onPreview;
    std::function<void(std::vector<ProjectSession::StripPlan>, double fadeIn, double fadeOut)> onApply;
    std::function<void(const audioAnalysis::StripSettings&)> onSettings;
    const std::vector<ProjectSession::StripPlan>& plans() const { return planned; }
    const juce::String& countLine() const { return count; }
    const juce::String& removalLine() const { return removal; }
    std::array<juce::Slider*, 6> sliders() { return { &threshold, &minimum, &preRoll, &postRoll, &fadeIn, &fadeOut }; }

    void paint(juce::Graphics& g) override
    {
        paintTitle(g, "Strip Silence");
        const char* captions[] { "Threshold", "Minimum silence", "Pre-roll", "Post-roll", "Fade in", "Fade out" };
        int i = 0;
        for (auto* s : sliders()) captionAt(g, *s, captions[i++]);
        auto area = juce::Rectangle<int>(pad, resultTop, getWidth() - 2 * pad, 34);
        if (!ready) { paintProgress(g, area); return; }
        g.setColour(palette::text);
        g.setFont(style::font(13.0f));
        g.drawText(count, area.removeFromTop(17), juce::Justification::centredLeft, true);
        g.setColour(palette::danger);
        g.setFont(style::font(11.0f));
        g.drawText(removal, area.removeFromTop(15), juce::Justification::centredLeft, true);
    }
    void resized() override
    {
        int y = pad + 16 + gap;
        for (auto* s : sliders())
        {
            s->setBounds(pad + 96, y, getWidth() - 2 * pad - 96, row);
            y += row + 4;
        }
        resultTop = y + gap - 4;
        layoutButtons(resultTop + 34 + gap);
    }

private:
    juce::Slider threshold, minimum, preRoll, postRoll, fadeIn, fadeOut;
    audioAnalysis::StripSettings settings;
    std::vector<ProjectSession::StripPlan> planned;
    juce::String count, removal;
    int resultTop = 0;

    void analysisReady() override { refresh(); }
    void refresh()
    {
        if (!ready) return;
        planned.clear();
        int pieces = 0, silent = 0;
        juce::String silentName;
        const auto& measured = job->results();
        for (size_t i = 0; i < regions.size() && i < measured.size(); ++i)
        {
            const auto& region = regions[i].second;
            auto kept = audioAnalysis::keptRanges(measured[i], region.stretch, region.partSeconds(), settings);
            if (kept.empty()) { ++silent; silentName = names[i]; }
            pieces += static_cast<int>(kept.size());
            planned.push_back({ regions[i].first, std::move(kept) });
        }
        const auto parts = static_cast<int>(regions.size());
        count = juce::String(pieces) + (pieces == 1 ? " piece" : " pieces") + " from " + juce::String(parts) + (parts == 1 ? " part" : " parts");
        removal = silent == 0 ? juce::String()
                : silent == 1 ? silentName + " is entirely silent and will be removed"
                              : juce::String(silent) + " parts are entirely silent and will be removed";
        primary.setEnabled(true);
        primary.setToggleState(true, juce::dontSendNotification);
        if (onPreview) onPreview(std::make_pair(planned, settings.thresholdDb));
        repaint();
    }
    void apply() override
    {
        if (onApply) onApply(planned, settings.fadeIn, settings.fadeOut);
    }
};

// D77 board 3: Part Gain…, hung from the first selected audio part. One value slider on the gain line's scale (0 dB at
// 70 % of the travel, +24 dB at its end, silence at its start) shows the first part's gain; moving it moves every
// part by the same amount (their relative levels stay) and applies live, one undo step per drag (a typed value or a
// wheel step is one too). No buttons: Escape or a click outside closes.
class PartGainView final : public juce::Component
{
public:
    struct Part { juce::ValueTree identity; juce::String name; double db = 0; };
    // gains: the new gain of each part; continuing: the change joins the drag's undo step.
    std::function<void(std::vector<std::pair<juce::ValueTree, double>> gains, bool continuing)> onChange;

    explicit PartGainView(std::vector<Part> p) : parts(std::move(p))
    {
        const auto first = parts.empty() ? 0.0 : parts.front().db;
        gain.setNormalisableRange(juce::NormalisableRange<double>(gainCurve::silentDb, gainCurve::maximumDb,
            [](double, double, double position) { return gainCurve::dbOf(position); },
            [](double, double, double db) { return gainCurve::positionOf(db); }));
        style::makeValueSlider(gain, 0.0, true);
        gain.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 22);
        gain.setTitle("Gain");
        gain.textFromValueFunction = [](double db) { return ProjectSession::gainText(db); };
        gain.valueFromTextFunction = [](const juce::String& text)
        {
            const auto plain = text.replace(juce::String::fromUTF8("−"), "-").upToFirstOccurrenceOf("dB", false, true).trim();
            return plain.containsIgnoreCase("inf") ? gainCurve::silentDb : plain.retainCharacters("-+0123456789.").getDoubleValue();
        };
        gain.setValue(first, juce::dontSendNotification);
        gain.onDragStart = [this] { dragging = true; continuing = false; };
        gain.onDragEnd = [this] { dragging = false; continuing = false; };
        gain.onValueChange = [this] { changed(); };
        addAndMakeVisible(gain);
        setWantsKeyboardFocus(true);
        setSize(268, 92 + 16 * static_cast<int>(std::min<size_t>(parts.size(), 6)) + (parts.size() > 1 ? 18 : 0));
    }
    juce::Slider& slider() { return gain; }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey || key == juce::KeyPress::returnKey)
        {
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
            return true;
        }
        return false;
    }
    void resized() override { gain.setBounds(pad, pad + 40, getWidth() - pad * 2, 22); }
    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().reduced(pad);
        auto title = area.removeFromTop(16);
        g.setColour(palette::text);
        g.setFont(style::font(13.0f).boldened());
        const auto width = juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), "Part Gain")) + 2;
        g.drawText("Part Gain", title.removeFromLeft(width), juce::Justification::centredLeft, false);
        if (parts.size() > 1)
        {
            g.setColour(palette::secondary);
            g.setFont(style::font(11.0f));
            g.drawText(juce::String::fromUTF8("  · ") + juce::String(static_cast<int>(parts.size())) + " audio parts", title, juce::Justification::centredLeft, false);
        }
        g.setColour(palette::secondary);
        g.setFont(style::font(11.0f));
        g.drawText("Gain", area.removeFromTop(24).withTrimmedTop(8), juce::Justification::centredLeft, false);
        area.removeFromTop(30);
        g.setColour(palette::divider);
        g.fillRect(area.removeFromTop(1));
        area.removeFromTop(6);
        g.setFont(style::font(11.0f));
        if (parts.size() > 1)
        {
            g.setColour(palette::secondary);
            g.drawText("Every part moves by " + ProjectSession::gainText(delta()), area.removeFromTop(16), juce::Justification::centredLeft, false);
            area.removeFromTop(2);
        }
        for (size_t i = 0; i < std::min<size_t>(parts.size(), 6); ++i)
        {
            auto line = area.removeFromTop(16);
            g.setColour(palette::text);
            g.drawText(parts[i].name, line.removeFromLeft(line.getWidth() / 2), juce::Justification::centredLeft, true);
            g.setColour(palette::secondary);
            g.drawText(ProjectSession::gainText(parts[i].db) + juce::String::fromUTF8(" → ") + ProjectSession::gainText(target(parts[i].db)),
                       line, juce::Justification::centredRight, false);
        }
    }

private:
    static constexpr int pad = 12;
    std::vector<Part> parts;
    juce::Slider gain;
    bool dragging = false, continuing = false;
    double delta() const { return parts.empty() ? 0.0 : gain.getValue() - parts.front().db; }
    double target(double from) const
    {
        if (gain.getValue() <= audioAnalysis::minimumGain) return audioAnalysis::minimumGain;
        return juce::jlimit(audioAnalysis::minimumGain, audioAnalysis::maximumGain, from + delta());
    }
    void changed()
    {
        std::vector<std::pair<juce::ValueTree, double>> gains;
        for (const auto& part : parts) gains.emplace_back(part.identity, target(part.db));
        if (onChange) onChange(std::move(gains), continuing);
        continuing = dragging;
        repaint();
    }
};
}
