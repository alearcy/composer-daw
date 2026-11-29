#pragma once
#include "ControllerCurve.h"
#include "MasterMonoPlugin.h"
#include "Grid.h"
#include "MeterMap.h"
#include "MarkerMap.h"
#include "ChordMap.h"
#include "ChordVoicing.h"
#include "ChordNotes.h"
#include "Transposition.h"
#include "MidiFunctions.h"
#include "StepQueue.h"
#include "ArrangementTrack.h"
#include "Locators.h"
#include "TapTempo.h"
#include "Timecode.h"
#include "TempoMap.h"
#include "TrackHeight.h"
#include "TrackRouting.h"
#include "TrackFolders.h"
#include "RenderExport.h"
#include "MonitorFx.h"
#include "ArticulationDirections.h"
#include "RetrospectiveCapture.h"
#include "AudioMedia.h"
#include "AudioAnalysis.h"
#include "AudioQuantise.h"
#include "MidiTakes.h"
#include "AudioTakes.h"
#include "GainCurve.h"
#include <tracktion_engine/tracktion_engine.h>
#include <vector>
#include <optional>
#include <mutex>
#include <set>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <array>
#include <atomic>

namespace composer
{
// Default part/track colour when a track has no custom colour. It mirrors the first
// colour of the style kit palette (composer::style::colours::tracks[0]); the rendered
// check keeps the two in step without making the session depend on the GUI kit.
inline const juce::Colour defaultTrackColour { 0xff2e7d6e };

// The composer's channels: every Tracktion audio track except D58's hidden sidechain summing buses,
// which are engine plumbing and never a channel the composer sees, counts, selects or exports.
inline juce::Array<tracktion::AudioTrack*> channelTracks(const tracktion::Edit& edit)
{
    auto tracks = tracktion::getAudioTracks(edit);
    tracks.removeIf([](auto* track) { return sidechain::tagged(track->state); });
    return tracks;
}

struct NoteValue
{
    double start = 0, duration = 1;
    int pitch = 60, velocity = 80;
    bool operator==(const NoteValue&) const = default;
};

struct PartInfo
{
    juce::ValueTree identity;
    juce::String name;
    int track = 0;
    double start = 0, length = 16;
    // D05: an audio part (a Tracktion wave clip, locked to real time); missing when its file is not found.
    bool audio = false, missing = false;
    bool muted = false; // D106: Tracktion clip mute; a muted part plays nothing
};

struct NoteEdit
{
    juce::ValueTree identity;
    NoteValue value;
};

struct RecordingPreview
{
    PartInfo part;
    std::vector<NoteEdit> notes;
};

// All access belongs to the message thread. Tracktion owns the musical state and undo history.
class ProjectSession : private juce::Timer, private juce::ChangeListener
{
public:
    explicit ProjectSession(const juce::File& settingsDirectory);
    ~ProjectSession();
    juce::Result initialisePlayback();
    std::unique_ptr<juce::AudioDeviceSelectorComponent> createAudioSettings();
    juce::Result selectAllAudioChannels(bool inputs);
    struct TrackLatency { int chainSamples = 0, pdcWaitSamples = -1; double sampleRate = 0; };
    TrackLatency trackLatency(const juce::ValueTree&) const;
    // -1 is the instrument slot; 0..N are the ordinary external insert slots.
    double pluginLatencySeconds(const juce::ValueTree&, int slot) const;
    double trackTimeOffsetMs(const juce::ValueTree&) const;
    juce::Result setTrackTimeOffsetMs(const juce::ValueTree&, double);
    bool lowLatencyAutomatic() const { return lowLatencyAuto; }
    bool lowLatencyEnabled() const { return lowLatencyActive; }
    bool lowLatencyRequested() const { return lowLatencyManual; }
    int lowLatencyBufferSize() const { return lowLatencyBuffer; }
    juce::Array<int> availableBufferSizes() const;
    int currentBufferSize() const;
    double playbackLatencySeconds() const;
    juce::Result setLowLatencyAutomatic(bool);
    juce::Result setLowLatencyEnabled(bool);
    juce::Result setLowLatencyBufferSize(int);
    juce::Result updateLowLatency();
    // D38: automatic low latency holds for a take (Record to Stop).
    void setTakeLowLatency(bool taking);
    juce::String lowLatencyStatus() const;

    std::vector<juce::MidiDeviceInfo> audioInputs() const;
    juce::String audioInputID(const juce::ValueTree& target = {}) const;
    juce::String audioInputName(const juce::ValueTree& target = {}) const;
    juce::Result setAudioInput(const juce::String&, const juce::ValueTree& target = {});
    bool audioMonitoring(const juce::ValueTree& target = {}) const;
    juce::Result setAudioMonitoring(bool, const juce::ValueTree& target = {});
    juce::Result setAudioInputChannels(const juce::String& inputID, int channels);
    void updateAudioInputs();
    std::vector<juce::MidiDeviceInfo> audioOutputs() const;
    juce::String audioOutputID(const juce::ValueTree& target = {}) const;
    juce::String audioOutputName(const juce::ValueTree& target = {}) const;
    juce::Result setAudioOutput(const juce::String&, const juce::ValueTree& target = {});
    // Legacy document compatibility only; new hardware routing belongs to VirtualExternal.
    // These APIs are not exposed by track controls or the command registry.
    std::vector<juce::MidiDeviceInfo> midiOutputs() const;
    juce::Result setMidiOutput(const juce::String& deviceID, const juce::ValueTree& target = {});
    juce::String midiOutputID(const juce::ValueTree& target = {}) const;
    // Name of another track currently owning this external destination, if any.
    juce::String midiOutputOwner(const juce::String& deviceID, const juce::ValueTree& exceptTrack = {}) const;
    std::unique_ptr<juce::PluginListComponent> createPluginSettings();
    juce::Array<juce::PluginDescription> instruments() const;
    juce::Result loadInstrument(const juce::PluginDescription&);
    // D93: loads one instance per track, one after another, through the same asynchronous loader.
    juce::Result loadInstrument(const juce::PluginDescription&, const std::vector<juce::ValueTree>& tracks);
    juce::Result removeInstrument();
    juce::Result showInstrumentEditor();
    juce::String instrumentName(const juce::ValueTree& target = {}) const;
    juce::String pluginWarnings() const;
    // D88: quarantine. A quarantined plugin is loaded in no project on this computer until released;
    // its slots keep their state, an effect passes audio through and an instrument is silent.
    struct QuarantinedPlugin { juce::String id, name, format, reason; juce::Time since; };
    struct QuarantinedSlot { juce::String plugin, place, reason; };
    std::vector<QuarantinedPlugin> quarantinedPlugins() const;
    std::vector<QuarantinedSlot> quarantinedSlots() const; // in the open project
    juce::String quarantineReason(const juce::String& pluginIdentifier) const; // empty when not quarantined
    // The hosted plugin of an insert slot or of the Plugin slot; empty for a rack or an empty slot.
    juce::String effectPluginIdentifier(int slot, const juce::ValueTree&) const;
    juce::String instrumentPluginIdentifier(const juce::ValueTree&) const;
    juce::String pluginDisplayName(const juce::String& pluginIdentifier) const;
    // The reason an insert slot (-1: the Plugin slot) is quarantined, or empty; and the sentence a
    // quarantined slot shows as its tooltip and instead of an editor.
    juce::String slotQuarantine(int slot, const juce::ValueTree&) const;
    static juce::String quarantineMessage(const juce::String& plugin, const juce::String& reason);
    juce::Result quarantinePlugin(const juce::String& pluginIdentifier);
    // Retry loads the plugin once under the load guard and releases it only if it loads.
    juce::Result retryQuarantinedPlugin(const juce::String& pluginIdentifier);
    juce::Result releaseQuarantinedPlugin(const juce::String& pluginIdentifier);
    // Judges every plugin load started so far; a plugin that created no instance is quarantined.
    void settlePluginLoads();
    // A plugin was quarantined by a failed load: its name and reason, for the status row.
    std::function<void(const juce::String&)> onPluginQuarantined;
    std::function<void(const juce::String&)> onLowLatencyFailed; // a take's automatic buffer change failed
    bool isLoadingInstrument() const { return pendingInstrument != nullptr; }
    juce::String instrumentLoadStatus() const { return loadStatus; }
    std::vector<juce::MidiDeviceInfo> midiInputs() const;
    juce::String midiInputID(const juce::ValueTree& target = {}) const;
    juce::Result setMidiInput(const juce::String&, const juce::ValueTree& target = {});
    // D67: each track stores Auto, On or Off; Auto follows the application-wide automatic mode.
    // monitoring() is the effective state outside a take (On, or Auto while its condition holds);
    // a recording take forces monitoring on regardless.
    enum class MonitorMode { automatic, on, off };
    enum class AutoMonitoring { manual, onArm, onSelection, onArmOrSelection };
    bool monitoring(const juce::ValueTree& target = {}) const;
    MonitorMode monitorMode(const juce::ValueTree& target = {}) const;
    void setMonitorMode(MonitorMode, const juce::ValueTree& target = {});
    void setMonitoring(bool enabled, const juce::ValueTree& target = {}) { setMonitorMode(enabled ? MonitorMode::on : MonitorMode::off, target); }
    // Auto -> On -> Off -> Auto, one undoable step; refused while recording.
    void cycleMonitorMode(const juce::ValueTree& target = {});
    // True when an Auto track monitors because it is armed or selected.
    bool autoMonitoringLive(const juce::ValueTree& target = {}) const;
    AutoMonitoring autoMonitoring() const { return autoMonitoringState; }
    void setAutoMonitoring(AutoMonitoring);
    static juce::String autoMonitoringName(AutoMonitoring);
    juce::ValueTree armedTrackIdentity() const;
    juce::ValueTree recordingTarget() const;
    juce::Result toggleRecordArm(const juce::ValueTree&);
    bool recordingOn(const juce::ValueTree&) const;
    juce::Result record();
    bool isRecording() const;
    void updateMidiInputs();
    void updateRecordingPreview();
    std::optional<RecordingPreview> recordingPreview() const;
    // D106 audio recording. Audio tracks arm independently, any number of them; a MIDI track's arm stays
    // exclusive among MIDI tracks (D19). Record records the armed MIDI track and every armed audio track in
    // one pass, each audio track into a WAV 24-bit file in the package's Audio/ folder.
    bool recordArmed(const juce::ValueTree&) const;
    std::vector<juce::ValueTree> armedAudioTracks() const;
    // The tracks Record would record now: an armed MIDI track, armed audio tracks, or the selected track.
    bool canRecord() const;
    std::function<void(const juce::String&)> onRecoveryWarning;
    juce::File recoveryDirectory() const;
    juce::String pollRecovery();
    void retireRecovery();
    juce::String takeRecoveryNotice() { return std::exchange(recoveryNotice, {}); }

