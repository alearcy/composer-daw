#pragma once
#include "PresetLibrary.h"
#include "ProjectPackage.h"

// D110: the project template library on disk. A category is a folder of the library root and a template one
// `.cleftemplate` package in it, laid out like a `.clefproject` (Project.xml, Audio/, Frozen/) plus a small
// Template.xml that says whether the template keeps its parts, so a listing never reads the document.
// Names, categories, Trash and moves follow the preset libraries (presetLibrary).
namespace composer::projectTemplate
{
inline const juce::String extension { ".cleftemplate" };
inline constexpr const char* infoName = "Template.xml";

struct Entry
{
    juce::File file;
    juce::String name, category;
    bool parts = false; // the template keeps MIDI and audio parts
};

inline bool isTemplate(const juce::File& file) { return file.hasFileExtension(extension); }

inline juce::File fileFor(const juce::File& root, const juce::String& category, const juce::String& name)
{
    return presetLibrary::fileFor(root, category, name, extension);
}
inline juce::String freeName(const juce::File& root, const juce::String& category, const juce::String& name)
{
    return presetLibrary::freeName(root, category, name, extension);
}

inline bool includesParts(const juce::File& package)
{
    if (const auto xml = juce::XmlDocument::parse(package.getChildFile(infoName))) return xml->getBoolAttribute("parts");
    return false;
}
inline juce::Result writeInfo(const juce::File& package, bool parts)
{
    juce::XmlElement info("CLEFTEMPLATE");
    info.setAttribute("parts", parts);
    return info.writeTo(package.getChildFile(infoName)) ? juce::Result::ok() : juce::Result::fail("The template could not be written.");
}

inline std::vector<Entry> templates(const juce::File& root, const juce::String& category)
{
    std::vector<Entry> result;
    auto found = root.getChildFile(presetLibrary::legal(category)).findChildFiles(juce::File::findDirectories, false, "*" + extension);
    found.sort();
    for (const auto& package : found)
        if (projectPackage::exists(package))
            result.push_back({ package, presetLibrary::shown(package.getFileNameWithoutExtension()), category, includesParts(package) });
    return result;
}

// A template named by its category and name; an invalid File when it is not in the library.
inline juce::File find(const juce::File& root, const juce::String& category, const juce::String& name)
{
    const auto package = fileFor(root, category, name);
    return projectPackage::exists(package) ? package : juce::File();
}

// The package a template path names, as "category" and "name" (the library keeps no index).
inline std::pair<juce::String, juce::String> identify(const juce::File& package)
{
    return { presetLibrary::shown(package.getParentDirectory().getFileName()), presetLibrary::shown(package.getFileNameWithoutExtension()) };
}

inline juce::Result rename(const juce::File& package, const juce::File& root, const juce::String& name)
{
    const auto category = identify(package).first;
    if (presetLibrary::legal(name).isEmpty()) return juce::Result::fail("A template needs a name.");
    const auto target = fileFor(root, category, name);
    if (target == package) return juce::Result::ok();
    if (target.exists()) return juce::Result::fail(name.trim() + " already exists in " + category + ".");
    return package.moveFileTo(target) ? juce::Result::ok() : juce::Result::fail("The template could not be renamed.");
}

inline juce::Result move(const juce::File& package, const juce::File& root, const juce::String& category)
{
    const auto name = identify(package).second;
    const auto target = fileFor(root, category, name);
    if (target == package) return juce::Result::ok();
    if (target.exists()) return juce::Result::fail(name + " already exists in " + category + ".");
    if (!target.getParentDirectory().createDirectory().wasOk() || !package.moveFileTo(target))
        return juce::Result::fail("The template could not be moved.");
    return juce::Result::ok();
}
}
