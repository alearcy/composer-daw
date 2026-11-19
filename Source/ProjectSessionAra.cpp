#include "ProjectSession.h"
#include "ProjectPackage.h"
#include "PluginQuarantine.h"
#include "AudioFades.h"

// D87 ARA 2: audio parts edited in an ARA plugin (Melodyne) through Tracktion's ARA host. A part is in ARA when
// its clip's stretch mode is `ara` and it names the plugin (araPluginDescription); the plugin's edits live in the
// Edit's ARA document, saved with the project. An ARA part never uses a stretch proxy (E02 finding).
// A part whose plugin is not scanned or is quarantined is *dormant*: it keeps its plugin description and the
// project keeps the ARA document, but the clip plays its original file through the normal stretcher; it wakes
// when the plugin is available again. Message thread only.
namespace composer
{
namespace te = tracktion;

namespace
{
const juce::Identifier dormantId("composerAraDormant");
// A part rendered through its plugin keeps the way back: the plugin (araPluginDescription), its edits (Tracktion's
// archive on the clip) and what the part played before the render. Edit with that plugin restores them.
const juce::Identifier renderedId("composerAraRendered"), renderedSourceId("composerAraSource"), renderedSpeedId("composerAraSpeed"),
                       renderedOffsetId("composerAraOffset"), renderedReversedId("composerAraReversed");
const juce::Identifier renderedIds[] { renderedId, renderedSourceId, renderedSpeedId, renderedOffsetId, renderedReversedId };
bool rendered(const te::WaveAudioClip& wave) { return wave.state.hasProperty(renderedId) && !wave.isUsingARA(); }
const juce::Identifier archiveIds[] { te::IDs::araArchive, te::IDs::araArchiveSourceID, te::IDs::araArchiveModID, te::IDs::araDocumentArchiveID };

bool stretched(const te::WaveAudioClip& wave) { return std::abs(ProjectSession::stretchRatioOf(wave) - 1.0) > 1.0e-6; }
// D73/D75: the copy a plain part played is bookkeeping of ProjectSessionQuantise.cpp; ARA reads the original.
const juce::Identifier warpPlayingId { "composerWarpPlaying" }, warpOriginalId { "composerWarpOriginal" };
void forgetCopy(te::WaveAudioClip& wave)
{
    wave.state.removeProperty(warpPlayingId, nullptr);
    wave.state.removeProperty(warpOriginalId, nullptr);
}
bool dormant(const te::WaveAudioClip& wave) { return wave.state.hasProperty(dormantId); }
bool inAra(const te::WaveAudioClip& wave) { return wave.isUsingARA() || dormant(wave); }
juce::String pluginId(te::WaveAudioClip& wave) { return wave.araPluginDescription.get().createIdentifierString(); }
// The stretch mode a part plays with outside ARA.
int plainMode() { return static_cast<int>(te::TimeStretcher::defaultMode); }

// Runs the message loop until `done`, for work that needs it (the plugin's analysis, the render thread's result).
bool pumpUntil(const std::function<bool()>& done, double timeoutSeconds)
{
    const auto start = juce::Time::getMillisecondCounterHiRes();
    while (!done())
    {
        if (juce::Time::getMillisecondCounterHiRes() - start > timeoutSeconds * 1000.0) return false;
        juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
    }
    return true;
}
}

ProjectSession::AraGraphRelease::AraGraphRelease(ProjectSession& owner) : session(owner)
{
    auto& transport = session.edit->getTransport();
    active = transport.getCurrentPlaybackContext() != nullptr;
    if (!active) return;
    session.stop();
    transport.freePlaybackContext();
}
ProjectSession::AraGraphRelease::~AraGraphRelease()
{
    if (!active) return;
    session.edit->getTransport().ensureContextAllocated();
    session.edit->restartPlayback();
}

std::vector<ProjectSession::AraPlugin> ProjectSession::araPlugins() const
{
    std::vector<AraPlugin> result;
    // VST3 only: Tracktion's ARA host binds no other format (an AU of the same plugin would be a second, dead row).
    for (const auto& description : engine->getPluginManager().getARACompatiblePlugDescriptions())
        if (const auto id = description.createIdentifierString(); description.pluginFormatName == "VST3" && !quarantine->contains(id))
            result.push_back({ id, description.name });
    return result;
}
bool ProjectSession::isAraPart(const juce::ValueTree& identity) const
{
    const auto* wave = findAudioPart(identity);
    return wave != nullptr && inAra(*wave);
}
bool ProjectSession::hasAraPart(const std::vector<juce::ValueTree>& identities) const
{
    return std::any_of(identities.begin(), identities.end(), [this](const auto& identity) { return isAraPart(identity); });
}
void ProjectSession::describeAra(AudioPartView& view, te::WaveAudioClip& wave) const
{
    if (rendered(wave)) { view.araRenderedFrom = wave.araPluginDescription.get().name; return; }
    if (!inAra(wave)) return;
    const auto description = wave.araPluginDescription.get();
    view.araPlugin = description.name.isNotEmpty() ? description.name : juce::String("ARA plugin");
    if (dormant(wave))
        view.araProblem = quarantine->contains(description.createIdentifierString()) ? "is quarantined" : "is not installed";
}

bool ProjectSession::canEditWithAra(const std::vector<juce::ValueTree>& identities, const juce::String& plugin) const
{
    if (!edit || isRecording()) return false;
    const auto plugins = araPlugins();
    if (std::none_of(plugins.begin(), plugins.end(), [&](const auto& p) { return p.id == plugin; })) return false;
    return std::any_of(identities.begin(), identities.end(), [&](const juce::ValueTree& identity)
    {
        auto* wave = findAudioPart(identity);
        return wave && !mediaMissing(wave->state[te::IDs::source].toString()) && !(wave->isUsingARA() && pluginId(*wave) == plugin);
    });
}
bool ProjectSession::araEditSwitchesPlugin(const std::vector<juce::ValueTree>& identities, const juce::String& plugin) const
{
    return std::any_of(identities.begin(), identities.end(), [&](const juce::ValueTree& identity)
    {
        auto* wave = findAudioPart(identity);
        return wave && inAra(*wave) && pluginId(*wave) != plugin;
    });
}

juce::Result ProjectSession::editWithAra(const std::vector<juce::ValueTree>& identities, const juce::String& plugin)
{
    if (const auto refused = refuseAudioTakes(identities); refused.failed()) return refused; // D76
    if (!canEditWithAra(identities, plugin)) return juce::Result::fail("Select an audio part to edit with an ARA plugin.");
    juce::PluginDescription description;
    for (const auto& candidate : engine->getPluginManager().getARACompatiblePlugDescriptions())
        if (candidate.pluginFormatName == "VST3" && candidate.createIdentifierString() == plugin) description = candidate;
    std::vector<te::WaveAudioClip*> waves;
    for (const auto& identity : identities)
        if (auto* wave = findAudioPart(identity); wave && !mediaMissing(originalReferenceOf(*wave))
                                                  && !(wave->isUsingARA() && pluginId(*wave) == plugin))
            waves.push_back(wave);
    const AraGraphRelease release(*this); // a part switching plugin loses its first proxy here
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Edit with " + description.name);
    for (auto* wave : waves)
    {
        // A part of another plugin leaves it first; its edits there stay in the part's state for undo.
        if (inAra(*wave)) leaveAra(*wave, false);
        if (rendered(*wave) && pluginId(*wave) == plugin)
        {
            // Back from a render: the original file and what the part played of it, through whatever was done
            // to the rendered part since (trim, slip, stretch); the plugin's edits come back from the archive.
            if (wave->getIsReversed())
            {
                history.undoCurrentTransactionOnly();
                reconcileAra();
                return juce::Result::fail("Reverse " + wave->getName() + " back before returning to " + description.name + ".");
            }
            const auto reference = wave->state[renderedSourceId].toString();
            if (mediaMissing(reference))
            {
                history.undoCurrentTransactionOnly();
                reconcileAra();
                return juce::Result::fail("The original file of " + wave->getName() + " is missing; relink it first.");
            }
            const double since = stretchRatioOf(*wave); // the stretch applied after the render
            const double speed = static_cast<double>(wave->state[renderedSpeedId]) / since;
            const auto position = wave->getPosition();
            const auto offset = te::TimeDuration::fromSeconds(static_cast<double>(wave->state[renderedOffsetId]) * since) + position.getOffset();
            const bool wasReversed = wave->state[renderedReversedId];
            wave->state.setProperty(te::IDs::source, reference, &history);
            forgetCopy(*wave);
            wave->sourceMediaChanged();
            wave->setIsReversed(wasReversed);
            setStretchRatio(*wave, 1.0 / speed, &history);
            wave->setPosition({ position.time, offset });
        }
        else
        {
            // Edits discarded by an earlier Remove ARA (or made in another plugin) never come back on entering.
            for (const auto& id : archiveIds) wave->state.removeProperty(id, &history);
            // D75: a plain part playing a prepared copy enters with its original file; its stretch moves to
            // Tracktion's speed for the plugin, its warp markers wait unplayed until it leaves ARA.
            if (const auto original = originalReferenceOf(*wave); original != wave->state[te::IDs::source].toString())
            {
                const auto position = wave->getPosition();
                wave->state.setProperty(te::IDs::source, original, &history);
                wave->sourceMediaChanged();
                wave->setPosition(position);
            }
            forgetCopy(*wave);
        }
        for (const auto& id : renderedIds) wave->state.removeProperty(id, &history);
        wave->setUsesProxy(false); // before the mode: an ARA clip with proxies on queues a stretch job that cannot run
        wave->araPluginDescription = description;
        wave->setTimeStretchMode(te::TimeStretcher::ara);
        applyStretchSpeed(*wave, &history); // D75: the plugin stretches at Tracktion's speed, set before it opens
        if (!wave->setupARA(true))
        {
            history.undoCurrentTransactionOnly();
            quarantine->settle();
            reconcileAra();
            return juce::Result::fail(description.name + " could not open " + wave->getName() + ".");
        }
    }
    quarantine->settle(); // D88: the load guard's marker goes once the instances exist
    modified = true;
    return juce::Result::ok();
}

void ProjectSession::leaveAra(te::WaveAudioClip& wave, bool keepPlugin)
{
    auto* history = &edit->getUndoManager();
    wave.tearDownARA(); // keeps the plugin's edits in the part's state, so undo (or a return from a render) brings them back
    wave.state.removeProperty(dormantId, history);
    wave.setTimeStretchMode(static_cast<te::TimeStretcher::Mode>(plainMode()));
    if (!keepPlugin) wave.araPluginDescription.resetToDefault();
    wave.setUsesProxy(true);
    applyStretchSpeed(wave, history); // D75: a plain part plays its prepared copy at speed 1
}

bool ProjectSession::canRemoveAra(const std::vector<juce::ValueTree>& identities) const
{
    if (!edit || isRecording()) return false;
    return std::any_of(identities.begin(), identities.end(), [this](const juce::ValueTree& identity)
    {
        const auto* wave = findAudioPart(identity);
        return wave && (inAra(*wave) || rendered(*wave));
    });
}
juce::Result ProjectSession::removeAra(const std::vector<juce::ValueTree>& identities)
{
    if (!canRemoveAra(identities)) return juce::Result::fail("No selected part is in ARA.");
    const AraGraphRelease release(*this);
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Remove ARA");
    for (const auto& identity : identities)
    {
        auto* wave = findAudioPart(identity);
        if (!wave) continue;
        if (rendered(*wave))
        {
            // A rendered part stays on its rendered file; only the way back to the plugin's edits goes.
            for (const auto& id : renderedIds) wave->state.removeProperty(id, &history);
            for (const auto& id : archiveIds) wave->state.removeProperty(id, &history);
            wave->araPluginDescription.resetToDefault();
        }
        else if (inAra(*wave))
        {
            leaveAra(*wave, false);
            prepareStretched(*wave);
        }
    }
    modified = true;
    return juce::Result::ok();
}

bool ProjectSession::canRenderAra(const std::vector<juce::ValueTree>& identities) const
{
    if (!edit || isRecording()) return false;
    return std::any_of(identities.begin(), identities.end(), [this](const juce::ValueTree& identity)
    {
        const auto* wave = findAudioPart(identity);
        return wave && wave->isUsingARA() && !mediaMissing(wave->state[te::IDs::source].toString());
    });
}

// The plugin's output for the part alone, with no gain, fade, track or master stage: the part is copied with
// its ARA edits into a scratch Edit and rendered there, so nothing in the project changes while it renders.
juce::Result ProjectSession::renderAraPart(te::WaveAudioClip& wave, const juce::File& target)
{
    if (!setUpAra(wave)) return juce::Result::fail(wave.araPluginDescription.get().name + " is not available.");
    const auto info = te::AudioFile(*engine, projectPackage::resolve(mediaRoot(), wave.state[te::IDs::source].toString())).getInfo();
    if (info.sampleRate <= 0 || info.numChannels <= 0) return juce::Result::fail("Could not read the part's audio file.");
    auto state = araCopyState(wave);
    const auto length = wave.getPosition().getLength();
    state.setProperty(te::IDs::start, 0.0, nullptr);
    state.setProperty(te::IDs::gain, 0.0, nullptr);
    state.setProperty(te::IDs::mute, false, nullptr);
    state.setProperty(te::IDs::fadeIn, 0.0, nullptr);
    state.setProperty(te::IDs::fadeOut, 0.0, nullptr);
    state.setProperty(te::IDs::autoCrossfade, false, nullptr);

    auto scratch = te::Edit::createSingleTrackEdit(*engine, te::Edit::forRendering);
    scratch->filePathResolver = [root = mediaRoot()](const juce::String& stored) { return projectPackage::resolve(root, stored); };
    auto tracks = te::getAudioTracks(*scratch);
    auto* copy = tracks.isEmpty() ? nullptr : dynamic_cast<te::WaveAudioClip*>(te::insertClipWithState(*tracks[0], state));
    if (copy == nullptr || !copy->setupARA(true))
    {
        quarantine->settle();
        return juce::Result::fail("Could not prepare " + wave.getName() + " for rendering.");
    }
    quarantine->settle();
    te::Renderer::Parameters parameters(*scratch);
    parameters.destFile = target;
    parameters.time = { te::TimePosition(), te::TimePosition() + length };
    parameters.audioFormat = engine->getAudioFileFormatManager().getWavFormat();
    parameters.sampleRateForAudio = info.sampleRate;
    parameters.bitDepth = 32; // float: a note raised in the plugin may pass full scale
    parameters.mustRenderInMono = info.numChannels == 1;
    parameters.usePlugins = false;
    parameters.useMasterPlugins = false;
    // The anti-click fades belong to the part, which keeps them; the rendered file has none.
    const auto antiClick = audioFades::antiClick.exchange(false);
    bool finished = false, succeeded = false;
    juce::String error;
    auto render = te::EditRenderer::render(std::move(parameters), [&](auto result)
    {
        succeeded = result.has_value();
        if (!succeeded) error = juce::String(result.error());
        finished = true;
    });
    const bool inTime = pumpUntil([&] { return finished; }, 600.0);
    render.reset();
    scratch.reset();
    if (antiClick) { audioFades::antiClick.store(true); edit->restartPlayback(); }
    if (!inTime || !succeeded || !target.existsAsFile())
    {
        target.deleteFile();
        return juce::Result::fail("Could not render " + wave.getName() + (error.isNotEmpty() ? ": " + error : juce::String(".")));
    }
    return juce::Result::ok();
}

juce::Result ProjectSession::renderAra(const std::vector<juce::ValueTree>& identities)
{
    if (!canRenderAra(identities)) return juce::Result::fail("No selected part can be rendered through its ARA plugin.");
    stop();
    const auto folder = mediaRoot().getChildFile(projectPackage::audioFolder);
    if (!folder.createDirectory()) return juce::Result::fail("Could not create the project's Audio folder.");
    struct Done { te::WaveAudioClip::Ptr wave; juce::String reference; };
    std::vector<Done> done;
    juce::StringArray taken;
    for (const auto& identity : identities)
    {
        auto* wave = findAudioPart(identity);
        if (!wave || !wave->isUsingARA() || mediaMissing(wave->state[te::IDs::source].toString())) continue;
        const auto legal = juce::File::createLegalFileName(wave->getName());
        const auto stem = legal.containsChar('.') ? legal.upToLastOccurrenceOf(".", false, false) : legal;
        const auto name = audioMedia::uniqueName(folder, (stem.isNotEmpty() ? stem : juce::String("Part")) + " ARA.wav", taken);
        taken.add(name);
        if (auto result = renderAraPart(*wave, folder.getChildFile(name)); result.failed())
        {
            for (const auto& entry : done) projectPackage::resolve(mediaRoot(), entry.reference).deleteFile();
            return result;
        }
        done.push_back({ wave, projectPackage::reference(name) });
    }
    mediaPresence.clear();
    const AraGraphRelease release(*this);
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(done.size() > 1 ? "Render ARA parts to audio" : "Render ARA to audio");
    for (const auto& [wave, reference] : done)
    {
        // The file holds exactly what the part played: stretch and reverse are in it, the part starts at its start.
        const auto position = wave->getPosition();
        // The way back (Edit with the plugin again): what the part played, kept beside the plugin and its edits.
        wave->state.setProperty(renderedSourceId, wave->state[te::IDs::source], &history);
        wave->state.setProperty(renderedSpeedId, wave->getSpeedRatio(), &history);
        wave->state.setProperty(renderedOffsetId, position.getOffset().inSeconds(), &history);
        wave->state.setProperty(renderedReversedId, wave->getIsReversed(), &history);
        wave->state.setProperty(renderedId, true, &history);
        leaveAra(*wave, true);
        wave->setIsReversed(false);
        setStretchRatio(*wave, 1.0, &history);
        wave->state.setProperty(te::IDs::source, reference, &history);
        wave->sourceMediaChanged();
        wave->setPosition({ position.time, te::TimeDuration() });
    }
    modified = true;
    return juce::Result::ok();
}

te::ExternalPlugin* ProjectSession::araEditorPlugin(const juce::ValueTree& identity)
{
    auto* wave = findAudioPart(identity);
    if (!wave || !wave->isUsingARA()) return nullptr;
    auto proxy = wave->getARAProxy();
    if (proxy == nullptr || !proxy->isValid())
    {
        if (!setUpAra(*wave)) return nullptr;
        proxy = wave->getARAProxy();
    }
    return proxy != nullptr ? proxy->getPlugin() : nullptr;
}
juce::String ProjectSession::araPluginIdentifier(const juce::ValueTree& identity) const
{
    auto* wave = findAudioPart(identity);
    return wave != nullptr && inAra(*wave) ? pluginId(*wave) : juce::String();
}
void ProjectSession::showAraSelection(const juce::ValueTree& identity)
{
    if (auto* wave = findAudioPart(identity))
        if (auto proxy = wave->getARAProxy(); proxy != nullptr && proxy->isValid())
            proxy->notifyViewSelection();
}

// Sets the part's ARA proxy up outside any undo step. Tracktion writes the new plugin instance's own state
// through the Edit's undo manager; left there, those writes would be an empty undo step and would end the redo
// history. They are taken back at once, which also gives the redo history back.
bool ProjectSession::setUpAra(te::WaveAudioClip& wave)
{
    auto& history = edit->getUndoManager();
    history.beginNewTransaction();
    const bool ready = wave.setupARA(true);
    history.undoCurrentTransactionOnly();
    quarantine->settle(); // D88: the load guard's marker goes once the instance exists
    return ready;
}
juce::ValueTree ProjectSession::araCopyState(te::WaveAudioClip& wave)
{
    // The copy carries the plugin's edits as an archive Tracktion restores when the copy sets up ARA. The part
    // itself must not keep it: a stale archive would replace newer edits the next time the part sets up ARA.
    if (wave.isUsingARA()) wave.captureARAStateToValueTree();
    auto state = wave.state.createCopy();
    if (wave.isUsingARA()) for (const auto& id : archiveIds) wave.state.removeProperty(id, nullptr);
    return state;
}
bool ProjectSession::captureAraEdits()
{
    // Undo and redo drop a part's ARA proxy without asking the plugin for its edits; the part keeps them here.
    bool any = false;
    for (auto* track : channelTracks(*edit))
        for (auto* item : track->getClips())
            if (auto* wave = dynamic_cast<te::WaveAudioClip*>(item); wave != nullptr && wave->isUsingARA())
            {
                wave->captureARAStateToValueTree();
                any = true;
            }
    return any;
}

void ProjectSession::reconcileAra()
{
    if (!edit) return;
    juce::StringArray available;
    for (const auto& plugin : araPlugins()) available.add(plugin.id);
    std::optional<AraGraphRelease> release; // only when a live part has to sleep
    // The plugin is gone: the part plays its original file; its description, its edits and the ARA document stay.
    const auto sleep = [this, &release](te::WaveAudioClip& wave)
    {
        if (wave.getARAProxy() != nullptr && !release) release.emplace(*this);
        wave.tearDownARA();
        wave.state.setProperty(dormantId, true, nullptr);
        wave.state.setProperty(te::IDs::elastiqueMode, plainMode(), nullptr);
        wave.state.setProperty(te::IDs::proxyAllowed, true, nullptr);
        if (stretched(wave)) prepareStretch(wave);
    };
    for (auto* track : channelTracks(*edit))
        for (auto* item : track->getClips())
        {
            auto* wave = dynamic_cast<te::WaveAudioClip*>(item);
            if (wave == nullptr) continue;
            const bool named = wave->state.hasProperty(te::IDs::araPluginDescription);
            const bool usable = named && available.contains(pluginId(*wave));
            const bool online = !mediaMissing(wave->state[te::IDs::source].toString());
            if (wave->isUsingARA())
            {
                // D75: an undo can bring a part back into ARA while it still plays the copy prepared outside it (the
                // copy is not history): the plugin reads the original file.
                if (const auto original = originalReferenceOf(*wave); original != wave->state[te::IDs::source].toString())
                {
                    const auto position = wave->getPosition();
                    wave->state.setProperty(te::IDs::source, original, nullptr);
                    wave->sourceMediaChanged();
                    wave->setPosition(position);
                }
                forgetCopy(*wave);
                if (wave->state.getProperty(te::IDs::proxyAllowed, true)) wave->state.setProperty(te::IDs::proxyAllowed, false, nullptr);
                if (usable && !online) continue; // ARA resumes with the file (D05 shows the missing state)
                bool live = usable;
                if (usable && (wave->getARAProxy() == nullptr || !wave->getARAProxy()->isValid())) live = setUpAra(*wave);
                if (!live) sleep(*wave);
                // An archive captured for undo and not consumed must not outlive this pass.
                else for (const auto& id : archiveIds) wave->state.removeProperty(id, nullptr);
            }
            else if (dormant(*wave))
            {
                if (!named) { wave->state.removeProperty(dormantId, nullptr); continue; }
                if (!usable || !online) continue;
                wave->state.removeProperty(dormantId, nullptr);
                wave->state.setProperty(te::IDs::proxyAllowed, false, nullptr);
                wave->state.setProperty(te::IDs::elastiqueMode, static_cast<int>(te::TimeStretcher::ara), nullptr);
                if (!setUpAra(*wave)) sleep(*wave);
            }
        }
}
}