    struct AudioRecordingPreview
    {
        PartInfo part;
        tracktion::RecordingThumbnailManager::Thumbnail::Ptr thumbnail; // the live waveform from the part's start
        int channels = 1;
        double fileStart = 0; // seconds into the file at the part's start (a loop take: of the current pass)
    };
    std::vector<AudioRecordingPreview> audioRecordingPreviews() const;
    // Polled by the UI timer: when the disk could not keep up, filled or failed during a take, stops it
    // (keeping what was recorded, one undo step as usual) and says what to tell the composer.
    struct AudioRecordingStop
    {
        juce::String heading, cause;
        struct Row { juce::String track, file, kept; };
        std::vector<Row> rows;
    };
    std::optional<AudioRecordingStop> checkAudioRecording();
    // D106 Mute Part: Tracktion's clip mute on the given parts, one undoable step.
    bool partMuted(const juce::ValueTree& part) const;
    juce::Result setPartsMuted(const std::vector<juce::ValueTree>& parts, bool muted);
    // D65 Capture MIDI: the last phrase played into the record target's input without Record.
    // updateCaptureClock samples the transport (UI timer); the phrase is transient, never saved.
    void updateCaptureClock();
    // Cached for the UI's polling; recomputed when the buffer, target or transport segment changes.
    const std::optional<capture::Phrase>& pendingCapture();
    juce::Result captureMidi();
    // D66 MIDI takes. The record mode is global (on the edit, default Merge) and per track (none = follow the
    // global one); a take and Capture MIDI use the target's effective mode. Changes are undoable and refused
    // while recording.
    takes::Mode recordMode() const;
    juce::Result setRecordMode(takes::Mode);
    std::optional<takes::Mode> trackRecordMode(const juce::ValueTree& track) const;
    juce::Result setTrackRecordMode(const juce::ValueTree& track, std::optional<takes::Mode>);
    takes::Mode effectiveRecordMode(const juce::ValueTree& track) const;
    // Takes of a part (0 = a normal part) and the most of any part on a track; lane visibility is view state.
    int partTakeCount(const juce::ValueTree& part) const;
    int trackTakeCount(const juce::ValueTree& track) const;
    bool takeLanesShown(const juce::ValueTree& track) const;
    void setTakeLanesShown(const juce::ValueTree& track, bool);
    // A take's notes in project beats for its lane, and the project-beat ranges where the comp plays it.
    struct TakeNote { double start = 0, length = 0; int pitch = 60; bool playing = false; };
    std::vector<TakeNote> takeNotes(const juce::ValueTree& part, int take) const;
    std::vector<std::pair<double, double>> takeRanges(const juce::ValueTree& part, int take) const;
    // Comp by selection: take plays over [from, to) project beats in each part of the track that holds it.
    juce::Result compTake(const juce::ValueTree& track, int take, double from, double to);
    // The project beats inside a part where its comp changes take, and moving one of them (one undo step); the cut
    // must stay strictly between its neighbours and inside the part.
    std::vector<double> compBoundaries(const juce::ValueTree& part) const;
    juce::Result moveCompBoundary(const juce::ValueTree& part, double from, double to);
    // Each acts on the given parts that hold the take (one undo step).
    juce::Result useWholeTake(const std::vector<juce::ValueTree>& parts, int take);
    juce::Result deleteTake(const std::vector<juce::ValueTree>& parts, int take);
    // An empty take added to each MIDI part and played over all of it, without recording; take lanes open.
    juce::Result newTake(const std::vector<juce::ValueTree>& parts);
    juce::Result flattenComp(const std::vector<juce::ValueTree>& parts);
    juce::Result takeToNewTrack(const std::vector<juce::ValueTree>& parts, int take);
    // The parts of a track that hold the take.
    std::vector<juce::ValueTree> partsWithTake(const juce::ValueTree& track, int take) const;
    // Take lanes: a name ("Take n" unless renamed) and a height per lane index, saved with the track; each
    // change is one undo step. A blank name restores the default.
    static constexpr int takeLaneDefaultHeight = 40;
    juce::String takeLaneName(const juce::ValueTree& track, int take) const;
    juce::Result renameTakeLane(const juce::ValueTree& track, int take, const juce::String& name);
    int takeLaneHeight(const juce::ValueTree& track, int take) const;
    juce::Result setTakeLaneHeight(const juce::ValueTree& track, int take, int height);
    // Editing a take: the part becomes the editor's only part and shows that take; the comp is unchanged.
    // Selecting a part (this one included) returns the editor to the comp.
    juce::Result editTake(const juce::ValueTree& part, int take);
    std::optional<int> editedTake() const;
    // False for a note the comp does not play (a parked note of the edited take).
    bool notePlays(const juce::ValueTree& note) const;
    // D76 audio takes. An audio part with takes (a host) answers the take queries and edits above as a MIDI
    // part does; the rest of its comp is here. Beats are project beats; crossfades and slip are seconds.
    bool isAudioTakePart(const juce::ValueTree& part) const;
    // One stretch of a take's audio, or of the comp as it plays (compAudio), for drawing: [start, end) beats of
    // `file` from `fileOffset` seconds, at its gain. `playing`: the comp plays it there.
    struct TakeAudio { juce::File file; double start = 0, end = 0, fileOffset = 0, gainDb = 0; bool playing = false; };
    std::vector<TakeAudio> takeAudio(const juce::ValueTree& part, int take) const;
    std::vector<TakeAudio> compAudio(const juce::ValueTree& part) const;
    // Each cut's crossfade: where it is, its length as it plays (fitted), whether it has its own length, its shape.
    struct CompCrossfade { double beat = 0, seconds = 0; bool own = false, equalGain = false; };
    std::vector<CompCrossfade> compCrossfades(const juce::ValueTree& part) const;
    juce::Result setCompCrossfade(const juce::ValueTree& part, double beat, double seconds);
    juce::Result setCompCrossfadeShape(const juce::ValueTree& part, double beat, bool equalGain);
    // The project's default comp crossfade (Project settings, 0–200 ms, undoable).
    double compCrossfadeDefault() const;
    juce::Result setCompCrossfadeDefault(double seconds);
    // Slip: the take's audio moves inside the part by delta seconds; the part and the comp stay (one undo step).
    double takeSlip(const juce::ValueTree& part, int take) const;
    juce::Result slipTake(const juce::ValueTree& part, int take, double deltaSeconds);
    // A take lane's gain in dB (−30…+12), for that take in every part of the track (one undo step).
    double takeGain(const juce::ValueTree& track, int take) const;
    juce::Result setTakeGain(const juce::ValueTree& track, int take, double db);
    // Solo take: the track plays that take over its whole parts instead of the comp. View state: never saved or
    // undoable; any comp edit, undo, redo or another lane's solo ends it.
    std::optional<int> soloTake(const juce::ValueTree& track) const;
    juce::Result setSoloTake(const juce::ValueTree& track, std::optional<int> take);
    // Tracks recorded in one New take pass share their comp: the number of linked parts (0 = none).
    int takeGroupSize(const juce::ValueTree& part) const;
    juce::Result unlinkTakes(const std::vector<juce::ValueTree>& parts);
    // A part with takes refuses D05 processing, D73 quantise and D75 stretch until its comp is flattened.
    bool anyAudioTakePart(const std::vector<juce::ValueTree>& parts) const;
    static constexpr const char* flattenFirst = "has takes. Flatten the comp first.";
    // "<part> has takes. Flatten the comp first." for the first part with takes among them, else ok.
    juce::Result refuseAudioTakes(const std::vector<juce::ValueTree>& parts) const;
    // The notice a New take pass left (some tracks of a group recorded alone), taken once.
    std::optional<juce::String> takeTakeGroupNotice() { return std::exchange(takeGroupNotice, std::nullopt); }
    // Keybed feedback only: pitches currently sounding from the selected track's MIDI input.
    // Live MIDI is never model state; Tracktion keeps owning the model, routing and history.
    std::array<bool, 128> liveSoundingPitches() const;
    // Piano-roll keybed audition: a key press injects one live MIDI note into the selected track's own
    // live-input path, exactly as physical input reaches it, so the track's instrument sounds and no
    // clip, routing, selection or history entry changes. Display state only, like the key lights.
    juce::Result auditionKeyDown(int pitch, int velocity);
    void auditionKeyUp(int pitch);
    void auditionKeyUpAll();
    std::array<bool, 128> auditionedPitches() const; // Keybed lights only.
    bool canPlay() const;
    juce::Result play();
    void stop();
    bool isPlaying() const;
    // F03: where a Play press starts. Resume keeps the playhead; previousStart replays the passage
    // from the position the last run began at, until the composer moves the playhead. The mode is
    // document view state: it reopens with the project and never dirties it or joins the history.
    // Count-in: the click alone for one or two bars (of the first meter) before the start position. Record
    // always counts in when it is on; Play only with countInOnPlay and the loop off. Machine settings.
    enum class CountIn { off, oneBar, twoBars };
    CountIn countIn() const;
    juce::Result setCountIn(CountIn);
    bool countInOnPlay() const;
    juce::Result setCountInOnPlay(bool);
    // Machine settings (Settings › General): a loaded plugin opens its window at once; the arrangement and
    // the piano roll scroll to keep the playhead in view. Both default on.
    bool openPluginOnLoad() const;
    juce::Result setOpenPluginOnLoad(bool);
    bool followPlayhead() const;
    juce::Result setFollowPlayhead(bool);
    enum class PlayStartMode { resume, previousStart };
    PlayStartMode playStartMode() const { return playStartModeState; }
    void setPlayStartMode(PlayStartMode);
    // F03: document view state written at save time: the MIDI editor panel, its height and the
    // selected part/track. Never undoable and never part of the dirty flag.
    void setDocumentViewState(bool editorOpen, int editorHeight);
    bool documentEditorOpen() const { return documentEditorOpenState; }
    int documentEditorHeight() const { return documentEditorHeightState; }
    // D59.4 review 3: the FX Racks tab keeps its own panel height; 0 opens it at the tallest allowed.
    int documentRacksHeight() const { return documentRacksHeightState; }
    void setDocumentRacksHeight(int height) { documentRacksHeightState = std::max(0, height); }
    // D42: the tempo row's height and collapsed state, document view state like the editor panel.
    int tempoTrackHeight() const { return tempoTrackHeightState; }
    void setTempoTrackHeight(int logicalPixels);
    bool tempoTrackCollapsed() const { return tempoTrackCollapsedState; }
    // D48: the zoom of both surfaces, document view state like the editor panel; the setter clamps.
    struct ViewZoom
    {
        // D105: the arrangement reaches 384 000 px per beat, 16 px per sample at 48 kHz and 120 bpm.
        static constexpr double minArrangement = 2, maxArrangement = 384000, minRoll = 2, maxRoll = 320;
        static constexpr int minRow = 6, maxRow = 24;
        double arrangementPixelsPerBeat = 18, rollPixelsPerQuarter = 88;
        int rollRowHeight = 18;
        bool operator==(const ViewZoom&) const = default;
    };
    const ViewZoom& viewZoom() const { return viewZoomState; }
    void setViewZoom(ViewZoom);
    // D05 refinement: the arrangement's waveform zoom, a drawing scale for every audio part (never a gain),
    // document view state saved with the zoom; the setter clamps. In and Out move to the next step.
    static constexpr double minWaveformZoom = 1, maxWaveformZoom = 16;
    static constexpr std::array<double, 9> waveformZoomSteps { 1, 1.5, 2, 3, 4, 6, 8, 12, 16 };
    double waveformZoom() const { return waveformZoomState; }
    void setWaveformZoom(double factor);
    // The next step above (in) or below the current scale; the current scale at a limit.
    double waveformZoomStep(bool in) const;
    // D77: Show Gain Lines, document view state saved with the zoom (off in a new document). The arrangement and the
    // audio editor each have their own (composer, 2026-11-19).
    bool showGainLines() const { return showGainLinesState; }
    void setShowGainLines(bool shown) { showGainLinesState = shown; }
    bool showEditorGainLines() const { return showEditorGainLinesState; }
    void setShowEditorGainLines(bool shown) { showEditorGainLinesState = shown; }
    // D48: the arrangement W/H fits with their previous views, document view state so W and H
    // still toggle back after reopening. Width keeps scale, x scroll and width; height keeps the
    // track heights (by track id), y scroll and height.
    struct ArrangementFit
    {
        double scale = 0;
        double view = 0; // D105: whole-arrangement pixels for width (past int range at sample zoom), y for height
        int visible = 0;
        std::vector<std::pair<juce::String, int>> heights;
        bool active = false;
        bool operator==(const ArrangementFit&) const = default;
    };
    struct ArrangementFits { ArrangementFit beforeWidth, afterWidth, beforeHeight, afterHeight; };
    ArrangementFits& arrangementFits() { return arrangementFitsState; }
    const ArrangementFits& arrangementFits() const { return arrangementFitsState; }
    void setTempoTrackCollapsed(bool collapsed) { tempoTrackCollapsedState = collapsed; }
    // D56: the lower panel shows the mixer instead of the piano roll, and the bank's visible
    // sections. Document view state like the editor panel: saved, never undoable or dirtying.
    // Pan and width (once 32 and 64) are always shown, so those bits are unused.
    enum MixerSection { mixerInput = 1, mixerTrim = 2, mixerInserts = 4, mixerSends = 8, mixerRecord = 16,
                        mixerOutput = 128 };
    static constexpr int mixerSectionsDefault = mixerInserts | mixerOutput,
        mixerSectionsAll = mixerInput | mixerTrim | mixerInserts | mixerSends | mixerRecord | mixerOutput;
    bool mixerShown() const { return mixerShownState; }
    void setMixerShown(bool shown) { mixerShownState = shown; if (shown) racksShownState = false; }
    // D59: the third lower-panel tab; at most one of mixer and FX Racks is shown.
    bool racksShown() const { return racksShownState; }
    void setRacksShown(bool shown) { racksShownState = shown; if (shown) mixerShownState = false; }
    int mixerSections() const { return mixerSectionsState; }
    void setMixerSections(int sections) { mixerSectionsState = sections & mixerSectionsAll; }
    // The mixer's own folder disclosure, independent of the arrangement's; saved view state.
    bool mixerFolderCollapsed(const juce::String& id) const { return mixerCollapsedState.count(id) > 0; }
    void setMixerFolderCollapsed(const juce::String& id, bool collapsed)
    { if (collapsed) mixerCollapsedState.insert(id); else mixerCollapsedState.erase(id); }
    // D56: the mixer bank in presentation order. A column without a track is a collapsed or empty
    // visual folder's placeholder; `folders` runs from the root folder to the innermost one. A bus
    // folder's bus leads its members (and alone stands for the folder when collapsed). The dock
    // holds FX returns, the other buses and the master, in that order.
    struct MixerLayout
    {
        struct Column { juce::ValueTree track; juce::StringArray folders; };
        std::vector<Column> bank;
        std::vector<juce::ValueTree> dock;
    };
    // D101: a non-empty normalised `filter` (trackFilter) keeps only the musical channels whose name
    // contains it, with every folder that encloses one, expanded; a channel hidden by D54 visibility
    // that matches is shown. The dock is never filtered.
    MixerLayout mixerLayout(const juce::String& filter = {}) const;
    // D45: marker lanes and markers. Markers are Tracktion MarkerClips on the edit's single marker
    // track, so they save, reopen and undo with the edit; a clip's sync type is the marker's anchor
    // (bars/beats or locked to time) and the tempo remap honours it. Lanes are a list on the edit
    // root; each marker names its lane. Every change is one undo step.
    std::vector<marker::Lane> markerLanes() const;
    std::vector<marker::Marker> markers() const;
    std::optional<marker::Marker> markerById(int id) const;
    juce::Result addMarkerLane(const juce::String& name, juce::String* createdId = nullptr);
    juce::Result renameMarkerLane(const juce::String& lane, const juce::String& name);
    juce::Result moveMarkerLane(const juce::String& lane, int delta);
    // A transparent colour returns the lane to its default hue.
    juce::Result setMarkerLaneColour(const juce::String& lane, juce::Colour);
    // Removes the lane and every marker on it.
    juce::Result removeMarkerLane(const juce::String& lane);
    // An empty lane id means the first lane, created when none exists. `end` is ignored for a point.
    juce::Result addMarker(const juce::String& lane, double start, double end, bool range, int* createdId = nullptr);
    // Replaces every field of the marker with that id (`original`); `changed.id` may be a new, unused id.
    juce::Result updateMarker(int original, const marker::Marker& changed, const juce::String& undoName);
    // Several markers as one undo step (a drag of a selection); ids are kept.
    juce::Result updateMarkers(const std::vector<marker::Marker>& changed, const juce::String& undoName);
    juce::Result removeMarkers(const std::vector<int>& ids);
    // Lane height and collapsed state are document view state, like the tempo row.
    int markerLaneHeight(const juce::String& lane) const;
    void setMarkerLaneHeight(const juce::String& lane, int logicalPixels);
    bool markerLaneCollapsed(const juce::String& lane) const;
    void setMarkerLaneCollapsed(const juce::String& lane, bool collapsed);
    juce::Result setLoopToMarkerRange(int id);
    // D06: the global chord lane and its scale row, children of the edit state written through the
    // edit's undo manager (no schema bump: a document without them has no chords and C major).
    // Chords never overlap: an added or changed chord trims the ones it covers (chord::place).
    std::vector<chord::Event> chords() const;
    std::optional<chord::Event> chordById(int id) const;
    // The stored scale changes; with none, C major is in force from bar 1.
    std::vector<chord::ScaleEvent> scaleChanges() const;
    chord::Scale scaleAt(double beat) const;
    juce::Result addChord(double start, double end, const chord::Chord&, int* createdId = nullptr);
    // Several chords as one undo step (a drag of a selection); ids are kept, new ids are added.
    juce::Result updateChords(const std::vector<chord::Event>& changed, const juce::String& undoName);
    juce::Result removeChords(const std::vector<int>& ids);
    // A change at an existing change's start replaces its scale.
    juce::Result addScaleChange(double start, const chord::Scale&, int* createdId = nullptr);
    juce::Result updateScaleChange(const chord::ScaleEvent&);
    juce::Result removeScaleChanges(const std::vector<int>& ids);
    // D06.3: the chord track from notes. The notes of the given parts in project beats; the chords
    // heard in notes, one per change on the grid at this zoom; and the write that replaces the chords
    // over a range with them (chords there are cut back or removed), one undo step.
    std::vector<chord::HeldNote> heldNotesOfParts(const std::vector<juce::ValueTree>& parts) const;
    std::vector<chord::Event> chordsFromNotes(const std::vector<chord::HeldNote>&, double pixelsPerBeat) const;
    juce::Result replaceChords(double from, double to, std::vector<chord::Event>, const juce::String& undoName);
    // D06.3: the piano roll's harmony view (Fold, scale rows), saved with the document.
    struct ChordRollView
    {
        chord::Fold fold = chord::Fold::off;
        bool scaleRows = true;
        // D78 revision: the Transpose row between the locator band and the articulations, shown by default while
        // the project has a transposition.
        bool transposeRow = true;
        bool operator==(const ChordRollView&) const = default;
    };
    const ChordRollView& chordRollView() const { return chordRollState; }
    void setChordRollView(const ChordRollView& view) { chordRollState = view; }
    // D06.3: the modifier that builds a chord from a note (with Option it strums): Control, else Command.
    // An application setting (Settings › Editing), never part of a document.
    bool chordGesturesUseCommand() const;
    void setChordGesturesUseCommand(bool);
    // Shown, height, collapsed and armed are document view state, saved with it. A new document
    // hides the lane, like the arrangement track; arming it shows it.
    bool chordLaneShown() const { return chordLaneView.shown; }
    void setChordLaneShown(bool shown) { chordLaneView.shown = shown; }
    int chordLaneHeight() const { return chordLaneView.height; }
    void setChordLaneHeight(int logicalPixels) { chordLaneView.height = std::clamp(logicalPixels, chord::minimumHeight, chord::maximumHeight); }
    bool chordLaneCollapsed() const { return chordLaneView.collapsed; }
    void setChordLaneCollapsed(bool collapsed) { chordLaneView.collapsed = collapsed; }
    bool chordLaneArmed() const { return chordLaneView.armed; }
    void setChordLaneArmed(bool armed);
    // The chord held on any MIDI input now (held and sustained keys), for the lane's display and
    // the chord editor. Read on the message thread from counters the MIDI thread writes.
    std::vector<int> chordInputPitches() const;
    std::optional<chord::Chord> playedChord() const { return chord::recognise(chordInputPitches()); }
    // Armed chord recording: polled by the host's UI timer while recording; Stop commits it.
    void updateChordRecording();
    // D06.3 follow-up: the lane as it will be after the take in progress (the chords heard so far,
    // the one still sounding up to now), for the lane to draw while recording. Empty outside a take.
    std::optional<std::vector<chord::Event>> recordingChordLane() const;
    // D06.3 follow-up: what is played on a MIDI input is heard while the chord editor is open or the
    // chord track records: the Play via track (else the selected MIDI track) monitors, as D67's Auto.
    void setChordEditorListening(bool);
    juce::ValueTree chordListeningTrack() const;
    // D06.2: from chords to notes. The last write settings (voicing and rhythm) belong to the
    // document and also voice Play via and the audition.
    const chord::WriteSettings& chordWriteSettings() const { return chordWrite; }
    void setChordWriteSettings(const chord::WriteSettings&);
    // Where a write over [from, to) of a track would land: the given part (the stamp), else the
    // track's first part touching the range, else a new part; and the notes already starting there.
    struct ChordWriteTarget
    {
        juce::ValueTree part;      // invalid: a new part is created over the range
        juce::String partName;
        bool extends = false;      // the part grows to cover the range
        int notes = 0;             // notes of the track that start inside the range
    };
    ChordWriteTarget chordWriteTarget(const juce::ValueTree& track, double from, double to, const juce::ValueTree& part = {}) const;
    // Writes the events (project beats), voiced with the write settings, into a MIDI track: one undo
    // step. Replace first removes the track's notes that start inside the range.
    juce::Result writeChords(const juce::ValueTree& track, const std::vector<chord::Event>&, chord::Conflict,
                             const juce::ValueTree& part = {});
    // D68: split a chord into one track per note. The voices of the given notes (note states, from
    // the piano roll or the selected parts), all on one track; fails with the reason to show when
    // there is nothing to split. Splitting writes one new MIDI track per voice (top first, no
    // instrument) below the source, each with a part per source part, and keeps or deletes the
    // originals: one undo step.
    juce::Result voicesToSplit(const std::vector<juce::ValueTree>& notes, int& voices) const;
    juce::Result splitIntoVoiceTracks(const std::vector<juce::ValueTree>& notes, bool keepOriginals);
    // The chord-track entry: the events voiced with the write settings, one new track per voice
    // below `below` (else at the end), each with one part over the range.
    int chordVoiceCount(const std::vector<chord::Event>&) const;
    juce::Result writeChordsToVoiceTracks(const juce::ValueTree& below, const std::vector<chord::Event>&);
    // D69: moves each out-of-scale note of the given notes (note states) to the nearest pitch of the
    // scale in force at its start, ties downward; only pitch changes. One undo step; `moved` counts
    // the notes changed. Fails with the reason to show when there is nothing to change.
    // D102 addition: it runs the drawer's Scale quantize function (one path, one undo name).
    juce::Result quantisePitchToScale(const std::vector<juce::ValueTree>& notes, int& moved,
                                      chord::ScaleDirection = chord::ScaleDirection::nearest);
    // D78: the global transposition lane. Events (bar/beat, −12…+12 semitones) are children of the edit state written
    // through the edit's undo manager; a document without them is untransposed (no schema bump). The offset applies
    // when notes sound: parts, Play via, auditions and live input on every track that follows it; audio parts play a
    // copy shifted by it. Written notes never change, except a recorded take, which is written at played − offset.
    std::vector<transpose::Event> transpositions() const;
    int transpositionAt(double beat) const;
    // An event at an existing event's start replaces its offset.
    juce::Result addTransposition(double start, int semitones, int* createdId = nullptr);
    // Several events as one undo step (a drag of a selection); ids are kept. A moved event landing on another's
    // start replaces it.
    juce::Result updateTranspositions(const std::vector<transpose::Event>& changed, const juce::String& undoName);
    juce::Result removeTranspositions(const std::vector<int>& ids);
    // Removes every event: one undo step.
    juce::Result resetTransposition();
    // The given events (else the one in force at `beat`, else a new one at bar 1) up or down by `delta`.
    juce::Result nudgeTranspositions(const std::vector<int>& ids, int delta, double beat);
    // Follow global transposition: a track (or folder) follows unless it, or a folder around it, is excluded.
    bool followsTransposition(const juce::ValueTree& track) const;
    bool ownFollowsTransposition(const juce::ValueTree& track) const;
    bool folderFollowsTransposition(const juce::String& folder) const;
    bool ownFolderFollowsTransposition(const juce::String& folder) const;
    // One undo step; folders apply to their members through followsTransposition.
    juce::Result setFollowsTransposition(const std::vector<juce::ValueTree>& tracks, const std::vector<juce::String>& folders, bool follows);
    // The offset a track sounds at a beat (0 when it plays as written).
    int transpositionFor(const juce::ValueTree& track, double beat) const;
    // Notes of following MIDI tracks starting in [from, to) whose sounding pitch is outside 0–127.
    int notesOutOfTranspositionRange(double from, double to) const;
    // The pitch of an audio part's played copy (seconds in the copy), empty when it plays untransposed.
    transpose::PitchCurve pitchCurveOf(const tracktion::WaveAudioClip&) const;
    // Shown, height and collapsed are document view state, saved with it. A new document hides the lane.
    bool transposeLaneShown() const { return transposeLaneView.shown; }
    void setTransposeLaneShown(bool shown) { transposeLaneView.shown = shown; }
    int transposeLaneHeight() const { return transposeLaneView.height; }
    void setTransposeLaneHeight(int logicalPixels) { transposeLaneView.height = std::clamp(logicalPixels, transpose::minimumHeight, transpose::maximumHeight); }
    bool transposeLaneCollapsed() const { return transposeLaneView.collapsed; }
    void setTransposeLaneCollapsed(bool collapsed) { transposeLaneView.collapsed = collapsed; }
    // Notes a take recorded with an offset could not write (below 0 or above 127), for the status line.
    int droppedTransposedNotes() const { return transposeDropped; }
    // How many of the given notes lie outside the scale in force at their start.
    int notesOutsideScale(const std::vector<juce::ValueTree>& notes) const;
    // D102 MIDI functions on the given notes (note states: the selected notes, else every note of the
    // selected MIDI parts). `fromSelection` limits Humanize's controllers to the selected notes' range.
    // scaleQuantize (2026-11-13) is appended so the persisted section order stays; the drawer shows it after Transpose.
    enum class MidiFunction { quantize, humanize, transpose, noteOperator, strum, legato, scaleQuantize };
    struct MidiFunctionRequest
    {
        MidiFunction function = MidiFunction::quantize;
        midifn::QuantizeSettings quantize;
        midifn::HumanizeSettings humanize;
        midifn::TransposeSettings transpose;
        midifn::OperatorSettings noteOperator;
        midifn::StrumSettings strum;
        int legatoOverlapTicks = 0; // D47: 0-960
        chord::ScaleDirection scaleDirection = chord::ScaleDirection::nearest;
        juce::int64 seed = 1;
        std::vector<juce::ValueTree> notes;
        bool fromSelection = false;
    };
    static juce::String midiFunctionName(MidiFunction);
    // One undo step named after the function; `changed` counts the notes (and points) changed, and
    // `produced` (when given) receives every resulting note, the Note operator's repeats included.
    // Fails with the reason to show when there is nothing to change; a pending preview is cancelled first.
    juce::Result runMidiFunction(const MidiFunctionRequest&, int& changed, std::vector<juce::ValueTree>* produced = nullptr);
    // Live preview: the first call opens one transaction (and holds back Tracktion's automatic
    // transactions); every later call rolls that transaction back to the original notes and writes the
    // new result, so a preview never accumulates. A different function cancels the pending one first.
    // On failure the originals stay and the preview remains pending.
    juce::Result previewMidiFunction(const MidiFunctionRequest&, int& changed, std::vector<juce::ValueTree>* produced = nullptr);
    // Keeps the previewed result as one undo step.
    void applyMidiPreview();
    // Restores the original notes with no history; true when something was rolled back. If another edit
    // has started its own transaction since, the preview is left as it is (never undoing foreign work).
    bool cancelMidiPreview();
    std::optional<MidiFunction> midiPreview() const;
    // D103 step input: note events of the active part's track MIDI input (every input when it follows
    // all), one lock-free queue per device. Fails without a MIDI part or a chosen input.
    juce::Result startStepListening();
    void stopStepListening();
    bool stepListening() const { return !stepListeners.empty() || stepListeningOn; }
    // Message thread: the events since the last call in arrival order; `missed` after a queue overflow.
    // Devices that vanished are dropped and new matching ones attached.
    std::vector<step::Event> takeStepEvents(bool& missed);
    juce::String stepInputSettings() const;
    void setStepInputSettings(const juce::String&);
    // D102: the drawer's parameters and sections, an application setting (opaque JSON text).
    juce::String midiFunctionSettings() const;
    void setMidiFunctionSettings(const juce::String&);
    // Play via (rule 1a): the instrument track the lane is heard through; invalid = None. A deleted
    // target reads as None. Its notes are published to the playback graph, never written into parts.
    juce::ValueTree chordPlayVia() const;
    juce::Result setChordPlayVia(const juce::ValueTree& track);
    void refreshChordPlayback();
    // The chord through the Play via instrument while the transport is stopped; silent with None.
    void auditionChord(const chord::Chord&);
    void stopChordAudition();
    // Host hook: keys a focused plugin window does not consume reach the project's command registry.
    std::function<bool(const juce::KeyPress&)> onPluginWindowKey;
    // Host hook (D87): the component that shows this plugin's editor inside the app instead of a plugin window
    // (the ARA editor panel), or null for the usual window. Tracktion owns it as the plugin's window.
    std::function<std::unique_ptr<juce::Component>(tracktion::Plugin&)> embeddedPluginEditor;
    // Host hook (D58): the header bar a sidechain-capable plugin's window shows above its editor.
    std::function<std::unique_ptr<juce::Component>(const juce::ValueTree& plugin)> pluginWindowHeader;
    // Loop on/off is transport view state. Without loop locators the loop follows the selected part,
    // otherwise the whole arrangement; with them it is their range (D90).
    bool isLooping() const;
    juce::Result setLooping(bool);
    struct LoopRange { double startBeats = 0, endBeats = 0; };
    LoopRange loopRangeInBeats() const;
    // D90 locators: document state on the edit root, in beats. Every change is one undo step, dirties
    // the document and saves with it. Loop and punch are empty until set; the project always has a
    // start (beat 0 by default) and an end that follows the last part until it is fixed.
    std::optional<locator::Range> loopLocators() const;
    // The loop without locators: the selected part, otherwise the whole arrangement.
    locator::Range automaticLoop() const;
    std::optional<locator::Range> punchRange() const;
    // An empty range clears the loop or punch locators.
    juce::Result setLocators(locator::Kind, std::optional<locator::Range>);
    // The end is empty (start == end) for a project with no parts and an end that follows content.
    locator::Range projectRange() const;
    bool projectEndFollowsContent() const;
    juce::Result setProjectStart(double beat);
    // An empty end follows the content again.
    juce::Result setProjectEnd(std::optional<double> beat);
    // Punch on/off is transport view state like the loop toggle. With punch on, a MIDI take keeps only
    // what it captured between punch in and punch out.
    bool punchEnabled() const { return punchOn; }
    void setPunchEnabled(bool enabled) { punchOn = enabled; }
    // Called by the UI timer: stops playback (never a recording or a loop) that crossed the project end.
    bool stopAtProjectEnd();
    // D30 metronome. Tracktion renders the click at the output-device boundary, after the master
    // fader, so it is never part of a track, a recording or a routed bus. The on/off state is
    // transport view state (off for every new or reopened document); the level is an application
    // setting applied to the document that is open.
    bool metronomeEnabled() const { return metronomeEnabledState; }
    juce::Result setMetronomeEnabled(bool);
    // Tracktion clamps its click gain to 0.2..1.0, i.e. -14 dB..0 dB.
    static constexpr double metronomeMinimumDb = -14.0;
    // The composer's default click level, restored by double-click and Option-click on the control.
    static constexpr double metronomeDefaultDb = -6.0;
    double metronomeVolumeDb() const;
    juce::Result setMetronomeVolumeDb(double db);
    // D31: a locate restores the whole MIDI state of each track (controllers, pitch bend, channel
    // pressure, poly aftertouch) from the clips before the new position. The switch is an
    // application setting, on by default, and never musical model state.
    bool midiChaseEnabled() const { return midiChaseEnabledState; }
    juce::Result setMidiChaseEnabled(bool);
    // D47: the legato overlap in ticks (0-960), an application setting shared by every project.
    int legatoOverlapTicks() const;
    juce::Result setLegatoOverlapTicks(int);
    // D98: the documents opened or saved last on this computer, newest first (D97's last document leads).
    struct RecentDocument { juce::File file; juce::Time opened; };
    static constexpr int maximumRecentDocuments = 10;
    std::vector<RecentDocument> recentDocuments() const;
    juce::Result removeRecentDocument(const juce::File&);
    juce::Result clearRecentDocuments();
    juce::File lastDocument() const;
    // D98: what launch does; a stored D97 reopen switch maps onto reopenLast or empty.
    enum class StartupMode { chooser, reopenLast, empty };
    StartupMode startupMode() const;
    juce::Result setStartupMode(StartupMode);
    // D97/D98: marks a launch load with the document it loads; a mark left by a crash names it next launch.
    bool startupLoadInterrupted() const { return interruptedStartupDocument() != juce::File(); }
    juce::File interruptedStartupDocument() const;
    void markStartupLoad(const juce::File& loading);
    // D97: the external plugins a document will instantiate, each with its track or rack, in document order.
    struct PluginPlace { juce::String plugin, place; };
    static std::vector<PluginPlace> activePlugins(const juce::File&);
    // Rebuilds the published per-track state for the position the transport is about to play from.
    void refreshMidiChase();
    double positionInBeats() const;
    // D60: what the composer hears while playing, late by the master pair's Monitor FX latency.
    // Only playhead drawing and position readouts use it; editing and transport keep positionInBeats.
    double displayPositionInBeats() const;
    juce::Result seek(double beat);
    juce::Result seekInSelectedPart(double localBeat);
    // Ruler drag: same validated target as seek(), without halting an already stopped transport on every mouse move.
    juce::Result scrub(double beat);
    juce::Result scrubInSelectedPart(double localBeat);
    double tempo() const;
    juce::Result setTempo(double bpm);
    // D40 tap tempo. One tap is one beat of the meter's denominator at the playhead; from the second
    // tap of a sequence the averaged BPM goes to the tempo segment at the playhead without stopping
    // playback, and a whole sequence is one undo step. `seconds` is on the hi-res millisecond clock.
    juce::Result tapTempo(double seconds);
    int tapCount() const { return tapSequence.taps(); }
    // D41 Conductor: while on, taps during playback (not recording) follow the tempo and punch it into
    // the tempo map as ramps; stopped, they do nothing. A pass is one undo step and closes on stop, a
    // pause over 3 s, the playhead moving back before the last tap, or switching off; the original
    // tempo returns one denominator beat after the last tap.
    bool conductorEnabled() const { return conductorOn; }
    void setConductorEnabled(bool);
    // Called by the UI timer: closes a finished conductor pass and ends a D40 sequence after its pause.
    void updateTapState(double seconds);
    std::vector<conductor::Point> tempoPoints() const;
    // D42: replaces the whole tempo map as one undo step; parts and the playhead keep their beats.
    // The map must start at beat 0 with strictly increasing beats and BPM inside 20–300.
    juce::Result setTempoPoints(const std::vector<conductor::Point>&, const juce::String& undoName);
    // Fired after every tap from any source, MIDI included.
    std::function<void()> onTap;
    // The learned MIDI trigger is an application preference. Tracktion's external-controller path
    // takes only the trigger's own messages from its device; everything else reaches the tracks.
    std::optional<tap::Trigger> tapTrigger() const { return tapTriggerState; }
    void setTapTrigger(std::optional<tap::Trigger>);
    void learnTapTrigger(bool start);
    bool learningTapTrigger() const;
    std::function<void()> onTapTriggerLearned;
    // What the trigger device's MIDI thread asks, and what then reaches the message thread.
    bool tapTriggerWants(const juce::MidiMessage&) const;
    void receiveTapMidi(const juce::MidiMessage&);
    // D43: the document's meter map. Tracktion owns the settings inside the edit, so they are saved,
    // reopened and undone with the project without a schema change. A change starts a new bar where
    // it sits and snaps to a whole beat, exactly like the engine's own time signatures.
    std::vector<meter::Change> timeSignatures() const;
    meter::Change timeSignatureAt(double beat) const;
    std::vector<meter::Bar> barsInRange(double fromBeat, double toBeat) const;
    // D44: timeline rows. The rows and the two transport formats are view state saved with the
    // document; the frame rate and start timecode are document state in the edit's history. Only
    // the Timecode row reads the start: Time and Samples are elapsed from project zero.
    int rulerRows() const { return rulerRowsState; }
    juce::Result toggleRulerRow(timecode::Format);
    timecode::Format transportFormat(int field) const { return transportFormats[static_cast<size_t>(field & 1)]; }
    void setTransportFormat(int field, timecode::Format format) { transportFormats[static_cast<size_t>(field & 1)] = format; }
    timecode::Rate timecodeRate() const;
    juce::String timecodeStart() const;
    std::int64_t timecodeStartFrame() const;
    juce::Result setTimecode(timecode::Rate, const juce::String& start);
    double secondsAtBeat(double beat) const;
    double beatAtSeconds(double seconds) const;
    // The running device rate, else the last one seen (44.1 kHz before any device opened).
    double displaySampleRate() const;
    juce::String formatPosition(timecode::Format, double beat) const;
    std::optional<double> parsePosition(timecode::Format, const juce::String&) const;
    // D39: the project grid. View state like the play-start mode: saved with the document, never in
    // the history or the dirty flag. Auto resolves per surface from its own pixels per beat.
    grid::Setting gridSetting() const { return gridState; }
    void setGridSetting(grid::Setting);
    int gridValue(double beat, double pixelsPerBeat) const;
    // Zero when the grid is Free.
    double gridStep(double beat, double pixelsPerBeat) const;
    // Free returns the beat unchanged; otherwise the nearest (or preceding) target of its bar.
    double snapToGrid(double beat, double pixelsPerBeat, grid::Rounding = grid::Rounding::nearest) const;
    // Free draws 1/16 lines without snapping to them.
    std::vector<double> gridLines(double fromBeat, double toBeat, double pixelsPerBeat) const;
    juce::Result setTimeSignature(double beat, int numerator, int denominator);
    // Only a change after the first one can be removed; the document always keeps a meter at beat 0.
    juce::Result removeTimeSignature(double beat);
    // Returns false after a selected destination disappears; never reconnects automatically.
    bool checkMidiConnection();
    juce::String takeArticulationPlaybackError();
    juce::Result validateArticulationPlayback() const;
    // A composer's new document is empty (no track, no part); the starter Piano track with one
    // empty part is the fixture the session starts on before a document is chosen.
    juce::Result newComposition(bool starterPianoPart = true);
    juce::Result open(const juce::File&);
    // D97 revision (2026-11-11): the same open with Tracktion's Edit built on its EditLoader thread, so
    // the message thread keeps running (the loading screen animates). Each plugin still instantiates on
    // the message thread, one at a time. The file is read and validated here; `done` runs later on the
    // message thread with the result of the open, unless the session is gone by then. A document that
    // fails to read calls `done` before this returns and gives no handle. Keep the handle for the whole
    // load: releasing it cancels the load and waits for the loader thread.
    std::shared_ptr<tracktion::EditLoader::Handle> openAsync(const juce::File&, std::function<void(juce::Result)> done, juce::File recoveredFrom = {});
    juce::Result save(const juce::File&);
    std::vector<PartInfo> parts() const;
    juce::StringArray trackNames() const;
    // Musical channels only: the master is not a musical track and never takes a number.
    int musicalTrackCount() const;
    juce::String trackName(const juce::ValueTree&) const;
    bool trackHasParts(const juce::ValueTree&) const;
    juce::ValueTree selectedTrackIdentity() const;
    int selectedTrackIndex() const;
    juce::ValueTree trackIdentity(int index) const;
    const std::vector<juce::ValueTree>& selectedTrackIdentities() const { return trackSelection; }
    bool selectTrack(int index, bool extend = false);
    juce::ValueTree selectedPart() const;
    bool selectPart(const juce::ValueTree&);
    // D46: the part selection, in arrangement order; selectedPart() is its active member. The MIDI
    // editor shows the whole set. Saved with the document, never in the history.
    std::vector<juce::ValueTree> selectedParts() const;
    bool isPartSelected(const juce::ValueTree&) const;
    // Replaces the selection; the active part must belong to it (an invalid one takes the first).
    bool selectParts(const std::vector<juce::ValueTree>&, const juce::ValueTree& active = {});
    // Makes a selected part active, showing it if it was a ghost or hidden.
    bool setActivePart(const juce::ValueTree&);
    // Per-part editor visibility (D46): view state of the part, saved with it, never undoable.
    enum class PartVisibility { shown, ghost, hidden };
    PartVisibility partVisibility(const juce::ValueTree&) const;
    // The active part is always shown: hiding it hands the active role to the next shown part.
    juce::Result setPartVisibility(const juce::ValueTree&, PartVisibility);
    // Moves every part by the same track and beat offset in one undo step, or none of them.
    juce::Result moveParts(const std::vector<juce::ValueTree>&, int trackOffset, double beatOffset);
    // The editor frame: beats from the earliest shown or ghost part of the selection. With one part
    // it is that part's local time. notes(), addNotes(), editNotes() and deleteNotes() use it.
    double editorOriginInBeats() const;
    double editorLengthInBeats() const;
    // The part a note belongs to, or an invalid tree.
    juce::ValueTree partOfNote(const juce::ValueTree& note) const;
    // Notes of the ghost parts in the editor frame: reference only, never edited.
    std::vector<NoteEdit> ghostNotes() const;
    // Hybrid-role channels are MIDI tracks or audio tracks (D100); FX returns and subgroup buses
    // are separate roles with their own creation commands.
    using TrackRole = trackRole::Role;
    using TrackKind = trackKind::Kind;
    TrackRole role(const juce::ValueTree&) const;
    juce::Result addTrack(); // a MIDI track
    juce::Result addAudioTrack();
    juce::Result addFxTrack();
    juce::Result addBusTrack();
    // D93: several channels of one role in one undo step. Folder applies to MIDI and audio tracks only;
    // `output` is the master (invalid tree), an existing bus, or a new bus when newBus is set.
    // `kind` applies to the hybrid role (D100).
    struct NewTracks
    {
        TrackRole role = TrackRole::hybrid;
        TrackKind kind = TrackKind::midi;
        int count = 1;
        juce::String baseName;
        juce::Colour colour;
        juce::ValueTree output;
        bool newBus = false, folder = false;
    };
    juce::Result addTracks(const NewTracks&, std::vector<juce::ValueTree>* created = nullptr);
    // D93: one step — create an FX or bus channel and a post-fader 0 dB send into it from each source.
    juce::Result sendToNewChannel(const std::vector<juce::ValueTree>& sources, TrackRole destination);
    // D93: one step — create a bus named from the sources' common prefix and route their outputs to it.
    juce::Result routeToNewBus(const std::vector<juce::ValueTree>& sources);
    std::vector<juce::ValueTree> fxTracks() const;
    std::vector<juce::ValueTree> busTracks() const;
    // D29: exactly one master channel per document. It is created with the document, pinned at
    // the bottom of the sequencer, cannot be deleted and holds no clips, MIDI, instrument or sends.
    static constexpr const char* masterTrackName = "Master";
    juce::ValueTree masterTrackIdentity() const;
    bool hasMasterTrack() const;
    // The document had to gain a master (and its routes) while opening; the caller reports it and
    // the document stays modified until it is saved.
    bool masterCreatedForDocument() const { return masterCreated; }
    // Master monitoring fold: post-fader, pre-meter, saved with the document and undoable.
    bool masterMono() const;
    // D60: listening-only chains per output pair; machine state, never in the document.
    MonitorFx& monitorFx() { return *monitor; }
    // The output pair the master feeds on the current device, -1 when it has none.
    int masterOutputPair() const;
    juce::Result setMasterMono(bool);
    struct FxBus { int bus = 0; juce::ValueTree track; juce::String name; };
    // Every channel owning an aux return (FX tracks and, since D93, buses): the send destinations.
    std::vector<FxBus> fxBuses() const;
    // Send targets for a source: FX and bus channels, without itself or any that would close a loop.
    std::vector<FxBus> sendDestinations(const juce::ValueTree& source) const;
    // Channel-strip primitives shared with the D25 inspector; Tracktion owns the values.
    double trackGainDb(const juce::ValueTree&) const;
    juce::Result setTrackGainDb(const juce::ValueTree&, double db);
    double trackPan(const juce::ValueTree&) const;
    juce::Result setTrackPan(const juce::ValueTree&, double pan);
    // D56 gang: each channel moves by the same offset from its own value at the gesture start,
    // clamped to the parameter range. Inside a channel gesture the whole drag is one undo step.
    enum class ChannelParameter { gain, pan, width, trim };
    // Tracktion's volume parameter is a 0..1 fader position, which tops out at +6 dB.
    static constexpr double faderMinimumDb = -100.0, faderMaximumDb = 6.0;
    double channelValue(ChannelParameter, const juce::ValueTree&) const;
    juce::Result offsetChannels(ChannelParameter, const std::vector<std::pair<juce::ValueTree, double>>& origins, double delta);
    // Serial external audio-effect inserts before the fader (FX 1 stays the hybrid VI slot).
    juce::Array<juce::PluginDescription> effects() const;
    // beforeSlot inserts the effect before that existing slot (0..count); -1 appends after the
    // last insert, immediately before the fader. This is how a new FX lands between two others.
    juce::Result loadEffect(const juce::PluginDescription&, const juce::ValueTree&, int beforeSlot = -1);
    juce::StringArray effectNames(const juce::ValueTree&) const;
    bool effectBypassed(int slot, const juce::ValueTree&) const;
    // FX 1 on a hybrid channel is an insert like any other, so it can be bypassed too.
    bool instrumentBypassed(const juce::ValueTree&) const;
    juce::Result setInstrumentBypassed(const juce::ValueTree&, bool bypassed);
    juce::Result setEffectBypassed(int slot, const juce::ValueTree&, bool bypassed);
    // Moves an insert one position earlier (-1) or later (+1) inside the serial effect block.
    juce::Result moveEffect(int slot, const juce::ValueTree&, int delta);
    juce::Result showEffectEditor(int slot, const juce::ValueTree&);
    juce::Result removeEffect(int slot, const juce::ValueTree&);

