#include "DawProject.h"
#include <charconv>
#include <cmath>
#include <set>

namespace composer::dawproject
{
namespace
{
constexpr juce::int64 maximumDocumentBytes = 64 * 1024 * 1024; // project.xml or metadata.xml
constexpr juce::int64 maximumStateBytes = 64 * 1024 * 1024;     // one plugin State file

juce::String number(double value)
{
    if (std::isinf(value)) return value > 0 ? "inf" : "-inf";
    if (!std::isfinite(value)) value = 0;
    char buffer[64];
    const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), value);
    return error == std::errc() ? juce::String(buffer, static_cast<size_t>(end - buffer)) : juce::String(value);
}

double numberOf(const juce::String& text)
{
    const auto trimmed = text.trim();
    if (trimmed == "inf") return std::numeric_limits<double>::infinity();
    if (trimmed == "-inf") return -std::numeric_limits<double>::infinity();
    return trimmed.getDoubleValue();
}

const char* unitText(TimeUnit unit) { return unit == TimeUnit::beats ? "beats" : "seconds"; }

std::optional<TimeUnit> unitOf(const juce::XmlElement& element, const char* attribute)
{
    if (!element.hasAttribute(attribute)) return std::nullopt;
    return element.getStringAttribute(attribute) == "seconds" ? TimeUnit::seconds : TimeUnit::beats;
}

void setNameable(juce::XmlElement& element, const juce::String& name, const juce::String& colour, const juce::String& comment = {})
{
    if (name.isNotEmpty()) element.setAttribute("name", name);
    if (colour.isNotEmpty()) element.setAttribute("color", colour);
    if (comment.isNotEmpty()) element.setAttribute("comment", comment);
}

// ---- Writing --------------------------------------------------------------------------------------------

juce::XmlElement* addParameter(juce::XmlElement& parent, const char* tag, const Parameter& p)
{
    auto* element = parent.createNewChildElement(tag);
    if (p.id.isNotEmpty()) element->setAttribute("id", p.id);
    if (p.parameterID >= 0) element->setAttribute("parameterID", p.parameterID);
    if (p.isBool) { element->setAttribute("value", p.value >= 0.5 ? "true" : "false"); return element; }
    if (p.maximum) element->setAttribute("max", number(*p.maximum));
    if (p.minimum) element->setAttribute("min", number(*p.minimum));
    element->setAttribute("unit", p.unit.isEmpty() ? juce::String("normalized") : p.unit);
    element->setAttribute("value", number(p.value));
    return element;
}

void addPoints(juce::XmlElement& parent, const char* tag, const Envelope& envelope)
{
    auto* points = parent.createNewChildElement(tag);
    if (!envelope.boolean) points->setAttribute("unit", envelope.unit);
    auto* target = points->createNewChildElement("Target");
    switch (envelope.target)
    {
        case Envelope::Target::parameter: target->setAttribute("parameter", envelope.parameter); break;
        case Envelope::Target::controller: target->setAttribute("expression", "channelController"); break;
        case Envelope::Target::pitchBend: target->setAttribute("expression", "pitchBend"); break;
        case Envelope::Target::channelPressure: target->setAttribute("expression", "channelPressure"); break;
        case Envelope::Target::polyPressure: target->setAttribute("expression", "polyPressure"); break;
        case Envelope::Target::programChange: target->setAttribute("expression", "programChange"); break;
        case Envelope::Target::other: break;
    }
    if (envelope.channel >= 0) target->setAttribute("channel", envelope.channel);
    if (envelope.key >= 0) target->setAttribute("key", envelope.key);
    if (envelope.controller >= 0) target->setAttribute("controller", envelope.controller);
    for (const auto& point : envelope.points)
    {
        auto* p = points->createNewChildElement(envelope.boolean ? "BoolPoint" : "RealPoint");
        p->setAttribute("time", number(point.time));
        if (envelope.boolean) { p->setAttribute("value", point.value >= 0.5 ? "true" : "false"); continue; }
        p->setAttribute("value", number(point.value));
        p->setAttribute("interpolation", point.hold ? "hold" : "linear");
    }
}

void addNotes(juce::XmlElement& parent, const std::vector<Note>& notes)
{
    auto* list = parent.createNewChildElement("Notes");
    for (const auto& n : notes)
    {
        auto* note = list->createNewChildElement("Note");
        note->setAttribute("time", number(n.time));
        note->setAttribute("duration", number(n.duration));
        note->setAttribute("channel", n.channel);
        note->setAttribute("key", n.key);
        note->setAttribute("vel", number(n.velocity));
        note->setAttribute("rel", number(n.release));
    }
}

