#pragma once
#include "ProjectSession.h"

namespace composer
{
namespace
{
// D93: compound creation, sends into buses, and the outputs-plus-sends feedback check.
static void checkTrackCreation(const juce::File& directory)
{
    using Role = ProjectSession::TrackRole;
    ProjectSession session(directory.getChildFile("TrackCreation"));
    require(session.newComposition().wasOk(), "Creation fixture");
    const auto first = session.trackIdentity(0);
    const auto byName = [&](const juce::String& name)
    {
        for (int i = 0; i < session.trackNames().size(); ++i)
            if (session.trackName(session.trackIdentity(i)) == name) return session.trackIdentity(i);
        return juce::ValueTree();
    };
    const auto indexOf = [&](const juce::ValueTree& track)
    {
        for (int i = 0; i < session.trackNames().size(); ++i)
            if (session.trackIdentity(i) == track) return i;
        return -1;
    };

    require(session.addTrack().wasOk() && session.trackName(session.selectedTrackIdentity()) == "Track 2",
        "Default MIDI track names are English");
    require(session.undo(), "Drop the probe track");

    // ---- Add Multiple Tracks: count, names, colour, new bus, folder, one undo ----
    const int before = session.musicalTrackCount();
    ProjectSession::NewTracks strings;
    strings.count = 3;
    strings.baseName = "Violins";
    strings.colour = juce::Colour(0xff4a86e8);
    strings.newBus = true;
    strings.folder = true;
    std::vector<juce::ValueTree> made;
    require(session.addTracks(strings, &made).wasOk() && made.size() == 3, "Create three tracks at once");
    const auto violinsBus = byName("Violins Bus");
    require(violinsBus.isValid() && session.role(violinsBus) == Role::bus, "A new bus gathers them");
    for (int i = 0; i < 3; ++i)
    {
        const auto& track = made[static_cast<size_t>(i)];
        require(session.trackName(track) == "Violins " + juce::String(i + 1) && session.role(track) == Role::hybrid
            && session.trackColour(track) == strings.colour
            && session.trackOutputDestination(track) == violinsBus, "Each track is numbered, coloured and routed");
    }
    require(session.folderTracks(made.front()[juce::Identifier(trackFolder::trackProperty)].toString()).size() == 3,
        "The three tracks share a new folder");
    require(session.undo() && session.musicalTrackCount() == before && !byName("Violins Bus").isValid(),
        "One undo removes tracks, bus and folder");
    require(session.redo() && byName("Violins 3").isValid(), "Redo restores them");
    ProjectSession::NewTracks invalid;
    invalid.count = 0;
    require(session.addTracks(invalid).failed(), "Count is validated");

    ProjectSession::NewTracks returns;
    returns.role = Role::fx;
    returns.count = 2;
    require(session.addTracks(returns).wasOk() && byName("FX 1").isValid() && byName("FX 2").isValid(),
        "FX tracks number among themselves");

    // ---- One-step send to a new FX or bus track ------------------------------
    session.selectTrack(0);
    require(session.sendToNewChannel({ first }, Role::bus).wasOk(), "Send to a new bus in one step");
    const auto sendBus = byName("Bus 2");
    auto sends = session.sends(first);
    require(sendBus.isValid() && sends.size() == 1 && sends.front().resolved && sends.front().destination == "Bus 2"
        && !sends.front().preFader && std::abs(sends.front().levelDb) < 0.01 && sends.front().enabled,
        "The new bus receives a post-fader 0 dB send");
    require(session.selectedTrackIdentity() == first, "The source stays selected");
    require(session.undo() && session.sends(first).empty() && !byName("Bus 2").isValid(), "One undo removes bus and send");

    session.selectTrack(indexOf(made[0]));
    session.selectTrack(indexOf(made[1]), true);
    require(session.sendToNewChannel(session.selectedTrackIdentities(), Role::fx).wasOk(), "Send selection to a new FX track");
    require(session.sends(made[0]).size() == 1 && session.sends(made[1]).size() == 1
        && session.sends(made[0]).front().destination == "FX 3", "Each selected track sends into it");

    // ---- Route the selection to a new bus, named from the common prefix --------
    ProjectSession::NewTracks horns;
    horns.count = 2;
    horns.baseName = "Horn";
    std::vector<juce::ValueTree> hornTracks;
    require(session.addTracks(horns, &hornTracks).wasOk(), "Horn fixture");
    require(session.routeToNewBus(hornTracks).wasOk(), "Route selection to a new bus");
    auto hornBus = byName("Horn Bus");
    require(hornBus.isValid() && session.trackOutputDestination(hornTracks[0]) == hornBus
        && session.trackOutputDestination(hornTracks[1]) == hornBus, "Both horns feed the Horn Bus");
    require(session.undo() && !byName("Horn Bus").isValid()
        && session.trackOutputDestination(hornTracks[0]) == session.masterTrackIdentity(), "One undo removes bus and routes");
    require(session.redo() && (hornBus = byName("Horn Bus")).isValid(), "Redo the Horn Bus");

    // ---- Feedback through outputs and sends is rejected -----------------------
    const auto entry = [&](const juce::ValueTree& track)
    {
        for (const auto& e : session.fxBuses()) if (e.track == track) return e.bus;
        return -1;
    };
    require(entry(hornBus) >= 0 && entry(violinsBus) >= 0, "Buses own aux returns");
    require(session.setTrackOutput(hornBus, violinsBus).wasOk(), "Horn Bus feeds Violins Bus");
    require(session.setSend(violinsBus, entry(hornBus), true, 0.0, false).failed(), "A send back up the chain is rejected");
    const auto open = session.sendDestinations(violinsBus);
    require(std::none_of(open.begin(), open.end(), [&](const auto& e) { return e.track == hornBus || e.track == violinsBus; }),
        "Send destinations omit itself and loop-closing buses");
    require(session.setSend(hornTracks[0], entry(violinsBus), true, -6.0, false).wasOk(), "A track can send into a bus");
    require(session.setTrackOutput(violinsBus, hornBus).failed(), "An output closing the loop is rejected");
    const auto refused = session.deleteTracks({ violinsBus });
    require(refused.failed() && refused.getErrorMessage().contains("Horn 1"), "Bus deletion lists incoming sends");

    // ---- Save and reopen; old buses gain their return on open -----------------
    const auto file = directory.getChildFile("Creation.composer");
    require(session.save(file).wasOk() && session.open(file).wasOk(), "Save and reopen");
    const auto reopenedHorn = byName("Horn 1");
    sends = session.sends(reopenedHorn);
    require(sends.size() == 1 && sends.front().resolved && sends.front().destination == "Violins Bus",
        "A send into a bus survives reopen");
    require(!session.isModified(), "Reopen leaves the document clean");
    auto xml = juce::XmlDocument::parse(projectPackage::editFile(file));
    require(xml != nullptr, "Parse saved document");
    for (auto* track : xml->getChildIterator())
        if (track->getStringAttribute("name") == "Horn Bus")
            for (int i = track->getNumChildElements(); --i >= 0;)
                if (auto* plugins = track->getChildElement(i); plugins->hasTagName("PLUGIN") && plugins->getStringAttribute("type") == "auxreturn")
                    track->removeChildElement(plugins, true);
    const auto legacy = directory.getChildFile("LegacyBus.composer");
    require(xml->writeTo(legacy) && session.open(legacy).wasOk(), "Open a bus saved without a return");
    require(entry(byName("Horn Bus")) >= 0, "An older bus gains an aux return on open");
    std::cout << "D93 track creation, bus sends and feedback checks PASS\n";
}
}
}