    // D59 racks: a Tracktion RackType played by one RackInstance in the serial insert block.
    // Racks and nodes are named by EditItemID strings; the rack's own input and output nodes
    // are rackInput and rackOutput. A UI pin is MIDI (Tracktion pin 0) or an audio pair whose
    // channels are Tracktion pins first..first + count - 1.
    static inline const juce::String rackInput { "in" }, rackOutput { "out" };
    // D59.3a: `via` names the hidden outlet node whose MIDI pin 0 carries a split's zone pin.
    struct RackPin { juce::String name; bool midi = false; int first = 0, count = 2; juce::String via; bool sidechain = false; };
    struct RackNode
    {
        juce::String id, name, type;
        juce::Point<float> position; // 0..1 inside the rack's graph
        bool bypassed = false, plugin = false, missing = false;
        bool quarantined = false;      // D88
        juce::String pluginIdentifier; // D88: of a hosted plugin
        juce::String format; // "VST3" or "AudioUnit" for hosted plugins
        std::vector<RackPin> inputs, outputs;
        juce::StringArray exposed; // D59.2: plugin parameters shown as knobs on the node
        juce::String caption; // D59.5: an Empty node's template branch ("Low", "Side")
        int listRows = 0;          // D59.3b: the rows a CC Remap lists
        juce::StringArray articulationSends; // Complete Sends values determine the Split's field width.
        bool modulator = false;    // D59.4: has a mod output (LFO, Envelope, Pump)
        juce::StringArray modTargets; // D59.4: "→ Gain › Gain · +50 %", one per mod cable it sends
        bool folded = false;          // D59.4 review 3: shown as one line (view state saved with the rack)
    };
    struct RackCable
    {
        juce::String source; int sourcePin = 0;
        juce::String dest; int destPin = 0;
        bool midi = false;
        bool operator==(const RackCable& o) const
        { return source == o.source && sourcePin == o.sourcePin && dest == o.dest && destPin == o.destPin; }
    };
    struct Rack
    {
        juce::String id, name, slotName;
        int slot = 0, latencySamples = 0; // slot -1: the instrument (Plugin) slot
        bool bypassed = false, instrument = false;
        // D59.4 review 3: a folded rack is a spine in the tab. Without a stored state only a track's first rack is open.
        bool folded = false;
        std::vector<RackNode> nodes;
        std::vector<RackCable> cables;
    };
    std::vector<Rack> racks(const juce::ValueTree& track) const;
    std::optional<Rack> rack(const juce::String& rackID) const;
    // D59.4: the rack's instance, for the D58 sidechain calls that feed Rack In's SC pin.
    juce::ValueTree rackPluginState(const juce::String& rackID) const;
    // Appends an empty, transparent rack as the last insert.
    juce::Result addRack(const juce::ValueTree& track);
    // D59.3a: an instrument rack in the Plugin slot: a new transparent one on an empty slot, or the
    // slot's instrument moved (same instance) into a new rack, cabled MIDI In -> it -> Out.
    juce::Result addInstrumentRack(const juce::ValueTree& track);
    juce::Result wrapInstrumentInRack(const juce::ValueTree& track);
    juce::String instrumentRack(const juce::ValueTree& track) const;
    juce::String rackAtSlot(int slot, const juce::ValueTree& track) const;
    juce::Result renameRack(const juce::String& rackID, const juce::String& name);
    juce::Result deleteRack(const juce::String& rackID);
    bool canAddArticulationSplit(const juce::String& rackID) const;
    juce::Result addRackNode(const juce::String& rackID, const juce::String& nativeType, juce::Point<float>);
    juce::Result addRackPlugin(const juce::String& rackID, const juce::PluginDescription&, juce::Point<float>);
    juce::Result removeRackNodes(const juce::String& rackID, const juce::StringArray& nodes);
    // Copies nodes with their state and the cables among them; `created` receives the new IDs.
    juce::Result duplicateRackNodes(const juce::String& rackID, const juce::StringArray& nodes, juce::StringArray* created = nullptr);
    juce::Result moveRackNode(const juce::String& rackID, const juce::String& node, juce::Point<float>);
    // A cable between pins of the same kind that would not close a loop; one undo step.
    bool canConnectRack(const juce::String& rackID, const RackCable&) const;
    juce::Result connectRack(const juce::String& rackID, const RackCable&);
    juce::Result disconnectRack(const juce::String& rackID, const std::vector<RackCable>&);
    juce::Result setRackNodesBypassed(const juce::String& rackID, const juce::StringArray& nodes, bool bypassed);
    // D59.4 review 3: fold state of nodes and racks, saved with the rack (so with its preset) but view state:
    // never an undo step, like a controller lane's collapse.
    juce::Result setRackNodesFolded(const juce::String& rackID, const juce::StringArray& nodes, bool folded);
    juce::Result setRackFolded(const juce::String& rackID, bool folded);
    juce::Result showRackNodeEditor(const juce::String& rackID, const juce::String& node);
    // Native node values by parameter ID ("gain", "pan", "width", "wet", "split1".."split4") and
    // the plain settings "invertLeft", "invertRight" and "bands" (which prunes vanished pins).
    double rackNodeValue(const juce::String& rackID, const juce::String& node, const juce::String& key) const;
    // The newest `count` mono input samples a Crossover heard, for its live spectrum, and the rate.
    bool rackSpectrumInput(const juce::String& rackID, const juce::String& node, float* dest, int count, double& sampleRate) const;
    juce::Result setRackNodeValue(const juce::String& rackID, const juce::String& node, const juce::String& key, double value);
    // A native parameter's value (in its own units) as text with its unit: "C3", "+12 st", "-6.0 dB".
    juce::String rackValueText(const juce::String& rackID, const juce::String& node, const juce::String& key, double value) const;
    // D59.3a: the CC numbers a MIDI Filter lists (its "ccN" settings).
    juce::Array<int> rackNodeControllers(const juce::String& rackID, const juce::String& node) const;
    // D59.3b text settings: an articulation's "name3" and "trigger3" ("C0", "CC32 · 3", "PC 5", "Ch 2"),
    // a CC Remap's "map" ("1>11 2>21"). Empty when the node has no such setting. One undo step each.
    juce::String rackNodeText(const juce::String& rackID, const juce::String& node, const juce::String& key) const;
    juce::Result setRackNodeText(const juce::String& rackID, const juce::String& node, const juce::String& key, const juce::String& text);
    // D59.3b: removes one Articulation Split row (0-based) with its output and cables; later rows move up.
    // A row is its stable outlet ID. Transparent resets to the owning track colour.
    juce::Colour articulationColour(const juce::String& rackID, const juce::String& node, const juce::String& row) const;
    juce::Result setArticulationColour(const juce::String& rackID, const juce::String& node, const juce::String& row, juce::Colour);
    // Distinct random colours for every row of an Articulation Split, in one undo step.
    juce::Result randomiseArticulationColours(const juce::String& rackID, const juce::String& node);
    juce::Result removeArticulationRow(const juce::String& rackID, const juce::String& node, int row);
    // The articulation an Articulation Split plays now (-1 for another node), for its "Active" readout.
    int rackPlayingArticulation(const juce::String& rackID, const juce::String& node) const;
    int rackConfiguredArticulation(const juce::String& rackID, const juce::String& node) const;
    // D59.3b: the range of the first Range Guard on the track's instrument path, lowest and highest note.
    std::optional<std::pair<int, int>> instrumentRange(const juce::ValueTree& track) const;

