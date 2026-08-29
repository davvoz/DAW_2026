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
    void drawSelectedClipEditor(std::vector<ArrangementTrack>& tracks, const daw::core::tempo::TempoMap& tempoMap);

    void ensureEngineLoaded(daw::gui::backend::PlaybackEngine& engine, const daw::core::tempo::TempoMap& tempoMap);

    void syncDirtyTracks(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine);

    void pasteClipboard(std::vector<ArrangementTrack>& tracks, const daw::gui::backend::PlaybackEngine& engine,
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

    struct ClipboardEntry {
        bool isMidi{false};
        std::size_t sourceTrackIndex{0};
        ArrangementClip audioClip;
        ArrangementMidiClip midiClip;
    };
    std::optional<ClipboardEntry> clipboard_;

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

    daw::core::tempo::TimeSignatureMap timeSignatureMap_;
};

}
