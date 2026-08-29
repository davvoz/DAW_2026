#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::plugin_host {

using ParameterId = daw::core::graph::NodeParameterId;

struct ParameterInfo {
    ParameterId id{};
    std::string name;
    float minValue{0.0f};
    float maxValue{1.0f};
    float defaultValue{0.0f};
};

class IPluginInstance : public daw::core::graph::IAudioGraphNode {
public:
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual std::size_t numParameters() const noexcept = 0;
    [[nodiscard]] virtual ParameterInfo parameterInfo(std::size_t index) const = 0;

    [[nodiscard]] virtual float getParameterRealtime(ParameterId id) const noexcept = 0;
};

}