    // D59.2 macros: the rack's Tracktion MacroParameterList. A mapping is a Tracktion modifier
    // assignment on a parameter of a node of the same rack; the target's base sits at its minimum,
    // so the assignment alone places it between the values at 0 % and 100 % (normalised 0..1).
    static constexpr int maximumMacros = 16, newRackMacros = 8;
    enum class MacroKind { knob, toggle, momentary };
    enum class MacroCurve { linear, equalPower, exponential, logarithmic, step };
    struct MacroMapping
    {
        juce::String node, parameter, label; // label: "Node › Parameter"
        double at0 = 0.0, at100 = 1.0;
        MacroCurve curve = MacroCurve::linear;
        bool invert = false;
    };
    struct Macro
    {
        juce::String id, name;
        MacroKind kind = MacroKind::knob;
        double value = 0.0, defaultValue = 0.0;
        bool pinned = false;
        int cc = -1, channel = 0; // learned MIDI controller, -1 none
        juce::String device;
        std::vector<MacroMapping> mappings;
    };
    struct RackParameter { juce::String id, name; };
    // A node's power switch as a mapping target (Tracktion has no parameter for it): the node is
    // on while the mapped value is at or above half way.
    static inline const juce::String nodePower { "composer.power" };
    // Bumped by every macro value change (a knob, a button, a controller): views poll it on their
    // timers and follow the values in place, without a rebuild.
    int macroValueRevision() const { return macroRevision; }
    // What a macro shows under its control: its one mapped parameter's value in that parameter's
    // units ("-6.0 dB", "On"), or its percentage when it maps none or several.
    juce::String macroValueText(const juce::String& rackID, const Macro&) const;
    std::vector<Macro> macros(const juce::String& rackID) const;
    std::optional<Macro> macro(const juce::String& rackID, const juce::String& macroID) const;
    juce::Result setMacroCount(const juce::String& rackID, int count);
    // Inside a channel gesture a whole knob drag is one undo step.
    juce::Result setMacroValue(const juce::String& rackID, const juce::String& macroID, double value);
    juce::Result resetMacro(const juce::String& rackID, const juce::String& macroID);
    juce::Result renameMacro(const juce::String& rackID, const juce::String& macroID, const juce::String& name);
    juce::Result setMacroKind(const juce::String& rackID, const juce::String& macroID, MacroKind);
    juce::Result setMacroDefault(const juce::String& rackID, const juce::String& macroID, double value);
    juce::Result setMacroPinned(const juce::String& rackID, const juce::String& macroID, bool pinned);
    // Maps over the target's whole range; the target follows the macro at once.
    juce::Result mapMacro(const juce::String& rackID, const juce::String& macroID, const juce::String& node, const juce::String& parameter);
    juce::Result setMacroMapping(const juce::String& rackID, const juce::String& macroID, int index, const MacroMapping&);
    juce::Result unmapMacro(const juce::String& rackID, const juce::String& macroID, int index);
    // The macro driving a node parameter, if any.
    juce::String macroMapping(const juce::String& rackID, const juce::String& node, const juce::String& parameter) const;
    // A parameter value in its own units ("-6.0 dB") and back, normalised 0..1.
    juce::String rackParameterText(const juce::String& rackID, const juce::String& node, const juce::String& parameter, double normalised) const;
    std::optional<double> parseRackParameter(const juce::String& rackID, const juce::String& node, const juce::String& parameter, const juce::String&) const;
    double rackParameterNormalised(const juce::String& rackID, const juce::String& node, const juce::String& parameter) const;
    juce::Result setRackParameterNormalised(const juce::String& rackID, const juce::String& node, const juce::String& parameter, double);
    // A plugin node's automatable parameters, and the ones exposed as knobs on its node.
    std::vector<RackParameter> rackParameters(const juce::String& rackID, const juce::String& node) const;
    juce::StringArray exposedParameters(const juce::String& rackID, const juce::String& node) const;
    juce::Result setExposedParameters(const juce::String& rackID, const juce::String& node, const juce::StringArray&);
    // Map mode: while armed, a parameter of the rack touched anywhere (a plugin window included) is
    // mapped to the armed macro. Empty macroID disarms.
    void armMacroMap(const juce::String& rackID, const juce::String& macroID);
    juce::String armedMacroRack() const { return mapRack; }
    juce::String armedMacro() const { return mapMacroID; }
    // MIDI learn: the next controller from any MIDI input is stored on the macro.
    void learnMacroMidi(const juce::String& rackID, const juce::String& macroID);
    juce::String learningMacro() const;
    juce::Result clearMacroMidi(const juce::String& rackID, const juce::String& macroID);
    // Delivered on the message thread: a learned controller moved its macros.
    void receiveMacroController(const juce::String& device, int channel, int controller, int value);
    std::function<void()> onMacrosChanged;
    // Pinned macros of a track's racks in chain order, and the header toggle (saved per track).
    std::vector<std::pair<juce::String, Macro>> pinnedMacros(const juce::ValueTree& track) const;
    bool pinnedMacrosShown(const juce::ValueTree& track) const;
    // Cheap enough for painting: no rack descriptions are built.
    bool hasPinnedMacros(const juce::ValueTree& track) const;
    juce::Result setPinnedMacrosShown(const juce::ValueTree& track, bool shown);

    // D61 automation (Source/ProjectSessionAutomation.cpp). A parameter is named by a key: the
    // channel's own "channel/volume", "channel/pan", "channel/width", "channel/mute", or
    // "<owner EditItemID>/<paramID>" for a send, an insert, a rack node or a rack macro. Track curves
    // are Tracktion's own, kept in the parameter's state; lanes are view state saved with the track.
    struct AutomationTarget
    {
        juce::String key, group, name; // group: "Channel", "Sends", a plugin's or a rack's name
        bool discrete = false, automated = false;
    };
    // Every automatable parameter of a channel, grouped in picker order.
    std::vector<AutomationTarget> automationTargets(const juce::ValueTree& track) const;
    std::optional<AutomationTarget> automationTarget(const juce::ValueTree& track, const juce::String& key) const;
    // A point's value is normalised 0..1 over the parameter's range; curve is Tracktion's bend, -1..1.
    struct AutomationPoint { double beat = 0, value = 0, curve = 0; };
    std::vector<AutomationPoint> automationPoints(const juce::ValueTree& track, const juce::String& key) const;
    // Replaces the whole curve (sorted, clamped, discrete values snapped) in one undo step; an empty
    // list removes it. A Width or Mute curve creates its channel stage in the same step.
    juce::Result setAutomationPoints(const juce::ValueTree& track, const juce::String& key,
                                     std::vector<AutomationPoint>, const juce::String& undoName = "Edit automation");
    // D61.2 Region automation: points that live in a part (Tracktion's absolute clip curve; inside the
    // part it wins over the Track curve). Beats are part-local, the notes' frame, inside the part. One
    // undo step; an empty list removes the part's curve. Parts carry these points when they move, copy,
    // split or go.
    std::vector<AutomationPoint> regionAutomationPoints(const juce::ValueTree& part, const juce::String& key) const;
    juce::Result setRegionAutomationPoints(const juce::ValueTree& part, const juce::String& key,
                                           std::vector<AutomationPoint>, const juce::String& undoName = "Edit region automation");
    // D61.3: several lanes' curves (a part's Region curve with part) replaced in one undo step; all or nothing.
    struct AutomationEdit { juce::ValueTree track; juce::String key; juce::ValueTree part; std::vector<AutomationPoint> points; };
    juce::Result setAutomationEdits(const std::vector<AutomationEdit>&, const juce::String& undoName);
    // A Track curve or any part's Region curve.
    bool hasAutomation(const juce::ValueTree& track, const juce::String& key) const;
    // Removes the points the lane's curve does not need (within 1 % of the range; bends and steps kept),
    // on the Track curve or, with region, on every part's Region curve. One undo step.
    juce::Result simplifyAutomation(const juce::ValueTree& track, const juce::String& key, bool region);
    // Delete and Reset remove the Track curve and every part's Region curve of the parameter.
    juce::Result deleteAutomation(const juce::ValueTree& track, const juce::String& key);
    // Removes the curve and returns the parameter to its default (0 dB, centre, 100 %, off, the plugin's
    // own default), in one undo step. The lane stays open.
    juce::Result resetAutomation(const juce::ValueTree& track, const juce::String& key);
    // The parameter's own text for a normalised value ("-3.1 dB", "on"), and back (nullopt when invalid).
    juce::String automationValueText(const juce::ValueTree& track, const juce::String& key, double normalised) const;
    std::optional<double> automationValueFromText(const juce::ValueTree& track, const juce::String& key, const juce::String&) const;
    // The value the parameter has now (following its curve while read is on), normalised.
    double automationCurrentValue(const juce::ValueTree& track, const juce::String& key) const;
    // Open lanes in order. Heights take the track range and presets (D18), default 64.
    static constexpr int automationLaneDefault = 64, automationLaneMinimum = trackHeight::minimum, automationLaneMaximum = trackHeight::maximum;
    struct AutomationLane { juce::String key; int height = automationLaneDefault; bool region = false; };
    std::vector<AutomationLane> automationLanes(const juce::ValueTree& track) const;
    // Opens (or keeps) the lane last and shows the track's lanes; a Width or Mute lane creates its
    // stage, one undo step. Hiding a lane keeps its curve playing.
    juce::Result addAutomationLane(const juce::ValueTree& track, const juce::String& key);
    juce::Result hideAutomationLane(const juce::ValueTree& track, const juce::String& key);
    juce::Result setAutomationLaneHeight(const juce::ValueTree& track, const juce::String& key, int height);
    // The curve's colour (lines and points; the header keeps the track's): transparent follows the track.
    // One undo step; a hidden lane keeps it, with its height.
    juce::Colour automationLaneColour(const juce::ValueTree& track, const juce::String& key) const;
    juce::Result setAutomationLaneColour(const juce::ValueTree& track, const juce::String& key, juce::Colour);
    // Distinct random colours for every open automation lane of these tracks, in one undo step.
    juce::Result randomiseAutomationLaneColours(const std::vector<juce::ValueTree>& tracks);
    // Opens a lane for every parameter with a curve.
    juce::Result showAutomatedLanes(const juce::ValueTree& track);
    bool automationLanesShown(const juce::ValueTree& track) const;
    juce::Result setAutomationLanesShown(const juce::ValueTree& track, bool shown);
    int automatedParameterCount(const juce::ValueTree& track) const;
    // Region | Track (view state, no undo step). A new lane is Track; Region lanes also show in the roll.
    bool automationLaneRegion(const juce::ValueTree& track, const juce::String& key) const;
    juce::Result setAutomationLaneRegion(const juce::ValueTree& track, const juce::String& key, bool region);
    // Lane read (R): off, the Track and Region curves are bypassed and the parameter stays where it is
    // put. One undo step.
    bool automationLaneRead(const juce::ValueTree& track, const juce::String& key) const;
    juce::Result setAutomationLaneRead(const juce::ValueTree& track, const juce::String& key, bool read);
    // Global read: an engine setting, not the document's.
    bool automationRead() const;
    void setAutomationRead(bool);
    // D62 record modes: one per channel (Tracktion's track AutomationMode, saved with the track, one
    // undo step). Outside Read, a channel writes while the transport plays: Touch while a control is held
    // (a MIDI controller or a typed value: until 500 ms after its last move), then the curve returns with
    // the glide; Latch from the first move to stop; Write every lane from play to stop, then Latch. A
    // moved parameter without a lane gets one. The pass lands at stop in one undo step, thinned, on the
    // lane's Track curve or, for a Region lane, in the parts under it. Global read off writes nothing.
    tracktion::AutomationMode automationMode(const juce::ValueTree& track) const;
    juce::Result setAutomationMode(const std::vector<juce::ValueTree>& tracks, tracktion::AutomationMode);
    juce::Result cycleAutomationMode(const std::vector<juce::ValueTree>& tracks);
    juce::Result setAllAutomationRead();
    static juce::String automationModeName(tracktion::AutomationMode);
    // Writing now (an empty key: any lane of the channel), and the runs written so far in this pass, in
    // project beats, for the lanes' live stroke.
    bool automationWriting(const juce::ValueTree& track, const juce::String& key = {}) const;
    std::vector<std::vector<AutomationPoint>> automationWriteRuns(const juce::ValueTree& track, const juce::String& key) const;
    // The Touch glide back to the curve (also Latch's at stop), an application setting.
    static constexpr int automationGlideDefaultMs = 250, automationGlideMaximumMs = 2000;
    int automationGlideMs() const;
    juce::Result setAutomationGlideMs(int milliseconds);
    // A pass's messages (a new lane, Write now Latch, Region refused, read off); the surfaces poll the rest.
    std::function<void(const juce::String&)> onAutomationStatus;
    // Tests drive the pass's playhead (seconds) with this clock instead of the transport's; the pass then
    // ends only with stop().
    std::function<double()> automationClock;
    // The last parameter moved by hand (a control or a plugin window) on a channel: track and key.
    std::optional<std::pair<juce::ValueTree, juce::String>> lastTouchedParameter() const;
    // The key of a channel's send level to aux bus `bus` (empty when there is no such send).
    juce::String sendAutomationKey(const juce::ValueTree& track, int bus) const;
    // The key of a rack macro, and of a rack node's parameter (empty when they no longer exist).
    juce::String macroAutomationKey(const juce::String& rackID, const juce::String& macroID) const;
    static juce::String nodeAutomationKey(const juce::String& node, const juce::String& parameter) { return node + "/" + parameter; }

    // D59.4 modulation (Source/Modulation.h): a mod cable from an LFO, Envelope or Pump node to a
    // control of a node of the same rack (a node parameter, an exposed plugin parameter, another
    // modulator's control); macros and the morph take none. The amount is bipolar, -1..1 of the
    // target's range; sources add up and clamp. One undo step per edit.
    struct Modulation
    {
        juce::String source, sourceName; // the modulator node
        juce::String node, parameter, label; // label: "Strings Hi › Expression"
        double amount = 0.5;
        MacroCurve curve = MacroCurve::linear;
        bool invert = false;
    };
    std::vector<Modulation> modulations(const juce::String& rackID) const;
    // False for a missing source or target, a modulator's own control, a node's power, a macro or the
    // morph, or a cable that would close a modulation loop.
    bool canModulate(const juce::String& rackID, const juce::String& source, const juce::String& node, const juce::String& parameter) const;
    juce::Result modulate(const juce::String& rackID, const juce::String& source, const juce::String& node, const juce::String& parameter);
    juce::Result setModulation(const juce::String& rackID, const Modulation&);
    juce::Result unmodulate(const juce::String& rackID, const juce::String& source, const juce::String& node, const juce::String& parameter);
    // A modulated control's normalised base (where its knob sits), live value and summed swing.
    struct ModulationView { double base = 0.0, live = 0.0, low = 0.0, high = 0.0; };
    std::optional<ModulationView> modulationView(const juce::String& rackID, const juce::String& node, const juce::String& parameter) const;

    // D59.4 snapshots: A and B hold every macro's value; the morph (0 = A, 1 = B) sets the macros
    // between them, knobs linearly, toggles and momentary buttons at 50 %. It lives on a hidden node
    // (`node`) made by the first Store, so automation reaches it (node, "morph"); pinned,
    // it shows in the macro lane as the macro `morphMacro`. A macro moved by hand keeps its value
    // until the morph moves again.
    static inline const juce::String morphMacro { "composer.morph" };
    struct Snapshots { juce::String node; bool storedA = false, storedB = false, pinned = false; double morph = 0.0; };
    Snapshots snapshots(const juce::String& rackID) const;
    juce::Result storeSnapshot(const juce::String& rackID, bool b);
    // Joins a channel gesture when one is open (a fader drag is one undo step).
    juce::Result setMorph(const juce::String& rackID, double value);
    juce::Result setMorphPinned(const juce::String& rackID, bool pinned);
    // An automated morph moves the macros, on a 20 Hz timer, without undo steps.
    void followMorphs();

    // D59.5 rack presets. A preset is the rack's whole Tracktion tree (nodes and their state, positions,
    // cables, macros and mappings, mod cables, snapshots, pins, fold state) in a COMPOSERRACK wrapper that
    // records its kind. Loading remaps every ID, so one preset loads any number of times. The files live
    // in Source/PresetLibrary.h; templates are presets built here from native nodes and Empty nodes.
    static inline const juce::Identifier rackPresetType { "COMPOSERRACK" };
    juce::ValueTree rackPreset(const juce::String& rackID) const;
    static bool presetIsInstrument(const juce::ValueTree& preset);
    static juce::StringArray rackTemplates();
    static juce::ValueTree rackTemplate(const juce::String& name);
    // An effect preset becomes a new rack at the end of the chain, an instrument preset the Plugin slot's
    // rack (an occupied slot fails unless `replaceInstrument`). With `fill`, the preset takes that empty
    // rack's place instead. `created` receives the new rack's ID. One undo step.
    // `inOpenTransaction`: joins the caller's undo step instead of opening its own (a new track with its rack).
    juce::Result loadRackPreset(const juce::ValueTree& track, const juce::ValueTree& preset, const juce::String& fill = {},
                                bool replaceInstrument = false, juce::String* created = nullptr, bool inOpenTransaction = false);
    // A rack with no node of its own (snapshots aside): a preset dropped on it fills it.
    bool rackIsEmpty(const juce::String& rackID) const;
    // An installed plugin takes a node's place (an Empty node, or a missing plugin): its position and the
    // cables whose pins it has. The old node's state goes. One undo step.
    juce::Result replaceRackNode(const juce::String& rackID, const juce::String& node, const juce::PluginDescription&);
    // A plugin node of the rack dropped on an Empty node moves there and takes the Empty's cables.
    juce::Result placeOnEmptyNode(const juce::String& rackID, const juce::String& empty, const juce::String& pluginNode);
    // Where presets are kept (~/Music/Composer DAW/Racks unless a check moves it).
    juce::File rackLibraryRoot() const;
    void setRackLibraryRoot(const juce::File&);

    // D94 track presets. A preset is one channel, or a folder with its bus, its members and its nested
    // folders: each channel's own Tracktion tree without parts, mute or solo, the racks it plays and the
    // folder definitions. Sends and outputs to channels outside the preset are kept by name and role.
    static inline const juce::Identifier trackPresetType { "COMPOSERTRACK" };
    // A folder's bus channel saves its folder. Invalid for the master or a missing track.
    juce::ValueTree trackPreset(const juce::ValueTree& track, const juce::String& folder = {}) const;
    // Inserts the preset before the channel at beforeTrackIndex (channelTracks order), in `folder`; a lone
    // FX or bus joins the pinned block. Every ID is new, so a preset loads any number of times. Sends and
    // outputs reconnect to a channel of the same name and role, else go (outputs to the master) and
    // `missing` names them. One undo step; `created` receives the channels in order.
    juce::Result loadTrackPreset(const juce::ValueTree& preset, int beforeTrackIndex, const juce::String& folder = {},
                                 juce::StringArray* missing = nullptr, std::vector<juce::ValueTree>* created = nullptr,
                                 bool ownStep = true); // false: inside the caller's undo step
    // "Track", "FX", "Bus", "Folder · 5" or "Bus · 2", from the root's attributes (a file's head is enough).
    static juce::String trackPresetCaption(const juce::String& kind, int count);
    juce::File trackLibraryRoot() const;
    void setTrackLibraryRoot(const juce::File&);
    // D94: a new MIDI track named after the instrument at the drop point (one undo step), then the
    // instrument through the asynchronous loader.
    juce::Result addInstrumentTrack(const juce::PluginDescription&, int beforeTrackIndex, const juce::String& folder = {});
    // D94: a rack template or preset dropped on empty space: a new MIDI track named `name`, at the
    // index and folder, holding the rack (an instrument preset in its Plugin slot). One undo step.
    juce::Result addTrackWithRack(const juce::ValueTree& preset, const juce::String& name, int beforeTrackIndex,
                                  const juce::String& folder = {}, juce::String* created = nullptr);
    // D94: the browser's per-user view state (width, segment) and the favourite plugins.
    struct BrowserView { int width = 248; int segment = 0; };
    BrowserView browserView() const;
    void setBrowserView(BrowserView);
    juce::StringArray favouritePlugins() const; // PluginDescription::createIdentifierString()
    void setFavouritePlugin(const juce::PluginDescription&, bool favourite);
    // UI10.7 (per-user): the last eight plugins loaded from a picker, newest first, and the format a
    // plugin installed in several formats loads by default ("AudioUnit" or "VST3").
    juce::StringArray recentPlugins() const;
    void noteRecentPlugin(const juce::PluginDescription&);
    juce::String preferredPluginFormat() const;
    void setPreferredPluginFormat(const juce::String& format);

