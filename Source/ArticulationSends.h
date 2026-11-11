#pragma once
#include "RackMidiNodes.h"

namespace composer::rackNode
{
inline constexpr const char* sendsError = "Type notes, CC1:23, one optional CH1 (1-16), V1-V127 (keyswitch velocity only), or PR0:0:1 (banks 0-127, program 1-128), separated by commas; at most 16 messages.";
inline constexpr const char* invalidSendsError = "An Articulation Split has invalid Sends. Playback stopped; the stored configuration was kept.";

struct ArticulationSends
{
    struct Entry
    {
        enum Kind { note, controller, program, bankProgram };
        Kind kind = note;
        int a = 0, b = 0, c = 0;
        bool operator==(const Entry& other) const { return kind == other.kind && a == other.a && b == other.b && c == other.c; }
        int events() const { return kind == note ? 2 : kind == bankProgram ? 3 : 1; }
    };
    std::array<Entry, 16> entries {};
    int count = 0, channel = 0, velocity = 100;
    bool valid = true;
    bool operator==(const ArticulationSends& other) const
    { return entries == other.entries && count == other.count && channel == other.channel && velocity == other.velocity && valid == other.valid; }
    int events() const
    { int n = 0; for (int i = 0; i < count; ++i) n += entries[static_cast<size_t>(i)].events(); return n; }

    juce::String text() const
    {
        juce::StringArray parts;
        for (int i = 0; i < count; ++i)
        {
            const auto& e = entries[static_cast<size_t>(i)];
            if (e.kind == Entry::note) parts.add(noteName(e.a));
            else if (e.kind == Entry::controller) parts.add("CC" + juce::String(e.a) + ":" + juce::String(e.b));
            else if (e.kind == Entry::program) parts.add("PC " + juce::String(e.a + 1));
            else parts.add("PR" + juce::String(e.a) + ":" + juce::String(e.b) + ":" + juce::String(e.c + 1));
        }
        if (channel != 0) parts.add("CH" + juce::String(channel));
        if (velocity != 100) parts.add("V" + juce::String(velocity));
        return parts.joinIntoString(",");
    }
};

inline std::optional<int> sendsNumber(const juce::String& raw, int maximum)
{
    const auto text = raw.trim();
    if (text.isEmpty()) return {};
    int n = 0;
    for (auto c : text)
    {
        if (c < '0' || c > '9' || n > (maximum - static_cast<int>(c - '0')) / 10) return {};
        n = n * 10 + static_cast<int>(c - '0');
        if (n > maximum) return {};
    }
    return n;
}

inline std::optional<ArticulationSends> parseSends(const juce::String& raw)
{
    if (raw.length() > 2048) return {};
    ArticulationSends result;
    const auto text = raw.trim();
    if (text.isEmpty()) return result;
    const auto parts = juce::StringArray::fromTokens(text, ",", {});
    if (parts.size() > 18) return {};
    bool hasVelocity = false;
    for (const auto& part : parts)
    {
        const auto token = part.trim().toUpperCase();
        if (token.isEmpty()) return {};
        if (token.startsWith("CH"))
        {
            const auto ch = sendsNumber(token.substring(2), 16);
            if (!ch || *ch == 0 || result.channel != 0) return {};
            result.channel = *ch;
            continue;
        }
        if (token.startsWithChar('V'))
        {
            const auto velocity = sendsNumber(token.substring(1), 127);
            if (!velocity || *velocity == 0 || hasVelocity) return {};
            result.velocity = *velocity;
            hasVelocity = true;
            continue;
        }
        if (result.count == static_cast<int>(result.entries.size())) return {};
        ArticulationSends::Entry entry;
        if (token.startsWith("CC") || token.startsWith("PR") || token.startsWith("PC"))
        {
            const bool cc = token.startsWith("CC"), pr = token.startsWith("PR");
            auto rest = token.substring(2);
            if (!pr) rest = rest.replace("=", " ").replace(juce::String::fromUTF8("·"), " ");
            auto numbers = juce::StringArray::fromTokens(rest, pr || rest.containsChar(':') ? ":" : " ", {});
            if (!pr && !rest.containsChar(':')) numbers.removeEmptyStrings();
            if (numbers.size() != (cc ? 2 : pr ? 3 : 1)) return {};
            const auto a = sendsNumber(numbers[0], cc || pr ? 127 : 128);
            if (!a || (!cc && !pr && *a == 0)) return {};
            if (cc || pr)
            {
                const auto b = sendsNumber(numbers[1], 127);
                if (!b) return {};
                entry.b = *b;
            }
            if (pr)
            {
                const auto c = sendsNumber(numbers[2], 128);
                if (!c || *c == 0) return {};
                entry.c = *c - 1;
            }
            entry.kind = cc ? ArticulationSends::Entry::controller : pr ? ArticulationSends::Entry::bankProgram : ArticulationSends::Entry::program;
            entry.a = !cc && !pr ? *a - 1 : *a;
        }
        else
        {
            // Validate the octave before the shared pitch parser, which also accepts permissive numeric text.
            if (token[0] >= 'A' && token[0] <= 'G')
            {
                int at = 1;
                if (token[at] == '#' || token[at] == 'B' || token[at] == 0x266f || token[at] == 0x266d) ++at;
                auto octave = token.substring(at).trim();
                if (octave.startsWithChar('-')) octave = octave.substring(1);
                if (!sendsNumber(octave, 12)) return {};
                const auto pitch = parseNote(part.trim());
                if (!std::isfinite(pitch) || pitch < 0 || pitch > 127 || pitch != std::round(pitch)) return {};
                entry.a = static_cast<int>(pitch);
            }
            else
            {
                const auto pitch = sendsNumber(token, 127);
                if (!pitch) return {};
                entry.a = *pitch;
            }
        }
        result.entries[static_cast<size_t>(result.count++)] = entry;
    }
    if (result.count == 0) return {}; // Modifiers by themselves do not send anything.
    return result;
}
}
