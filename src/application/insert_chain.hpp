#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "application/audio_engine.hpp"
#include "application/graph_engine.hpp"
#include "core/graph/node_id.hpp"
#include "core/plugin_host/i_plugin_host.hpp"
#include "core/plugin_host/i_plugin_instance.hpp"

namespace daw::application {

// One loaded plugin sitting in a channel's post-fader insert chain. `instance` is a non-owning
// pointer into the node GraphEngine owns -- stable across GraphEngine::nodes_ growth because a
// vector<unique_ptr<T>> resize relocates the unique_ptrs, not the heap object they point to.
struct PluginInsertHandle {
    daw::core::graph::NodeId nodeId{};
    daw::core::plugin_host::IPluginInstance* instance{nullptr};
    daw::core::plugin_host::PluginDescriptor descriptor;
    bool bypassed{false};

    // GUI-owned echo of each parameter's last commanded value, seeded from the plugin's declared
    // defaults. Never read from the plugin instance itself: the instance's live values are written
    // by the realtime audio thread without synchronization, so a cross-thread read here would race.
    std::vector<float> parameterValues;
};

// Wires a channel's plugin inserts in series, post-fader: channelOutput -> insert[0] -> ... ->
// destination. A bypassed insert is simply left out of the connected sequence (its node stays
// allocated but unreachable, same as GraphEngine already tolerates for removed clip/placeholder
// nodes). Never calls GraphEngine::build() itself -- the caller decides when to rebuild/commit,
// same split of responsibility as GraphEngine::connect/disconnect vs. build().
class InsertChain {
public:
    InsertChain(GraphEngine& graph, daw::core::graph::NodeId channelOutput, daw::core::graph::NodeId destination);

    [[nodiscard]] std::optional<daw::core::graph::NodeId> addPlugin(daw::core::plugin_host::IPluginHost& host,
                                                                       const daw::core::plugin_host::PluginDescriptor& descriptor,
                                                                       double sampleRate,
                                                                       std::uint32_t maxBlockSizeFrames,
                                                                       std::string& outError);

    bool removePlugin(daw::core::graph::NodeId node);
    bool setBypassed(daw::core::graph::NodeId node, bool bypassed);

    // Severs every edge currently wiring channelOutput through to destination (with or without
    // active inserts). For tearing a whole channel down, e.g. when its track is deleted.
    void disconnectAll();

    [[nodiscard]] std::optional<SetNodeParameterCommand> setParameterValue(daw::core::graph::NodeId node,
                                                                              daw::core::graph::NodeParameterId id,
                                                                              float value);

    [[nodiscard]] std::span<const PluginInsertHandle> inserts() const noexcept { return inserts_; }

private:
    void rewire();

    GraphEngine& graph_;
    daw::core::graph::NodeId channelOutput_;
    daw::core::graph::NodeId destination_;
    std::vector<daw::core::graph::NodeId> activeChain_;
    std::vector<PluginInsertHandle> inserts_;
};

}
