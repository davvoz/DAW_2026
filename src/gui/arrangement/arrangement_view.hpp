#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/clip/audio_clip.hpp"
#include "core/graph/node_id.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/project/track.hpp"
#include "core/routing/mixer_types.hpp"
#include "core/tempo/time_signature_map.hpp"
#include "gui/browser/file_browser_view.hpp"
#include "gui/inspector/note_inspector_view.hpp"
#include "gui/pianoroll/piano_roll_view.hpp"
#include "gui/waveform_editor/waveform_view.hpp"

namespace daw::gui::backend {
class PlaybackEngine;
}

namespace daw::core::tempo {
class TempoMap;
}

namespace daw::gui::arrangement {

// One placed audio clip plus the display metadata core::clip::AudioClip
// itself deliberately doesn't carry (Core stays pure domain data with no
// notion of a human-readable label — see core/clip/audio_clip.hpp).
struct ArrangementClip {
    daw::core::clip::AudioClip clip;
    std::string label;  // filename stem, or "Tono NNNHz" for a synthetic source

    // The live graph node currently playing this clip, if any — set by
    // ArrangementView::syncDirtyTracks() the first time this clip is wired
    // in, nullopt before that (or right after this clip's node was just
    // retired ahead of being replaced). Never touched outside that method;
    // see ArrangementTrack::dirty for why a *changed* clip is always fully
    // retired and re-added rather than patched in place.
    std::optional<daw::core::graph::NodeId> wiredNode;
};

// One placed MIDI clip. No separate label field needed — unlike AudioClip,
// core::midi::MidiClip already carries its own `name`.
struct ArrangementMidiClip {
    daw::core::midi::MidiClip clip;

    // See ArrangementClip::wiredNode's own comment — identical role.
    std::optional<daw::core::graph::NodeId> wiredNode;
};

// One track as edited in the Arrangement view. Mirrors core::project::Track
// (name, kind, numChannels, clips/midiClips) — converted to a real
// core::project::Track only where PlaybackEngine::addTrack() needs the raw
// fields (see ArrangementView::syncDirtyTracks()). `kind` is fixed for the
// life of the track, same as every mainstream DAW: an Audio track only ever
// gains entries in `clips`, a Midi track only ever gains entries in
// `midiClips` (see core::project::TrackKind's own comment).
struct ArrangementTrack {
    std::string name;
    daw::core::project::TrackKind kind{daw::core::project::TrackKind::Audio};
    std::uint32_t numChannels{2};  // Audio kind only
    std::vector<ArrangementClip> clips;
    std::vector<ArrangementMidiClip> midiClips;

    // This track's Mixer channel, once ArrangementView::syncDirtyTracks()
    // has wired it in — nullopt until then (every freshly-added track
    // starts nullopt+dirty, so the very next sync pass wires it).
    std::optional<daw::core::routing::MixerChannelId> wiredChannel;

