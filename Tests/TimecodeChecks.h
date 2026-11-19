#pragma once
#include "Timecode.h"
// D44 — Bars, Timecode, Time and Samples rows, the transport formats and the timecode settings.
namespace tc = composer::timecode;

namespace composer
{
struct TimecodeChecks
{
    static void arithmetic()
    {
        using tc::Rate;
        const auto label = [](std::int64_t frame, Rate rate) { return tc::text(tc::fieldsOf(frame, rate), rate); };
        // Drop-frame skips ;00 and ;01 at every minute but the tenth.
        require(label(1799, Rate::fps2997drop) == "00:00:59;29" && label(1800, Rate::fps2997drop) == "00:01:00;02",
                "Drop-frame jumps from 00:00:59;29 to 00:01:00;02");
        require(label(17982, Rate::fps2997drop) == "00:10:00;00", "Drop-frame keeps ;00 at the tenth minute");
        for (std::int64_t frame : { 0LL, 1799LL, 1800LL, 17981LL, 17982LL, 107891LL, 107892LL, 2589407LL })
            require(tc::frameOf(tc::fieldsOf(frame, Rate::fps2997drop), Rate::fps2997drop) == frame, "Drop-frame round trips");
        // One real hour is 107892 frames at 29.97: NDF falls behind the clock, DF matches it.
        const auto hour = tc::frameAt(3600.0, Rate::fps2997, 0);
        require(hour == 107892 && label(hour, Rate::fps2997) == "00:59:56:12" && label(hour, Rate::fps2997drop) == "01:00:00;00",
                "29.97 NDF drifts, DF stays on the clock");
        // 59.94 DF drops four labels a minute and still matches the clock after an hour.
        require(label(3599, Rate::fps5994drop) == "00:00:59;59" && label(3600, Rate::fps5994drop) == "00:01:00;04"
                    && label(35964, Rate::fps5994drop) == "00:10:00;00"
                    && label(tc::frameAt(3600.0, Rate::fps5994drop, 0), Rate::fps5994drop) == "01:00:00;00",
                "59.94 DF drops four frames a minute");
        for (std::int64_t frame : { 0LL, 3599LL, 3600LL, 35963LL, 35964LL, 5178815LL })
            require(tc::frameOf(tc::fieldsOf(frame, Rate::fps5994drop), Rate::fps5994drop) == frame, "59.94 DF round trips");
        require(!tc::parse("00:01:00;03", Rate::fps5994drop) && tc::parse("00:01:00;04", Rate::fps5994drop)
                    && tc::parse("00:00:00:49", Rate::fps50) && !tc::parse("00:00:00:50", Rate::fps50),
                "50 and 59.94 DF labels are validated");
        require(tc::frameAt(1.0, Rate::fps23976, 0) == 23 && tc::frameAt(1.0, Rate::fps24, 0) == 24,
                "23.976 counts real-time frames");
        // The start offset wraps at 24 hours.
        const auto start = tc::frameOf({ 23, 59, 59, 24 }, Rate::fps25);
        require(label(tc::frameAt(1.0, Rate::fps25, start), Rate::fps25) == "00:00:00:24", "Timecode wraps at 24 hours");
        require(!tc::parse("00:01:00;00", Rate::fps2997drop) && tc::parse("00:10:00;00", Rate::fps2997drop)
                    && !tc::parse("00:00:00:25", Rate::fps25) && !tc::parse("24:00:00:00", Rate::fps25) && !tc::parse("1:2", Rate::fps25),
                "Invalid timecodes are refused");
        require(tc::sampleAt(1.0, 48000) == 48000 && tc::sampleAt(0.5, 44100) == 22050, "Samples follow the rate");
        require(tc::clock(90.5) == "0:01:30.500" && tc::clock(3725.007) == "1:02:05.007", "Clock labels");
        require(tc::parseClock("1:30.5") == 90.5 && tc::parseClock("0:01:30.500") == 90.5 && tc::parseClock("12") == 12.0
                    && !tc::parseClock("abc") && !tc::parseClock("1:2:3:4"), "Clock parsing");
        // Steps: labels at least 92 px apart at 100 px per second.
        require(tc::timecodeStep(100, Rate::fps25, 92) == 25 && tc::clockStep(100, 92) == 1
                    && tc::sampleStep(100.0 / 48000.0, 92) == 50000 && tc::timecodeStep(4000, Rate::fps25, 92) == 1,
                "Label steps follow the zoom");
        // Ruler marks fall on round labels, also in drop-frame and across midnight.
        const auto dfStart = tc::frameOf({ 0, 0, 58, 0 }, Rate::fps2997drop);
        require(label(tc::nextRoundFrame(dfStart + 1, 150, Rate::fps2997drop), Rate::fps2997drop) == "00:01:00;02",
                "A dropped round label moves to the next shown frame");
        require(label(tc::nextRoundFrame(tc::frameOf({ 0, 0, 1, 3 }, Rate::fps25), 25, Rate::fps25), Rate::fps25) == "00:00:02:00",
                "Marks land on whole seconds");
        const auto late = tc::frameOf({ 23, 59, 59, 10 }, Rate::fps25);
        require(tc::nextRoundFrame(late, 25, Rate::fps25) == tc::framesPerDay(Rate::fps25), "A mark crosses midnight");
        require(!tc::toggled(tc::bit(tc::Format::bars), tc::Format::bars), "The last row cannot be turned off");
        require(tc::toggled(tc::bit(tc::Format::bars), tc::Format::samples) == (tc::bit(tc::Format::bars) | tc::bit(tc::Format::samples)),
                "A row toggles on");
        require(tc::rulerHeight(tc::allRows, 24) == 72 && tc::rulerHeight(tc::bit(tc::Format::time), 30) == 30,
                "The first row keeps the base height; each extra row adds 16 px");
    }

