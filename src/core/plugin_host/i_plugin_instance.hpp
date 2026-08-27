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

// A running instance of a hosted plugin. It is also a graph node: the audio
// graph (Phase 3) treats a plugin exactly like any other processor, which is
// the point of the abstraction — the Core never has to special-case
// "plugin" versus "built-in" nodes. setParameterRealtime() is inherited
// from IAudioGraphNode unchanged (Phase 3 moved it there precisely so
// built-in nodes and plugins share one parameter-routing mechanism); this
// interface only adds what is specific to being a hosted plugin: metadata
// and the ability to read a parameter back (needed for automation/UI
// display, not needed by simple built-in nodes yet).
class IPluginInstance : public daw::core::graph::IAudioGraphNode {
public:
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual std::size_t numParameters() const noexcept = 0;
    [[nodiscard]] virtual ParameterInfo parameterInfo(std::size_t index) const = 0;

    // Realtime-safe: called from the audio thread only.
    [[nodiscard]] virtual float getParameterRealtime(ParameterId id) const noexcept = 0;
};

}  // namespace daw::core::plugin_host
