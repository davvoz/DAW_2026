#pragma once

#include <array>
#include <memory>
#include <vector>

#include "core/graph/i_audio_graph_node.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/plugin_host/i_plugin_instance.hpp"

namespace daw::core::graph::nodes {

// Plays a MidiClip's notes through a hosted plugin instrument (numInputChannels() == 0, i.e. an
// event-driven source) instead of the built-in SimpleSynthVoice pool that MidiClipPlayerNode
// uses. The instrument handles its own polyphony -- this node only needs to translate the clip's
// notes for the current block into pushNoteOn()/pushNoteOff() calls before delegating to the
// instrument's own process().
class InstrumentClipPlayerNode final : public IAudioGraphNode {
public:
    static constexpr std::size_t kMaxTrackedNotes = 32;

    InstrumentClipPlayerNode(std::shared_ptr<const daw::core::midi::MidiClip> clip,
                              std::unique_ptr<daw::core::plugin_host::IPluginInstance> instrument,
                              std::uint32_t maxBlockFrames, double fallbackTempoBpm = 120.0);
    ~InstrumentClipPlayerNode() override;

    InstrumentClipPlayerNode(const InstrumentClipPlayerNode&) = delete;
    InstrumentClipPlayerNode& operator=(const InstrumentClipPlayerNode&) = delete;

    void process(const AudioBlockContext& context) noexcept override;
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 0; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return 1; }
    void setParameterRealtime(NodeParameterId id, float value) noexcept override;

private:
    struct TrackedNote {
        std::uint8_t pitch{0};
        double offBeat{0.0};
        bool active{false};
    };

    std::shared_ptr<const daw::core::midi::MidiClip> clip_;
    std::unique_ptr<daw::core::plugin_host::IPluginInstance> instrument_;
    double fallbackTempoBpm_;

    std::uint32_t instrumentOutputChannels_;
    std::vector<float> scratchBuffer_;          // instrumentOutputChannels_ * maxBlockFrames, contiguous per channel
    std::vector<float*> scratchChannelPointers_;

    std::int64_t freeRunningSamplePosition_{0};
    bool hasProcessedBlock_{false};
    double lastBlockEndBeat_{0.0};

    std::array<TrackedNote, kMaxTrackedNotes> trackedNotes_{};

    void allNotesOff(std::int32_t sampleOffset) noexcept;
};

}