void addAudio(juce::XmlElement& parent, const AudioFile& file)
{
    auto* audio = parent.createNewChildElement("Audio");
    audio->setAttribute("channels", file.channels);
    audio->setAttribute("duration", number(file.duration));
    audio->setAttribute("sampleRate", file.sampleRate);
    auto* reference = audio->createNewChildElement("File");
    reference->setAttribute("path", file.path);
    if (file.external) reference->setAttribute("external", "true");
}

void addClip(juce::XmlElement& parent, const Clip& clip)
{
    auto* element = parent.createNewChildElement("Clip");
    setNameable(*element, clip.name, clip.colour, clip.comment);
    element->setAttribute("time", number(clip.time));
    element->setAttribute("duration", number(clip.duration));
    element->setAttribute("contentTimeUnit", unitText(clip.contentTimeUnit));
    element->setAttribute("playStart", number(clip.playStart));
    if (clip.playStop) element->setAttribute("playStop", number(*clip.playStop));
    if (clip.loopStart) element->setAttribute("loopStart", number(*clip.loopStart));
    if (clip.loopEnd) element->setAttribute("loopEnd", number(*clip.loopEnd));
    if (clip.fadeIn || clip.fadeOut) element->setAttribute("fadeTimeUnit", unitText(clip.fadeTimeUnit));
    if (clip.fadeIn) element->setAttribute("fadeInTime", number(*clip.fadeIn));
    if (clip.fadeOut) element->setAttribute("fadeOutTime", number(*clip.fadeOut));
    if (!clip.enabled) element->setAttribute("enable", "false");
    if (clip.audio)
    {
        if (clip.warps.empty()) { addAudio(*element, *clip.audio); return; }
        auto* warps = element->createNewChildElement("Warps");
        warps->setAttribute("contentTimeUnit", "seconds");
        addAudio(*warps, *clip.audio);
        for (const auto& w : clip.warps)
        {
            auto* warp = warps->createNewChildElement("Warp");
            warp->setAttribute("time", number(w.time));
            warp->setAttribute("contentTime", number(w.contentTime));
        }
        return;
    }
    if (clip.envelopes.empty()) { addNotes(*element, clip.notes); return; }
    auto* lanes = element->createNewChildElement("Lanes");
    addNotes(*lanes, clip.notes);
    for (const auto& envelope : clip.envelopes) addPoints(*lanes, "Points", envelope);
}

void addDevice(juce::XmlElement& parent, const Device& device)
{
    auto* element = parent.createNewChildElement(device.element);
    if (device.id.isNotEmpty()) element->setAttribute("id", device.id);
    element->setAttribute("name", device.name);
    if (device.deviceID.isNotEmpty()) element->setAttribute("deviceID", device.deviceID);
    element->setAttribute("deviceName", device.name);
    element->setAttribute("deviceRole", device.role);
    if (device.vendor.isNotEmpty()) element->setAttribute("deviceVendor", device.vendor);
    element->setAttribute("loaded", device.loaded ? "true" : "false");
    if (!device.parameters.empty())
    {
        auto* parameters = element->createNewChildElement("Parameters");
        for (const auto& p : device.parameters) addParameter(*parameters, p.isBool ? "BoolParameter" : "RealParameter", p);
    }
    Parameter enabled { {}, device.enabled ? 1.0 : 0.0 };
    enabled.isBool = true;
    addParameter(*element, "Enabled", enabled);
    if (device.statePath.isNotEmpty()) element->createNewChildElement("State")->setAttribute("path", device.statePath);
}

