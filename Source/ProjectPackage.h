#pragma once
#include <juce_core/juce_core.h>
#include <functional>

// D05: a Clef project is a package, a folder that Finder shows as one file:
//   Name.clefproject/Project.xml   the Tracktion Edit
//   Name.clefproject/Audio/        imported media, referenced as "Audio/<file>"
//   Name.clefproject/Frozen/       frozen tracks' files (D81), referenced as "Frozen/<file>"
// Older .composer documents can be packages or flat XML files. Saving a flat file in place
// upgrades it to a package and keeps the flat file alongside it with the -legacy suffix.
namespace composer::projectPackage
{
// Plain literals: a juce::String at namespace scope would be built before JUCE is initialised.
inline constexpr const char* extension = ".clefproject";
inline constexpr const char* legacyExtension = ".composer";
inline constexpr const char* openWildcard = "*.clefproject;*.composer";
inline constexpr const char* saveWildcard = "*.clefproject";
inline constexpr const char* documentName = "Project.xml";
inline constexpr const char* audioFolder = "Audio";
inline constexpr const char* frozenFolder = "Frozen"; // D81: frozen tracks' files, referenced as "Frozen/<file>"
inline constexpr const char* legacySuffix = "-legacy";

inline bool hasProjectExtension(const juce::File& document)
{
    return document.hasFileExtension(extension) || document.hasFileExtension(legacyExtension);
}

inline juce::File saveAsPath(const juce::File& document)
{
    if (document.hasFileExtension(extension)) return document;
    if (document.hasFileExtension(legacyExtension)) return document.withFileExtension(extension);
    return document.getSiblingFile(document.getFileName() + extension);
}

inline bool isPackage(const juce::File& document) { return document.isDirectory(); }
// The XML file that holds the Edit: inside a package, or the legacy flat file itself.
inline juce::File editFile(const juce::File& document)
{
    return isPackage(document) ? document.getChildFile(documentName) : document;
}
inline bool exists(const juce::File& document) { return editFile(document).existsAsFile(); }

// A media reference as the document stores it: "Audio/<name>", resolved against the media root.
inline juce::String reference(const juce::String& fileName) { return juce::String(audioFolder) + "/" + fileName; }
inline juce::File resolve(const juce::File& mediaRoot, const juce::String& stored)
{
    if (stored.isEmpty()) return {};
    if (juce::File::isAbsolutePath(stored)) return juce::File(stored);
    return mediaRoot == juce::File() ? juce::File() : mediaRoot.getChildFile(stored);
}

// The first free "Name.composer-legacy", "Name 2.composer-legacy", … beside a flat document.
inline juce::File legacyBackup(const juce::File& flat)
{
    const auto parent = flat.getParentDirectory();
    const auto stem = flat.getFileNameWithoutExtension(), extension = flat.getFileExtension() + legacySuffix;
    for (int n = 1;; ++n)
    {
        auto candidate = parent.getChildFile((n == 1 ? stem : stem + " " + juce::String(n)) + extension);
        if (!candidate.exists()) return candidate;
    }
}

// Saves `writeEdit(Project.xml)` into the package at `target`. `currentRoot` is the folder whose Audio/
// the open document uses now (its package, or the untitled media folder); every file in it is carried
// into a new target, so undo and redo keep finding media after Save As. All or nothing:
// - target is the current package: Project.xml is replaced atomically, nothing else changes;
// - otherwise a new package is built; an existing flat file there is renamed to its -legacy backup and an
//   existing package is set aside, then moved to the trash only once the new package is complete. Any
//   failure removes what this save created and puts the set-aside document back.
inline juce::Result save(const juce::File& target, const juce::File& currentRoot,
                         const std::function<bool(const juce::File&)>& writeEdit)
{
    const auto failed = juce::Result::fail("Save failed. The previous document is still available.");
    const auto writeAtomically = [&](const juce::File& xml)
    {
        juce::TemporaryFile temporary(xml);
        return writeEdit(temporary.getFile()) && temporary.overwriteTargetFileWithTemporary();
    };
    if (isPackage(target) && target == currentRoot)
    {
        if (!target.getChildFile(audioFolder).createDirectory()) return failed;
        return writeAtomically(target.getChildFile(documentName)) ? juce::Result::ok() : failed;
    }
    // Never create the folders around the document: only the package itself.
    if (!target.getParentDirectory().isDirectory()) return failed;
    juce::File aside;
    bool asideIsBackup = false;
    if (target.existsAsFile())
    {
        aside = legacyBackup(target);
        asideIsBackup = true;
    }
    else if (target.isDirectory())
    {
        aside = target.getSiblingFile(target.getFileName() + ".replacing-" + juce::String::toHexString(juce::Random::getSystemRandom().nextInt64()));
    }
    if (aside != juce::File() && !target.moveFileTo(aside)) return failed;
    const auto rollBack = [&]
    {
        if (target.exists()) target.deleteRecursively();
        if (aside != juce::File()) aside.moveFileTo(target);
        return failed;
    };
    const auto audio = target.getChildFile(audioFolder);
    if (!target.createDirectory() || !audio.createDirectory()) return rollBack();
    const auto sourceAudio = currentRoot.getChildFile(audioFolder);
    if (currentRoot != juce::File() && sourceAudio.isDirectory())
        for (const auto& entry : juce::RangedDirectoryIterator(sourceAudio, false, "*", juce::File::findFiles))
            if (!entry.getFile().copyFileTo(audio.getChildFile(entry.getFile().getFileName()))) return rollBack();
    // D81: frozen tracks' files travel with the document.
    if (const auto sourceFrozen = currentRoot.getChildFile(frozenFolder); currentRoot != juce::File() && sourceFrozen.isDirectory())
    {
        const auto frozen = target.getChildFile(frozenFolder);
        if (!frozen.createDirectory()) return rollBack();
        for (const auto& entry : juce::RangedDirectoryIterator(sourceFrozen, false, "*", juce::File::findFiles))
            if (!entry.getFile().copyFileTo(frozen.getChildFile(entry.getFile().getFileName()))) return rollBack();
    }
    if (!writeAtomically(target.getChildFile(documentName))) return rollBack();
    if (aside != juce::File() && !asideIsBackup && !aside.moveToTrash()) aside.deleteRecursively();
    return juce::Result::ok();
}
}
