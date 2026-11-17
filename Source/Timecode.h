#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

namespace composer::timecode
{
// D44: the ruler rows and the transport formats as pure arithmetic. Tracktion's display format has
// no 23.976 or drop-frame, so SMPTE is counted here in whole frames from the project start timecode.
enum class Format { bars, timecode, time, samples };
inline constexpr std::array<Format, 4> formats { Format::bars, Format::timecode, Format::time, Format::samples };
inline const char* name(Format f)
{
    switch (f)
    {
        case Format::bars: return "Bars";
        case Format::timecode: return "Timecode";
        case Format::time: return "Time";
        case Format::samples: return "Samples";
    }
    return "";
}

// A set of rows as a bitmask in the fixed display order; at least one row stays on.
inline constexpr int bit(Format f) { return 1 << static_cast<int>(f); }
inline constexpr int allRows = 0b1111;
inline int rowCount(int rows) { int n = 0; for (auto f : formats) n += (rows & bit(f)) != 0; return n; }
inline std::vector<Format> rowsOf(int rows)
{
    std::vector<Format> shown;
    for (auto f : formats) if (rows & bit(f)) shown.push_back(f);
    return shown;
}
inline std::optional<int> toggled(int rows, Format f)
{
    const auto next = (rows ^ bit(f)) & allRows;
    if (next == 0) return std::nullopt;
    return next;
}
// The first shown row keeps the surface's own ruler height; every further row adds `extraRowHeight`.
inline constexpr int extraRowHeight = 16;
inline int rulerHeight(int rows, int baseHeight) { return baseHeight + extraRowHeight * std::max(0, rowCount(rows) - 1); }

enum class Rate { fps23976, fps24, fps25, fps2997, fps2997drop, fps30, fps50, fps5994, fps5994drop, fps60 };
inline constexpr std::array<Rate, 10> rates { Rate::fps23976, Rate::fps24, Rate::fps25, Rate::fps2997, Rate::fps2997drop,
                                              Rate::fps30, Rate::fps50, Rate::fps5994, Rate::fps5994drop, Rate::fps60 };
inline const char* name(Rate r)
{
    switch (r)
    {
        case Rate::fps23976: return "23.976";
        case Rate::fps24: return "24";
        case Rate::fps25: return "25";
        case Rate::fps2997: return "29.97 NDF";
        case Rate::fps2997drop: return "29.97 DF";
        case Rate::fps30: return "30";
        case Rate::fps50: return "50";
        case Rate::fps5994: return "59.94 NDF";
        case Rate::fps5994drop: return "59.94 DF";
        case Rate::fps60: return "60";
    }
    return "";
}
// Frames in one timecode second (the label), and frames in one real second.
inline int nominal(Rate r)
{
    switch (r)
    {
        case Rate::fps23976: case Rate::fps24: return 24;
        case Rate::fps25: return 25;
        case Rate::fps50: return 50;
        case Rate::fps5994: case Rate::fps5994drop: case Rate::fps60: return 60;
        default: return 30;
    }
}
inline bool isPullDown(Rate r)
{
    return r == Rate::fps23976 || r == Rate::fps2997 || r == Rate::fps2997drop || r == Rate::fps5994 || r == Rate::fps5994drop;
}
inline double realFps(Rate r) { return isPullDown(r) ? nominal(r) * 1000.0 / 1001.0 : nominal(r); }
// Drop-frame skips 2 labels (29.97) or 4 (59.94) at every minute except each tenth.
inline int dropped(Rate r) { return r == Rate::fps2997drop ? 2 : r == Rate::fps5994drop ? 4 : 0; }
inline bool isDrop(Rate r) { return dropped(r) > 0; }
inline std::int64_t framesPerTenMinutes(Rate r) { return 600LL * nominal(r) - 9LL * dropped(r); }
inline std::int64_t framesPerDay(Rate r) { return 24LL * 6 * framesPerTenMinutes(r); }

struct Fields { int hours = 0, minutes = 0, seconds = 0, frames = 0; };

inline Fields fieldsOf(std::int64_t frame, Rate r)
{
    const auto day = framesPerDay(r);
    frame = ((frame % day) + day) % day;
    if (const std::int64_t drop = dropped(r); drop > 0)
    {
        const auto perMinute = 60LL * nominal(r) - drop;
        const auto tens = frame / framesPerTenMinutes(r), rest = frame % framesPerTenMinutes(r);
        frame += 9 * drop * tens + (rest < drop ? 0 : drop * ((rest - drop) / perMinute));
    }
    const int fps = nominal(r);
    return { static_cast<int>(frame / (3600LL * fps)), static_cast<int>(frame / (60LL * fps) % 60),
             static_cast<int>(frame / fps % 60), static_cast<int>(frame % fps) };
}
inline bool isValid(const Fields& f, Rate r)
{
    if (f.hours < 0 || f.hours > 23 || f.minutes < 0 || f.minutes > 59 || f.seconds < 0 || f.seconds > 59
        || f.frames < 0 || f.frames >= nominal(r)) return false;
    return !(f.seconds == 0 && f.frames < dropped(r) && f.minutes % 10 != 0);
}
inline std::int64_t frameOf(const Fields& f, Rate r)
{
    const std::int64_t fps = nominal(r);
    const auto totalMinutes = f.hours * 60LL + f.minutes;
    return (totalMinutes * 60 + f.seconds) * fps + f.frames - dropped(r) * (totalMinutes - totalMinutes / 10);
}
inline std::string text(const Fields& f, Rate r)
{
    char buffer[24];
    std::snprintf(buffer, sizeof buffer, "%02d:%02d:%02d%c%02d", f.hours, f.minutes, f.seconds, isDrop(r) ? ';' : ':', f.frames);
    return buffer;
}
// Accepts `hh:mm:ss:ff`, with `;` or `.` as any separator.
inline std::optional<Fields> parse(const std::string& s, Rate r)
{
    Fields f;
    char a = 0, b = 0, c = 0;
    if (std::sscanf(s.c_str(), "%d%c%d%c%d%c%d", &f.hours, &a, &f.minutes, &b, &f.seconds, &c, &f.frames) != 7) return std::nullopt;
    for (auto separator : { a, b, c })
        if (separator != ':' && separator != ';' && separator != '.') return std::nullopt;
    if (!isValid(f, r)) return std::nullopt;
    return f;
}

// Ruler labels land on round timecode, not on round frame counts: drop-frame counts and labels
// differ, so the step runs over the label number (hh:mm:ss:ff read at the nominal rate).
inline std::int64_t labelNumber(std::int64_t frame, Rate r)
{
    const auto f = fieldsOf(frame, r);
    return ((f.hours * 60LL + f.minutes) * 60 + f.seconds) * nominal(r) + f.frames;
}
// The frame (within one day) carrying label `label`; a dropped label moves to the next one shown.
inline std::int64_t frameOfLabel(std::int64_t label, Rate r)
{
    const std::int64_t fps = nominal(r);
    Fields f { static_cast<int>(label / (3600 * fps)), static_cast<int>(label / (60 * fps) % 60),
               static_cast<int>(label / fps % 60), static_cast<int>(label % fps) };
    if (!isValid(f, r)) f.frames = dropped(r);
    return frameOf(f, r);
}
// The first frame at or after `frame` whose label is a multiple of `step`, across midnight.
inline std::int64_t nextRoundFrame(std::int64_t frame, std::int64_t step, Rate r)
{
    const auto day = framesPerDay(r), labelsPerDay = 24LL * 3600 * nominal(r);
    const auto base = (frame >= 0 ? frame / day : (frame - day + 1) / day) * day;
    auto label = (labelNumber(frame, r) + step - 1) / step * step;
    auto offset = base;
    if (label >= labelsPerDay) { label -= labelsPerDay; offset += day; }
    auto next = offset + frameOfLabel(label, r);
    if (next < frame) next = offset + frameOfLabel(label + step < labelsPerDay ? label + step : 0, r) + (label + step < labelsPerDay ? 0 : day);
    return next;
}

// Elapsed seconds from project zero to the frame shown there, and back. Frames floor, so the label
// changes exactly on a frame boundary.
inline std::int64_t frameAt(double seconds, Rate r, std::int64_t startFrame)
{
    return startFrame + static_cast<std::int64_t>(std::floor(seconds * realFps(r) + 1.0e-6));
}
inline double secondsAt(std::int64_t frame, Rate r, std::int64_t startFrame)
{
    return static_cast<double>(frame - startFrame) / realFps(r);
}

// `h:mm:ss.mmm`, elapsed from project zero; D105: `h:mm:ss.mmmm` (tenths of a millisecond) with four decimals.
inline std::string clock(double seconds, int decimals = 3)
{
    const std::int64_t unit = decimals == 4 ? 10000 : 1000;
    const auto ticks = static_cast<std::int64_t>(std::floor(std::max(0.0, seconds) * static_cast<double>(unit) + 1.0e-6));
    const auto whole = ticks / unit;
    char buffer[40];
    std::snprintf(buffer, sizeof buffer, "%lld:%02lld:%02lld.%0*lld", static_cast<long long>(whole / 3600),
                  static_cast<long long>(whole / 60 % 60), static_cast<long long>(whole % 60), decimals == 4 ? 4 : 3,
                  static_cast<long long>(ticks % unit));
    return buffer;
}
// Accepts `h:mm:ss.mmm`, `mm:ss.mmm` or plain seconds.
inline std::optional<double> parseClock(const std::string& s)
{
    double parts[3] {};
    int count = 0;
    size_t from = 0;
    while (count < 3)
    {
        const auto colon = s.find(':', from);
        const auto piece = s.substr(from, colon == std::string::npos ? std::string::npos : colon - from);
        char* end = nullptr;
        parts[count] = std::strtod(piece.c_str(), &end);
        if (piece.empty() || end == piece.c_str() || *end != 0 || parts[count] < 0) return std::nullopt;
        ++count;
        if (colon == std::string::npos) break;
        from = colon + 1;
        if (count == 3) return std::nullopt;
    }
    double seconds = 0;
    for (int i = 0; i < count; ++i) seconds = seconds * 60 + parts[i];
    return seconds;
}
inline std::int64_t sampleAt(double seconds, double sampleRate)
{
    return static_cast<std::int64_t>(std::llround(std::max(0.0, seconds) * sampleRate));
}

// Label steps for the time rows: the first step whose labels land at least `minPixels` apart.
// Timecode steps are frames at the rate's nominal count; clock and sample steps are seconds.
inline std::int64_t timecodeStep(double pixelsPerSecond, Rate r, double minPixels)
{
    const std::int64_t fps = nominal(r);
    const std::int64_t steps[] { 1, 2, 5, 10, fps, 2 * fps, 5 * fps, 10 * fps, 15 * fps, 30 * fps, 60 * fps,
                                 120 * fps, 300 * fps, 600 * fps, 900 * fps, 1800 * fps, 3600 * fps };
    for (auto step : steps)
        if (static_cast<double>(step) / realFps(r) * pixelsPerSecond >= minPixels) return step;
    return steps[std::size(steps) - 1];
}
inline double clockStep(double pixelsPerSecond, double minPixels)
{
    const double steps[] { 0.0001, 0.0002, 0.0005, 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30,
                           60, 120, 300, 600, 900, 1800, 3600 };
    for (auto step : steps)
        if (step * pixelsPerSecond >= minPixels) return step;
    return steps[std::size(steps) - 1];
}
// Samples step in the 1-2-5 series, so labels read as round numbers.
inline std::int64_t sampleStep(double pixelsPerSample, double minPixels)
{
    for (std::int64_t decade = 1; decade < 1000000000000LL; decade *= 10)
        for (auto m : { 1, 2, 5 })
            if (static_cast<double>(decade * m) * pixelsPerSample >= minPixels) return decade * m;
    return 1000000000000LL;
}
}
