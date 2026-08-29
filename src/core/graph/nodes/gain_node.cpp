#include "core/graph/nodes/gain_node.hpp"

#include <algorithm>

namespace daw::core::graph::nodes {

namespace {

constexpr float kMinGain = 0.0f;
constexpr float kMaxGain = 2.0f;
}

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

}
