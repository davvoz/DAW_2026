#pragma once

#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::graph::nodes {

class PanNode final : public IAudioGraphNode {
public:
    static constexpr NodeParameterId kPanParameter{0};

    explicit PanNode(float initialPan = 0.0f);

    void process(const AudioBlockContext& context) noexcept override;
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 1; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return 2; }
    void setParameterRealtime(NodeParameterId id, float value) noexcept override;

private:

    void recomputeGains() noexcept;

    float pan_;
    float leftGain_;
    float rightGain_;
};

}
