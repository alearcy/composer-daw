#pragma once
#include "MainComponent.h"
#include "PluginPicker.h"
#include "ColourPicker.h"
#include "SidechainHeader.h"
#include "QuarantineChecks.h"
#include "ChordLane.h"
#include "ChordEditor.h"
#include "ChordWriteDialog.h"

namespace composer
{
// UI10: real-component renders for the library files no other check renders: the call-out's plugin
// picker, the colour picker, the range overlay and the plugin window's sidechain header.
// `ProjectSessionTests --library-snapshots <folder>` writes them; nothing is asserted beyond the files.
struct LibrarySnapshotChecks
{
    static void write(const juce::Image& image, const juce::File& folder, const char* name)
    {
        folder.createDirectory();
        juce::PNGImageFormat png;
        juce::FileOutputStream stream(folder.getChildFile(name));
        stream.setPosition(0); stream.truncate();
        if (!png.writeImageToStream(image, stream)) throw std::runtime_error(name);
    }
    // The component on the surface its host gives it, with the call-out's divider edge when asked.
    static juce::Image on(juce::Component& view, juce::Colour surface, bool edge)
    {
        juce::Image image(juce::Image::ARGB, view.getWidth() + 2, view.getHeight() + 2, true);
        juce::Graphics g(image);
        g.fillAll(surface);
        if (edge) { g.setColour(palette::divider); g.drawRect(image.getBounds(), 1); }
        g.drawImageAt(view.createComponentSnapshot(view.getLocalBounds()), 1, 1);
        return image;
    }
    static void run(const juce::File& directory, const juce::File& folder)
    {
        MainComponent main(directory.getChildFile("LibrarySnapshots"));
        auto& session = main.session;
        {
            // D67: the monitor's states, left to right: Auto live, Auto idle, On, Off, recording, disabled. x4.
            using Button = style::TrackStateButton;
            struct State { bool on, automatic, enabled; };
            const State states[] { {true, true, true}, {false, true, true}, {true, false, true}, {false, false, true},
                                   {true, false, true}, {false, true, false} };
            constexpr int scale = 4, w = 22, h = 20, gap = 8;
            juce::Image image(juce::Image::ARGB, (w * scale + gap) * 6 + gap, h * scale + 2 * gap, true);
            juce::Graphics g(image);
            g.fillAll(palette::surface);
            int x = gap;
            for (const auto& state : states)
            {
                Button button(Button::Kind::monitor);
                button.setSize(w, h);
                button.setToggleState(state.on, juce::dontSendNotification);
                button.setMonitorMark(state.automatic ? Button::MonitorMark::automatic : Button::MonitorMark::manual);
                button.setEnabled(state.enabled);
                g.drawImageAt(button.createComponentSnapshot(button.getLocalBounds(), true, static_cast<float>(scale)), x, gap);
                x += w * scale + gap;
            }
            write(image, folder, "monitor-states.png");
        }
        {
            // D06.1: the chord lane with the mockup's progression and a selected chord, and the chord editor.
            session.setChordLaneShown(true);
            const auto add = [&session](double start, double end, const char* name) { session.addChord(start, end, *chord::parse(name)); };
            add(0, 8, "C"); add(8, 12, "Am7"); add(12, 16, "Dm9"); add(16, 20, "G7sus4"); add(20, 24, "G7");
            add(24, 32, "Cmaj7/E"); add(32, 40, "Am"); add(40, 44, "E7(b9)"); add(44, 48, "Am");
            session.addScaleChange(32, { 9, chord::Mode::harmonicMinor });
            // D06.2: Play via the first track, as on board 1.
            session.setChordPlayVia(session.trackIdentity(0));
            ChordLane lane(session, 15);
            lane.setLookAndFeel(&main.getLookAndFeel());
            lane.setSize(1040, lane.totalHeight());
            lane.setView(300, 0);
            lane.select({ 3 });
            write(on(lane, palette::background, false), folder, "chord-lane.png");
            lane.setLookAndFeel(nullptr);
            {
                // D06.2: Write chords to track with board 3's progression and settings.
                auto settings = session.chordWriteSettings();
                settings.spread = chord::Spread::drop2;
                settings.separateBass = true;
                session.setChordWriteSettings(settings);
                std::vector<chord::Event> chosen;
                for (const auto& e : session.chords()) if (e.id >= 3 && e.id <= 5) chosen.push_back(e);
                ChordWritePanel panel(session, session.trackIdentity(0), chosen);
                panel.setLookAndFeel(&main.getLookAndFeel());
                write(on(panel, palette::surface, true), folder, "chord-write-dialog.png");
                panel.setLookAndFeel(nullptr);
                session.setChordWriteSettings({});
            }
            ChordEditor editor(session, *chord::parse("G7(b9)/B"), {}, juce::String::fromUTF8("Chord · bar 5"));
            editor.setLookAndFeel(&main.getLookAndFeel());
            write(on(editor, palette::surface, true), folder, "chord-editor.png");
            editor.setLookAndFeel(nullptr);
        }
        auto& engine = *tracktion::Engine::getEngines()[0];
        engine.getPluginManager().createPluginInstance = [](const juce::PluginDescription& d, double, int, juce::String&)
            -> std::unique_ptr<juce::AudioPluginInstance> { return std::make_unique<quarantineFixture::Gain>(d); };
        juce::PluginDescription base;
        MonitorGainEffect().fillInPluginDescription(base);
        const std::pair<const char*, const char*> effects[] { { "Pro-Q 3", "FabFilter" }, { "Pro-C 2", "FabFilter" }, { "Saturn 2", "FabFilter" },
            { "Valhalla Room", "Valhalla DSP" }, { "Valhalla VintageVerb", "Valhalla DSP" }, { "Altiverb 8", "Audio Ease" }, { "Seventh Heaven", "LiquidSonics" } };
        int uid = 0x1B00;
        juce::PluginDescription first;
        for (const auto& [name, maker] : effects)
        {
            auto d = base;
            d.name = name; d.manufacturerName = maker; d.category = "Fx"; d.fileOrIdentifier = "/Library/Audio/Plug-Ins/VST3/" + juce::String(name) + ".vst3";
            d.uniqueId = d.deprecatedUid = ++uid;
            engine.getPluginManager().knownPluginList.addType(d);
            if (first.name.isEmpty()) first = d;
        }
        if (session.newComposition().failed()) throw std::runtime_error("library snapshots: fixture");
        const auto track = session.selectedTrackIdentity();

        {
            PluginPicker picker(session, "Add audio effect", session.effects(), "Audio effects", {}, "Add", [](const juce::PluginDescription&) {});
            picker.setLookAndFeel(&main.look);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
            write(on(picker, palette::surface, true), folder, "callout-plugin-picker.png");
            picker.setLookAndFeel(nullptr);
        }
        {
            ColourPicker picker("Track", juce::Colour(0xff4a6ba8));
            picker.setLookAndFeel(&main.look);
            picker.setSize(320, 400);
            write(on(picker, palette::background, false), folder, "colour-picker.png");
            picker.setLookAndFeel(nullptr);
        }
        {
            juce::Image image(juce::Image::ARGB, 360, 96, true);
            juce::Graphics g(image);
            g.fillAll(palette::canvas);
            style::paintRangeOverlay(g, { 16.0f, 16.0f, 150.0f, 64.0f }, true);
            style::paintRangeOverlay(g, { 194.0f, 16.0f, 150.0f, 64.0f }, false);
            write(image, folder, "range-overlay.png");
        }
        if (session.loadEffect(first, track, -1).wasOk())
            for (auto* hosted : tracktion::getAudioTracks(*engine.getActiveEdits().getEdits()[0]))
                for (auto* plugin : hosted->pluginList)
                    if (dynamic_cast<tracktion::ExternalPlugin*>(plugin) != nullptr)
                    {
                        SidechainHeader header(session, plugin->state, [] {});
                        header.setLookAndFeel(&main.look);
                        header.setSize(420, 28);
                        write(on(header, palette::background, false), folder, "plugin-window-header.png");
                        header.setLookAndFeel(nullptr);
                    }
        engine.getPluginManager().createPluginInstance = {};
    }
};
}
