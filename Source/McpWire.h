#pragma once
#include <juce_core/juce_core.h>
#include <optional>

// D89: newline-delimited messages over a loopback socket, shared by the app and clef-mcp.
namespace composer::mcp
{
inline constexpr size_t maximumLine = 8 * 1024 * 1024;

inline bool writeLine(juce::StreamingSocket& socket, const juce::String& text)
{
    const auto line = text.removeCharacters("\r\n") + "\n";
    const auto* data = line.toRawUTF8();
    int remaining = static_cast<int>(line.getNumBytesAsUTF8());
    while (remaining > 0)
    {
        const int sent = socket.write(data, remaining);
        if (sent <= 0) return false;
        data += sent;
        remaining -= sent;
    }
    return true;
}

class LineReader
{
public:
    explicit LineReader(juce::StreamingSocket& s) : socket(s) {}
    // The next line, or nothing when the peer closed, `exiting` said so or the timeout (ms, -1 none) passed.
    template <typename Exiting>
    std::optional<juce::String> read(Exiting&& exiting, int timeout)
    {
        const auto start = juce::Time::getMillisecondCounter();
        for (;;)
        {
            if (const auto end = buffer.find('\n'); end != std::string::npos)
            {
                const auto line = juce::String::fromUTF8(buffer.data(), static_cast<int>(end));
                buffer.erase(0, end + 1);
                return line;
            }
            if (exiting() || buffer.size() > maximumLine) return std::nullopt;
            if (timeout >= 0 && juce::Time::getMillisecondCounter() - start > static_cast<juce::uint32>(timeout)) return std::nullopt;
            const int ready = socket.waitUntilReady(true, 100);
            if (ready < 0) return std::nullopt;
            if (ready == 0) continue;
            char chunk[8192];
            const int received = socket.read(chunk, sizeof(chunk), false);
            if (received <= 0) return std::nullopt;
            buffer.append(chunk, static_cast<size_t>(received));
        }
    }

private:
    juce::StreamingSocket& socket;
    std::string buffer;
};
}