    // Sync's whole diffing strategy: rather than a per-field diff of what
    // changed (fragile — AudioClip/MidiClip have no operator== and no
    // stable id, and a deep field-by-field comparison risks silently
    // missing one, i.e. an edit that plays back stale — see this
    // increment's own design notes), any edit anywhere in this track just
    // sets this to true. The next sync pass (see
    // ArrangementView::syncDirtyTracks()) then unconditionally retires and
    // re-adds *every* clip in this track — more nodes churned than a
    // precise diff would need, but correct by construction: nothing can be
    // silently missed. Starts true so a freshly-constructed track gets
    // wired on the first sync.
    bool dirty{true};
};

// The unified arrangement view (post-"motore unico", post-"Arrangement view
// unificata"): every track stacked vertically, each with a horizontal lane
// showing its clips positioned on one shared timeline, a moving playhead,
// click-to-seek on the ruler, drag-to-move clips — plus, since this
// increment, an inline detail editor below the timeline for whichever clip
// is currently selected (click a clip once to select it): the Piano Roll
// for a MIDI clip, or the warp/trim/fade/gain editor for an audio clip.
// This is what lets the separate "Piano Roll"/"Clip Editor" tabs be removed
// entirely — there is exactly one screen now, matching the user's original
// critique of the old three-tab structure to its logical end (see
// ARCHITECTURE.md, "Arrangement view unificata" and this increment's own
// entry).
//
// Edits reach the running engine live, without a manual "Applica" step or
// an audible engine teardown: every structural or in-place edit (add/
// remove/move a clip or track; a note, a warp marker, a trim/fade/gain
// value) marks its ArrangementTrack::dirty; once per frame,
// syncDirtyTracks() pushes every dirty track's current content into
// PlaybackEngine's incremental graph-editing API (addTrack()/
// addAudioClipNode()/addMidiClipNode()/removeClipNode()/removeTrack()/
// commitGraphChanges(), see playback_engine.hpp) — which mutates the
// already-running AudioEngine's graph in place (see
// application::GraphEngine's own "a node is never destroyed, only
// disconnected" design) instead of tearing it down and rebuilding it from
// scratch the way the old "Applica" button used to.
//
// There is no cheap way to know from inside this class whether a given
// frame's PianoRollView/WaveformView interaction actually changed anything
// (neither returns a changed-bool), so `dirty` is set conservatively — any
// frame in which a clip's detail editor is open marks its track dirty,
// whether or not anything in it actually changed. Combined with
// syncDirtyTracks()'s own throttle (see kSyncThrottleSeconds), the
// practical cost is a harmless trickle of retired-but-never-freed nodes
// while a clip is merely being looked at, not a rebuild storm — see
// ArrangementTrack::dirty and syncDirtyTracks() for the rest of this
// design.
class ArrangementView {
public:
    ArrangementView();

    // Call between ImGui::NewFrame() and ImGui::Render(). `tracks` is
    // mutated in place. `tempoMap` is forwarded to
    // PlaybackEngine::loadProject() whenever a rebuild happens, and is
    // itself editable here (the project's single shared tempo, replacing
    // the old per-clip-tab BPM field — see this increment's own notes).
    void draw(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
              daw::core::tempo::TempoMap& tempoMap);

private:
    void drawToolbar(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                      daw::core::tempo::TempoMap& tempoMap);
    void drawTimeline(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                       const daw::core::tempo::TempoMap& tempoMap);
    void drawSelectedClipEditor(std::vector<ArrangementTrack>& tracks, const daw::core::tempo::TempoMap& tempoMap);

    // Opens the device on first use (a fresh PlaybackEngine, or right after
    // an explicit reload) by loading a deliberately empty Project — real
    // content always arrives afterward through syncDirtyTracks()'s
    // incremental calls, never through this. A no-op once
    // engine.isLoaded() is already true, which after the first call it
    // always is (nothing in this view calls PlaybackEngine::loadProject()
    // again). Also reapplies this view's own loop region/enabled state,
    // same reasoning as PlaybackEngine::loadProject()'s own doc comment: a
    // freshly opened AudioEngine always starts with loop state disabled.
    void ensureEngineLoaded(daw::gui::backend::PlaybackEngine& engine, const daw::core::tempo::TempoMap& tempoMap);

    // Once per frame (called at the end of draw()): wires every dirty
    // track's current clips into the already-running engine via
    // PlaybackEngine's incremental API (see ArrangementTrack::dirty), then
    // issues one PlaybackEngine::commitGraphChanges() covering every track
    // synced this pass. Throttled to at most once every
    // kSyncThrottleSeconds — see its own definition for why: `dirty` is set
    // conservatively (e.g. any frame a clip's detail editor is open, not
    // just a frame that actually changed it), and every clip a sync
    // touches gets a brand-new graph node (the old one is retired, never
    // freed — see application::GraphEngine's own design) whether or not it
    // really needed one, so syncing on every single frame would churn
    // through GraphEngine's fixed node budget far faster than real edits
    // ever would. Track/clip *removal* bypasses this throttle entirely —
    // see drawTimeline()'s own removal blocks, which disconnect and commit
    // immediately so a deletion is never still audible up to a throttle
    // window later.
    void syncDirtyTracks(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine);

