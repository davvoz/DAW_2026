#pragma once

#include <memory>

#include "core/graph/i_audio_graph_node.hpp"
#include "core/midi/midi_clip.hpp"

namespace daw::core::graph::nodes {

class MidiClipPlayerNode final : public IAudioGraphNode {
public:
    static constexpr std::uint32_t kMaxVoices = 16;

    explicit MidiClipPlayerNode(std::shared_ptr<const daw::core::midi::MidiClip> clip, double fallbackTempoBpm = 120.0);
    ~MidiClipPlayerNode() override;

    MidiClipPlayerNode(const MidiClipPlayerNode&) = delete;
    MidiClipPlayerNode& operator=(const MidiClipPlayerNode&) = delete;

    void process(const AudioBlockContext& context) noexcept override;
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 0; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return 1; }
    void setParameterRealtime(NodeParameterId, float) noexcept override {}

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
