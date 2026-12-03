#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <optional>
#include <vector>

// D85: the open DAWproject interchange format (github.com/bitwig/dawproject, MIT), version 1.0: a ZIP holding
// project.xml, metadata.xml and the files they reference. This layer only reads and writes the format; it knows
// nothing of Tracktion or of the Clef document (ProjectSessionDawProject.cpp maps between them).
namespace composer::dawproject
{
inline constexpr const char* extension = ".dawproject";
inline constexpr const char* wildcard = "*.dawproject";
inline constexpr const char* formatVersion = "1.0";

enum class TimeUnit { beats, seconds };

// A Points lane: an automation curve. Values are in `unit` ("normalized", "linear", "decibel", "bpm", …).
struct Envelope
{
    enum class Target { parameter, controller, pitchBend, channelPressure, polyPressure, programChange, other };
    struct Point { double time = 0, value = 0; bool hold = false; };
    Target target = Target::parameter;
    juce::String parameter;          // the id a Target parameter names
    int controller = -1, channel = -1, key = -1;
    juce::String unit = "normalized";
    TimeUnit timeUnit = TimeUnit::beats;
    bool boolean = false;            // BoolPoint values (0 or 1)
    std::vector<Point> points;
};

struct Note
{
    double time = 0, duration = 0, velocity = 0.8, release = 0.8; // velocities 0..1
    int channel = 0, key = 60;
};

struct AudioFile
{
    juce::String path;               // inside the archive, or a file path when external
    bool external = false;
    double duration = 0;             // seconds
    int channels = 2, sampleRate = 44100;
};

struct Clip
{
    juce::String name, colour, comment;
    double time = 0, duration = 0, playStart = 0;
    std::optional<double> playStop, loopStart, loopEnd, fadeIn, fadeOut;
    TimeUnit timeUnit = TimeUnit::beats, contentTimeUnit = TimeUnit::beats, fadeTimeUnit = TimeUnit::beats;
    bool enabled = true;
    std::vector<Note> notes;         // note content
    std::vector<Envelope> envelopes; // MIDI expression inside the clip
    std::optional<AudioFile> audio;  // audio content
    struct Warp { double time = 0, contentTime = 0; };
    std::vector<Warp> warps;         // time in the clip's contentTimeUnit, contentTime in seconds
    juce::StringArray unsupported;   // content kinds this reader skipped (video, nested clips, …)
};

struct Parameter
{
    juce::String id;
    double value = 0;
    juce::String unit;               // RealParameter unit; empty for Bool
    std::optional<double> minimum, maximum;
    int parameterID = -1;            // a plugin's own parameter number
    bool isBool = false;
};

struct Device
{
    juce::String element = "Vst3Plugin"; // Vst3Plugin, AuPlugin, ClapPlugin, Vst2Plugin, Device, BuiltinDevice, …
    juce::String id, name, deviceID, vendor, role = "audioFX";
    juce::String statePath;          // in the archive
    juce::MemoryBlock state;         // the State file's bytes (read() fills it; write() embeds it at statePath)
    bool enabled = true, loaded = true;
    std::vector<Parameter> parameters;
};

struct Send
{
    juce::String id, destination;
    Parameter volume;                // linear gain
    bool pre = false, enabled = true;
};

struct Channel
{
    juce::String id, role = "regular", destination;
    int audioChannels = 2;
    Parameter volume { {}, 1.0, "linear" }, pan { {}, 0.5, "normalized" }, mute { {}, 0, {}, {}, {}, -1, true };
    bool solo = false;
    std::vector<Device> devices;
    std::vector<Send> sends;
};

struct Track
{
    juce::String id, name, colour, comment;
    juce::StringArray contentTypes;  // audio, notes, automation, markers, tracks, video
    bool loaded = true;
    std::optional<Channel> channel;
    std::vector<Track> children;
};

// Everything the arrangement holds for one track: its clips and its track-level automation.
struct Lane
{
    juce::String track;
    std::vector<Clip> clips;
    std::vector<Envelope> envelopes;
};

struct Marker { double time = 0; TimeUnit timeUnit = TimeUnit::beats; juce::String name, colour; };

struct MetaData { juce::String title, artist, composer, comment; };

struct Project
{
    juce::String application = "Clef", applicationVersion;
    double tempo = 120;
    int numerator = 4, denominator = 4;
    juce::String tempoID, timeSignatureID;
    std::vector<Track> structure;
    std::vector<Lane> lanes;
    std::vector<Marker> markers;
    std::optional<Envelope> tempoAutomation;                 // unit bpm
    struct Meter { double time = 0; int numerator = 4, denominator = 4; };
    std::vector<Meter> meters; TimeUnit meterUnit = TimeUnit::beats;
    MetaData metadata;
    juce::StringArray notices;       // what the reader skipped, in words
};

// D85: what an import or export could not carry as it was. "Flattened" content travelled in another form (an
// articulation as keyswitches); "lost" content did not travel. One line per kind and detail.
struct Report
{
    struct Item { juce::String kind, detail; bool lost = true; };
    std::vector<Item> items;
    void add(const juce::String& kind, const juce::String& detail, bool lost = true)
    {
        for (const auto& i : items) if (i.kind == kind && i.detail == detail && i.lost == lost) return;
        items.push_back({ kind, detail, lost });
    }
    bool empty() const { return items.empty(); }
    int count(bool lost) const { int n = 0; for (const auto& i : items) n += i.lost == lost ? 1 : 0; return n; }
    // Grouped, plain text: "Not carried" then "Converted", each kind with its details.
    juce::String text() const
    {
        juce::String result;
        for (const bool lost : { true, false })
        {
            juce::StringArray kinds;
            for (const auto& i : items) if (i.lost == lost) kinds.addIfNotAlreadyThere(i.kind);
            if (kinds.isEmpty()) continue;
            if (result.isNotEmpty()) result << "\n";
            result << (lost ? "Not carried:\n" : "Converted:\n");
            for (const auto& kind : kinds)
            {
                juce::StringArray details;
                for (const auto& i : items) if (i.lost == lost && i.kind == kind && i.detail.isNotEmpty()) details.add(i.detail);
                result << juce::String::fromUTF8("• ") << kind << (details.isEmpty() ? juce::String() : ": " + details.joinIntoString("; ")) << "\n";
            }
        }
        return result.trimEnd();
    }
};

// A file to put into the archive under `path`.
struct Embedded { juce::String path; juce::File file; juce::MemoryBlock data; };

// The XML documents, for the writer and for tests that validate them against the schema.
std::unique_ptr<juce::XmlElement> projectXml(const Project&);
std::unique_ptr<juce::XmlElement> metadataXml(const MetaData&);

// Writes the archive atomically: a failure keeps the previous file.
juce::Result write(const Project&, const std::vector<Embedded>&, const juce::File& archive);

// Reads project.xml and metadata.xml; every embedded file the project names is extracted under `extractTo`
// (created when missing) and its path rewritten to the extracted file's full path. External files keep theirs.
juce::Result read(const juce::File& archive, Project&, const juce::File& extractTo);
// Parses a project.xml document already in memory (tests, and read()).
juce::Result parse(const juce::XmlElement& project, Project&);

// Every track of the structure, depth first.
void forEachTrack(const std::vector<Track>&, const std::function<void(const Track&, const Track* parent)>&);

// Conversions shared by both directions.
juce::String colourText(juce::uint32 argb);      // "#rrggbb"
std::optional<juce::uint32> parseColour(const juce::String&);
double gainFromParameter(const Parameter&);      // linear gain from linear, decibel or normalized
}
