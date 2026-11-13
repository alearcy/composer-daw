#pragma once
#include "ProjectSession.h"
#include "PresetLibrary.h"
#include "DocumentXml.h"

namespace composer
{
inline void checkMidiFileImports(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("FileImports"));
    std::vector<juce::ValueTree> ids;
    require(session.addNotes({ { 1, 2, 60, 90 } }, ids).wasOk(), "Import safety: original notes");
    const auto original = directory.getChildFile("Original.composer");
    require(session.save(original).wasOk(), "Import safety: save original");
    const auto part = session.selectedPart();
    const auto unchanged = [&]
    {
        require(session.selectedPart() == part && session.file() == original && !session.isModified()
            && session.notes().size() == 1 && session.notes()[0].value == NoteValue { 1, 2, 60, 90 },
            "Rejected import preserves document, selection, notes and clean state");
    };
    const auto midi = directory.getChildFile("Raw.mid");
    const auto writeMidi = [&](const std::vector<juce::uint8>& events, int format)
    {
        juce::MemoryOutputStream bytes;
        bytes.write("MThd", 4); bytes.writeIntBigEndian(6);
        bytes.writeShortBigEndian(static_cast<short>(format)); bytes.writeShortBigEndian(1); bytes.writeShortBigEndian(480);
        bytes.write("MTrk", 4); bytes.writeIntBigEndian(static_cast<int>(events.size()));
        bytes.write(events.data(), events.size());
        require(midi.replaceWithData(bytes.getData(), bytes.getDataSize()), "Write raw MIDI fixture");
    };
    for (const int format : { 0, 1 })
        for (const int status : { 0x80, 0x90, 0x8f, 0x9f })
            for (const int pitch : { 128, 255 })
            {
                writeMidi({ 0, static_cast<juce::uint8>(status), static_cast<juce::uint8>(pitch), 64, 0, 0xff, 0x2f, 0 }, format);
                const auto result = session.importMidi(midi);
                require(result.failed() && result.getErrorMessage().contains("data byte"), "Reject a high-bit note byte before indexing");
                unchanged();
            }
    // Other channel data bytes share the same decoder, but metadata and SysEx have their own grammar.
    writeMidi({ 0, 0xb0, 255, 64, 0, 0xff, 0x2f, 0 }, 0);
    require(session.importMidi(midi).getErrorMessage().contains("data byte"), "Reject a high-bit controller number");
    unchanged();
    writeMidi({ 0, 0x90, 60, 255, 0, 0xff, 0x2f, 0 }, 0);
    require(session.importMidi(midi).getErrorMessage().contains("data byte"), "Reject a high-bit velocity");
    unchanged();
    for (const int format : { 0, 1 })
    {
        writeMidi({ 0, 0x90, 0, 1, 0, 127, 127, 0x83, 0x60, 0x80, 0, 64, 0, 127, 0, 0, 0xff, 0x2f, 0 }, format);
        require(session.importMidi(midi).wasOk() && session.notes().size() == 2
            && session.notes()[0].value.pitch == 0 && session.notes()[1].value.pitch == 127,
            "Import boundary pitches and velocities, including running status, in SMF 0/1");
    }
}

