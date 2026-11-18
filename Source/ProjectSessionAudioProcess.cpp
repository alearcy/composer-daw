#include "ProjectSession.h"
#include "ProjectPackage.h"

// D72 reverse, part gain, normalise and strip silence on audio parts. All of it is non-destructive and uses
// Tracktion's own clip state: `isReversed` (Tracktion renders a reversed copy of the file into the edit's temporary
// folder, off the audio thread) and the clip level's gain. Copy, paste, split and save carry both, so there is no
// schema change. The measurements run in audioAnalysis::Job; everything here is on the message thread and each edit
// is one undo step.
namespace composer
{
namespace te = tracktion;

namespace
{
constexpr double epsilon = 1.0e-6;
}

juce::PropertiesFile& ProjectSession::applicationSettings() const { return engine->getPropertyStorage().getPropertiesFile(); }

bool ProjectSession::canProcessAudioParts(const std::vector<juce::ValueTree>& identities) const
{
    if (!edit || isRecording()) return false;
    return std::any_of(identities.begin(), identities.end(), [this](const juce::ValueTree& identity)
    {
        const auto* wave = findAudioPart(identity);
        return wave && !mediaMissing(wave->state[te::IDs::source].toString());
    });
}

juce::Result ProjectSession::reverseAudioParts(const std::vector<juce::ValueTree>& identities)
{
    if (const auto refused = refuseAudioTakes(identities); refused.failed()) return refused; // D76
    if (!canProcessAudioParts(identities)) return juce::Result::fail("Select an audio part to reverse.");
    std::vector<te::WaveAudioClip*> waves;
    for (const auto& identity : identities)
        if (auto* wave = findAudioPart(identity); wave && !mediaMissing(wave->state[te::IDs::source].toString()))
            waves.push_back(wave);
    // D87: the plugin reads the file forwards; the part is rendered first (the command asks).
    if (hasAraPart(identities)) return juce::Result::fail("Render the part's ARA edits to audio before reversing it.");
    edit->getUndoManager().beginNewTransaction(waves.size() > 1 ? "Reverse audio parts" : "Reverse audio part");
    for (auto* wave : waves)
    {
        // The reversed file is the original backwards, so the region the part shows starts as far from the file's
        // end as it ended from its start. All in the part's (stretched) time.
        const auto position = wave->getPosition();
        const auto whole = playedLength(*wave).inSeconds();
        const auto offset = std::max(0.0, whole - position.getOffset().inSeconds() - position.getLength().inSeconds());
        wave->setIsReversed(!wave->getIsReversed());
        wave->setPosition({ position.time, te::TimeDuration::fromSeconds(offset) });
    }
    modified = true;
    return juce::Result::ok();
}

std::vector<std::pair<juce::ValueTree, audioAnalysis::Region>> ProjectSession::audioAnalysisRegions(const std::vector<juce::ValueTree>& identities) const
{
    std::vector<std::pair<juce::ValueTree, audioAnalysis::Region>> result;
    if (!edit) return result;
    for (const auto& part : parts())
    {
        if (std::find(identities.begin(), identities.end(), part.identity) == identities.end()) continue;
        auto* wave = findAudioPart(part.identity);
        if (!wave) continue;
        // D75: a stretched part without markers plays its original file uniformly stretched: measured there. An ARA
        // part stretches at Tracktion's speed; a warped part is measured in the copy it plays (stretch included).
        const auto warped = isWarped(part.identity) && !wave->isUsingARA();
        const auto reference = warped ? wave->state[te::IDs::source].toString() : originalReferenceOf(*wave);
        if (mediaMissing(reference)) continue;
        audioAnalysis::Region region;
        region.file = projectPackage::resolve(mediaRoot(), reference);
        region.stretch = warped ? 1.0 : stretchRatioOf(*wave);
        region.reversed = wave->getIsReversed();
        const auto position = wave->getPosition();
        const auto source = te::AudioFile(*engine, region.file).getLength(); // the measured file, reversed or not
        auto from = position.getOffset().inSeconds() / region.stretch;
        auto to = (position.getOffset() + position.getLength()).inSeconds() / region.stretch;
        if (region.reversed) std::tie(from, to) = std::pair { source - to, source - from };
        region.fileFrom = juce::jlimit(0.0, source, from);
        region.fileTo = juce::jlimit(region.fileFrom, source, to);
        result.emplace_back(part.identity, region);
    }
    return result;
}

juce::Result ProjectSession::setAudioPartGains(const std::vector<std::pair<juce::ValueTree, double>>& gains)
{
    {
        std::vector<juce::ValueTree> parts;
        for (const auto& [part, gain] : gains) parts.push_back(part);
        if (const auto refused = refuseAudioTakes(parts); refused.failed()) return refused; // D76
    }
    if (!edit || isRecording()) return juce::Result::fail("Audio parts cannot be normalised while recording.");
    std::vector<std::pair<te::WaveAudioClip*, float>> changes;
    for (const auto& [identity, db] : gains)
    {
        auto* wave = findAudioPart(identity);
        if (!wave || mediaMissing(wave->state[te::IDs::source].toString()) || !std::isfinite(db)) continue;
        const auto value = static_cast<float>(juce::jlimit(audioAnalysis::minimumGain, audioAnalysis::maximumGain, db));
        if (std::abs(wave->getGainDB() - value) > 1.0e-4f) changes.emplace_back(wave, value);
    }
    if (changes.empty()) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction(gains.size() > 1 ? "Normalise audio parts" : "Normalise audio part");
    for (const auto& [wave, value] : changes) wave->setGainDB(value);
    modified = true;
    return juce::Result::ok();
}

bool ProjectSession::canResetAudioPartGain(const std::vector<juce::ValueTree>& identities) const
{
    if (!edit || isRecording()) return false;
    return std::any_of(identities.begin(), identities.end(), [this](const juce::ValueTree& identity)
    {
        const auto* wave = findAudioPart(identity);
        return wave && std::abs(wave->getGainDB()) > 1.0e-4f && !mediaMissing(wave->state[te::IDs::source].toString());
    });
}

juce::Result ProjectSession::resetAudioPartGain(const std::vector<juce::ValueTree>& identities)
{
    if (const auto refused = refuseAudioTakes(identities); refused.failed()) return refused; // D76
    if (!canResetAudioPartGain(identities)) return juce::Result::fail("No selected audio part has a gain.");
    edit->getUndoManager().beginNewTransaction("Reset part gain");
    for (const auto& identity : identities)
        if (auto* wave = findAudioPart(identity); wave && !mediaMissing(wave->state[te::IDs::source].toString()))
            wave->setGainDB(0.0f);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::stripSilence(const std::vector<StripPlan>& plans, double fadeIn, double fadeOut)
{
    {
        std::vector<juce::ValueTree> parts;
        for (const auto& plan : plans) parts.push_back(plan.part);
        if (const auto refused = refuseAudioTakes(parts); refused.failed()) return refused; // D76
    }
    if (!edit || isRecording()) return juce::Result::fail("Silence cannot be stripped while recording.");
    if (!std::isfinite(fadeIn) || !std::isfinite(fadeOut)) return juce::Result::fail("Invalid fade length.");
    fadeIn = std::max(0.0, fadeIn);
    fadeOut = std::max(0.0, fadeOut);
    for (const auto& plan : plans) // D87: measured on the original file, so the part is rendered first (the command asks)
        if (isAraPart(plan.part)) return juce::Result::fail("Render the part's ARA edits to audio before stripping silence.");
    struct Work { te::WaveAudioClip* wave; std::vector<juce::Range<double>> kept; };
    std::vector<Work> work;
    std::vector<juce::ValueTree> selection;
    for (const auto& plan : plans)
    {
        auto* wave = findAudioPart(plan.part);
        if (!wave || mediaMissing(wave->state[te::IDs::source].toString())) continue;
        const auto length = wave->getPosition().getLength().inSeconds();
        if (audioAnalysis::keepsWhole(plan.kept, length)) { selection.push_back(plan.part); continue; }
        work.push_back({ wave, plan.kept });
    }
    if (work.empty()) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction("Strip silence");
    for (auto& job : work)
    {
        auto* wave = job.wave;
        if (job.kept.empty()) { wave->removeFromParent(); continue; }
        auto* track = wave->getClipTrack();
        const auto position = wave->getPosition();
        const auto start = position.getStart().inSeconds(), length = position.getLength().inSeconds();
        const auto ownIn = wave->getFadeIn().inSeconds(), ownOut = wave->getFadeOut().inSeconds();
        std::vector<double> cuts;
        for (const auto& piece : job.kept)
            for (const auto t : { piece.getStart(), piece.getEnd() })
                if (t > epsilon && t < length - epsilon) cuts.push_back(t);
        std::sort(cuts.begin(), cuts.end());
        cuts.erase(std::unique(cuts.begin(), cuts.end(), [](double a, double b) { return std::abs(a - b) < epsilon; }), cuts.end());
        // Split at every piece edge from left to right; each split leaves the remainder on the right.
        struct Segment { te::Clip* clip; double from, to; };
        std::vector<Segment> segments;
        te::Clip* rest = wave;
        double from = 0;
        for (const auto cut : cuts)
        {
            auto* right = track->splitClip(*rest, te::TimePosition::fromSeconds(start + cut));
            if (!right) return juce::Result::fail("Could not split the part.");
            segments.push_back({ rest, from, cut });
            rest = right;
            from = cut;
        }
        segments.push_back({ rest, from, length });
        for (const auto& segment : segments)
        {
            const auto middle = (segment.from + segment.to) / 2;
            const bool keep = std::any_of(job.kept.begin(), job.kept.end(), [middle](const auto& r) { return r.contains(middle); });
            if (!keep) { segment.clip->removeFromParent(); continue; }
            auto* audio = dynamic_cast<te::AudioClipBase*>(segment.clip);
            if (!audio) continue;
            // The part's own fades stay at its own edges; every new edge gets the call-out's fades.
            writeAudioFades(*audio, segment.from <= epsilon ? ownIn : fadeIn, segment.to >= length - epsilon ? ownOut : fadeOut);
            selection.push_back(audio->state);
        }
    }
    reconcileCrossfades(); // D70: an outer crossfade with an unchanged overlap stays
    if (!selectParts(selection, {})) restoreSelection();
    modified = true;
    return juce::Result::ok();
}
}
