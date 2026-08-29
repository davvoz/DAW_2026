#pragma once

#include <cstdint>
#include <span>

#include "core/graph/transport_snapshot.hpp"

namespace daw::core::graph {

struct AudioBlockContext {
    std::span<const float* const> inputs;
    std::span<float* const> outputs;
    std::uint32_t numFrames{0};
    double sampleRate{0.0};

    TransportSnapshot transport;
};

enum class NodeParameterId : std::uint32_t {};

class IAudioGraphNode {
public:
    virtual ~IAudioGraphNode() = default;

    virtual void process(const AudioBlockContext& context) noexcept = 0;

    [[nodiscard]] virtual std::uint32_t numInputChannels() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t numOutputChannels() const noexcept = 0;

    virtual void setParameterRealtime(NodeParameterId id, float value) noexcept = 0;
};

}