    // Ctrl+C / Ctrl+V handling for the currently selected clip (see
    // drawTimeline()'s own keyboard-shortcut block). Pastes onto the
    // clipboard's own source track, at the current playhead position — no
    // separate "paste target" selection exists, matching the simplest
    // mainstream-DAW convention (Ableton/Logic/FL all default a bare paste
    // to the copied clip's own track).
    void pasteClipboard(std::vector<ArrangementTrack>& tracks, const daw::gui::backend::PlaybackEngine& engine,
                         const daw::core::tempo::TempoMap& tempoMap);

    float pixelsPerSecond_{80.0f};

    // See syncDirtyTracks()'s own comment for why this throttle exists.
    // 150ms is short enough that an edit feels immediate, long enough that
    // a continuous interaction (a slider drag, a clip's detail editor
    // sitting open) syncs a handful of times per second rather than once
    // per frame.
    static constexpr double kSyncThrottleSeconds = 0.15;
    // Set to a value far enough in the past that the very first dirty
    // frame always syncs immediately, never waiting out the throttle.
    double lastSyncSeconds_{-1000.0};

    // Snaps every interactive timeline placement (clip move/trim, loop
    // region create/move/resize, double-click clip creation — see
    // drawTimeline()'s own snapSeconds/snapBeats/gridResolutionBeatsAt
    // lambdas) to the nearest grid line, reusing WarpMarkerTrack::snapToGrid()
    // (Fase 4) rather than a new snap primitive — same "nearest grid line"
    // semantics already used by the Piano Roll (gui/pianoroll/piano_roll_grid.cpp)
    // and MIDI quantization. The grid resolution itself follows the
    // governing time signature's denominator-note (4/4 -> quarter, 6/8 ->
    // eighth), not a fixed quarter note. On by default, matching mainstream
    // DAW convention.
    bool snapToGridEnabled_{true};
    std::string statusMessage_{"Pronto."};

    // Set while dragging a clip: which track/clip index, what kind of drag
    // (moving the whole clip, or trimming one edge — see drawTimeline()'s
    // own comment on why MIDI clips only ever get TrimEnd, never
    // TrimStart), and enough of a snapshot at drag start for each frame to
    // compute an absolute new value from the *current* total mouse delta
    // rather than compounding per-frame deltas.
    struct DragState {
        std::size_t trackIndex{0};
        std::size_t clipIndex{0};

        enum class Mode { Move, TrimStart, TrimEnd };
        Mode mode{Mode::Move};

        // Move (audio+MIDI): the clip's own start, in seconds (MIDI clips
        // convert to/from beats at the drag boundary).
        double startPositionAtDragBeginSeconds{0.0};

        // TrimStart (audio only): sourceOffsetSeconds at drag begin,
        // nudged by the same delta as startPositionAtDragBeginSeconds so
        // the clip's *end* stays fixed while its start trims (see the math
        // in drawTimeline()'s own TrimStart drag-update block).
        double sourceOffsetAtDragBeginSeconds{0.0};

        // TrimEnd (audio): the clip's resolved sourceLengthSeconds at drag
        // begin. TrimStart (audio): the length to preserve while trimming
        // the start (same resolved value, reused).
        double lengthAtDragBeginSeconds{0.0};

        // TrimEnd (MIDI only): the clip's resolved length in beats
        // (midiClipDurationBeats(), which already applies clip.lengthBeats
        // when set) at drag begin.
        double lengthAtDragBeginBeats{0.0};
    };
    std::optional<DragState> drag_;

    // Which clip's inline detail editor is open below the timeline. A
    // plain click (no drag) on a clip selects it; clicking empty lane
    // background, or the editor's own close button, clears it.
    struct Selection {
        std::size_t trackIndex{0};
        std::size_t clipIndex{0};

