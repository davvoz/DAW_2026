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

struct ArrangementClip {
    daw::core::clip::AudioClip clip;
    std::string label;

    // Wav file this clip's audio was loaded from; empty for clips whose source is generated
    // (e.g. the demo tone) rather than loaded from disk. Used to reload clip.source on project open.
    std::string sourcePath;

    std::optional<daw::core::graph::NodeId> wiredNode;
};

struct ArrangementMidiClip {
    daw::core::midi::MidiClip clip;

    std::optional<daw::core::graph::NodeId> wiredNode;
};

struct ArrangementTrack {
    std::string name;
    daw::core::project::TrackKind kind{daw::core::project::TrackKind::Audio};
    std::uint32_t numChannels{2};
    std::vector<ArrangementClip> clips;
    std::vector<ArrangementMidiClip> midiClips;

    std::optional<daw::core::routing::MixerChannelId> wiredChannel;

    bool dirty{true};
};

class ArrangementView {
public:
    ArrangementView();

    void draw(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
              daw::core::tempo::TempoMap& tempoMap);

private:
    void drawToolbar(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                      daw::core::tempo::TempoMap& tempoMap);
    void drawTimeline(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                       const daw::core::tempo::TempoMap& tempoMap);
    void drawSelectedClipEditor(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                                 const daw::core::tempo::TempoMap& tempoMap);

    void drawProjectControls(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                              daw::core::tempo::TempoMap& tempoMap);
    void newProject(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                     daw::core::tempo::TempoMap& tempoMap);
    void openProject(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                      daw::core::tempo::TempoMap& tempoMap);
    void saveProject(const std::vector<ArrangementTrack>& tracks, const daw::core::tempo::TempoMap& tempoMap);
    void saveProjectAs(const std::vector<ArrangementTrack>& tracks, const daw::core::tempo::TempoMap& tempoMap);
    // Fully tears down and rebuilds the audio engine (AudioEngine/Mixer/device, not just the
    // graph connections) for the vector of tracks as it stands right now, then marks every track
    // dirty so the ordinary syncDirtyTracks() path re-wires them next frame. Used by New/Open
    // instead of disconnecting tracks one by one: MixerChannelId/NodeId handles from a previous
    // project must never be reused, and this is also how a freshly loaded TempoMap/TimeSignatureMap
    // actually reaches the engine (PlaybackEngine only applies them when the engine is (re)built).
    void resetEngineForCurrentTracks(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                                      const daw::core::tempo::TempoMap& tempoMap);
    // Clears every piece of transient view state that could otherwise outlive a project switch:
    // selection, drag/marquee state, warp marker edit buffer, and clipboards. Without this, e.g.
    // warp marker edits made against a clip in the previous project can be written into a clip at
    // the same selection index in the newly loaded one (selection-unchanged shortcut in
    // drawSelectedClipEditor never notices the underlying project changed).
    void resetTransientViewState();

    void ensureEngineLoaded(daw::gui::backend::PlaybackEngine& engine, const daw::core::tempo::TempoMap& tempoMap);

    void syncDirtyTracks(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine);

    void pasteClipboard(std::vector<ArrangementTrack>& tracks, const daw::gui::backend::PlaybackEngine& engine,
                         const daw::core::tempo::TempoMap& tempoMap);

    void duplicateSelection(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                             const daw::core::tempo::TempoMap& tempoMap);

    float pixelsPerSecond_{80.0f};

    static constexpr double kSyncThrottleSeconds = 0.15;

    double lastSyncSeconds_{-1000.0};

    bool snapToGridEnabled_{true};
    std::string statusMessage_{"Pronto."};

    struct DragState {
        std::size_t trackIndex{0};
        std::size_t clipIndex{0};

        enum class Mode { Move, TrimStart, TrimEnd };
        Mode mode{Mode::Move};

        double startPositionAtDragBeginSeconds{0.0};

        double sourceOffsetAtDragBeginSeconds{0.0};

        double lengthAtDragBeginSeconds{0.0};

        double lengthAtDragBeginBeats{0.0};
    };
    std::optional<DragState> drag_;

    struct Selection {
        std::size_t trackIndex{0};
        std::size_t clipIndex{0};

        [[nodiscard]] bool operator==(const Selection&) const noexcept = default;
    };
    std::optional<Selection> selection_;

    std::vector<Selection> selectedClips_;
    std::vector<std::size_t> selectedTracks_;

    struct ClipboardEntry {
        bool isMidi{false};
        std::size_t sourceTrackIndex{0};
        double relativeOffsetSeconds{0.0};
        double relativeOffsetBeats{0.0};
        ArrangementClip audioClip;
        ArrangementMidiClip midiClip;
    };
    std::vector<ClipboardEntry> clipClipboard_;
    std::vector<ArrangementTrack> trackClipboard_;

    std::optional<Selection> lastSyncedSelection_;
    daw::gui::pianoroll::PianoRollView pianoRollView_;
    daw::gui::inspector::NoteInspectorView noteInspector_;
    float swingPercent_{50.0f};

    daw::gui::waveform_editor::WaveformView waveformView_;
    std::vector<daw::gui::waveform_editor::EditableWarpMarker> selectedClipWarpMarkers_;

    bool loopEnabled_{false};
    double loopStartSeconds_{0.0};
    double loopEndSeconds_{0.0};

    struct LoopDragState {
        enum class Mode { Create, Move, ResizeStart, ResizeEnd };
        Mode mode{Mode::Create};

        double startSecondsAtDragBegin{0.0};
        double endSecondsAtDragBegin{0.0};

        double anchorSeconds{0.0};
    };
    std::optional<LoopDragState> loopDrag_;

    float arrangementBodyHeight_{380.0f};
    float clipEditorHeight_{320.0f};

    struct PanelResizeState {
        std::string panelId;
        float heightAtDragBegin{0.0f};
    };
    std::optional<PanelResizeState> panelResize_;

    void drawPanelResizeSplitter(const char* id, float& height, float minHeight, float maxHeight);

    struct MarqueeSelectionState {
        float anchorScreenX{0.0f};
        float anchorScreenY{0.0f};
        bool additive{false};
        std::vector<Selection> baseSelection;
    };
    std::optional<MarqueeSelectionState> marqueeSelection_;

    daw::core::tempo::TimeSignatureMap timeSignatureMap_;

    std::string currentProjectPath_;
};

}