    // Input trim is a channel gain stage before the instrument and the inserts, not the fader.
    // The stage is created on the first non-default value and persists with the track.
    static constexpr double trimMinimumDb = -24.0, trimMaximumDb = 24.0;
    double inputTrimDb(const juce::ValueTree&) const;
    bool hasInputTrimStage(const juce::ValueTree&) const;
    juce::Result setInputTrimDb(const juce::ValueTree&, double db);
    // Stereo width is the mid/side partner of pan, shown as 0-100 %: 0 % = mono,
    // 100 % = the untouched stereo image. Like the trim it is a lazily created channel stage
    // that persists with the track.
    static constexpr double minimumWidth = 0.0, maximumWidth = 1.0;
    double trackWidth(const juce::ValueTree&) const;
    bool hasWidthStage(const juce::ValueTree&) const;
    juce::Result setTrackWidth(const juce::ValueTree&, double width);
    // Post-fader peak levels from the channel's own Tracktion LevelMeterPlugin. The caller owns
    // ballistics, hold and clipping display; these are raw dB values read on the message thread.
    struct MeterReading
    {
        double leftDb = -100.0, rightDb = -100.0;
        bool clipped = false;
    };
    // Each reader (0 the channel strip, 1 the D55 header meter) has its own client, so readers
    // never steal each other's peaks.
    MeterReading trackMeter(const juce::ValueTree&, int reader = 0);
    // Display ballistics on the -60..+6 dB scale shared by the strip and the header meters.
    struct MeterBallistics
    {
        static float fraction(double db)
        {
            return std::isfinite(db) ? juce::jlimit(0.0f, 1.0f, static_cast<float>((db + 60.0) / 66.0)) : 0.0f;
        }
        float peakL = 0, peakR = 0, holdL = 0, holdR = 0;
        int holdTicksL = 0, holdTicksR = 0;
        void update(const MeterReading& reading)
        {
            const auto one = [](double db, float& peak, float& hold, int& holdTicks)
            {
                const auto value = fraction(db);
                peak = juce::jmax(value, peak - 0.05f);
                if (value >= hold) { hold = value; holdTicks = 24; }
                else if (holdTicks > 0) --holdTicks;
                else hold = juce::jmax(0.0f, hold - 0.03f);
            };
            one(reading.leftDb, peakL, holdL, holdTicksL);
            one(reading.rightDb, peakR, holdR, holdTicksR);
        }
    };
    // Aux sends to FX returns. Bus numbers match the FX track's Aux Return plugin.
    struct SendInfo
    {
        int bus = 0;
        juce::String destination;
        double levelDb = 0;
        bool enabled = true, preFader = false, resolved = true;
    };
    std::vector<SendInfo> sends(const juce::ValueTree&) const;
    juce::Result setSend(const juce::ValueTree& source, int bus, bool enabled, double levelDb, bool preFader);
    juce::Result removeSend(const juce::ValueTree& source, int bus);
    // D58 sidechain: plugins are named by their Tracktion plugin state. Sources are hybrid
    // channels other than the plugin's own; several are summed by a hidden bus the plugin owns.
    struct SidechainSource
    {
        juce::ValueTree track;
        juce::String name;
        bool linked = false, enabled = true, preFader = false;
        bool available = true;           // false for the plugin's own channel and loop-making sources
    };
    bool canSidechain(const juce::ValueTree& plugin) const;
    std::vector<SidechainSource> sidechainSources(const juce::ValueTree& plugin) const;
    // Links, updates or (linked = false) unlinks one source, as one undo step.
    juce::Result setSidechainSource(const juce::ValueTree& plugin, const juce::ValueTree& source, bool linked,
                                    bool preFader = false, bool enabled = true);
    juce::Result clearSidechain(const juce::ValueTree& plugin);
    // Off keeps the bus and its sends; the sidechain is "on" while the plugin points at its bus.
    bool hasSidechainSources(const juce::ValueTree& plugin) const;
    bool sidechainOn(const juce::ValueTree& plugin) const;
    juce::Result setSidechainOn(const juce::ValueTree& plugin, bool on);
    // The plugin's sidechain input buses by name and the one the summed sources reach.
    juce::StringArray sidechainInputs(const juce::ValueTree& plugin) const;
    int sidechainInput(const juce::ValueTree& plugin) const;
    juce::Result setSidechainInput(const juce::ValueTree& plugin, int input);
    // Names of the enabled sources an insert hears right now: empty while off or unlinked.
    juce::StringArray effectSidechainSources(int slot, const juce::ValueTree& track) const;
    juce::ValueTree effectPluginState(int slot, const juce::ValueTree& track) const;
    // Output routing: a track feeds the master (default/hardware) or one subgroup bus.
    std::vector<juce::ValueTree> busDestinations(const juce::ValueTree& source) const;
    juce::ValueTree trackOutputDestination(const juce::ValueTree& source) const;
    juce::Result setTrackOutput(const juce::ValueTree& source, const juce::ValueTree& bus);
    juce::Result resetTrackOutput(const juce::ValueTree& source);
    // True when the saved destination no longer resolves after a reopen or deletion.
    bool trackOutputUnresolved(const juce::ValueTree&) const;
    // Re-applies every recorded channel destination. Tracktion names a track output by ordinal
    // position, so inserting, moving or deleting a channel can silently re-point saved routes.
    void reconcileRouting();
    // Sources a delete would cut: routed tracks for a bus, sends for an FX return.
    juce::StringArray incomingRoutingSources(const juce::ValueTree& target) const;
    // D100: MIDI parts go on MIDI tracks only; MIDI and audio tracks both hold parts and have an input.
    bool canAcceptMidiParts(const juce::ValueTree&) const;
    bool canHoldParts(const juce::ValueTree&) const;
    // Visual folders and explicit bus folders (D27).
    struct FolderInfo
    {
        juce::String id, name, parent;
        juce::Colour colour;
        juce::ValueTree bus;             // invalid for a visual-only folder
        bool hasBus() const { return bus.isValid(); }
    };
    std::vector<FolderInfo> folders() const;
    FolderInfo folder(const juce::String& id) const;
    juce::String trackFolder(const juce::ValueTree& track) const;
    std::vector<juce::ValueTree> folderTracks(const juce::String& folder) const;
    // Every channel inside the folder, including the members of nested folders.
    std::vector<juce::ValueTree> folderTracksDeep(const juce::String&) const;
    // One undoable gesture: move a channel to a position and set its folder membership.
    juce::Result placeTrack(const juce::ValueTree&, int beforeTrackIndex, const juce::String& folder);
    std::vector<juce::String> childFolders(const juce::String& folder) const;
    juce::Result createFolder(const juce::String& name, const std::vector<juce::ValueTree>& members);
    juce::Result renameFolder(const juce::String&, const juce::String& name);
    juce::Result setFolderColour(const juce::String&, juce::Colour);
    juce::Result setFolderParent(const juce::String&, const juce::String& parent);
    juce::Result moveTracksToFolder(const std::vector<juce::ValueTree>&, const juce::String& folder);
    // Keeps the member tracks; a bus folder restores the saved child outputs first.
    juce::Result removeFolder(const juce::String&);
    juce::Result deleteFolderWithContents(const juce::String&);
    // Converting to a bus is a routing change and reports exactly which outputs move.
    juce::String folderOutputPreview(const juce::String&) const;
    juce::Result convertFolderToBus(const juce::String&);
    // Refuses instead of guessing when children or the bus changed since conversion.
    juce::String folderConversionConflicts(const juce::String&) const;
    juce::Result convertFolderToVisual(const juce::String&);
    // A visual folder's own row height (a bus folder's row is its bus channel's); saved, undoable.
    int folderHeight(const juce::String&) const;
    juce::Result setFolderHeight(const juce::String&, int logicalPixels);
    bool folderCollapsed(const juce::String&) const;
    void setFolderCollapsed(const juce::String&, bool collapsed);
    // D50: root channels and root folders pinned to a sticky block above the scrolling rows.
    // Saved and undoable; a folder member follows its folder and cannot be pinned alone.
    bool pinnedTop(const juce::ValueTree& track) const;
    bool folderPinnedTop(const juce::String&) const;
    juce::Result setPinnedTop(const std::vector<juce::ValueTree>& tracks, const std::vector<juce::String>& folders, bool pinned);
    // D53: the arrangement track. Welded (the default, one global switch) blocks carry the parts
    // inside them: parts crossing a block edge are split there, and delete/insert/duplicate ripple
    // the later parts and blocks. Tempo, meter and markers never move. Loose blocks move alone.
    std::vector<arrangementTrack::Block> arrangementBlocks() const;
    bool arrangementWelded() const;
    juce::Result setArrangementWelded(bool);
    // Lane visibility: saved with the document, not undoable.
    bool arrangementTrackShown() const;
    void setArrangementTrackShown(bool);
    juce::Result addArrangementBlock(double start, double end, const juce::String& name, int* createdId = nullptr);
    juce::Result renameArrangementBlock(int id, const juce::String& name);
    juce::Result setArrangementBlockColour(int id, juce::Colour);
    // Edges only: content never follows a resize.
    juce::Result resizeArrangementBlock(int id, double start, double end);
    juce::Result moveArrangementBlock(int id, double newStart, bool copy);
    juce::Result deleteArrangementBlock(int id);
    juce::Result insertArrangementBlock(double at, double length, const juce::String& name);
    // A copy right after the block; welded, the later parts and blocks make room.
    juce::Result duplicateArrangementBlock(int id);
    // The playlist: block ids in play order, repeats allowed. Flatten writes the sequence into the
    // timeline as a linear song and removes the blocks, in one undo step.
    std::vector<int> playlist() const;
    juce::Result setPlaylist(const std::vector<int>&);
    bool playlistPlayback() const { return playlistOn; }
    // Play locates to the first entry and starts the transport; Stop (or any transport stop) ends it.
    juce::Result startPlaylist();
    void stopPlaylist();
    // The entry being played, -1 when the playlist is not playing.
    int playlistCurrentEntry() const { return playlistOn ? playlistEntry : -1; }
    void followPlaylist();
    juce::Result flattenPlaylist();
    // D54: hidden channels leave the arrangement rows but keep playing; saved and undoable.
    bool trackHidden(const juce::ValueTree&) const;
    juce::Result setTracksHidden(const std::vector<juce::ValueTree>&, bool hidden);
    // Ten named view presets in the document: the hidden channels plus the collapsed folders.
    static constexpr int viewPresetCount = 10;
    struct ViewPreset { int slot = 0; juce::String name; };
    std::vector<ViewPreset> viewPresets() const;
    juce::Result saveViewPreset(int slot, const juce::String& name);
    // Visibility is one undo step; folder collapse stays view state.
    juce::Result recallViewPreset(int slot);
    juce::String selectedFolder() const { return selectedFolderID; }
    void selectFolder(const juce::String&);
    // Selected folder, else the folder of the selected channel.
    juce::String folderTarget() const;
    void clearTrackSelection();
    int trackHeight(const juce::ValueTree&) const;
    juce::Result setTrackHeight(const juce::ValueTree&, int logicalPixels);
    // D48: several heights in one undo step.
    juce::Result setTrackHeights(const std::vector<std::pair<juce::ValueTree, int>>&);
    // D49: inline note editing and its velocity lane, per MIDI-capable track. View state: saved with
    // the track, never undoable, no schema bump; other tracks are ignored.
    bool inlineEditing(const juce::ValueTree&) const;
    bool inlineVelocityLane(const juce::ValueTree&) const;
    void setInlineEditing(const std::vector<juce::ValueTree>&, bool on);
    void setInlineVelocityLane(const std::vector<juce::ValueTree>&, bool on);
    // Height of the inline velocity lane in logical pixels, dragged by its top edge; same view state.
    static constexpr int inlineVelocityDefault = 24, inlineVelocityMinimum = 8, inlineVelocityMaximum = 200;
    int inlineVelocityHeight(const juce::ValueTree&) const;
    void setInlineVelocityHeight(const juce::ValueTree&, int height);
    bool trackMuted(const juce::ValueTree&) const;
    bool trackSoloed(const juce::ValueTree&) const;
    juce::Result setTrackState(const std::vector<juce::ValueTree>&, bool solo, bool enabled);
    void beginTrackStateGesture(bool solo);
    void endTrackStateGesture();
    // One undo step for a whole fader/trim drag: nested setters join the open transaction.
    void beginChannelGesture(const juce::String& name);
    void endChannelGesture();
    // Effective track colour: the raw Tracktion colour when a valid custom one exists,
    // otherwise the established default. Missing/invalid (transparent) values fall back.
    // D52: the track's own colour, else the nearest coloured folder's, else the default.
    juce::Colour trackColour(const juce::ValueTree&) const;
    bool trackHasCustomColour(const juce::ValueTree&) const;
    // Own or inherited from a folder: the header and strip show it.
    bool trackHasColour(const juce::ValueTree&) const;
    juce::Result setTrackColour(const juce::ValueTree&, const juce::Colour&);
    juce::Result resetTrackColour(const juce::ValueTree&);
    // Distinct random colours for these tracks, in one undo step.
    juce::Result randomiseTrackColours(const std::vector<juce::ValueTree>&);
    juce::Result renameTrack(const juce::ValueTree&, const juce::String&);
    juce::Result deleteTrack(const juce::ValueTree&);
    // Deleting a bus or FX return with incoming routes requires an explicit disconnect.
    juce::Result deleteTracks(const std::vector<juce::ValueTree>&, bool disconnectIncoming = false);
    juce::Result addPart(int track, double start, double length = 16);
    // Gesture batch: one Tracktion transaction for a paint or erase stroke.
    struct PartSpec { int track = 0; double start = 0, length = 16; };
    juce::Result addParts(const std::vector<PartSpec>&);
    juce::Result deleteParts(const std::vector<juce::ValueTree>&);
    juce::Result movePart(const juce::ValueTree&, int track, double start);
    // D34: move only the end; notes keep their musical positions and may never be cut off.
    juce::Result resizePart(const juce::ValueTree&, double length);
    juce::Result copyPart(const juce::ValueTree&);
    bool canPastePart() const { return partClipboard.has_value(); }
    juce::Result pastePart(int track, double start);
    juce::Result duplicatePart(const juce::ValueTree&);
    juce::Result deletePart(const juce::ValueTree&);
    juce::Result renamePart(const juce::ValueTree&, const juce::String&);
    // D05 audio parts. They share the arrangement's part operations above (select, move, resize, split,
    // copy, paste, duplicate, delete, rename); only the MIDI editor and note operations skip them.
    struct AudioPartView
    {
        juce::String reference;  // as stored: "Audio/<file>" inside the package
        juce::File file;         // resolved against the media root
        double startSeconds = 0, lengthSeconds = 0, offsetSeconds = 0, sourceSeconds = 0;
        bool missing = false;
        // D70: the fades as they play (seconds, Tracktion's curves), and the overlap with the audio part that
        // crossfades into this one's start (overlapIn) or out of its end (overlapOut); 0 when that edge is
        // free. An overlapped edge whose fade is 0 is a removed crossfade: the two parts sum there.
        double fadeInSeconds = 0, fadeOutSeconds = 0, overlapInSeconds = 0, overlapOutSeconds = 0;
        tracktion::AudioFadeCurve::Type fadeInShape = tracktion::AudioFadeCurve::convex, fadeOutShape = tracktion::AudioFadeCurve::convex;
        // D71: how long the part plays its audio against the file (1.25 = 125 %, slower). The offset and
        // sourceSeconds (the whole file) are in the part's stretched time; the file's own seconds are those
        // divided by stretch. While a changed stretch is being prepared the part plays silent.
        double stretch = 1;
        bool preparing = false;
        float prepared = 0; // 0…1 while preparing
        // D72: the visible region plays backwards (Tracktion renders a reversed copy; preparing until it exists),
        // and the part's gain in dB (Normalise; 0 = unity).
        bool reversed = false;
        double gainDb = 0;
        // D87: the ARA plugin the part is edited in (empty outside ARA), and why it is not live ("is not
        // installed", "is quarantined"; empty when it is). A part with a problem plays its original file.
        juce::String araPlugin, araProblem;
        // The ARA plugin a rendered part came from, while Edit with that plugin can still bring its edits back.
        juce::String araRenderedFrom;
        // D73: the part has warp markers; warpPending: its copy (D75: warped or stretched) is being rendered while
        // the previous one plays (`prepared` gives the progress).
        bool warped = false, warpPending = false;
        // A part that plays a prepared copy (warped or stretched, D75): its original file, its length and markers;
        // views draw it through the map and the stretch at once. originalSeconds is 0 for a part playing its file.
        juce::File originalFile;
        double originalSeconds = 0;
        std::vector<audioQuantise::Marker> warpMarkers;
        // D75: the mode the part plays with, and whether it is the part's own (not Auto).
        stretch::Mode stretchMode = stretch::Mode::polyphonic;
        bool stretchModeOwn = false;
    };
    std::optional<AudioPartView> audioPart(const juce::ValueTree&) const;
    // D70: an audio part's view as moving `moving` by trackOffset tracks and beatOffset beats would leave it: its
    // start and the crossfades the move forms, changes or ends, as the move's reconciliation will write them. A
    // drag preview: the move itself is not validated.
    std::optional<AudioPartView> audioPartMoved(const juce::ValueTree& part, const std::vector<juce::ValueTree>& moving,
                                                int trackOffset, double beatOffset) const;
    bool isAudioPart(const juce::ValueTree& identity) const { return audioPart(identity).has_value(); }
    // Every selected part, MIDI and audio, in arrangement order. selectedParts() keeps the MIDI ones.
    std::vector<juce::ValueTree> selectedArrangementParts() const;
    // The part the arrangement's part keys act on: the active MIDI part, else the first selected audio part.
    juce::ValueTree activeArrangementPart() const;
    // D05 trim of an audio part's left edge: the start moves and the offset into the file follows, so the
    // audio stays where it is in time. Never before the file's start, never past the part's end.
    juce::Result trimPartStart(const juce::ValueTree&, double startBeat);
    // D70 fades and crossfades. A fade's length is clamped so the two fades never exceed the part; an edge
    // that is part of a crossfade has no fade of its own (its length is the overlap). One undo step each.
    juce::Result setAudioFade(const juce::ValueTree& part, bool fadeIn, double seconds);
    enum class FadeEdge { in, out, crossfade };
    // The shape of the fade in, fade out or crossfade of the given audio parts that have one; a crossfade
    // takes Convex (Equal power) or Linear (Equal gain) and sets both of its sides.
    juce::Result setAudioFadeShape(const std::vector<juce::ValueTree>& parts, FadeEdge, tracktion::AudioFadeCurve::Type);
    bool hasAudioFade(const std::vector<juce::ValueTree>& parts, FadeEdge) const;
    // The one crossfade into the start of `part` (the arrangement's Option-drag on it), both of its sides.
    juce::Result setCrossfadeShape(const juce::ValueTree& part, tracktion::AudioFadeCurve::Type);
    // The shape the given parts share on that edge, for the menu's ticks; none when they differ or have none.
    std::optional<tracktion::AudioFadeCurve::Type> audioFadeShape(const std::vector<juce::ValueTree>& parts, FadeEdge) const;
    // Fade In to Playhead / Fade Out from Playhead on the selected audio parts the playhead is inside.
    juce::Result fadeToPlayhead(bool fadeIn);
    bool canFadeToPlayhead(bool fadeIn) const;
    // Removes the fades and crossfades of the given audio parts; a removed crossfade's overlap sums.
    juce::Result removeAudioFades(const std::vector<juce::ValueTree>& parts);
    bool canRemoveAudioFades(const std::vector<juce::ValueTree>& parts) const;
    // Crossfades each pair of the given audio parts that touch or overlap on one track; touching parts are
    // extended over each other by half of crossfadeSelectedSeconds each way, as far as their files allow.
    static constexpr double crossfadeSelectedSeconds = 0.020;
    juce::Result crossfadeAudioParts(const std::vector<juce::ValueTree>& parts);
    // D71 part-edge time stretch. The ratio is new length / old length; every part is anchored at its end
    // (fromLeft) or its start. MIDI parts scale their content in beats (notes, controllers, takes and comp,
    // articulation directions, region automation) and keep no ratio; an audio part keeps its total ratio (D75:
    // composerStretch) and plays a copy prepared through its stretch mode (an ARA part: its plugin stretches, at
    // Tracktion's speed ratio), and its fades scale. One undo step.
    static constexpr double minimumStretch = 0.25, maximumStretch = 4.0;
    struct StretchLimits { double low = 1, high = 1; juce::String refusal; };
    // The gesture ratios the given parts accept together (an audio part's total stays within 25–400 %), or why
    // they cannot be stretched.
    StretchLimits stretchLimits(const std::vector<juce::ValueTree>& parts, bool fromLeft) const;
    juce::Result stretchParts(const std::vector<juce::ValueTree>& parts, double ratio, bool fromLeft);
    // Reset Stretch: the given audio parts back to 100 %, start fixed, fades scaled back, clamped to the file.
    juce::Result resetStretch(const std::vector<juce::ValueTree>& parts);
    bool canResetStretch(const std::vector<juce::ValueTree>& parts) const;
    // D75 stretch modes (Specs/D75-Audio-Stretch-Algorithms.md). A part or a track without a mode of its own is
    // Auto: a part follows its track, a track the project; the project always has one (Polyphonic until chosen).
    // Each setter is one undo step; parts that follow a changed default prepare their audio again, playing the
    // previous copy meanwhile. Not on ARA parts (their plugin stretches) nor while recording.
    std::optional<stretch::Mode> partStretchMode(const juce::ValueTree& part) const;   // nullopt: Auto
    std::optional<stretch::Mode> trackStretchMode(const juce::ValueTree& track) const; // nullopt: Auto
    stretch::Mode projectStretchMode() const;
    stretch::Mode effectiveStretchMode(const juce::ValueTree& part) const;
    stretch::Mode effectiveTrackStretchMode(const juce::ValueTree& track) const;
    // The parts a mode can be set on (plain audio parts), or why none can.
    juce::String stretchModeRefusal(const std::vector<juce::ValueTree>& parts) const;
    juce::Result setPartStretchMode(const std::vector<juce::ValueTree>& parts, std::optional<stretch::Mode>);
    // What a default change did, for the status row: stretched or warped parts that follow it, those preparing a new
    // copy (the others had theirs on disk) and those keeping a mode of their own.
    struct StretchModeChange { int following = 0, preparing = 0, ownMode = 0; };
    juce::Result setTrackStretchMode(const std::vector<juce::ValueTree>& tracks, std::optional<stretch::Mode>, StretchModeChange* = nullptr);
    juce::Result setProjectStretchMode(stretch::Mode, StretchModeChange* = nullptr);
    // An audio part's total edge stretch (1 = none), and the file its markers and stretch refer to (its source,
    // unless it plays a prepared copy of it).
    static double stretchRatioOf(const tracktion::WaveAudioClip&);
    static juce::String originalReferenceOf(const tracktion::WaveAudioClip&);
    // Writes the part's ratio; Tracktion's speed follows it only in ARA (live or dormant), where Tracktion stretches.
    static void setStretchRatio(tracktion::WaveAudioClip&, double ratio, juce::UndoManager*);
    // D73 audio quantise (Specs/D73-Audio-Quantise.md). Transients and warp markers are in the part's original
    // file seconds ("source"); the part plays a warped copy of that file, rendered off the message thread
    // (preparing until it exists). Part seconds count from the part's start, through its offset, D71 stretch,
    // D72 reverse and the warp map.
    struct Transient { double seconds = 0; bool hand = false; float peak = 1; };
    // The transients used: hand-placed ones and the detected candidates whose peak reaches the part's threshold.
    std::vector<Transient> transients(const juce::ValueTree& part) const;
    // The detected candidates below the threshold (drawn grey; raising or lowering the threshold detects nothing).
    std::vector<Transient> ignoredTransients(const juce::ValueTree& part) const;
    double transientThreshold(const juce::ValueTree& part) const; // dB of the file's level, -60…0
    // Live while dragging (`undoable` false), then once with undo when the drag ends.
    void setTransientThreshold(const juce::ValueTree& part, double db, bool undoable);
    // Guide parts give the transients of a quantize group; several are merged. One undo step.
    bool isGuidePart(const juce::ValueTree& part) const;
    juce::Result setGuideParts(const std::vector<juce::ValueTree>& parts, bool guide);
    bool detectingTransients(const juce::ValueTree& part) const;
    float transientProgress(const juce::ValueTree& part) const;
    // Find markers: detects the candidates in the background; the detected ones are replaced when it finishes, hand
    // edits kept. Not an undo step: the detection is derived from the file. A part is never detected on its own.
    juce::Result detectTransients(const std::vector<juce::ValueTree>& parts);
    // Hand edits, one undo step each. A removed detected transient stays removed after another detection.
    juce::Result addTransient(const juce::ValueTree& part, double seconds);
    juce::Result moveTransient(const juce::ValueTree& part, double from, double to);
    juce::Result removeTransients(const juce::ValueTree& part, const std::vector<double>& seconds);
    // The markers that pull the part's audio: its edges, guided ones and its own whose transient is active. An
    // inactive own marker stays stored and pulls again when its transient comes back (feedback 6).
    std::vector<audioQuantise::Marker> warpMarkers(const juce::ValueTree& part) const;
    // The part's markers as the user sees them: one per active transient, at the warp seconds it plays now.
    std::vector<audioQuantise::Marker> audioMarkers(const juce::ValueTree& part) const;
    // A pentagon drag: the marker at `source` plays at `warp` (warped-file seconds), its neighbours kept; the first
    // one pins the part's edges. One undo step.
    juce::Result moveWarpMarker(const juce::ValueTree& part, double source, double warp, audioQuantise::MarkerKind);
    // Removes the stored markers at `sources` (edges stay), one undo step.
    juce::Result removeWarpMarkers(const juce::ValueTree& part, const std::vector<double>& sources);
    // A warp written before markers were the transients: once, its markers get their transients (no undo).
    void adoptEarlierWarp(const juce::ValueTree& part);
    // No warp copy is rendered while held (a threshold drag); releasing renders what changed.
    void holdWarpRenders(bool held);
    double audioFileSeconds(const juce::ValueTree& part) const;
    bool isWarped(const juce::ValueTree& part) const;
    juce::File audioOriginalFile(const juce::ValueTree& part) const; // the file the markers refer to
    // Replaces the part's markers (normalised) in one undo step named `undoName`; no markers is Reset warp.
    juce::Result setWarpMarkers(const juce::ValueTree& part, const std::vector<audioQuantise::Marker>&, const juce::String& undoName);
    bool canResetWarp(const std::vector<juce::ValueTree>& parts) const;
    juce::Result resetWarp(const std::vector<juce::ValueTree>& parts);
    double partSecondsOf(const juce::ValueTree& part, double sourceSeconds) const;
    double sourceSecondsOf(const juce::ValueTree& part, double partSeconds) const;
    // The warp marker that would put `sourceSeconds` at `partSeconds` of the part (its warped-file seconds).
    double warpSecondsAt(const juce::ValueTree& part, double partSeconds) const;
    struct AudioQuantiseRequest
    {
        std::vector<juce::ValueTree> parts;
        // The parts flagged guide give the transients, merged; with none, each part follows its own.
        bool slice = false;             // Warp otherwise
        bool move = true;               // false: Slice at markers, the pieces stay where they are
        midifn::QuantizeSettings settings;
        double crossfade = 0.005;       // Slice, seconds
    };
    // Why the parts cannot be quantized (empty when they can).
    juce::String audioQuantiseRefusal(const std::vector<juce::ValueTree>& parts) const;
    // One undo step, "Quantize audio"; `moved` counts the guide transients that move.
    juce::Result runAudioQuantise(const AudioQuantiseRequest&, int& moved);
    // Cuts the parts at their markers (the guides', merged, as Quantize), nothing moves. One undo step.
    juce::Result sliceAtMarkers(const std::vector<juce::ValueTree>& parts, double crossfade, int& cuts);
    // As runAudioQuantise, but rewritten in place on every call until applied or cancelled (D102's preview).
    juce::Result previewAudioQuantise(const AudioQuantiseRequest&, int& moved);
    void applyAudioQuantisePreview();
    bool cancelAudioQuantisePreview();
    bool audioQuantisePreviewing() const { return audioPreviewState.has_value(); }
    // D104 slip editing: every part's content slides by `beats` under its fixed edges (positive = later). Audio
    // changes its file offset (the beats converted at the tempo at its start), MIDI moves its content in its own
    // beats. One undo step. The limits are the deltas the parts accept together: an audio part's content stops
    // at its file's start and end, MIDI is free; a missing audio part or a looped MIDI part refuses.
    struct SlipLimits { double low = 0, high = 0; juce::String refusal; };
    SlipLimits slipLimits(const std::vector<juce::ValueTree>& parts) const;
    juce::Result slipParts(const std::vector<juce::ValueTree>& parts, double beats);
    double secondsPerBeatAt(double seconds) const;
    // D72 reverse, part gain, normalise and strip silence. Non-destructive: the files in Audio/ never change. Each
    // edit is one undo step; MIDI and missing parts among `parts` are ignored.
    // An online audio part is among them and nothing is recording.
    bool canProcessAudioParts(const std::vector<juce::ValueTree>& parts) const;
    // Flips each part: its visible region plays backwards (the offset mirrors into the reversed file); position,
    // length, fades, stretch and gain stay.
    juce::Result reverseAudioParts(const std::vector<juce::ValueTree>& parts);
    // The online audio parts among `parts`, in arrangement order, with what each plays of its original file.
    std::vector<std::pair<juce::ValueTree, audioAnalysis::Region>> audioAnalysisRegions(const std::vector<juce::ValueTree>& parts) const;
    // Normalise: sets each part's gain (dB, clamped to Tracktion's −100 … +24 dB), replacing the one it had.
    juce::Result setAudioPartGains(const std::vector<std::pair<juce::ValueTree, double>>& gains);
    juce::Result resetAudioPartGain(const std::vector<juce::ValueTree>& parts);
    bool canResetAudioPartGain(const std::vector<juce::ValueTree>& parts) const;
    // D77 gain-trim curves (Specs/D77-Gain-Trim-Automation.md): points anchored to the part's original file seconds
    // (content seconds for a part with takes), each level relative to the part gain. Online plain parts and parts with
    // takes; never ARA parts (Tracktion plays them past the clip's plugin list), missing parts or while recording.
    static constexpr const char* gainLaneKey = "composer.gainCurve";
    // The audio editor's lanes run in seconds: the same curve, its lane times in part-local seconds.
    static constexpr const char* gainLaneSecondsKey = "composer.gainCurve.seconds";
    // "+4.2 dB", "−6.0 dB" (a true minus), "−∞ dB".
    static juce::String gainText(double db);
    bool canEditGainCurve(const juce::ValueTree& part) const;
    std::vector<gainCurve::Point> gainCurvePoints(const juce::ValueTree& part) const;
    std::optional<gainCurve::Mapping> gainCurveMapping(const juce::ValueTree& part) const;
    // The part gain the curve is relative to (0 for a part with takes).
    double partGainDb(const juce::ValueTree& part) const;
    // Replaces the whole curve in one undo step (an empty list removes it) and gives the part its playback stage.
    juce::Result setGainCurve(const juce::ValueTree& part, std::vector<gainCurve::Point>, const juce::String& undoName = "Edit gain curve");
    bool canResetGainCurve(const std::vector<juce::ValueTree>& parts) const;
    juce::Result resetGainCurves(const std::vector<juce::ValueTree>& parts);
    // The D61 lane editor's view of the visible curve: part-local beats from the part's start, the line's position
    // 0…1 (gainCurve::positionOf of the total). Setting replaces the visible points and keeps the hidden ones.
    std::vector<AutomationPoint> gainLanePoints(const juce::ValueTree& part, bool inSeconds = false) const;
    juce::Result setGainLanePoints(const juce::ValueTree& part, const std::vector<AutomationPoint>&, const juce::String& undoName = "Edit gain curve",
                                   bool inSeconds = false);
    // Part gain as a gesture: the first call (continuing false) opens the "Change part gain" undo step, the next
    // ones join it. Parts with takes, missing and ARA parts are left unchanged.
    juce::Result changeAudioPartGains(const std::vector<std::pair<juce::ValueTree, double>>& gains, bool continuing);
    // Hands every playback stage the curve as its part plays it. Runs by itself after any edit change (20 Hz
    // follower); call it directly before an offline render.
    void syncGainStages();
    // Strip silence: each part becomes its kept pieces (part-local seconds) at their timeline positions; the first
    // and last piece keep the part's own fade at the part's edges, every new edge gets fadeIn / fadeOut. No kept
    // piece removes the part; a piece covering the whole part leaves it unchanged.
    struct StripPlan { juce::ValueTree part; std::vector<juce::Range<double>> kept; };
    juce::Result stripSilence(const std::vector<StripPlan>&, double fadeIn, double fadeOut);
    // D87 ARA 2: audio parts edited in an ARA plugin (Melodyne) through Tracktion's ARA host. The plugin's edits
    // are project state but not undo steps; entering, leaving and every arrangement edit are, and keep them.
    struct AraPlugin { juce::String id, name; };
    // The scanned ARA 2 plugins that are not quarantined.
    std::vector<AraPlugin> araPlugins() const;
    bool isAraPart(const juce::ValueTree&) const;
    bool hasAraPart(const std::vector<juce::ValueTree>& parts) const;
    // Edit with ARA plugin: the online audio parts among `parts` not already in that plugin enter it, keeping
    // position, length, offset, stretch, fades and gain. One undo step.
    bool canEditWithAra(const std::vector<juce::ValueTree>& parts, const juce::String& plugin) const;
    // A part among them is in another ARA plugin, whose edits entering this one discards (undoable).
    bool araEditSwitchesPlugin(const std::vector<juce::ValueTree>& parts, const juce::String& plugin) const;
    juce::Result editWithAra(const std::vector<juce::ValueTree>& parts, const juce::String& plugin);
    // Render ARA to audio: each live ARA part becomes a normal part on a new file in the package holding the
    // plugin's output (stretch included; gain and fades stay on the part). The part keeps its plugin, its edits
    // and what it played: Edit with that plugin again returns it to them (not while it is reversed), through any
    // trim, slip or stretch made since. Remove ARA on a rendered part discards that way back. Blocks while it renders, running the
    // message loop: the caller keeps the user out. One undo step.
    bool canRenderAra(const std::vector<juce::ValueTree>& parts) const;
    juce::Result renderAra(const std::vector<juce::ValueTree>& parts);
    // Remove ARA: back to the original file, the plugin's edits discarded. One undo step.
    bool canRemoveAra(const std::vector<juce::ValueTree>& parts) const;
    juce::Result removeAra(const std::vector<juce::ValueTree>& parts);
    // The plugin instance whose editor shows the part, or null when the part is not live in ARA.
    tracktion::ExternalPlugin* araEditorPlugin(const juce::ValueTree& part);
    // The identifier (as D88's quarantine knows plugins) of the ARA plugin a part names, live or unavailable.
    juce::String araPluginIdentifier(const juce::ValueTree& part) const;
    // Tells the open ARA editors that this part is the arrangement's selection.
    void showAraSelection(const juce::ValueTree& part);
    // Puts every ARA part in the state its plugin's availability asks for (live or dormant). After a document
    // opens, undo and redo, a quarantine change and a plugin scan.
    void reconcileAra();
    // The application's settings file (never a document): the D72 call-outs' last values.
    juce::PropertiesFile& applicationSettings() const;
    // D70 Settings › Editing: a 5 ms fade on every audio part edge that has none, in playback and render.
    // An application setting: never in the document or its undo history.
    bool antiClickFades() const;
    juce::Result setAntiClickFades(bool);
    // The folder whose Audio/ holds this document's media: its package, or the untitled media folder.
    juce::File mediaRoot() const;
    // An audio file's waveform overview through Tracktion's thumbnail cache: generated off the message thread
    // once, saved in the engine's temp folder and read back from it on the next open, so reopened projects
    // draw at once. It repaints `repaintTarget` while it loads; destroy it before this session.
    std::unique_ptr<juce::AudioThumbnailBase> createWaveformThumbnail(const juce::File&, juce::Component& repaintTarget);
    // D05 import: copies or converts the files off the message thread, then adds one part per file in
    // one undo step. The first file goes on `track` (an audio or MIDI track), the others on new audio
    // tracks directly below it; with no track every file gets a new audio track at the end. Refused files
    // are reported when the import completes; it fails at once only when nothing can be imported.
    juce::Result importAudio(const juce::Array<juce::File>&, const juce::ValueTree& track, double startBeat);
    struct PendingImport
    {
        struct Item
        {
            juce::String name;
            double seconds = 0;
            int row = 0;  // 0: the target track, k: the k-th new track below it
            audioMedia::ImportJob::Stage stage = audioMedia::ImportJob::Stage::waiting;
            float progress = 0;
        };
        juce::ValueTree track; // invalid: every item on a new track after the last one
        double startBeat = 0, startedMs = 0;
        bool relink = false;
        std::vector<Item> items;
    };
    std::optional<PendingImport> pendingImport() const;
    bool importing() const { return audioImportJob != nullptr; }
    void cancelAudioImport();
    struct ImportReport
    {
        std::vector<std::pair<juce::String, juce::String>> refused; // file name, reason
        int imported = 0;
        bool relink = false, cancelled = false;
        juce::String message; // the status line
    };
    // Message thread, polled: finishes a completed import (its parts, one undo step) and reports it once.
    std::optional<ImportReport> updateAudioImport();
    // D05 missing media: one entry per stored reference no file answers to.
    struct MissingAudio
    {
        juce::String reference, fileName;
        int parts = 0;
        juce::StringArray tracks;
    };
    std::vector<MissingAudio> missingAudio() const;
    // Locates `reference` at `replacement`, then the other missing files by name in the same folder; the
    // found files are copied into the project like an import and every part using them is relinked.
    juce::Result relinkMissingAudio(const juce::String& reference, const juce::File& replacement);
    // D05: the Browser's Audio segment folders: per-user settings, never project data.
    juce::Array<juce::File> audioFolders() const;
    juce::Result addAudioFolder(const juce::File&);
    juce::Result removeAudioFolder(const juce::File&);
    std::vector<directions::Direction> articulationDirections(const juce::ValueTree& part) const;
    std::optional<directions::Part> articulationPart(const juce::ValueTree&) const;
    double articulationSourceOrigin(const juce::ValueTree&) const;
    juce::Result editArticulationDirections(const juce::ValueTree&, std::vector<directions::Direction>,
                                          const std::vector<juce::String>& removed = {}, juce::StringArray* written = nullptr);
    // Empty id inserts/replaces at the beat; an existing id moves that direction atomically.
    juce::Result setArticulationDirection(const juce::ValueTree& part, directions::Direction, juce::String* writtenID = nullptr);
    juce::Result deleteArticulationDirections(const juce::ValueTree& part, const std::vector<juce::String>& ids);
    juce::Result compiledArticulationSpans(std::vector<directions::Span>&) const;
    juce::String partName(const juce::ValueTree&) const;
    juce::Result importMidi(const juce::File&);
    juce::Result exportMidi(const juce::File&);
    std::vector<NoteEdit> notes() const;
    std::vector<NoteEdit> notes(const juce::ValueTree& part) const;
    // D28 controller lanes. Points live in the part's MidiList; lane membership, height and collapse
    // state are view state of the part, so they reopen with the document and never enter history.
    std::vector<controller::Point> controllerPoints(const juce::ValueTree& part, int type) const;
    juce::Result setControllerPoints(const juce::ValueTree& part, int type, std::vector<controller::Point> points,
                                     const juce::String& transaction = "Edit controller");
    struct ControllerLaneView { int type = 1, height = 64; bool collapsed = false; juce::String name; };
    std::vector<ControllerLaneView> controllerLanes(const juce::ValueTree& part) const;
    juce::Result addControllerLane(const juce::ValueTree& part, int type);
    juce::Result removeControllerLane(const juce::ValueTree& part, int type);
    juce::Result setControllerLaneHeight(const juce::ValueTree& part, int type, int height);
    juce::Result setControllerLaneCollapsed(const juce::ValueTree& part, int type, bool collapsed);
    // A custom lane label is view state of the part; an empty name returns to the controller's name.
    juce::Result renameControllerLane(const juce::ValueTree& part, int type, const juce::String& name);
    // The velocity lane is part of the same lane stack and is resized like any other lane.
    int velocityLaneHeight(const juce::ValueTree& part) const;
    juce::Result setVelocityLaneHeight(const juce::ValueTree& part, int height);
    juce::Result simplifyControllerLane(const juce::ValueTree& part, int type);
    // Value in force at the part start because an earlier part of the same track left it there (D31).
    std::optional<int> inheritedControllerValue(const juce::ValueTree& part, int type) const;
    double lengthInBeats() const;
    double selectedPartStartInBeats() const;
    bool beatIsReachable(double beat) const;
    juce::Result moveTransport(double beat);
    // D06.3: the build and strum gestures name their own undo step.
    juce::Result addNotes(const std::vector<NoteValue>&, std::vector<juce::ValueTree>& added, const juce::String& undoName = "Insert notes");
    juce::Result editNotes(const std::vector<NoteEdit>&, const juce::String& undoName = "Edit notes");
    juce::Result deleteNotes(const std::vector<juce::ValueTree>&, const juce::String& undoName = "Delete notes");
    // D92 scissors, one transaction each. Note cuts are editor-frame beats; part cuts are project beats.
    // A cut closer than one tick to an edge, or to another cut, is ignored.
    juce::Result splitNotes(const std::vector<juce::ValueTree>& notes, const std::vector<double>& beats);
    bool splitCrossesNotes(const std::vector<juce::ValueTree>& parts, const std::vector<double>& beats) const;
    // cutNotes: notes crossing a cut are cut there; otherwise a crossing note stays whole in the left piece.
    juce::Result splitParts(const std::vector<juce::ValueTree>& parts, const std::vector<double>& beats, bool cutNotes);
    // D79 glue: per track, two or more of the given parts become one. MIDI parts alone are joined; audio parts, or
    // MIDI and audio together, are rendered (the Plugin slot and the parts' own stages, nothing of the channel)
    // into one audio part on a new file. A track with fewer than two of the parts is left alone.
    enum class GlueKind { midi, audio, hybrid };
    struct GlueGroup
    {
        juce::ValueTree track;
        std::vector<juce::ValueTree> parts; // by start
        GlueKind kind = GlueKind::midi;
        juce::String trackName, instrument; // instrument: the Plugin slot's name, for a hybrid group
    };
    std::vector<GlueGroup> glueGroups(const std::vector<juce::ValueTree>& parts) const;
    // Why the groups cannot be glued (recording, missing media, ARA, no or a quarantined instrument), or empty.
    juce::String glueRefusal(const std::vector<GlueGroup>&) const;
    // One undo step "Glue". While a group renders, `progress` (0…1 over all renders) runs on the message thread;
    // returning false cancels: the files go and nothing in the project changes.
    juce::Result glueParts(const std::vector<juce::ValueTree>& parts, const std::function<bool(float)>& progress = {});
    // D80 render: the master mix and stems (tracks, buses, FX returns, visual folders) of one or more ranges, as
    // the edit plays minus Monitor FX, which never reaches an offline graph. Stems are pre-master: each is its
    // channel's output on its own, sends and the master excluded. Mute is respected and solo ignored; a muted
    // source chosen explicitly renders as if unmuted.
    struct RenderSource
    {
        enum class Kind { track, bus, fx, folder };
        juce::String id, name, parent; // parent: the enclosing visual folder's id, if any
        Kind kind = Kind::track;
        int depth = 0, index = 0;      // index: the channel's number (1-based), 0 for a folder
        bool muted = false;
        juce::Colour colour;
        int members = 0;               // a folder's or bus's channels
    };
    // In arrangement order, each folder before its members; the master is the mix and is not listed.
    std::vector<RenderSource> renderSources() const;
    struct RenderRange { juce::String name; double start = 0, end = 0; }; // seconds
    // Empty when the kind has nothing to render (no selection, no range markers, an empty project).
    std::vector<RenderRange> renderRanges(renderExport::RangeKind) const;
    struct RenderFile
    {
        juce::String range, source, sourceId; // sourceId empty: the mix
        int index = 0;
        double start = 0, end = 0; // the range, seconds; the file also holds the tail
        juce::File file;
    };
    juce::File renderFolder(const renderExport::Settings&) const;
    // Every file the settings make, range by range, mix first. keepBoth gives a name that exists a " 2" suffix.
    std::vector<RenderFile> renderPlan(const renderExport::Settings&, bool keepBoth = false) const;
    // finishing: the file is being measured or encoded (after every file of its range rendered).
    struct RenderProgress { int file = 0, files = 0; float fileProgress = 0, total = 0; juce::String name; bool preparing = false, finishing = false; };
    struct RenderOutcome { std::vector<RenderFile> files; juce::StringArray warnings; double seconds = 0; juce::int64 bytes = 0; };
    // Renders the plan. `progress` runs on the message thread; false cancels: finished files stay, the partial
    // one is deleted. No undo step, and the document's modified state is kept.
    juce::Result render(const renderExport::Settings&, const std::vector<RenderFile>& plan, const juce::File& lame,
                        const std::function<bool(const RenderProgress&)>& progress, RenderOutcome& outcome);
    // Named presets and the last settings, saved in the document (an optional element older files lack).
    std::vector<std::pair<juce::String, renderExport::Settings>> renderPresets() const;
    juce::Result saveRenderPreset(const juce::String& name, const renderExport::Settings&);
    std::optional<renderExport::Settings> lastRenderSettings() const;
    void setLastRenderSettings(const renderExport::Settings&);
    // Settings › Audio: the LAME executable MP3 renders use; empty looks in the usual places.
    juce::String lamePath() const;
    // The rate the project plays at (the device's, 48 kHz without one): a render's "project rate".
    double engineSampleRate() const;
    void setLamePath(const juce::String&);
    // D82 bounce in place. Each target part is rendered by itself (32-bit float stereo, plus the tail) and becomes an
    // audio part: in place of the source part (Replace: the instrument only is printed) or on a new audio track
    // directly below, which takes over what is not printed, the source parts muted.
    enum class BounceSignal { instrument, postInsert, postFader };
    struct BounceSettings
    {
        bool newTrack = true;
        BounceSignal signal = BounceSignal::postInsert;
        double tailSeconds = 2.0; // 0–30
        BounceSignal effectiveSignal() const { return newTrack ? signal : BounceSignal::instrument; }
        bool operator==(const BounceSettings&) const = default;
    };
    struct BounceTarget { juce::ValueTree part, track; juce::String name, trackName; };
    // What a bounce would do: the given parts, else (with none) every part of the given tracks. `skipped` names the
    // tracks or parts left out with the reason ("Harp (frozen)"); `refusal` is the call-out when nothing is left.
    struct BounceSource { std::vector<juce::ValueTree> parts, tracks; };
    struct BouncePlan { std::vector<BounceTarget> targets; juce::StringArray skipped; juce::String refusal; int tracks = 0; };
    BouncePlan bouncePlan(const BounceSettings&, const BounceSource&) const;
    struct BounceProgress { int part = 0, parts = 0; float partProgress = 0, total = 0; juce::String name; bool preparing = false; };
    // One undo step "Bounce in Place"; cancel or a failure leaves no file and no history. `progress` runs on the
    // message thread; false cancels.
    juce::Result bounceInPlace(const BounceSettings&, const BounceSource&, const std::function<bool(const BounceProgress&)>& progress = {},
                               int* parts = nullptr, int* tracks = nullptr);
    // The last choices, saved in the document outside the undo history (an optional element).
    std::optional<BounceSettings> lastBounceSettings() const;
    void setLastBounceSettings(const BounceSettings&);

