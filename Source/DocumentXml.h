#pragma once
#include <juce_core/juce_core.h>

namespace composer::documentXml
{
inline constexpr int maximumBytes = 64 * 1024 * 1024, maximumDepth = 256;

// Documents, previews and presets share this policy before JUCE's recursive XML parser runs.
inline juce::Result read(const juce::File& file, std::unique_ptr<juce::XmlElement>& xml)
{
    xml.reset();
    if (!file.existsAsFile() || file.getSize() > maximumBytes)
        return juce::Result::fail("Document or preset missing or larger than the 64 MB limit.");
    juce::FileInputStream stream(file);
    if (!stream.openedOk()) return stream.getStatus();
    juce::MemoryBlock bytes;
    stream.readIntoMemoryBlock(bytes, maximumBytes + 1);
    if (stream.getStatus().failed()) return stream.getStatus();
    if (bytes.getSize() > maximumBytes)
        return juce::Result::fail("Document or preset larger than the 64 MB limit.");
    const auto text = juce::String::createStringFromData(bytes.getData(), static_cast<int>(bytes.getSize()));
    auto p = text.getCharPointer();
    const auto malformed = [] { return juce::Result::fail("Invalid XML document or preset."); };
    const auto skip = [&p](const char* ending, int length)
    {
        const auto offset = p.indexOf(juce::CharPointer_ASCII(ending));
        if (offset < 0) return false;
        p += offset + length;
        return true;
    };
    int depth = 0;
    while (!p.isEmpty())
    {
        if (p.getAndAdvance() != '<') continue;
        if (p.compareUpTo(juce::CharPointer_ASCII("!--"), 3) == 0)
        {
            p += 3;
            if (!skip("-->", 3)) return malformed();
            continue;
        }
        if (p.compareUpTo(juce::CharPointer_ASCII("![CDATA["), 8) == 0)
        {
            p += 8;
            if (!skip("]]>", 3)) return malformed();
            continue;
        }
        if (*p == '!') return juce::Result::fail("DTD and custom XML declarations are not supported in documents or presets.");
        if (*p == '?')
        {
            ++p;
            if (!skip("?>", 2)) return malformed();
            continue;
        }
        const bool closing = *p == '/';
        juce::juce_wchar previous = 0;
        while (!p.isEmpty() && *p != '>')
        {
            previous = p.getAndAdvance();
            if (previous == '\'' || previous == '"')
            {
                const auto quote = previous;
                while (!p.isEmpty() && *p != quote) ++p;
                if (p.isEmpty()) return malformed();
                ++p;
            }
        }
        if (p.isEmpty()) return malformed();
        ++p;
        if (closing)
        {
            if (--depth < 0) return malformed();
        }
        else
        {
            if (++depth > maximumDepth) return juce::Result::fail("XML nesting exceeds the document/preset limit of 256 elements.");
            if (previous == '/') --depth;
        }
    }
    if (depth != 0) return malformed();
    xml = juce::parseXML(text);
    return xml != nullptr ? juce::Result::ok() : malformed();
}
}
