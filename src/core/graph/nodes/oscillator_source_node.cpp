#include "core/graph/nodes/oscillator_source_node.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace daw::core::graph::nodes {

namespace {
constexpr float kMinFrequencyHz = 20.0f;
constexpr float kMaxFrequencyHz = 20000.0f;
}  // namespace

OscillatorSourceNode::OscillatorSourceNode(float initialFrequencyHz)
    : frequencyHz_(std::clamp(initialFrequencyHz, kMinFrequencyHz, kMaxFrequencyHz)) {}

void OscillatorSourceNode::process(const AudioBlockContext& context) noexcept {
    float* out = context.outputs[0];
    const double phaseIncrement = 2.0 * std::numbers::pi * static_cast<double>(frequencyHz_) / context.sampleRate;
    for (std::uint32_t frame = 0; frame < context.numFrames; ++frame) {
        out[frame] = static_cast<float>(std::sin(phase_));
        phase_ += phaseIncrement;
        if (phase_ >= 2.0 * std::numbers::pi) {
            phase_ -= 2.0 * std::numbers::pi;
        }
    }
}

void OscillatorSourceNode::setParameterRealtime(NodeParameterId id, float value) noexcept {
    if (id == kFrequencyParameter) {
        frequencyHz_ = std::clamp(value, kMinFrequencyHz, kMaxFrequencyHz);
    }
}

}  // namespace daw::core::graph::nodes