    // D81 freeze. A frozen track plays one file in place of its parts and of every plugin before its freeze point;
    // those plugins are unloaded and the parts and frozen slots are locked until the track is unfrozen. Fader, pan,
    // sends, the inserts after the freeze point, mute, solo and routing stay live.
    static constexpr const char* frozenMessage = "Track is frozen. Unfreeze to edit.";
    struct FreezeProgress { int track = 0, tracks = 0; float trackProgress = 0, total = 0; juce::String name; bool preparing = false; };
    struct MissingFreeze { juce::String track, file; };
    bool trackFrozen(const juce::ValueTree& track) const;
    bool partFrozen(const juce::ValueTree& part) const;
    // Why the track cannot be frozen (no parts, a routing channel, a plugin feeding other channels…), or empty.
    juce::String freezeRefusal(const juce::ValueTree& track) const;
    // The file no longer matches what the track would play (tempo, the transposition or chords it follows, parts).
    bool freezeStale(const juce::ValueTree& track) const;
    juce::String freezeStaleCause(const std::vector<juce::ValueTree>& tracks) const;
    std::vector<juce::ValueTree> frozenTracks(bool staleOnly = false) const;
    // Polled: the frozen tracks that went out of date since they were last reported, each change reported once.
    std::vector<juce::ValueTree> takeNewlyStaleFreezes();
    // The number of inserts before the freeze point (0: only the Plugin slot freezes; all of them by default).
    int freezePoint(const juce::ValueTree& track) const;
    juce::Result setFreezePoint(const juce::ValueTree& track, int insertsFrozen);
    // A slot of a frozen track that the file replaces (-1: the Plugin slot).
    bool insertFrozen(const juce::ValueTree& track, int slot) const;
    // Freezes every track that can be frozen (a frozen one is frozen again), one undo step for all. `progress`
    // runs on the message thread; false cancels: the tracks already rendered are frozen, the current one is not.
    juce::Result freezeTracks(const std::vector<juce::ValueTree>&, const std::function<bool(const FreezeProgress&)>& progress = {}, int* frozen = nullptr);
    juce::Result unfreezeTracks(const std::vector<juce::ValueTree>&);
    double freezeTailSeconds() const; // Settings › Render, 0–30 s
    void setFreezeTailSeconds(double);
    // Frozen tracks whose file was not found when the document opened (or an undo step came back): they were
    // unfrozen. Reported once.
    std::vector<MissingFreeze> takeMissingFreezes();
    // D83 disable. A disabled track (its own flag, or a folder around it) is left out of playback and renders and its
    // hosted plugins are unloaded; its parts stay editable. A folder's bus row stands for its folder.
    bool trackDisabled(const juce::ValueTree& track) const;   // in effect, by itself or by a folder
    bool disabledOwn(const juce::ValueTree& track) const;     // its own flag (a bus row: its folder's)
    juce::String disablingFolder(const juce::ValueTree& track) const; // the folder id that disables it, or empty
    bool folderDisabled(const juce::String& folder) const;    // the folder's own flag
    juce::String folderDisablingParent(const juce::String& folder) const; // a disabled folder around it, or empty
    // Why the track's own state cannot change (the master, frozen, recording, disabled by a folder), or empty.
    juce::String disableRefusal(const juce::ValueTree& track) const;
    // One undo step for the tracks and folders that can take it.
    juce::Result setTracksDisabled(const std::vector<juce::ValueTree>& tracks, const std::vector<juce::String>& folders, bool disabled);
    // The plugins, arm and monitoring follow the flags; cheap when nothing changed (polled, and after Undo/Redo/open).
    void reconcileDisabled();
    bool undo();
    bool redo();
    bool canUndo() const;
    // The step Undo and Redo would take (its undo name), for the status row.
    juce::String undoDescription() const;
    juce::String redoDescription() const;
    bool canRedo() const;
    bool isModified() const;
    void synchronisePluginState();
    juce::File file() const { return documentFile; }

private:
    // D97 revision: open's halves around Tracktion's Edit construction. The first reads and validates the
    // file, the second validates the built Edit and makes it the session's document.
    juce::Result readDocument(const juce::File&, juce::ValueTree& state);
    juce::Result adoptOpened(std::unique_ptr<tracktion::Edit>, const juce::File&, const juce::File& recoveredFrom = {});
    // Expires with the session, so a load that completes after it is dropped.
    std::shared_ptr<int> lifetime = std::make_shared<int>(0);
    // The Edit an async open built, parked until the message thread adopts it. The session's destructor
    // frees a parked Edit while the engine still exists (the loader thread has been joined by then).
    struct PendingOpen { std::mutex lock; std::unique_ptr<tracktion::Edit> edit; };
    std::shared_ptr<PendingOpen> pendingOpen;
    // One message-thread client on the selected channel's own meter plugin.
    struct MeterClient;
    std::vector<std::unique_ptr<MeterClient>> meterClients;
    void resetMeterClient();
    std::unique_ptr<tracktion::Edit::UndoTransactionInhibitor> trackStateGesture;
    bool channelGesture = false;
    std::optional<bool> gestureSolo;
    std::optional<tracktion::ClipCopy> partClipboard;
    std::optional<directions::Part> articulationClipboard;
    std::set<juce::String> unavailableArticulationsReported;
    double clipboardLength = 0;
    struct LiveNote { NoteValue value; int channel; bool held; };
    std::vector<LiveNote> liveNotes;
    double recordingStartBeat = 0;
    // Live MIDI key lights for the keybed; owned here, written on the MIDI thread, read on the
    // message thread. Nothing in this struct is musical state or a routing authority.
    struct LiveInputFeedback;
    std::unique_ptr<LiveInputFeedback> liveFeedback;
    std::vector<tracktion::PhysicalMidiInputDevice*> liveFeedbackDevices;
    juce::String liveFeedbackInput;
    // Keybed audition: the pitches a pointer press is holding down, and the live-input source that
    // told the track's instrument about them. Never musical state and never part of the history.
    std::array<bool, 128> auditioned {};
    juce::ValueTree auditionTrack;
    tracktion::MPESourceID auditionSource = tracktion::createUniqueMPESourceID();
    void syncLiveInputFeedback();
    void detachLiveInputFeedback();
    // D06: every physical MIDI input, for chord recognition; same thread rules as liveFeedback.
    struct ChordInput;
    std::unique_ptr<ChordInput> chordInput;
    std::vector<tracktion::PhysicalMidiInputDevice*> chordInputDevices;
    void syncChordInput();
    void detachChordInput();
    chord::WriteSettings chordWrite;
    tracktion::EditItemID chordPlayViaID;
    tracktion::AudioTrack* chordPlayViaTrack() const;
    void readChordWriteState();
    void writeChordWriteState(juce::ValueTree);
    void writeDocumentViewState(juce::ValueTree);
    juce::File recoverySlot, recoveryOriginal, captureCheckpoint;
    juce::String recoveryNotice;
    bool recoveryAfterStop = false, recoveryFailed = false;
    double recoveryDue = 0;
    juce::Result writeRecoveryCheckpoint(const std::vector<juce::ValueTree>& inputs = {});
    void registerRecoveryInput(const juce::String&, const juce::File&, double, double, int);
    juce::String restoreInterruptedAudio(const juce::File&);
    std::vector<int> chordAuditioned;
    juce::ValueTree chordAuditionTrack;
    struct ChordLaneView { int height = chord::defaultHeight; bool shown = false, collapsed = false, armed = false; } chordLaneView;
    ChordRollView chordRollState;
    struct TransposeLaneView { int height = transpose::defaultHeight; bool shown = false, collapsed = false; } transposeLaneView;
    // D78: the notes a track held when its take began, so Stop writes only the take's notes at played − offset.
    std::vector<juce::ValueTree> notesBeforeTransposedTake;
    int transposeDropped = 0;
    juce::ValueTree transpositionList(bool create);
    void storeTranspositions(std::vector<transpose::Event>);
    // Publishes each track's events to its playback node and lets audio parts follow; after every change.
    void refreshTransposition();
    void rememberNotesBeforeTransposedTake(tracktion::AudioTrack&);
    void transposeRecordedTake(tracktion::AudioTrack&);
    bool chordEditorListening = false;
    // Armed chord recording: the pass being heard and what earlier loop passes heard.
    std::optional<chord::Recorder> chordTake;
    std::vector<chord::Event> chordTakeEvents;
    double chordTakeLastBeat = 0, chordTakeStart = 0;
    bool chordTakeOnly = false; // a take with no MIDI track: the transport plays, only chords record
    void beginChordTake();
    void commitChordTake(bool insideTakeTransaction);
    juce::ValueTree chordList(bool create);
    tap::Sequence tapSequence;
    const tracktion::Edit* tapEdit = nullptr;
    // Held while a D40 sequence is writing, so Tracktion's idle timer cannot split its undo step.
    std::optional<tracktion::Edit::UndoTransactionInhibitor> tapInhibitor;
    std::optional<tap::Trigger> tapTriggerState;
    int tapControllerValue = 0;
    struct TapSurface;
    struct TapLearn;
    tracktion::ExternalController* tapController = nullptr;
    TapSurface* tapSurface = nullptr;
    std::unique_ptr<TapLearn> tapLearn;
    // D59.2: map-mode touch listener, and the MIDI listener for learning and following macro CCs.
    struct MacroTouch;
    struct MacroMidi;
    // shared_ptr: both are complete only in ProjectSessionRacks.cpp, the deleter travels with them.
    std::shared_ptr<MacroTouch> macroTouch;
    // D61: watches hand moves for "last touched"; key strings only, never a parameter pointer.
    struct AutomationTouch;
    std::shared_ptr<AutomationTouch> automationTouch;
    // D61: the last parameter moved by hand, located when asked for. The address is only compared, never read:
    // Tracktion offers no weak reference, and holding a Ptr would keep a deleted plugin's parameter alive.
    const tracktion::AutomatableParameter* lastTouched = nullptr;
    juce::String lastTouchedIdentity;
    tracktion::AutomatableParameter* automationParameter(const juce::ValueTree& track, const juce::String& key, bool createStage = false) const;
    // D61.2: the part's content start moved back by `shift` beats while its notes moved forward by the
    // same amount to keep their place (a split, a note-driven growth): the Region points move with the
    // notes; `trim` drops points outside the part and keeps the edge values. No transaction of its own.
    void moveRegionAutomation(tracktion::Clip&, double shift, bool trim, juce::UndoManager&);
    // D71: a stretched part's region curves scale with its content (content beats times factor).
    void scaleRegionAutomation(tracktion::Clip&, double factor, juce::UndoManager&);
    void copyRegionAutomation(tracktion::Clip& source, tracktion::Clip& target, juce::UndoManager&);
    // D79: the source's Region points inside [from, to) (its content beats) join the target's curves for the
    // same parameters, `delta` beats later (the target's content frame). No transaction of its own.
    void mergeRegionAutomation(tracktion::Clip& source, tracktion::Clip& target, double delta, double from, double to, juce::UndoManager&);
    // D79: what a glue group plays, from its first start to its last end, rendered into `target`.
    juce::Result renderGlue(const GlueGroup&, const juce::File& target, const std::function<bool(float)>& progress);
    // D79, D82: the parts of one track rendered by themselves in the live Edit (32-bit float WAV, written pitch,
    // latency compensated). `plays` names the channel's plugins left on; every other one, mute and solo are out.
    struct PartsRender
    {
        tracktion::AudioTrack* track = nullptr;
        std::vector<tracktion::Clip*> parts;
        double from = 0, to = 0;
        std::function<bool(tracktion::Plugin&)> plays;
        bool mono = false, liftOuterCrossfades = false;
        juce::String verb;
    };
    juce::Result renderParts(const PartsRender&, const juce::File& target, const std::function<bool(float)>& progress);
    // D70: a fade an outer edge of a range keeps as a crossfade with a part outside it.
    struct OuterFade
    {
        tracktion::WaveAudioClip* part = nullptr;
        double seconds = 0, remembered = 0;
        tracktion::AudioFadeCurve::Type type = tracktion::AudioFadeCurve::linear;
    };
    struct OuterFades { OuterFade in, out; };
    static OuterFades outerCrossfades(const std::vector<tracktion::Clip*>& parts, double from, double to);
    // D80: Tracktion stores a route into a channel as "track N" by position and writes it again only when it saves,
    // so after channels are inserted the stored name can point elsewhere than the route in force. A render that
    // rewrites a channel's output and puts it back would re-read that stale name; this writes every route as it
    // resolves now (no undo; the route itself does not change).
    void settleTrackOutputs();
    // D81: `boundary` is the list index of the first live plugin.
    juce::Result renderFreeze(tracktion::AudioTrack&, int boundary, const juce::File& target, const std::function<bool(float)>& progress);
    void applyFreeze(tracktion::AudioTrack&, const juce::String& reference, int boundary, juce::UndoManager*);
    void thawTrack(tracktion::AudioTrack&, juce::UndoManager*);
    juce::String freezeStamp(tracktion::AudioTrack&) const;
    // Frozen tracks without their file play live again; with removeOrphans, files no track names are deleted.
    void reconcileFreezes(bool removeOrphans);
    mutable std::unordered_map<std::uint64_t, std::pair<std::uint64_t, juce::String>> freezeStamps; // track id: generation, stamp
    std::unordered_map<std::uint64_t, juce::String> freezeAsked;
    std::vector<MissingFreeze> missingFreezes;
    std::unordered_set<std::uint64_t> freezeUnloaded; // the hosted plugins a freeze (or a D83 disable) unloaded
    std::unordered_set<std::uint64_t> disabledSeen;   // D83: the tracks disabled when the graph was last rebuilt
    std::uint64_t disabledGeneration = ~std::uint64_t {};
    // D80: Tracktion's hidden master volume stage at 0 dB and centred; true when it had to change.
    bool neutraliseEngineMaster();
    void reconnectRegionAutomation();
    // Inside setAutomationEdits: the curve setters join its transaction.
    bool automationBatch = false;
    void watchParameterTouches();
    // Ends every hand hold at once (a channel gesture ended, or a save).
    void releaseHeldAutomation();
    void clearHeldAutomationInSnapshot(juce::ValueTree);
    // D62: a write pass opens with playback and lands at stop.
    void startAutomationPass();
    void markAutomationStop();
    void endAutomationPass();
    void automationGestureEnded();
    std::shared_ptr<MacroMidi> macroMidi;
    void releaseMacroListeners();
    juce::String mapRack, mapMacroID;
    int macroRevision = 0;
    juce::File rackLibrary, trackLibrary; // D59.5, D94: empty for the default libraries
    void syncMacroMidi();
    // Undo restores a macro's stored value, not Tracktion's live one: this rejoins them.
    void syncMacrosFromState();
    juce::TimedCallback morphFollower { [this] { followMorphs(); } };
    // D77: the playback stages follow every edit change.
    juce::TimedCallback gainStageFollower { [this] { followGainStages(); } };
    std::uint64_t gainStagesGeneration = 0;
    void followGainStages();
    void ensureGainStages(tracktion::AudioTrack&, juce::UndoManager*);
    void renewCopiedGainStages(juce::UndoManager*);
    void applyTempo(double bpm);
    struct ConductorPass
    {
        const tracktion::Edit* edit = nullptr;
        std::vector<conductor::Point> original, taps;
        double unit = 1, lastTap = 0, lastBeat = 0;
        // Keeps Tracktion's idle timer from splitting the pass into several undo steps.
        std::optional<tracktion::Edit::UndoTransactionInhibitor> inhibitor;
    };
    bool conductorOn = false;
    std::optional<ConductorPass> conductorPass;
    void conductTap(double seconds);
    void closeConductorPass();
    void writeTempoMap(const std::vector<conductor::Point>&);
    juce::Result validateMidiOwnership() const;
    // D37: field checks for note edits; part bounds may grow as a consequence, so they are separate.
    static juce::Result validateNoteFields(const NoteValue&);
    // D37: one transaction that moves the part boundary and shifts every local note start together.
    void applyNoteDrivenPartGrowth(tracktion::MidiClip&, double newStart, double newLength, double shift, juce::UndoManager&);
    // D37 per part: the bounds a part takes to hold notes spanning [minimumStart, maximumEnd) in its
    // local beats, or nothing when they would cross the project origin.
    struct PartGrowth { double start = 0, length = 0, shift = 0; bool grow = false; };
    std::optional<PartGrowth> planPartGrowth(const tracktion::MidiClip&, double minimumStart, double maximumEnd) const;
    double partStartInBeats(const tracktion::MidiClip&) const;
    std::vector<tracktion::MidiClip*> editorParts(bool includeGhosts) const;
    tracktion::AudioTrack* insertChannel(const juce::String&, TrackRole, juce::Colour = {}, TrackKind = TrackKind::midi);
    // D93 building blocks: no transaction of their own, so compound gestures stay one undo step.
    tracktion::AudioTrack* insertRoutingChannel(const juce::String&, TrackRole, juce::Colour = {});
    juce::String nextChannelName(TrackRole) const;
    void placeNewChannel(tracktion::AudioTrack&, int beforeTrackIndex, const juce::String& folder);
    void routeOutputTo(tracktion::AudioTrack& source, tracktion::AudioTrack& destination);
    bool insertSend(tracktion::AudioTrack& source, int bus, bool preFader);
    void ensureBusReturns();
    // D100: an older track without a kind becomes an audio track only when it has an audio input and
    // neither an instrument nor MIDI parts; every other one becomes a MIDI track. Import-time, no undo.
    void assignTrackKinds();
    std::vector<juce::ValueTree> instrumentQueue;
    juce::PluginDescription queuedInstrument;
    // Adds the master channel and routes every channel still on the default output into it.
    // Returns false when the document already had a master.
    bool ensureMasterTrack();
    // D59.4 review 2: macros take no mod cables; a document saved before then loses its macro modulations on open.
    void dropMacroModulations();
    // "Back to the main output" is the master when the document has one, the hardware otherwise.
    void routeToMainOutput(tracktion::AudioTrack&);
    // Records the destination channel identity for a track-to-track route.
    void rememberOutputTrack(tracktion::AudioTrack&, tracktion::AudioTrack* destination);
    // Turns a saved folder route (channel identity or device id) into a live output.
    void restoreSavedOutput(tracktion::AudioTrack&, const juce::String& folderID);
    bool lowLatencyAuto = false, lowLatencyManual = false, lowLatencyActive = false, changingLatencyBuffer = false;
    bool lowLatencyTake = false; // D38: a take is running or starting (automatic mode)
    int lowLatencyBuffer = 128, normalBuffer = 0, appliedLowBuffer = 0, failedLatencyBuffer = 0;
    juce::String lowLatencyDevice, lowLatencyError;
    void loadLatencySettings();
    bool masterCreated = false;
    juce::Result deleteTracksInTransaction(const std::vector<juce::ValueTree>&, bool disconnectIncoming);
    // Folder helpers; ids are generated here and never reused.
    juce::ValueTree folderList(bool create);
    juce::ValueTree findFolderTree(const juce::String& id) const;
    juce::String nextFolderId() const;
    bool folderIsAncestor(const juce::String& candidate, const juce::String& folder) const;
    juce::String savedOutput(const juce::ValueTree& trackState, const juce::String& folderId) const;
    juce::String savedOutputForChain(const juce::ValueTree& trackState, const juce::String& folderId) const;
    bool folderChainHasBus(const juce::String& folderId) const;
    void applyFolderRouting(tracktion::AudioTrack& track, const juce::String& newFolder, const juce::String& oldFolder);
    void rememberOutputForFolder(const juce::ValueTree& trackState, const juce::String& folderId,
                                 tracktion::AudioTrack& track, tracktion::AudioTrack& busTrack);
    juce::String selectedFolderID;
    std::set<juce::String> collapsedFolders;
    // D58 helpers.
    tracktion::Plugin* findPlugin(const juce::ValueTree& pluginState) const;
    tracktion::AudioTrack* sidechainBus(const tracktion::Plugin&) const;
    // Drops links whose plugin, sources or bus are gone, inside the caller's transaction.
    void pruneSidechains();
    // Opens a just-loaded plugin's window when openPluginOnLoad is on.
    void showOnLoad(tracktion::Plugin&);
    // D53 helpers (ArrangementTrack.cpp).
    juce::ValueTree arrangementList(bool create);
    juce::ValueTree findBlockTree(int id) const;
    void splitClipsAt(double beat);
    std::vector<tracktion::Clip*> clipsWithin(double start, double end) const;
    void shiftContentFrom(double from, double delta, int exceptBlock = 0);
    void placeClip(tracktion::Clip&, double startBeat, double lengthBeats);
    tracktion::Clip* copyClip(tracktion::Clip&, double startBeat);
    int nextBlockId() const;
    bool playlistOn = false, playlistStarted = false, playlistPosted = false;
    int playlistEntry = -1, playlistIdleTicks = 0;
    // The follower's copy of the playlist and blocks, re-read only after a change under the arrangement list.
    struct PlaylistWatch : juce::ValueTree::Listener
    {
        juce::ValueTree list;
        bool stale = true;
        void watch(const juce::ValueTree& tree) { if (tree == list) return; list.removeListener(this); list = tree; list.addListener(this); stale = true; }
        void valueTreePropertyChanged(juce::ValueTree&, const juce::Identifier&) override { stale = true; }
        void valueTreeChildAdded(juce::ValueTree&, juce::ValueTree&) override { stale = true; }
        void valueTreeChildRemoved(juce::ValueTree&, juce::ValueTree&, int) override { stale = true; }
        void valueTreeChildOrderChanged(juce::ValueTree&, int, int) override { stale = true; }
        ~PlaylistWatch() override { list.removeListener(this); }
    } playlistWatch;
    std::vector<int> playlistEntries;
    std::vector<arrangementTrack::Block> playlistBlocks;
    void setPlaylistPlayback(bool);
    std::unique_ptr<juce::TimedCallback> playlistFollower;
    juce::Result preparePlayback();
    juce::Result startPlayback(bool allowCountIn);
    void applyLoopRange();
    bool loopEnabled = false, punchOn = false;
    // D90: a playback that started before the project end stops there.
    bool stopAtEnd = false;
    // D90: the punch range of the running take and what the track held before it, so Stop can drop
    // what the take captured outside the range inside the take's own undo step.
    std::optional<locator::Range> takePunch;
    std::vector<juce::ValueTree> notesBeforeTake, partsBeforeTake;
    void applyPunch();
    // D66: the running take's mode, the input whose merge flags it overrode (restored at Stop) and the
    // track's parts before it, so Stop can turn what Tracktion recorded into Replace or New take.
    takes::Mode takeMode = takes::Mode::merge;
    std::shared_ptr<tracktion::MidiInputDevice> takeInput;
    bool takeInputMerge = true, takeInputReplace = false;
    std::vector<juce::ValueTree> clipsBeforeTake;
    void restoreTakeInput();
    // The parts a Replace or New take muted while it records.
    std::vector<juce::ValueTree> takeMuted;
    void unmuteTakeParts();
    void applyRecordMode(tracktion::AudioTrack&, takes::Mode, const std::vector<juce::ValueTree>& clipsBefore,
                         std::optional<locator::Range> punch);
    tracktion::MidiClip* joinParts(std::vector<tracktion::MidiClip*>);
    // The take shown in the editor (D66 addition) and the scope that makes a note or controller edit write into it.
    struct EditedTake { juce::ValueTree part; int take = 0; };
    std::optional<EditedTake> takeInEditor;
    tracktion::MidiClip* editedTakePart() const;
    // Inside a note or controller edit while a take is in the editor: the part plays the whole take for the
    // edit, so every existing editing path writes into it, and the comp comes back (moved with any D37 growth)
    // in the same transaction. Without edits the transaction is discarded. Elsewhere it only begins the step.
    class TakeFocus
    {
    public:
        // Active only when `target` is the part whose take is in the editor.
        TakeFocus(ProjectSession&, juce::UndoManager&, tracktion::MidiClip* target);
        ~TakeFocus();
        void begin(const juce::String& name);
        bool active() const { return part != nullptr; }
    private:
        ProjectSession& session;
        juce::UndoManager& history;
        tracktion::MidiClip* part = nullptr;
        takes::Comp saved;
        double start = 0;
        int baseline = 0;
        JUCE_DECLARE_NON_COPYABLE(TakeFocus)
    };
    void shiftTakeLanes(tracktion::AudioTrack&, int removed, juce::UndoManager&);
    // D76: hosts and their segments.
    tracktion::WaveAudioClip* findAudioHost(const juce::ValueTree&) const;
    std::vector<tracktion::WaveAudioClip*> audioHosts(tracktion::AudioTrack&) const;
    std::vector<tracktion::WaveAudioClip*> groupOf(tracktion::WaveAudioClip&) const;
    std::vector<double> laneGains(const juce::ValueTree& track) const;
    audioTakes::Host hostGeometry(const tracktion::WaveAudioClip&) const;
    double contentOrigin(const tracktion::WaveAudioClip&) const;
    // Rebuilds every host's segments from its takes (inside the current step, or outside history for a solo).
    void reconcileAudioTakes(juce::UndoManager*);
    void reconcileAudioTakes(tracktion::AudioTrack&, juce::UndoManager*);
    // Writes a host's state and copies its comp to the rest of its group.
    void writeHost(tracktion::WaveAudioClip&, const audioTakes::State&, juce::UndoManager&, bool syncGroup = true);
    void endTakeSolos();
    tracktion::WaveAudioClip* makeAudioHost(tracktion::WaveAudioClip&);
    void coverHostRange(tracktion::WaveAudioClip&, double startSeconds, double endSeconds);
    tracktion::WaveAudioClip* joinAudioParts(std::vector<tracktion::WaveAudioClip*>);
    juce::Result flattenAudioHost(tracktion::WaveAudioClip&, juce::UndoManager&);
    // Comps the track's audio parts over [from, to) project beats; inside an open step when `inStep`.
    juce::Result compAudioTake(tracktion::AudioTrack&, int take, double from, double to, bool inStep);
    juce::Result audioTakeToNewTrack(const std::vector<juce::ValueTree>& parts, int take);
    std::map<juce::String, int> takeSolos; // track id -> soloed take
    std::optional<juce::String> takeGroupNotice;
    void coverRange(tracktion::MidiClip&, double from, double to);
    juce::Result setLocatorProperties(std::initializer_list<std::pair<juce::Identifier, juce::var>>, const juce::String& undoName);
    // Writes the click view state and the setting-owned level into the open edit without
    // dirtying a clean document.
    void applyMetronome();
    bool metronomeEnabledState = false;
    float metronomeGain = 0.5f;
    // D31: application setting, on by default, stored with the other session preferences.
    bool midiChaseEnabledState = true;
    AutoMonitoring autoMonitoringState = AutoMonitoring::onArmOrSelection;
    juce::Array<juce::MidiDeviceInfo> recordingInputs, recordingOutputs;
    juce::ValueTree recordingTrack;
    // D106: the audio tracks of the running take and their parts before it; the take's files as recorded.
    std::vector<juce::ValueTree> recordingAudioTracks;
    std::vector<std::vector<juce::ValueTree>> audioClipsBeforeTake;
    std::optional<locator::Range> audioTakeLoop;
    std::vector<juce::ValueTree> lastAudioTakeParts; // the parts the last take placed, for its stop notice
    mutable std::map<juce::String, tracktion::RecordingThumbnailManager::Thumbnail::Ptr> recordingThumbnails;
    juce::Result checkAudioTargets(const std::vector<juce::ValueTree>&) const;
    // The audio device a take started on (type, name, rate, buffer, active inputs): a change stops the take.
    juce::String audioTakeDevice;
    juce::String deviceFingerprint() const;
    void prepareAudioTake(const std::vector<juce::ValueTree>&);
    // Stop: the take's audio parts, placed and named, then the covered pieces of older parts muted.
    std::vector<juce::ValueTree> finishAudioTake();
    juce::File newRecordingFile(tracktion::Track&, const juce::String& extension) const;
    void refreshAutoMonitoringAfterSelection(const juce::ValueTree& before, bool folderBefore);
    juce::ValueTree autoMonitorSelectionAtRecord; // D67: Auto keeps this selection during a take
    // D65: transport segments in stream time, and what is consumed or belongs to a take.
    std::vector<capture::Segment> captureSegments;
    double captureNotBefore = 0, captureLastSample = 0;
    std::map<juce::String, double> captureConsumed;
    juce::String captureCacheKey;
    std::optional<capture::Phrase> captureCache;
    std::optional<capture::Phrase> computeCapture(tracktion::MidiInputDevice&, double now);
    std::optional<double> captureStreamNow(tracktion::MidiInputDevice* preferred = nullptr) const;
    std::shared_ptr<tracktion::MidiInputDevice> captureInput(const juce::ValueTree& target) const;
    void resetCapture();
    tracktion::AudioTrack* selectedTrack() const;
    tracktion::AudioTrack* resolveTrack(const juce::ValueTree&) const;
    tracktion::AudioTrack* channelOf(const juce::ValueTree&) const; // the channel with this identity; never the selected one
    // channelTracks() by position and by track id, read again only once the edit's state changed: headers, lanes and
    // paints ask resolveTrack and trackIdentity per track and per property. Each entry is weak; a missing or
    // deleted one falls back to a walk of the edit. Null off the message thread.
    struct ChannelIndex
    {
        std::uint64_t generation = ~std::uint64_t {};
        std::vector<tracktion::SafeSelectable<tracktion::AudioTrack>> tracks;
        std::unordered_map<std::uint64_t, size_t> byID;
        // Every clip on those tracks by its item ID: a view asks for a part on every paint.
        std::unordered_map<std::uint64_t, tracktion::SafeSelectable<tracktion::Clip>> clips;
    };
    mutable ChannelIndex channelIndexRead;
    mutable std::pair<std::uint64_t, double> contentEndRead { ~std::uint64_t {}, 0.0 }; // edit generation, last part end
    const ChannelIndex* channelIndex() const;
    tracktion::Clip* findClip(const juce::ValueTree&) const;
    tracktion::ExternalPlugin* instrument(tracktion::AudioTrack*) const;
    // D59.3a: what fills the Plugin slot: a hosted instrument or an instrument rack.
    tracktion::Plugin* instrumentSlot(tracktion::AudioTrack*) const;
    tracktion::MidiOutputDevice* outputDevice(const juce::String&) const;
    void timerCallback() override;
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    // Cached discovery only, never a second routing/model authority.
    mutable bool audioInputCacheDirty = true;
    mutable const juce::AudioIODevice* audioInputCacheDevice = nullptr;
    mutable juce::String audioInputCacheFingerprint;
    mutable std::vector<juce::MidiDeviceInfo> cachedAudioInputs;
    mutable std::vector<std::pair<juce::String, juce::String>> cachedAudioInputKeys;
    void cancelInstrumentLoad();
    void rememberDocument(const juce::File&);
    friend struct ChordChecks; // D06.1: writes damaged chord items straight into the edit state
    friend struct TakesChecks; // D66: drives the Stop placement without a MIDI device
    friend struct StartupStorageChecks; // D98: seeds D97-era application properties
    friend struct MidiFunctionChecks; // D102: reads the undo history the preview keeps
    friend struct StretchChecks; // D71: adds a take to a part as a recording leaves it
    friend struct StretchModeChecks; // D75: writes a pre-D75 stretch into a part
    friend struct SlipChecks; // D104: adds a take to a part
    friend struct AudioProcessChecks; // D72: waits for Tracktion's render jobs
    friend struct TranspositionChecks; // D78: drives a take recorded under an offset without a MIDI device
    friend struct AudioTakesUIChecks; // D76: builds a part with takes as a New take pass leaves it
    tracktion::MidiClip* findPart(const juce::ValueTree&) const;
    // D102 preview state: the inhibitor keeps the preview's changes in one transaction.
    struct MidiPreviewState
    {
        MidiFunction function = MidiFunction::quantize;
        std::unique_ptr<tracktion::Edit::UndoTransactionInhibitor> inhibitor;
        int depth = 0; // undo transactions once the preview has written
        bool written = false;
    };
    std::optional<MidiPreviewState> midiPreviewState;
    struct StepListener;
    std::vector<std::pair<tracktion::PhysicalMidiInputDevice*, std::unique_ptr<StepListener>>> stepListeners;
    // A vanished device is never touched again, so its listener is kept alive (never called by us) until
    // the session goes: a device being torn down may still be delivering to it.
    std::vector<std::unique_ptr<StepListener>> retiredStepListeners;
    juce::String stepInputID;
    bool stepListeningOn = false;
    void syncStepListeners();
    bool midiPreviewIsCurrent() const;
    juce::Result writeMidiFunction(const MidiFunctionRequest&, int& changed, std::vector<juce::ValueTree>* produced);
    // D68: the given notes with their parts and project-beat spans; fails when they cannot be split.
    struct VoiceNote { juce::ValueTree note; tracktion::MidiClip* part = nullptr; chord::HeldNote held; };
    juce::Result voiceNotes(const std::vector<juce::ValueTree>& notes, std::vector<VoiceNote>&) const;
    // D68: a new MIDI track after `after` (else at the end) in its folder; no transaction of its own.
    tracktion::AudioTrack* insertVoiceTrack(const juce::String& name, tracktion::AudioTrack* after, tracktion::AudioTrack* folderOf);
    void restoreSelection();
    void resetDocumentViewState();
    void restoreDocumentViewState();
    void setActiveTrack(const juce::ValueTree&);
    static juce::Result validate(const NoteValue&, double clipLength);
    std::shared_ptr<class PluginQuarantine> quarantine; // D88: before the engine, whose behaviour points at it
    std::unique_ptr<tracktion::Engine> engine;
    std::unique_ptr<tracktion::Edit> edit;
    std::unique_ptr<MonitorFx> monitor;
    tracktion::MidiClip::Ptr clip;
    // D46: stale entries are dropped on read; a selection that lost the active clip reads as {clip}.
    std::vector<juce::ValueTree> partSelection;
    // D73: the part chosen active in a selection of audio parts (the MIDI editor's `clip` stays empty then).
    juce::ValueTree activeAudioPart;
    juce::ValueTree activeTrack, trackAnchor;
    std::vector<juce::ValueTree> trackSelection;
    juce::File documentFile;
    // D05: media of a document that has no package yet (untitled or legacy flat); moved into the
    // package by the first save and removed with the session or the next document.
    mutable juce::File untitledMedia;
    void installMediaResolver(tracktion::Edit&);
    void adoptMediaRoot(const juce::File& previousRoot);
    void forgetUntitledMedia();
    // parts() runs on every paint and pointer move: whether a stored reference has a file is checked at most
    // twice a second per reference, and at once after an import, a relink or a change of media root.
    bool mediaMissing(const juce::String& reference, double now = 0) const; // now: a list asks once (ms counter)
    struct MediaPresence
    {
        std::map<juce::String, std::pair<bool, double>> entries; // reference: missing, when it was checked
        std::uint64_t epoch = 0; // bumps on clear: a list that applied presence applies it again
        std::pair<bool, double>& operator[](const juce::String& reference) { return entries[reference]; }
        void clear() { entries.clear(); ++epoch; }
    };
    mutable MediaPresence mediaPresence;
    juce::File audioClipboardFile; // D05: the file the copied audio part plays, so a paste never picks another
    std::unique_ptr<audioMedia::ImportJob> audioImportJob;
    // D73: warp renders and transient detections in flight; polled on the message thread.
    struct AudioQuantiseJobs;
    struct AudioQuantiseJobsDeleter { void operator()(AudioQuantiseJobs*) const; }; // complete only in its own file
    std::unique_ptr<AudioQuantiseJobs, AudioQuantiseJobsDeleter> quantiseJobs;
    friend struct AudioQuantiseJobs;
    struct AudioPreviewState
    {
        std::unique_ptr<tracktion::Edit::UndoTransactionInhibitor> inhibitor;
        int depth = 0;
        bool written = false;
    };
    std::optional<AudioPreviewState> audioPreviewState;
    bool audioPreviewIsCurrent() const;
    juce::Result writeAudioQuantise(const AudioQuantiseRequest&, int& moved);
    std::vector<Transient> transientsOf(const juce::ValueTree& part, bool ignored) const;
    juce::Result writeQuantiseGroup(const AudioQuantiseRequest&, const std::vector<juce::ValueTree>& group,
                                    const std::vector<juce::ValueTree>& guides, int& moved);
    void writeWarp(tracktion::WaveAudioClip&, const std::vector<audioQuantise::Marker>&);
    void ensureWarpRendered(const tracktion::WaveAudioClip&) const;
    void syncWarp(tracktion::WaveAudioClip&);
    bool warpRendersHeld = false;
    juce::String expectedWarpReference(const tracktion::WaveAudioClip&) const;
    std::map<juce::String, audioQuantise::Base> renderedWarps; // the plan each copy was rendered with (its file unset)
    // D75: what the part's copy is rendered from, and its total edge stretch (1 = none).
    audioQuantise::Plan stretchPlanOf(const tracktion::WaveAudioClip&) const;
    static void applyStretchSpeed(tracktion::WaveAudioClip&, juce::UndoManager*);
    // The whole file as the part plays it, in the part's stretched time (the copy's length, ready or not).
    tracktion::TimeDuration playedLength(tracktion::WaveAudioClip&) const;
    // After a stretch change: a plain part prepares its copy, a dormant ARA part Tracktion's proxy.
    void prepareStretched(tracktion::WaveAudioClip&);
    // Pre-D75 documents kept an audio part's stretch as Tracktion's speed ratio: once, without undo.
    void adoptEarlierStretch(tracktion::Edit&);
    StretchModeChange reprepare(const std::function<bool(const tracktion::WaveAudioClip&)>& follows);
    // Every change anywhere in the edit's state bumps the generation, so derived warp data (the pulling markers, the
    // expected copy, whether the part's source was synced to it) is computed once per change, not on every paint:
    // a Slice leaves hundreds of parts, each asked for several times per frame.
    struct StateGeneration final : juce::ValueTree::Listener
    {
        std::atomic<std::uint64_t> value { 0 };
        juce::ValueTree watched;
        ~StateGeneration() override { watched.removeListener(this); }
        bool watch(const juce::ValueTree& state)
        {
            if (watched == state) return false;
            watched.removeListener(this);
            watched = state;
            watched.addListener(this);
            ++value;
            return true;
        }
        void valueTreePropertyChanged(juce::ValueTree& tree, const juce::Identifier& property) override
        {
            // Tracktion writes the transport's position here many times a second while it plays: not a change of
            // the edit's content, and counting it would read everything again on every tick of a playback.
            if (property == tracktion::IDs::position && tree.hasType(tracktion::IDs::TRANSPORT)) return;
            ++value;
        }
        void valueTreeChildAdded(juce::ValueTree&, juce::ValueTree&) override { ++value; }
        void valueTreeChildRemoved(juce::ValueTree&, juce::ValueTree&, int) override { ++value; }
        void valueTreeChildOrderChanged(juce::ValueTree&, int, int) override { ++value; }
        void valueTreeRedirected(juce::ValueTree&) override { ++value; }
    };
    struct WarpCache
    {
        std::uint64_t generation = ~std::uint64_t {};
        juce::String expected;
        std::vector<audioQuantise::Marker> markers;
        audioQuantise::Plan plan; // D75: what the expected copy is rendered from
        bool synced = false;
    };
    mutable StateGeneration stateGeneration;
    // Counts every change of the open edit's state (and a change of edit): what is derived from the edit alone
    // is read again only when this moves. Message thread only.
    std::uint64_t editGeneration() const;
    std::vector<PartInfo> readParts() const;
    mutable std::vector<PartInfo> partsRead;
    mutable std::uint64_t partsGeneration = ~std::uint64_t {};
    mutable std::pair<std::uint64_t, double> partsPresence { ~std::uint64_t {}, 0.0 }; // presence epoch, when applied
    // audioPart() views, kept as parts() keeps its list: while the edit and file presence are unchanged, for at most
    // half a second. A view still preparing a copy, or of an ARA part, is read again every time.
    std::optional<AudioPartView> readAudioPart(const juce::ValueTree&) const;
    struct AudioPartRead { std::uint64_t generation = 0, presence = 0; double when = 0; AudioPartView view; };
    mutable std::unordered_map<juce::String, AudioPartRead> audioPartsRead;
    // The editor's notes (notes()), kept while the edit and what the editor shows are unchanged.
    std::vector<NoteEdit> readEditorNotes() const;
    struct EditorNotesKey
    {
        std::uint64_t generation = ~std::uint64_t {};
        juce::ValueTree active;
        std::vector<juce::ValueTree> selection;
        juce::ValueTree takePart;
        int take = -1;
        bool operator==(const EditorNotesKey&) const = default;
    };
    mutable EditorNotesKey editorNotesKey;
    mutable std::vector<NoteEdit> editorNotesRead;
    // D70: each audio part's overlap at its start and its end, in seconds, as describeFades reads them.
    mutable std::unordered_map<const tracktion::WaveAudioClip*, std::pair<double, double>> overlapsRead;
    mutable std::uint64_t overlapsGeneration = ~std::uint64_t {};
    mutable juce::File packageSeen; // the document last found to be a package, and when (mediaRoot)
    mutable double packageSeenAt = 0;
    mutable std::map<juce::String, WarpCache> warpCache; // by clip item ID
    WarpCache& warpCacheFor(const tracktion::WaveAudioClip&) const;
    float warpRenderProgress(const juce::String& reference) const;
    void resumeWarpRenders();
    void removeUnusedWarpCopies();
    void stretchAudioClip(tracktion::WaveAudioClip&, double ratio, bool fromLeft);
    bool lengthenByWarp(tracktion::WaveAudioClip&, double ratio);
    void cancelQuantiseJobs();
    std::optional<PendingImport> audioImportPlan;
    std::vector<std::pair<juce::String, juce::String>> audioImportRefused;
    std::vector<juce::String> audioImportReplaces; // relink: the stored reference each file answers to
    ImportReport completeAudioImport();
    tracktion::Clip* findAnyPart(const juce::ValueTree&) const;
    tracktion::WaveAudioClip* findAudioPart(const juce::ValueTree&) const;
    // D70: after an edit that can change where audio parts overlap, each overlap gets its crossfade, a
    // changed overlap turns it on again and an ended one takes its fades away (inside the edit's undo
    // step). adoptCrossfades marks the overlaps a document opens with as summed, as they played before D70.
    void reconcileCrossfades();
    void adoptCrossfades(tracktion::Edit&);
    // The overlaps of a track's audio parts that have no crossfade yet are remembered as summed (D82 tails).
    void sumOverlaps(tracktion::AudioTrack&, juce::UndoManager*);
    void describeFades(AudioPartView&, const tracktion::WaveAudioClip&) const;
    // D87.
    void describeAra(AudioPartView&, tracktion::WaveAudioClip&) const;
    void leaveAra(tracktion::WaveAudioClip&, bool keepPlugin);
    juce::Result renderAraPart(tracktion::WaveAudioClip&, const juce::File& target);
    static juce::ValueTree araCopyState(tracktion::WaveAudioClip&);
    bool setUpAra(tracktion::WaveAudioClip&);
    // While it lives the Edit has no playback graph. Tracktion's graph keeps each ARA part's proxy alive; a part
    // leaving ARA must lose its proxy while it still names its plugin, or the plugin's objects are destroyed
    // later, outside an ARA editing scope.
    struct AraGraphRelease
    {
        explicit AraGraphRelease(ProjectSession&);
        ~AraGraphRelease();
        ProjectSession& session;
        bool active = false;
    };
    bool captureAraEdits(); // true when a part is live in ARA
    static void prepareStretch(tracktion::WaveAudioClip&); // Tracktion's proxy render, started now (a dormant ARA part)
    // D70's fade writer: both fades fitted to the part, without Tracktion's proportional rescale.
    static void writeAudioFades(tracktion::AudioClipBase&, double in, double out);
    // D05: tempo and meter edits keep audio parts in real time; restores what Tracktion's remap moved.
    struct AudioTimeLock
    {
        explicit AudioTimeLock(tracktion::Edit&);
        ~AudioTimeLock();
        tracktion::Edit& edit;
        std::vector<std::pair<tracktion::Clip::Ptr, tracktion::ClipPosition>> positions;
    };
    bool modified = false, playbackInitialised = false;
    // Plugins whose editor window was created since the last save, open or new document: only their flushed
    // state can differ because of the composer.
    juce::Array<tracktion::EditItemID> pluginsShownSinceSave;
    // F03 view state: saved with the document, restored on open, never in the dirty flag.
    bool documentEditorOpenState = false;
    int documentEditorHeightState = 480, documentRacksHeightState = 0;
    int tempoTrackHeightState = 64;
    bool tempoTrackCollapsedState = false;
    bool mixerShownState = false, racksShownState = false;
    int mixerSectionsState = mixerSectionsDefault;
    std::set<juce::String> mixerCollapsedState;
    ViewZoom viewZoomState;
    double waveformZoomState = 1;
    bool showGainLinesState = false, showEditorGainLinesState = false;
    ArrangementFits arrangementFitsState;
    struct MarkerLaneView { int height = marker::defaultHeight; bool collapsed = false; };
    std::map<juce::String, MarkerLaneView> markerLaneViews;
    tracktion::MarkerClip* markerClip(int id) const;
    // Appends a lane inside the caller's transaction and returns its id.
    juce::String appendMarkerLane(const juce::String& name);
    juce::Result writeMarkers(const std::vector<std::pair<int, marker::Marker>>&, const juce::String& undoName);
    PlayStartMode playStartModeState = PlayStartMode::resume;
    grid::Setting gridState;
    int rulerRowsState = timecode::bit(timecode::Format::bars);
    std::array<timecode::Format, 2> transportFormats { timecode::Format::bars, timecode::Format::time };
    mutable double lastSampleRate = 44100;
    // Where the last playback run started; a locate clears it.
    std::optional<double> playAnchor;
    tracktion::Plugin::Ptr pendingInstrument;
    juce::ValueTree pendingTrack;
    double loadStarted = 0;
    juce::String loadStatus;
};
}