void addTrack(juce::XmlElement& parent, const Track& track)
{
    auto* element = parent.createNewChildElement("Track");
    element->setAttribute("id", track.id);
    setNameable(*element, track.name, track.colour, track.comment);
    if (!track.contentTypes.isEmpty()) element->setAttribute("contentType", track.contentTypes.joinIntoString(" "));
    element->setAttribute("loaded", track.loaded ? "true" : "false");
    if (const auto& c = track.channel)
    {
        auto* channel = element->createNewChildElement("Channel");
        channel->setAttribute("id", c->id);
        channel->setAttribute("role", c->role);
        channel->setAttribute("audioChannels", c->audioChannels);
        if (c->destination.isNotEmpty()) channel->setAttribute("destination", c->destination);
        channel->setAttribute("solo", c->solo ? "true" : "false");
        if (!c->devices.empty())
        {
            auto* devices = channel->createNewChildElement("Devices");
            for (const auto& d : c->devices) addDevice(*devices, d);
        }
        addParameter(*channel, "Mute", c->mute);
        addParameter(*channel, "Pan", c->pan);
        if (!c->sends.empty())
        {
            auto* sends = channel->createNewChildElement("Sends");
            for (const auto& s : c->sends)
            {
                auto* send = sends->createNewChildElement("Send");
                if (s.id.isNotEmpty()) send->setAttribute("id", s.id);
                send->setAttribute("destination", s.destination);
                send->setAttribute("type", s.pre ? "pre" : "post");
                Parameter enable { {}, s.enabled ? 1.0 : 0.0 };
                enable.isBool = true;
                addParameter(*send, "Enable", enable);
                addParameter(*send, "Volume", s.volume);
            }
        }
        addParameter(*channel, "Volume", c->volume);
    }
    for (const auto& child : track.children) addTrack(*element, child);
}
}

std::unique_ptr<juce::XmlElement> projectXml(const Project& project)
{
    auto root = std::make_unique<juce::XmlElement>("Project");
    root->setAttribute("version", formatVersion);
    auto* application = root->createNewChildElement("Application");
    application->setAttribute("name", project.application);
    application->setAttribute("version", project.applicationVersion);
    auto* transport = root->createNewChildElement("Transport");
    Parameter tempo { project.tempoID, project.tempo, "bpm" };
    tempo.minimum = 20; tempo.maximum = 999;
    addParameter(*transport, "Tempo", tempo);
    auto* signature = transport->createNewChildElement("TimeSignature");
    if (project.timeSignatureID.isNotEmpty()) signature->setAttribute("id", project.timeSignatureID);
    signature->setAttribute("denominator", project.denominator);
    signature->setAttribute("numerator", project.numerator);
    auto* structure = root->createNewChildElement("Structure");
    for (const auto& track : project.structure) addTrack(*structure, track);
    auto* arrangement = root->createNewChildElement("Arrangement");
    arrangement->setAttribute("id", "arrangement");
    auto* lanes = arrangement->createNewChildElement("Lanes");
    lanes->setAttribute("timeUnit", "beats");
    for (const auto& lane : project.lanes)
    {
        if (lane.clips.empty() && lane.envelopes.empty()) continue;
        auto* trackLanes = lanes->createNewChildElement("Lanes");
        trackLanes->setAttribute("track", lane.track);
        if (!lane.clips.empty())
        {
            auto* clips = trackLanes->createNewChildElement("Clips");
            for (const auto& clip : lane.clips) addClip(*clips, clip);
        }
        for (const auto& envelope : lane.envelopes) addPoints(*trackLanes, "Points", envelope);
    }
    if (!project.markers.empty())
    {
        auto* markers = arrangement->createNewChildElement("Markers");
        for (const auto& m : project.markers)
        {
            auto* marker = markers->createNewChildElement("Marker");
            setNameable(*marker, m.name, m.colour);
            marker->setAttribute("time", number(m.time));
        }
    }
    if (project.tempoAutomation && !project.tempoAutomation->points.empty())
        addPoints(*arrangement, "TempoAutomation", *project.tempoAutomation);
    if (!project.meters.empty())
    {
        auto* meters = arrangement->createNewChildElement("TimeSignatureAutomation");
        auto* target = meters->createNewChildElement("Target");
        if (project.timeSignatureID.isNotEmpty()) target->setAttribute("parameter", project.timeSignatureID);
        for (const auto& m : project.meters)
        {
            auto* point = meters->createNewChildElement("TimeSignaturePoint");
            point->setAttribute("time", number(m.time));
            point->setAttribute("numerator", m.numerator);
            point->setAttribute("denominator", m.denominator);
        }
    }
    return root;
}

std::unique_ptr<juce::XmlElement> metadataXml(const MetaData& metadata)
{
    auto root = std::make_unique<juce::XmlElement>("MetaData");
    const auto add = [&](const char* tag, const juce::String& text)
    { if (text.isNotEmpty()) root->createNewChildElement(tag)->addTextElement(text); };
    add("Title", metadata.title);
    add("Artist", metadata.artist);
    add("Composer", metadata.composer);
    add("Comment", metadata.comment);
    return root;
}

