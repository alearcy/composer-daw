#pragma once
// D110: project templates (save with and without parts, new from a template, the default, editing in place,
// clashes, the library) and the seven MCP tools, on a headless session.
#include "ProjectSession.h"
#include "ProjectTemplates.h"
#include "PresetLibrary.h"
#include "AudioEditingChecks.h"
#include "AssistantChecks.h"

namespace composer
{
inline void checkTemplates(const juce::File& directory)
{
    const auto trackNamesOf = [](const ProjectSession& s) { return s.trackNames().joinIntoString("|"); };
    ProjectSession session(directory.getChildFile("Templates"));
    const auto library = directory.getChildFile("TemplateLibrary");
    session.setTemplateLibraryRoot(library);
    session.setTrackLibraryRoot(directory.getChildFile("TrackLibrary"));
    require(session.templateLibraryRoot() == library, "D110: the library root is settable");

    // ---- A document with a structure and with parts ----
    require(session.newComposition().wasOk(), "D110: fixture composition");
    ProjectSession::NewTracks more;
    more.baseName = "Strings";
    require(session.addTracks(more).wasOk(), "D110: a second track");
    require(session.setTempo(90).wasOk(), "D110: a tempo");
    require(session.addMarkerLane("Form").wasOk(), "D110: a marker lane");
    const auto lane = session.markerLanes().front().id;
    require(session.addMarker(lane, 8, 8, false).wasOk(), "D110: a marker");
    std::vector<juce::ValueTree> notes;
    require(session.addNotes({ { 0, 1, 60, 90 }, { 1, 1, 64, 90 } }, notes).wasOk(), "D110: notes");
    const auto sources = directory.getChildFile("Sources");
    sources.createDirectory();
    const auto wave = AudioEditingChecks::writeWave(sources.getChildFile("Loop.wav"), 48000, 2, 1.0);
    require(session.addAudioTrack().wasOk(), "D110: an audio track");
    const auto audioTrack = session.selectedTrackIdentity();
    require(session.importAudio({ wave }, audioTrack, 4.0).wasOk(), "D110: audio import starts");
    AudioEditingChecks::finish(session);
    const auto names = trackNamesOf(session);
    const auto trackCount = session.trackNames().size();
    const auto partCount = session.parts().size();
    require(partCount >= 2 && trackCount >= 3, "D110: the fixture has tracks and parts");
    const auto project = directory.getChildFile("Source.clefproject");
    require(session.save(project).wasOk(), "D110: the fixture is saved");

    // ---- Save as Template: the open document is unchanged ----
    juce::File structure;
    require(session.saveAsTemplate("Film", "Skeleton", false, ProjectSession::TemplateClash::fail, &structure).wasOk(), "D110: structure-only template");
    require(structure == projectTemplate::fileFor(library, "Film", "Skeleton") && projectPackage::exists(structure)
            && structure.getChildFile("Audio").isDirectory() && !projectTemplate::includesParts(structure),
            "D110: a package in its category, marked without parts");
    require(session.file() == project && !session.isModified() && session.parts().size() == partCount && !session.isTemplateDocument(),
            "D110: saving a template leaves the document, its path and its state alone");
    juce::File full;
    require(session.saveAsTemplate("Film", "Full", true, ProjectSession::TemplateClash::fail, &full).wasOk(), "D110: template with parts");
    require(projectTemplate::includesParts(full) && full.getChildFile("Audio").getChildFile("Loop.wav").existsAsFile(),
            "D110: the parts and the audio they use are in the package");
    require(!structure.getChildFile("Audio").getChildFile("Loop.wav").existsAsFile(), "D110: no audio without parts");
    const auto listed = projectTemplate::templates(library, "Film");
    require(listed.size() == 2 && presetLibrary::categories(library).contains("Film"), "D110: the library lists both");

    // ---- Clashes ----
    require(session.saveAsTemplate("Film", "Full", false, ProjectSession::TemplateClash::fail).failed(), "D110: a clash fails by default");
    juce::File both;
    require(session.saveAsTemplate("Film", "Full", false, ProjectSession::TemplateClash::keepBoth, &both).wasOk()
            && both == projectTemplate::fileFor(library, "Film", "Full 2") && projectPackage::exists(full), "D110: keep both names Full 2");
    require(session.saveAsTemplate("Film", "Full 2", true, ProjectSession::TemplateClash::overwrite, &both).wasOk()
            && projectTemplate::includesParts(both), "D110: overwrite replaces the template");
    require(session.saveAsTemplate("", "X", false, ProjectSession::TemplateClash::fail).failed()
            && session.saveAsTemplate("Film", "  ", false, ProjectSession::TemplateClash::fail).failed(), "D110: a template needs a category and a name");

    // ---- New from a template: structure only ----
    require(session.newFromTemplate(structure).wasOk(), "D110: new from the structure template");
    require(session.file() == juce::File() && !session.isModified() && !session.isTemplateDocument(), "D110: the new document is untitled and clean");
    require(session.trackNames().size() == trackCount && trackNamesOf(session) == names && session.parts().empty() && session.chords().empty(),
            "D110: tracks and names kept, parts gone");
    require(std::abs(session.tempo() - 90) < 1.0e-9 && !session.markers().empty(), "D110: tempo and markers kept");
    require(session.recentDocuments().empty() || session.recentDocuments().front().file == project, "D110: a new document is not a recent session");

    // ---- New from a template: with parts; the first Save copies the audio ----
    require(session.newFromTemplate(full).wasOk(), "D110: new from the template with parts");
    require(session.file() == juce::File() && session.parts().size() == partCount, "D110: the parts came with it");
    const auto work = session.mediaRoot();
    require(work != full && work.getChildFile("Audio").getChildFile("Loop.wav").existsAsFile(), "D110: its media is a private copy");
    const auto kept = directory.getChildFile("FromTemplate.clefproject");
    require(session.save(kept).wasOk() && session.file() == kept && kept.getChildFile("Audio").getChildFile("Loop.wav").existsAsFile(),
            "D110: the first Save copies the audio into the new project");
    require(full.getChildFile("Audio").getChildFile("Loop.wav").existsAsFile() && !work.exists(), "D110: the template is untouched, the work copy gone");

    // ---- Edit a template in place ----
    require(session.open(structure).wasOk() && session.isTemplateDocument() && session.file() == structure, "D110: a template opens for editing");
    require(session.renameTrack(session.trackIdentity(1), "Renamed").wasOk() && session.isModified(), "D110: an edit");
    require(session.save(structure).wasOk() && projectTemplate::includesParts(structure) == false, "D110: Save writes back into the template");
    const auto recents = session.recentDocuments();
    require(std::none_of(recents.begin(), recents.end(), [&](const auto& r) { return r.file == structure; }), "D110: a template is never a recent session");
    require(session.newFromTemplate(structure).wasOk() && session.trackNames()[1] == "Renamed", "D110: the next new document has the edit");
    require(session.open(structure).wasOk() && session.isTemplateDocument(), "D110: reopened for editing");
    const auto converted = directory.getChildFile("Converted.clefproject");
    require(session.save(converted).wasOk() && !session.isTemplateDocument() && session.file() == converted, "D110: Save As leaves template mode");
    require(projectPackage::exists(structure) && session.recentDocuments().front().file == converted, "D110: the template stays, the project is recent");

    // ---- The default template ----
    bool missing = true;
    require(session.defaultTemplate(&missing) == juce::File() && !missing, "D110: Empty is the default");
    require(session.setDefaultTemplate(structure).wasOk() && session.defaultTemplate() == structure, "D110: a default template");
    const auto renamed = projectTemplate::fileFor(library, "Film", "Skeleton 2");
    require(projectTemplate::rename(structure, library, "Skeleton 2").wasOk() && projectPackage::exists(renamed), "D110: a template renames");
    require(session.defaultTemplate(&missing) == juce::File() && missing, "D110: a moved default is reported missing");
    require(session.setDefaultTemplate(renamed).wasOk() && session.defaultTemplate() == renamed, "D110: set again");
    require(presetLibrary::newCategory(library, "Pop").wasOk()
            && projectTemplate::move(renamed, library, "Pop").wasOk()
            && projectPackage::exists(projectTemplate::fileFor(library, "Pop", "Skeleton 2")), "D110: a template moves between categories");
    require(session.setDefaultTemplate({}).wasOk() && session.defaultTemplate(&missing) == juce::File() && !missing, "D110: the default clears");
    juce::File unused;
    require(session.stageTemplate(directory.getChildFile("Nothing.cleftemplate"), unused).failed(), "D110: a missing template cannot be staged");
}

inline void checkTemplateTools(const juce::File& directory)
{
    using namespace assistantChecks;
    ProjectSession session(directory.getChildFile("TemplateTools"));
    const auto library = directory.getChildFile("ToolTemplates");
    session.setTemplateLibraryRoot(library);
    session.setTrackLibraryRoot(directory.getChildFile("ToolTracks"));
    require(session.newComposition(false).wasOk(), "D110 tools: an empty composition");
    ToolLayer tools(session, nullptr);
    std::optional<ToolLayer::Question> asked;
    bool allow = true;
    tools.confirm = [&](const ToolLayer::Question& question, ToolLayer::Answer answer) { asked = question; answer(allow, {}); };

    // ---- Track presets ----
    const auto made = succeed(tools, "create_tracks", R"({"type":"midi","name":"Violins","count":1})");
    const auto track = made.data["tracks"][0]["id"].toString();
    require(succeed(tools, "list_track_presets").data["categories"].size() == 0, "D110 tools: no track presets yet");
    allow = false;
    require(!call(tools, "save_track_preset", R"({"track":")" + track + R"(","name":"Violins","category":"Strings"})").ok
            && asked && asked->path == presetLibrary::fileFor(session.trackLibraryRoot(), "Strings", "Violins", presetLibrary::trackExtension)
            && !presetLibrary::fileFor(session.trackLibraryRoot(), "Strings", "Violins", presetLibrary::trackExtension).exists(),
            "D110 tools: a refused save asks with the path and writes nothing");
    allow = true;
    require(succeed(tools, "save_track_preset", R"({"track":")" + track + R"(","name":"Violins","category":"Strings"})").data["saved"].toString() == "Violins",
            "D110 tools: save a track preset");
    require(!call(tools, "save_track_preset", R"({"track":")" + track + R"(","name":"Violins","category":"Strings"})").ok, "D110 tools: a clash fails by default");
    require(succeed(tools, "save_track_preset", R"({"track":")" + track + R"(","name":"Violins","category":"Strings","on_clash":"keep_both"})").data["saved"].toString() == "Violins 2",
            "D110 tools: keep both");
    const auto presets = succeed(tools, "list_track_presets").data;
    require(presets["categories"].size() == 1 && presets["categories"][0]["presets"].size() == 2
            && presets["categories"][0]["presets"][0]["kind"].toString() == "track", "D110 tools: the library lists the presets");
    const auto before = session.trackNames().size();
    const auto loaded = succeed(tools, "load_track_preset", R"({"category":"Strings","name":"Violins","before":")" + track + R"("})");
    require(loaded.data["tracks"].size() == 1 && session.trackNames().size() == before + 1 && loaded.undoName.isNotEmpty(), "D110 tools: load a track preset in one undo step");
    require(session.undo() && session.trackNames().size() == before, "D110 tools: one undo removes it");
    require(!call(tools, "load_track_preset", R"({"category":"Strings","name":"Missing"})").ok, "D110 tools: an unknown preset is refused");

    // ---- Templates ----
    require(succeed(tools, "list_project_templates").data["categories"].size() == 0 && succeed(tools, "list_project_templates").data["default"].isVoid(), "D110 tools: no templates yet");
    allow = false;
    require(!call(tools, "save_project_as_template", R"({"name":"Sketch","category":"Film"})").ok && asked
            && asked->path == projectTemplate::fileFor(library, "Film", "Sketch") && !asked->path.exists(), "D110 tools: a refused template save writes nothing");
    allow = true;
    require(succeed(tools, "save_project_as_template", R"({"name":"Sketch","category":"Film","include_parts":true})").data["saved"].toString() == "Sketch"
            && projectTemplate::includesParts(projectTemplate::fileFor(library, "Film", "Sketch")), "D110 tools: save the project as a template");
    require(!call(tools, "save_project_as_template", R"({"name":"Sketch","category":"Film"})").ok, "D110 tools: a template clash fails by default");
    const auto templates = succeed(tools, "list_project_templates").data;
    require(templates["categories"][0]["templates"][0]["name"].toString() == "Sketch" && static_cast<bool>(templates["categories"][0]["templates"][0]["includes_parts"]),
            "D110 tools: the library lists the template");
    require(succeed(tools, "set_default_template", R"({"category":"Film","name":"Sketch"})").ok
            && succeed(tools, "list_project_templates").data["default"]["name"].toString() == "Sketch", "D110 tools: set the default");
    require(!call(tools, "set_default_template", R"({"category":"Film","name":"Nope"})").ok && !call(tools, "set_default_template").ok, "D110 tools: an unknown or missing template is refused");
    allow = false;
    const auto untouched = session.trackNames().joinIntoString("|");
    require(!call(tools, "new_project_from_template", "{}").ok && asked && asked->destructive && session.trackNames().joinIntoString("|") == untouched,
            "D110 tools: a refused new project keeps the open one");
    allow = true;
    require(succeed(tools, "new_project_from_template", "{}").ok && session.file() == juce::File() && !session.isModified(), "D110 tools: no arguments use the default");
    require(succeed(tools, "new_project_from_template", R"({"category":"Film","name":"Sketch"})").ok, "D110 tools: a named template");
    require(succeed(tools, "new_project_from_template", R"({"empty":true})").ok && session.musicalTrackCount() == 0, "D110 tools: Empty");
    require(succeed(tools, "set_default_template", R"({"empty":true})").ok && succeed(tools, "list_project_templates").data["default"].isVoid(), "D110 tools: Empty as the default");
    require(!call(tools, "new_project_from_template", R"({"category":"Film","name":"Nope"})").ok, "D110 tools: an unknown template is refused");
}
}
