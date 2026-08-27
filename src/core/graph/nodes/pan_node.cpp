#include "core/graph/nodes/pan_node.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace daw::core::graph::nodes {

namespace {
constexpr float kMinPan = -1.0f;
constexpr float kMaxPan = 1.0f;
}  // namespace

PanNode::PanNode(float initialPan) : pan_(std::clamp(initialPan, kMinPan, kMaxPan)) {
    recomputeGains();
}

void PanNode::recomputeGains() noexcept {
    const double angle = (static_cast<double>(pan_) + 1.0) * std::numbers::pi / 4.0;
    leftGain_ = static_cast<float>(std::cos(angle));
    rightGain_ = static_cast<float>(std::sin(angle));
}

void PanNode::process(const AudioBlockContext& context) noexcept {
    const float* in = context.inputs[0];
    float* left = context.outputs[0];
    float* right = context.outputs[1];
    for (std::uint32_t frame = 0; frame < context.numFrames; ++frame) {
        const float sample = in[frame];
        left[frame] = sample * leftGain_;
        right[frame] = sample * rightGain_;
    }
}

void PanNode::setParameterRealtime(NodeParameterId id, float value) noexcept {
    if (id == kPanParameter) {
        pan_ = std::clamp(value, kMinPan, kMaxPan);
        recomputeGains();
    }
}

}  // namespace daw::core::graph::nodes