        [[nodiscard]] bool operator==(const Selection&) const noexcept = default;
    };
    std::optional<Selection> selection_;

    // Holds a full value copy of whichever clip was last Ctrl+C'd (see
    // drawTimeline()), tagged with its kind and originating track index so
    // Ctrl+V knows where and how to paste it back without a separate
    // "target track" selection step. Cleared never (survives across
    // selection changes and rebuilds, same as a real OS clipboard would) —
    // only ever overwritten by the next copy.
    struct ClipboardEntry {
        bool isMidi{false};
        std::size_t sourceTrackIndex{0};
        ArrangementClip audioClip;
        ArrangementMidiClip midiClip;
    };
    std::optional<ClipboardEntry> clipboard_;

    // Per-kind editing state, reset whenever `selection_` changes identity
    // (see drawSelectedClipEditor()'s own resync logic) — both PianoRollView
    // (its own note selection) and the warp-marker editable list would
    // otherwise keep pointing at indices from whatever clip was selected
    // before.
    std::optional<Selection> lastSyncedSelection_;
    daw::gui::pianoroll::PianoRollView pianoRollView_;
    daw::gui::inspector::NoteInspectorView noteInspector_;
    float swingPercent_{50.0f};

    daw::gui::waveform_editor::WaveformView waveformView_;
    std::vector<daw::gui::waveform_editor::EditableWarpMarker> selectedClipWarpMarkers_;
    daw::gui::browser::FileBrowserView fileBrowser_;

    // Timeline loop region, in project seconds (FreeSync mode — this view's
    // timeline is laid out in seconds, not beats, same as
    // pixelsPerSecond_). Lives here rather than in Project/ArrangementTrack
    // because it is playback-transport state, not arrangement content — the
    // same reasoning that already put timeSignatureMap_ on this class
    // instead of on Project. Applied live to PlaybackEngine (no rebuild
    // needed, see PlaybackEngine::setLoopEnabled/setLoopRegion) both on
    // every edit and once after each rebuild() (a fresh AudioEngine always
    // resets loop state to disabled/empty).
    bool loopEnabled_{false};
    double loopStartSeconds_{0.0};
    double loopEndSeconds_{0.0};

    // Drag state for editing the loop region directly on the timeline's
    // loop strip (see drawTimeline()'s own loop-strip block) — analogous to
    // DragState above, but for the one loop region rather than a clip.
    struct LoopDragState {
        enum class Mode { Create, Move, ResizeStart, ResizeEnd };
        Mode mode{Mode::Create};

        // Move/ResizeStart/ResizeEnd: the region's own bounds at drag
        // begin, so each frame computes an absolute new value from the
        // current total mouse delta rather than compounding per-frame
        // deltas (same reasoning as DragState's own snapshot fields).
        double startSecondsAtDragBegin{0.0};
        double endSecondsAtDragBegin{0.0};

        // Create only: the fixed edge the drag started from; the moving
        // mouse position becomes the other edge.
        double anchorSeconds{0.0};
    };
    std::optional<LoopDragState> loopDrag_;

    // The ruler's own bar/beat grid (see drawTimeline()) and, since this
    // increment, the project's real time signature: passed to
    // PlaybackEngine::loadProject() on every rebuild(), which copies it into
    // AudioEngine::timeSignatureMap() so TransportSnapshot::timeSigNumerator/
    // Denominator/Valid carry real values every block (see AudioEngine::
    // onAudioBlock()) instead of the always-false placeholder they used to
    // be. MidiClipPlayerNode still has no use for it (notes are always
    // quarter-note-relative regardless of signature, see
    // TimeSignatureMap's own class comment); the one real downstream
    // consumer today is vst3_plugin_instance.cpp's ProcessContext.
    daw::core::tempo::TimeSignatureMap timeSignatureMap_;
};

}  // namespace daw::gui::arrangement