inline void checkXmlFileImports(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("XmlImports"));
    const auto original = directory.getChildFile("XmlOriginal.composer");
    require(session.save(original).wasOk(), "XML safety: save original");
    const auto part = session.selectedPart();
    const auto originalBytes = projectPackage::editFile(original).loadFileAsString();
    const auto unchanged = [&]
    {
        require(session.selectedPart() == part && session.file() == original && !session.isModified()
            && projectPackage::editFile(original).loadFileAsString() == originalBytes, "Rejected XML preserves the current and saved document");
    };
    const auto writeXml = [](const juce::File& file, const juce::String& text, int encoding)
    {
        juce::MemoryOutputStream bytes;
        if (encoding < 2)
        {
            if (encoding == 1) { bytes.writeByte(char(0xef)); bytes.writeByte(char(0xbb)); bytes.writeByte(char(0xbf)); }
            bytes.write(text.toRawUTF8(), text.getNumBytesAsUTF8());
        }
        else
        {
            const bool bigEndian = encoding == 3;
            bytes.writeByte(bigEndian ? char(0xfe) : char(0xff));
            bytes.writeByte(bigEndian ? char(0xff) : char(0xfe));
            const auto utf16 = text.toUTF16();
            for (size_t i = 0; i + 1 < utf16.sizeInBytes() / sizeof(juce::CharPointer_UTF16::CharType); ++i)
            {
                const auto unit = static_cast<unsigned>(utf16.getAddress()[i]);
                bytes.writeByte(static_cast<char>(bigEndian ? unit >> 8 : unit & 255));
                bytes.writeByte(static_cast<char>(bigEndian ? unit & 255 : unit >> 8));
            }
        }
        require(file.replaceWithData(bytes.getData(), bytes.getDataSize()), "Write XML encoding fixture");
    };
    const auto malicious = directory.getChildFile("Recursive.composer");
    for (const auto& declarations : juce::StringArray {
        "<!ENTITY a \"x&a;\">", "<!ENTITY a \"x&b;\"><!ENTITY b \"xx&a;\">" })
        for (int encoding = 0; encoding < 4; ++encoding)
        {
            writeXml(malicious, "<?xml version=\"1.0\"?><!-- prefix -->\n<!DOCTYPE EDIT [" + declarations
                + "]><EDIT composerSchemaVersion=\"3\" name=\"&a;\"/>", encoding);
            const auto result = session.open(malicious);
            require(result.failed() && result.getErrorMessage().contains("DTD"), "Reject recursive entities before document parsing");
            require(ProjectSession::activePlugins(malicious).empty(), "Recent preview rejects recursive entities");
            bool called = false;
            const auto handle = session.openAsync(malicious, [&](juce::Result r) { called = true; require(r.failed(), "Async XML rejection"); });
            require(called && handle == nullptr, "Async open rejects before starting the loader");
            unchanged();
            for (const bool track : { false, true })
            {
                const auto tag = track ? juce::String("COMPOSERTRACK") : juce::String("COMPOSERRACK");
                const auto file = directory.getChildFile(track ? "Recursive.composertrack" : "Recursive.composerrack");
                writeXml(file, "<!DOCTYPE " + tag + " [" + declarations + "]><" + tag + " name=\"&a;\"/>", encoding);
                const auto preset = presetLibrary::load(file);
                require(!preset.isValid(), "Reject recursive entities in rack and track presets");
                const auto loaded = track ? session.loadTrackPreset(preset, 0) : session.loadRackPreset(session.trackIdentity(0), preset);
                require(loaded.failed(), "Rejected XML preset cannot mutate the project");
                unchanged();
            }
        }
    const auto external = directory.getChildFile("External.composer");
    writeXml(external, "<!DOCTYPE EDIT SYSTEM \"/dev/zero\"><EDIT composerSchemaVersion=\"3\" name=\"&a;\"/>", 0);
    require(session.open(external).failed() && ProjectSession::activePlugins(external).empty(), "Reject external DTD before any resource read");
    unchanged();

    std::unique_ptr<juce::XmlElement> parsed;
    const auto nested = directory.getChildFile("Nested.composer");
    for (const int depth : { documentXml::maximumDepth, documentXml::maximumDepth + 1 })
    {
        writeXml(nested, juce::String::repeatedString("<NODE>", depth) + juce::String::repeatedString("</NODE>", depth), 0);
        require(documentXml::read(nested, parsed).wasOk() == (depth == documentXml::maximumDepth), "Bound nesting before recursive XML parsing");
    }
    const auto large = directory.getChildFile("Oversized.composertrack");
    {
        juce::FileOutputStream out(large);
        require(out.openedOk() && out.setPosition(documentXml::maximumBytes) && out.writeByte('x'), "Create oversized XML fixture");
    }
    require(documentXml::read(large, parsed).failed() && !presetLibrary::load(large).isValid(), "Bound document and preset file reads");

    const auto text = juce::String::fromUTF8("Caffè 🎻 & \"Strings\" < > '");
    juce::XmlElement control("EDIT");
    control.setAttribute("composerSchemaVersion", 3);
    auto* plugin = control.createNewChildElement("TRACK")->createNewChildElement("PLUGIN");
    plugin->setAttribute("type", "vst"); plugin->setAttribute("name", text);
    for (int encoding = 0; encoding < 4; ++encoding)
    {
        writeXml(malicious, control.toString(), encoding);
        const auto plugins = ProjectSession::activePlugins(malicious);
        require(plugins.size() == 1 && plugins[0].plugin == text, "Preview retains Unicode and ordinary XML escapes in every encoding");
        writeXml(malicious, originalBytes, encoding);
        ProjectSession reopened(directory.getChildFile("Reopened-" + juce::String(encoding)));
        require(reopened.open(malicious).wasOk(), "Valid saved documents still open in UTF-8 and UTF-16");
        for (const auto& tag : juce::StringArray { "COMPOSERRACK", "COMPOSERTRACK" })
        {
            juce::XmlElement preset(tag); preset.setAttribute("name", text);
            writeXml(malicious, preset.toString(), encoding);
            require(presetLibrary::load(malicious)["name"].toString() == text, "Preset loader retains Unicode and ordinary XML escapes");
        }
    }
    writeXml(malicious, "<!-- <!DOCTYPE harmless> --><ROOT quote=\"&quot;&amp;&apos;&lt;&gt;\"><![CDATA[<!DOCTYPE text>]]></ROOT>", 0);
    require(documentXml::read(malicious, parsed).wasOk() && parsed->getStringAttribute("quote") == "\"&'<>"
        && parsed->getAllSubText() == "<!DOCTYPE text>", "Comments and CDATA remain literal, and built-in entities still decode");
    unchanged();
}

inline void checkFileImports(const juce::File& directory)
{
    checkMidiFileImports(directory);
    checkXmlFileImports(directory);
}
}