juce::Result write(const Project& project, const std::vector<Embedded>& embedded, const juce::File& archive)
{
    juce::ZipFile::Builder builder;
    const auto addText = [&](const juce::XmlElement& xml, const char* path)
    {
        auto text = xml.toString();
        builder.addEntry(new juce::MemoryInputStream(juce::MemoryBlock(text.toRawUTF8(), text.getNumBytesAsUTF8()), true),
                         9, path, juce::Time::getCurrentTime());
    };
    addText(*projectXml(project), "project.xml");
    addText(*metadataXml(project.metadata), "metadata.xml");
    std::set<juce::String> paths { "project.xml", "metadata.xml" };
    for (const auto& entry : embedded)
    {
        if (!paths.insert(entry.path).second) continue;
        if (entry.file != juce::File())
        {
            if (!entry.file.existsAsFile()) return juce::Result::fail("Missing file to embed: " + entry.file.getFullPathName());
            builder.addFile(entry.file, 0, entry.path); // audio is stored as it is
        }
        else builder.addEntry(new juce::MemoryInputStream(entry.data, true), 9, entry.path, juce::Time::getCurrentTime());
    }
    juce::TemporaryFile temporary(archive);
    {
        juce::FileOutputStream output(temporary.getFile());
        if (!output.openedOk()) return juce::Result::fail("Could not write " + archive.getFullPathName() + ".");
        if (!builder.writeToStream(output, nullptr)) return juce::Result::fail("Could not write the DAWproject archive.");
        output.flush();
        if (output.getStatus().failed()) return output.getStatus();
    }
    if (!temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail("Could not replace " + archive.getFileName() + ". The previous file is kept.");
    return juce::Result::ok();
}

// ---- Reading --------------------------------------------------------------------------------------------

namespace
{
Parameter readParameter(const juce::XmlElement* element, Parameter fallback)
{
    if (element == nullptr) return fallback;
    Parameter p = fallback;
    p.id = element->getStringAttribute("id");
    if (element->hasAttribute("parameterID")) p.parameterID = element->getIntAttribute("parameterID");
    if (element->hasTagName("BoolParameter") || fallback.isBool)
    {
        p.isBool = true;
        p.value = element->getStringAttribute("value") == "true" ? 1.0 : 0.0;
        return p;
    }
    if (element->hasAttribute("value")) p.value = numberOf(element->getStringAttribute("value"));
    if (element->hasAttribute("unit")) p.unit = element->getStringAttribute("unit");
    if (element->hasAttribute("min")) p.minimum = numberOf(element->getStringAttribute("min"));
    if (element->hasAttribute("max")) p.maximum = numberOf(element->getStringAttribute("max"));
    return p;
}

Envelope readPoints(const juce::XmlElement& points, TimeUnit inherited)
{
    Envelope envelope;
    envelope.timeUnit = unitOf(points, "timeUnit").value_or(inherited);
    envelope.unit = points.getStringAttribute("unit", "normalized");
    if (const auto* target = points.getChildByName("Target"))
    {
        const auto expression = target->getStringAttribute("expression");
        envelope.parameter = target->getStringAttribute("parameter");
        envelope.channel = target->getIntAttribute("channel", -1);
        envelope.key = target->getIntAttribute("key", -1);
        envelope.controller = target->getIntAttribute("controller", -1);
        envelope.target = envelope.parameter.isNotEmpty() ? Envelope::Target::parameter
            : expression == "channelController" ? Envelope::Target::controller
            : expression == "pitchBend" ? Envelope::Target::pitchBend
            : expression == "channelPressure" ? Envelope::Target::channelPressure
            : expression == "polyPressure" ? Envelope::Target::polyPressure
            : expression == "programChange" ? Envelope::Target::programChange : Envelope::Target::other;
    }
    for (const auto* point : points.getChildIterator())
    {
        if (point->hasTagName("Target")) continue;
        Envelope::Point p;
        p.time = numberOf(point->getStringAttribute("time"));
        if (point->hasTagName("BoolPoint"))
        {
            envelope.boolean = true;
            p.value = point->getStringAttribute("value") == "true" ? 1.0 : 0.0;
            p.hold = true;
        }
        else
        {
            p.value = numberOf(point->getStringAttribute("value"));
            p.hold = point->getStringAttribute("interpolation") == "hold" || point->hasTagName("IntegerPoint") || point->hasTagName("EnumPoint");
        }
        if (std::isfinite(p.time) && std::isfinite(p.value)) envelope.points.push_back(p);
    }
    return envelope;
}

void readNotes(const juce::XmlElement& notes, std::vector<Note>& result)
{
    for (const auto* n : notes.getChildWithTagNameIterator("Note"))
    {
        Note note;
        note.time = numberOf(n->getStringAttribute("time"));
        note.duration = numberOf(n->getStringAttribute("duration"));
        note.channel = n->getIntAttribute("channel");
        note.key = n->getIntAttribute("key", -1);
        note.velocity = n->hasAttribute("vel") ? numberOf(n->getStringAttribute("vel")) : 0.8;
        note.release = n->hasAttribute("rel") ? numberOf(n->getStringAttribute("rel")) : 0.8;
        result.push_back(note);
    }
}

AudioFile readAudio(const juce::XmlElement& audio)
{
    AudioFile file;
    file.channels = audio.getIntAttribute("channels", 2);
    file.sampleRate = audio.getIntAttribute("sampleRate", 44100);
    file.duration = numberOf(audio.getStringAttribute("duration"));
    if (const auto* reference = audio.getChildByName("File"))
    {
        file.path = reference->getStringAttribute("path");
        file.external = reference->getStringAttribute("external") == "true";
    }
    return file;
}

// Fills the clip from one content element, recursing through the Lanes a clip may wrap its content in.
void readContent(const juce::XmlElement& content, Clip& clip)
{
    if (content.hasTagName("Notes")) readNotes(content, clip.notes);
    else if (content.hasTagName("Points")) clip.envelopes.push_back(readPoints(content, clip.contentTimeUnit));
    else if (content.hasTagName("Audio")) clip.audio = readAudio(content);
    else if (content.hasTagName("Warps"))
    {
        for (const auto* child : content.getChildIterator())
            if (child->hasTagName("Warp"))
                clip.warps.push_back({ numberOf(child->getStringAttribute("time")), numberOf(child->getStringAttribute("contentTime")) });
            else if (child->hasTagName("Audio")) clip.audio = readAudio(*child);
            else clip.unsupported.addIfNotAlreadyThere("warped " + child->getTagName());
        if (content.getStringAttribute("contentTimeUnit") == "beats") clip.unsupported.addIfNotAlreadyThere("warps in beats");
    }
    else if (content.hasTagName("Lanes"))
        for (const auto* child : content.getChildIterator()) readContent(*child, clip);
    else if (content.hasTagName("Clips")) clip.unsupported.addIfNotAlreadyThere("nested clips");
    else clip.unsupported.addIfNotAlreadyThere(content.getTagName().toLowerCase());
}

Lane& laneFor(Project& project, const juce::String& track)
{
    for (auto& lane : project.lanes) if (lane.track == track) return lane;
    project.lanes.push_back({ track, {}, {} });
    return project.lanes.back();
}

void readTimeline(const juce::XmlElement& element, const juce::String& inheritedTrack, TimeUnit inheritedUnit, Project& project)
{
    const auto track = element.getStringAttribute("track", inheritedTrack);
    const auto unit = unitOf(element, "timeUnit").value_or(inheritedUnit);
    if (element.hasTagName("Lanes"))
    {
        for (const auto* child : element.getChildIterator()) readTimeline(*child, track, unit, project);
        return;
    }
    if (element.hasTagName("Clips"))
    {
        if (track.isEmpty()) { project.notices.addIfNotAlreadyThere("Clips without a track were skipped."); return; }
        auto& lane = laneFor(project, track);
        for (const auto* c : element.getChildWithTagNameIterator("Clip"))
        {
            Clip clip;
            clip.name = c->getStringAttribute("name");
            clip.colour = c->getStringAttribute("color");
            clip.comment = c->getStringAttribute("comment");
            clip.timeUnit = unit;
            clip.time = numberOf(c->getStringAttribute("time"));
            clip.duration = numberOf(c->getStringAttribute("duration"));
            clip.contentTimeUnit = unitOf(*c, "contentTimeUnit").value_or(unit);
            clip.playStart = numberOf(c->getStringAttribute("playStart", "0"));
            if (c->hasAttribute("playStop")) clip.playStop = numberOf(c->getStringAttribute("playStop"));
            if (c->hasAttribute("loopStart")) clip.loopStart = numberOf(c->getStringAttribute("loopStart"));
            if (c->hasAttribute("loopEnd")) clip.loopEnd = numberOf(c->getStringAttribute("loopEnd"));
            clip.fadeTimeUnit = unitOf(*c, "fadeTimeUnit").value_or(clip.contentTimeUnit);
            if (c->hasAttribute("fadeInTime")) clip.fadeIn = numberOf(c->getStringAttribute("fadeInTime"));
            if (c->hasAttribute("fadeOutTime")) clip.fadeOut = numberOf(c->getStringAttribute("fadeOutTime"));
            clip.enabled = c->getStringAttribute("enable", "true") != "false";
            if (c->hasAttribute("reference")) clip.unsupported.add("linked (alias) clip");
            for (const auto* content : c->getChildIterator()) readContent(*content, clip);
            if (!c->hasAttribute("duration") && clip.audio && clip.contentTimeUnit == unit)
                clip.duration = clip.playStop.value_or(clip.audio->duration) - clip.playStart;
            lane.clips.push_back(std::move(clip));
        }
        return;
    }
    if (element.hasTagName("Points"))
    {
        if (track.isEmpty()) { project.notices.addIfNotAlreadyThere("Automation without a track was skipped."); return; }
        laneFor(project, track).envelopes.push_back(readPoints(element, unit));
        return;
    }
    if (element.hasTagName("Markers"))
    {
        for (const auto* m : element.getChildWithTagNameIterator("Marker"))
            project.markers.push_back({ numberOf(m->getStringAttribute("time")), unit, m->getStringAttribute("name"), m->getStringAttribute("color") });
        return;
    }
    project.notices.addIfNotAlreadyThere(element.getTagName() + " lanes are not imported.");
}

Device readDevice(const juce::XmlElement& element)
{
    Device device;
    device.element = element.getTagName();
    device.id = element.getStringAttribute("id");
    device.name = element.getStringAttribute("deviceName", element.getStringAttribute("name"));
    device.deviceID = element.getStringAttribute("deviceID");
    device.vendor = element.getStringAttribute("deviceVendor");
    device.role = element.getStringAttribute("deviceRole", "audioFX");
    device.loaded = element.getStringAttribute("loaded", "true") != "false";
    if (const auto* enabled = element.getChildByName("Enabled")) device.enabled = enabled->getStringAttribute("value", "true") != "false";
    if (const auto* state = element.getChildByName("State")) device.statePath = state->getStringAttribute("path");
    if (const auto* parameters = element.getChildByName("Parameters"))
        for (const auto* p : parameters->getChildIterator()) device.parameters.push_back(readParameter(p, {}));
    return device;
}

Channel readChannel(const juce::XmlElement& element)
{
    Channel channel;
    channel.id = element.getStringAttribute("id");
    channel.role = element.getStringAttribute("role", "regular");
    channel.destination = element.getStringAttribute("destination");
    channel.audioChannels = element.getIntAttribute("audioChannels", 2);
    channel.solo = element.getStringAttribute("solo") == "true";
    channel.volume = readParameter(element.getChildByName("Volume"), channel.volume);
    channel.pan = readParameter(element.getChildByName("Pan"), channel.pan);
    channel.mute = readParameter(element.getChildByName("Mute"), channel.mute);
    if (const auto* devices = element.getChildByName("Devices"))
        for (const auto* d : devices->getChildIterator()) channel.devices.push_back(readDevice(*d));
    if (const auto* sends = element.getChildByName("Sends"))
        for (const auto* s : sends->getChildWithTagNameIterator("Send"))
        {
            Send send;
            send.id = s->getStringAttribute("id");
            send.destination = s->getStringAttribute("destination");
            send.pre = s->getStringAttribute("type") == "pre";
            send.volume = readParameter(s->getChildByName("Volume"), { {}, 1.0, "linear" });
            if (const auto* enable = s->getChildByName("Enable")) send.enabled = enable->getStringAttribute("value", "true") != "false";
            channel.sends.push_back(send);
        }
    return channel;
}

Track readTrack(const juce::XmlElement& element)
{
    Track track;
    if (element.hasTagName("Channel"))
    {
        // A channel at the top of the structure (often the master): a track with no content of its own.
        track.id = element.getStringAttribute("id");
        track.name = element.getStringAttribute("name");
        track.colour = element.getStringAttribute("color");
        track.channel = readChannel(element);
        return track;
    }
    track.id = element.getStringAttribute("id");
    track.name = element.getStringAttribute("name");
    track.colour = element.getStringAttribute("color");
    track.comment = element.getStringAttribute("comment");
    track.contentTypes = juce::StringArray::fromTokens(element.getStringAttribute("contentType"), " ", {});
    track.loaded = element.getStringAttribute("loaded", "true") != "false";
    if (const auto* channel = element.getChildByName("Channel")) track.channel = readChannel(*channel);
    for (const auto* child : element.getChildWithTagNameIterator("Track")) track.children.push_back(readTrack(*child));
    return track;
}

std::unique_ptr<juce::XmlElement> readEntry(juce::ZipFile& zip, const juce::String& name, juce::String& error)
{
    const auto index = zip.getIndexOfFileName(name, true);
    if (index < 0) { error = "The archive has no " + name + "."; return nullptr; }
    if (zip.getEntry(index)->uncompressedSize > maximumDocumentBytes) { error = name + " is larger than 64 MB."; return nullptr; }
    std::unique_ptr<juce::InputStream> stream(zip.createStreamForEntry(index));
    if (stream == nullptr) { error = name + " could not be read."; return nullptr; }
    auto xml = juce::parseXML(stream->readEntireStreamAsString());
    if (xml == nullptr) error = name + " is not valid XML.";
    return xml;
}

juce::String archivePath(juce::String path)
{
    path = path.replaceCharacter('\\', '/');
    while (path.startsWith("./")) path = path.substring(2);
    return path;
}
}

juce::Result parse(const juce::XmlElement& root, Project& project)
{
    if (!root.hasTagName("Project")) return juce::Result::fail("project.xml does not hold a DAWproject.");
    const auto version = root.getStringAttribute("version");
    if (!version.startsWith("1.")) return juce::Result::fail("DAWproject version " + (version.isEmpty() ? juce::String("(none)") : version)
                                                            + " is not supported; Clef reads version 1.");
    if (const auto* application = root.getChildByName("Application"))
    {
        project.application = application->getStringAttribute("name");
        project.applicationVersion = application->getStringAttribute("version");
    }
    if (const auto* transport = root.getChildByName("Transport"))
    {
        if (const auto* tempo = transport->getChildByName("Tempo"))
        {
            project.tempo = numberOf(tempo->getStringAttribute("value", "120"));
            project.tempoID = tempo->getStringAttribute("id");
        }
        if (const auto* signature = transport->getChildByName("TimeSignature"))
        {
            project.numerator = signature->getIntAttribute("numerator", 4);
            project.denominator = signature->getIntAttribute("denominator", 4);
            project.timeSignatureID = signature->getStringAttribute("id");
        }
    }
    if (const auto* structure = root.getChildByName("Structure"))
        for (const auto* child : structure->getChildIterator()) project.structure.push_back(readTrack(*child));
    if (const auto* arrangement = root.getChildByName("Arrangement"))
    {
        for (const auto* child : arrangement->getChildIterator())
        {
            if (child->hasTagName("Lanes")) readTimeline(*child, {}, unitOf(*child, "timeUnit").value_or(TimeUnit::beats), project);
            else if (child->hasTagName("Markers")) readTimeline(*child, {}, unitOf(*child, "timeUnit").value_or(TimeUnit::beats), project);
            else if (child->hasTagName("TempoAutomation")) project.tempoAutomation = readPoints(*child, TimeUnit::beats);
            else if (child->hasTagName("TimeSignatureAutomation"))
            {
                project.meterUnit = unitOf(*child, "timeUnit").value_or(TimeUnit::beats);
                for (const auto* p : child->getChildWithTagNameIterator("TimeSignaturePoint"))
                    project.meters.push_back({ numberOf(p->getStringAttribute("time")), p->getIntAttribute("numerator", 4), p->getIntAttribute("denominator", 4) });
            }
        }
    }
    if (const auto* scenes = root.getChildByName("Scenes"); scenes != nullptr && scenes->getNumChildElements() > 0)
        project.notices.add("Scenes (clip launcher) are not imported.");
    return juce::Result::ok();
}

juce::Result read(const juce::File& archive, Project& project, const juce::File& extractTo)
{
    if (!archive.existsAsFile()) return juce::Result::fail("The file is missing: " + archive.getFullPathName());
    juce::ZipFile zip(archive);
    if (zip.getNumEntries() == 0) return juce::Result::fail(archive.getFileName() + " is not a DAWproject archive.");
    juce::String error;
    auto document = readEntry(zip, "project.xml", error);
    if (document == nullptr) return juce::Result::fail(error);
    project = {};
    if (const auto parsed = parse(*document, project); parsed.failed()) return parsed;
    if (zip.getIndexOfFileName("metadata.xml", true) >= 0)
        if (auto metadata = readEntry(zip, "metadata.xml", error))
        {
            project.metadata.title = metadata->getChildElementAllSubText("Title", {});
            project.metadata.artist = metadata->getChildElementAllSubText("Artist", {});
            project.metadata.composer = metadata->getChildElementAllSubText("Composer", {});
            project.metadata.comment = metadata->getChildElementAllSubText("Comment", {});
        }
    if (!extractTo.isDirectory() && extractTo.createDirectory().failed())
        return juce::Result::fail("Could not prepare a folder for the imported audio.");
    // Each archive path is extracted once, under a plain file name of our own: an entry's path never
    // chooses where it lands on disk.
    std::map<juce::String, juce::String> extracted;
    const auto extract = [&](const juce::String& stored) -> juce::String
    {
        const auto path = archivePath(stored);
        if (const auto found = extracted.find(path); found != extracted.end()) return found->second;
        const auto index = zip.getIndexOfFileName(path, true);
        if (index < 0) return {};
        auto name = juce::File::createLegalFileName(juce::File::createFileWithoutCheckingPath("/" + path).getFileName());
        if (name.isEmpty()) name = "Audio";
        auto target = extractTo.getChildFile(name);
        for (int n = 2; target.exists(); ++n)
            target = extractTo.getChildFile(juce::File::createFileWithoutCheckingPath("/" + name).getFileNameWithoutExtension()
                                            + " " + juce::String(n) + juce::File::createFileWithoutCheckingPath("/" + name).getFileExtension());
        std::unique_ptr<juce::InputStream> in(zip.createStreamForEntry(index));
        juce::FileOutputStream out(target);
        if (in == nullptr || !out.openedOk() || out.writeFromInputStream(*in, -1) < 0) { target.deleteFile(); return {}; }
        out.flush();
        if (out.getStatus().failed()) { target.deleteFile(); return {}; }
        extracted[path] = target.getFullPathName();
        return target.getFullPathName();
    };
    for (auto& lane : project.lanes)
        for (auto& clip : lane.clips)
            if (clip.audio && !clip.audio->external)
            {
                const auto file = extract(clip.audio->path);
                if (file.isEmpty()) clip.unsupported.addIfNotAlreadyThere("audio file " + clip.audio->path + " missing from the archive");
                clip.audio->path = file;
                clip.audio->external = true;
            }
    std::function<void(std::vector<Track>&)> states = [&](std::vector<Track>& tracks)
    {
        for (auto& track : tracks)
        {
            if (track.channel)
                for (auto& device : track.channel->devices)
                {
                    if (device.statePath.isEmpty()) continue;
                    const auto index = zip.getIndexOfFileName(archivePath(device.statePath), true);
                    if (index < 0 || zip.getEntry(index)->uncompressedSize > maximumStateBytes) continue;
                    std::unique_ptr<juce::InputStream> in(zip.createStreamForEntry(index));
                    if (in != nullptr) in->readIntoMemoryBlock(device.state);
                }
            states(track.children);
        }
    };
    states(project.structure);
    return juce::Result::ok();
}

void forEachTrack(const std::vector<Track>& tracks, const std::function<void(const Track&, const Track*)>& visit)
{
    std::function<void(const std::vector<Track>&, const Track*)> walk = [&](const std::vector<Track>& list, const Track* parent)
    {
        for (const auto& track : list) { visit(track, parent); walk(track.children, &track); }
    };
    walk(tracks, nullptr);
}

juce::String colourText(juce::uint32 argb)
{
    return "#" + juce::String::toHexString(static_cast<int>(argb & 0xffffff)).paddedLeft('0', 6);
}

std::optional<juce::uint32> parseColour(const juce::String& text)
{
    auto hex = text.trim();
    if (!hex.startsWithChar('#')) return std::nullopt;
    hex = hex.substring(1);
    if ((hex.length() != 6 && hex.length() != 8) || !hex.containsOnly("0123456789abcdefABCDEF")) return std::nullopt;
    const auto value = static_cast<juce::uint32>(hex.getHexValue64());
    // #rrggbbaa when eight digits (alpha last), always opaque for a track colour.
    return 0xff000000u | (hex.length() == 8 ? (value >> 8) : value);
}

double gainFromParameter(const Parameter& p)
{
    if (p.unit == "decibel") return p.value <= -150.0 ? 0.0 : std::pow(10.0, p.value / 20.0);
    return std::max(0.0, p.value); // linear (and normalized, read as a gain)
}
}
