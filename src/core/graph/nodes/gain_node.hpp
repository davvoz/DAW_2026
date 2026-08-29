#pragma once

#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::graph::nodes {

class GainNode final : public IAudioGraphNode {
public:
    static constexpr NodeParameterId kGainParameter{0};

    explicit GainNode(std::uint32_t numChannels, float initialGain = 1.0f);

    void process(const AudioBlockContext& context) noexcept override;
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return numChannels_; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return numChannels_; }
    void setParameterRealtime(NodeParameterId id, float value) noexcept override;

private:
    std::uint32_t numChannels_;
    float gain_;
};

}
