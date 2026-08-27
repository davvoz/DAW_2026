#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/clip/audio_clip.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/project/track.hpp"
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
};

// One placed MIDI clip. No separate label field needed — unlike AudioClip,
// core::midi::MidiClip already carries its own `name`.
struct ArrangementMidiClip {
    daw::core::midi::MidiClip clip;
};

// One track as edited in the Arrangement view. Mirrors core::project::Track
// (name, kind, numChannels, clips/midiClips) — converted to a real
// core::project::Track only at rebuild time (see ArrangementView::rebuild()).
// `kind` is fixed for the life of the track, same as every mainstream DAW:
// an Audio track only ever gains entries in `clips`, a Midi track only ever
// gains entries in `midiClips` (see core::project::TrackKind's own comment).
struct ArrangementTrack {
    std::string name;
    daw::core::project::TrackKind kind{daw::core::project::TrackKind::Audio};
    std::uint32_t numChannels{2};  // Audio kind only
    std::vector<ArrangementClip> clips;
    std::vector<ArrangementMidiClip> midiClips;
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
// GraphEngine offers no live "push this edit into the running graph" path
// (Fase 3) — the same limitation every playback path in this codebase
// already accepts. Every edit made here (structural: add/remove/move a
// clip or track; or in-place: a note, a warp marker, a trim/fade/gain
// value) only takes effect after a rebuild: the explicit "Applica" button,
// or automatically when Play is pressed while an edit is pending. There is
// no cheap way to know from inside this class whether a given frame's
// PianoRollView/WaveformView interaction actually changed anything (neither
// returns a changed-bool) — this class conservatively assumes any frame in
// which a clip's detail editor is open might have changed it, rather than
// risk silently not rebuilding after a real edit. The visible cost is
// `needsRebuild_` (and therefore the "Applica" button) staying active while
// a clip is merely being looked at, not just edited — a harmless
// over-approximation, not a correctness gap.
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
    void rebuild(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                 const daw::core::tempo::TempoMap& tempoMap);

    // Ctrl+C / Ctrl+V handling for the currently selected clip (see
    // drawTimeline()'s own keyboard-shortcut block). Pastes onto the
    // clipboard's own source track, at the current playhead position — no
    // separate "paste target" selection exists, matching the simplest
    // mainstream-DAW convention (Ableton/Logic/FL all default a bare paste
    // to the copied clip's own track).
    void pasteClipboard(std::vector<ArrangementTrack>& tracks, const daw::gui::backend::PlaybackEngine& engine,
                         const daw::core::tempo::TempoMap& tempoMap);

    float pixelsPerSecond_{80.0f};
    bool needsRebuild_{true};
    std::string statusMessage_{"Nessuna traccia ancora applicata al motore. Premi Play per iniziare."};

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
