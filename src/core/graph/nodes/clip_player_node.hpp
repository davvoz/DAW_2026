#pragma once

#include <memory>

#include "core/clip/audio_sample_buffer.hpp"
#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::graph::nodes {

class ClipPlayerNode final : public IAudioGraphNode {
public:

    ClipPlayerNode(std::shared_ptr<const daw::core::clip::AudioSampleBuffer> buffer, double clipStartPositionSeconds,
                    bool loop);

    void process(const AudioBlockContext& context) noexcept override;
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 0; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return numChannels_; }
    void setParameterRealtime(NodeParameterId, float) noexcept override {}

private:
    std::shared_ptr<const daw::core::clip::AudioSampleBuffer> buffer_;
    double clipStartPositionSeconds_;
    bool loop_;
    std::uint32_t numChannels_;
};

}
