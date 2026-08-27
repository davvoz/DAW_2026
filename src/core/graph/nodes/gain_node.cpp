#include "core/graph/nodes/gain_node.hpp"

#include <algorithm>

namespace daw::core::graph::nodes {

namespace {
// setParameterRealtime is where a GUI-originated (i.e. external-boundary)
// value lands on this node, so it is clamped here rather than trusted —
// same reasoning as the Phase 2 AudioEngine gain clamp, just relocated to
// the node that actually owns the "gain" semantics now that parameter
// routing is generic (see ARCHITECTURE.md decision 1).
constexpr float kMinGain = 0.0f;
constexpr float kMaxGain = 2.0f;
}  // namespace

GainNode::GainNode(std::uint32_t numChannels, float initialGain)
    : numChannels_(numChannels), gain_(std::clamp(initialGain, kMinGain, kMaxGain)) {}

void GainNode::process(const AudioBlockContext& context) noexcept {
    for (std::uint32_t channel = 0; channel < numChannels_; ++channel) {
        const float* in = context.inputs[channel];
        float* out = context.outputs[channel];
        for (std::uint32_t frame = 0; frame < context.numFrames; ++frame) {
            out[frame] = in[frame] * gain_;
        }
    }
}

void GainNode::setParameterRealtime(NodeParameterId id, float value) noexcept {
    if (id == kGainParameter) {
        gain_ = std::clamp(value, kMinGain, kMaxGain);
    }
}

}  // namespace daw::core::graph::nodes
