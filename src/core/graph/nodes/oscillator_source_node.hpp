#pragma once

#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::graph::nodes {

class OscillatorSourceNode final : public IAudioGraphNode {
public:
    static constexpr NodeParameterId kFrequencyParameter{0};

    explicit OscillatorSourceNode(float initialFrequencyHz = 440.0f);

    void process(const AudioBlockContext& context) noexcept override;
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 0; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return 1; }
    void setParameterRealtime(NodeParameterId id, float value) noexcept override;

private:
    double phase_{0.0};
    float frequencyHz_;
};

}
