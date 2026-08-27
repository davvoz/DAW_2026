#pragma once

#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::graph::nodes {

// Mono sine source with no inputs. Its current purpose is standing in for
// the future Clip/Warp source chain (Phase 4/9, not built yet) so the graph
// engine has something to exercise end to end; it may or may not survive as
// a genuine built-in test-tone utility once real sources exist. Amplitude
// is deliberately NOT a parameter here: a GainNode placed right after this
// one in the graph owns that (see ARCHITECTURE.md decision 3) — this node's
// only responsibility is "produce a tone at a given frequency".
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

}  // namespace daw::core::graph::nodes
