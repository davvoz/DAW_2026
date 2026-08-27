#pragma once

#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::graph::nodes {

// Mono-to-stereo equal-power panner. A distinct class from GainNode (not
// just "gain with two channels"): its single responsibility is distributing
// one channel's energy across a stereo field, which is a different
// operation from scaling amplitude — changing the channel count is exactly
// the kind of thing that should not be folded into GainNode's contract.
class PanNode final : public IAudioGraphNode {
public:
    static constexpr NodeParameterId kPanParameter{0};  // -1.0 (left) .. +1.0 (right)

    explicit PanNode(float initialPan = 0.0f);

    void process(const AudioBlockContext& context) noexcept override;
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 1; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return 2; }
    void setParameterRealtime(NodeParameterId id, float value) noexcept override;

private:
    // Recomputes leftGain_/rightGain_ from pan_. Called only when the
    // parameter changes (not per-sample): the equal-power law needs
    // sin/cos, and there is no reason to pay that cost in the per-frame
    // loop when pan changes far less often than once per block.
    void recomputeGains() noexcept;

    float pan_;
    float leftGain_;
    float rightGain_;
};

}  // namespace daw::core::graph::nodes
