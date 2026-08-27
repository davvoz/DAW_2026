#pragma once

#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::graph::nodes {

// Elementwise amplitude scale, channel count fixed at construction. Used
// both for a per-chain "Gain" node and, positioned differently in the graph
// with more than one incoming connection, for a bus trim or the master
// fader — Bus/Master are not separate classes, see ARCHITECTURE.md
// decision 3 (Phase 3): summing multiple producers into one input is the
// graph engine's job, so from this node's point of view a bus and a chain
// gain are the exact same operation.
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

}  // namespace daw::core::graph::nodes