    static void session(const juce::File& directory)
    {
        composer::ProjectSession session(directory.getChildFile("Timecode"));
        require(session.newComposition().wasOk(), "Reset timecode fixture");
        require(session.rulerRows() == tc::bit(tc::Format::bars), "A new project shows the Bars row only");
        require(session.transportFormat(0) == tc::Format::bars && session.transportFormat(1) == tc::Format::time,
                "The transport defaults to Bars and Time");
        require(session.setTempo(120).wasOk(), "Fix the tempo at 120");
        require(session.formatPosition(tc::Format::bars, 0) == "1.1.000" && session.formatPosition(tc::Format::bars, 5.5) == "2.2.480",
                "Bars read bar.beat.tick");
        require(session.formatPosition(tc::Format::time, 2) == "0:00:01.000", "Time follows the tempo");
        require(session.timecodeRate() == tc::Rate::fps25 && session.formatPosition(tc::Format::timecode, 2) == "00:00:01:00",
                "A new project counts 25 fps from zero");

        require(session.setTimecode(tc::Rate::fps25, "00:00:00:25").failed(), "Frames above the rate are refused");
        require(session.setTimecode(tc::Rate::fps2997drop, "00:01:00;00").failed(), "Dropped labels are refused");
        require(session.setTimecode(tc::Rate::fps25, "01:00:00:00").wasOk(), "Set 01:00:00:00 at 25 fps");
        require(session.formatPosition(tc::Format::timecode, 2) == "01:00:01:00", "The start offsets the Timecode row");
        require(session.formatPosition(tc::Format::time, 2) == "0:00:01.000", "The start never offsets the Time row");
        require(std::abs(*session.parsePosition(tc::Format::timecode, "01:00:01:00") - 2) < 1.0e-6
                    && std::abs(*session.parsePosition(tc::Format::time, "0:00:01.000") - 2) < 1.0e-6
                    && std::abs(*session.parsePosition(tc::Format::bars, "2.2.480") - 5.5) < 1.0e-6
                    && !session.parsePosition(tc::Format::bars, "0") && !session.parsePosition(tc::Format::bars, "1.5"),
                "Typed positions parse in every format");
        require(session.setTimecode(tc::Rate::fps5994drop, "01:00:00;00").wasOk() && session.formatPosition(tc::Format::timecode, 2) == "01:00:00;59",
                "59.94 DF runs a thousandth slower than the clock");
        require(session.undo() && session.timecodeRate() == tc::Rate::fps25 && session.timecodeStart() == "01:00:00:00",
                "Undo restores rate and start in one step");
        require(session.undo() && session.timecodeStart() == "00:00:00:00", "Undo returns to the default start");
        require(session.redo() && session.redo() && session.timecodeRate() == tc::Rate::fps5994drop, "Redo reapplies the timecode");
        require(session.setTimecode(tc::Rate::fps25, "01:00:00:00").wasOk(), "Back to 25 fps");

        require(session.setTimeSignature(0, 6, 8).wasOk() && session.formatPosition(tc::Format::bars, 1.5) == "1.4.000",
                "Beats count in the meter's denominator");

        require(session.toggleRulerRow(tc::Format::bars).failed(), "Turning off the last row is refused");
        require(session.toggleRulerRow(tc::Format::timecode).wasOk() && session.toggleRulerRow(tc::Format::bars).wasOk()
                    && session.rulerRows() == tc::bit(tc::Format::timecode), "Bars can go once another row is on");
        session.setTransportFormat(0, tc::Format::timecode);
        session.setTransportFormat(1, tc::Format::samples);
        const auto file = directory.getChildFile("Timecode.composer");
        require(session.save(file).wasOk(), "Save the timecode project");
        require(session.newComposition().wasOk() && session.rulerRows() == tc::bit(tc::Format::bars), "New document resets rows");
        require(session.open(file).wasOk(), "Reopen the timecode project");
        require(session.rulerRows() == tc::bit(tc::Format::timecode) && session.transportFormat(0) == tc::Format::timecode
                    && session.transportFormat(1) == tc::Format::samples && session.timecodeRate() == tc::Rate::fps25
                    && session.timecodeStart() == "01:00:00:00", "Reopen keeps rows, formats, rate and start");
    }

    static void commands(const juce::File& directory)
    {
        MainComponent main(directory.getChildFile("TimecodeUI"));
        main.setSize(1240, 864);
        using composer::command::ID;
        for (int id : { composer::command::toggleRulerBars, composer::command::toggleRulerTimecode, composer::command::toggleRulerTime,
                        composer::command::toggleRulerSamples, composer::command::timecodeSettings })
        {
            const auto* entry = main.commands.find(id);
            require(entry != nullptr && entry->category == "View", "D44 commands are registered in View");
            const auto found = main.commands.search(entry->name);
            require(std::find(found.begin(), found.end(), id) != found.end(), "D44 commands appear in Commands search");
        }
        const auto before = main.roll.rulerHeight();
        require(main.commands.invoke(composer::command::toggleRulerSamples) && main.session.rulerRows() & tc::bit(tc::Format::samples),
                "The command turns the Samples row on");
        require(main.roll.rulerHeight() == before + tc::extraRowHeight, "The piano-roll ruler grows by one row");
        const auto menu = main.rulerRowsMenu();
        int ticked = 0;
        for (juce::PopupMenu::MenuItemIterator it(menu); it.next();) ticked += it.getItem().isTicked;
        // Bars and Samples, plus D78's piano-roll Transpose row, on by default.
        require(ticked == 3, "The ruler menu ticks the rows that are on");
    }

    static void run(const juce::File& directory)
    {
        arithmetic();
        session(directory);
        commands(directory);
    }
};
}
