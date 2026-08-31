#include "application/insert_chain.hpp"

#include <algorithm>
#include <utility>

namespace daw::application {

using daw::core::graph::NodeId;
using daw::core::graph::NodeParameterId;
using daw::core::plugin_host::IPluginHost;
using daw::core::plugin_host::IPluginInstance;
using daw::core::plugin_host::PluginDescriptor;

InsertChain::InsertChain(GraphEngine& graph, NodeId channelOutput, NodeId destination)
    : graph_(graph), channelOutput_(channelOutput), destination_(destination), activeChain_{channelOutput, destination} {}

void InsertChain::rewire() {
    std::vector<NodeId> newChain;
    newChain.reserve(inserts_.size() + 2);
    newChain.push_back(channelOutput_);
    for (const auto& insert : inserts_) {
        if (!insert.bypassed) {
            newChain.push_back(insert.nodeId);
        }
    }
    newChain.push_back(destination_);

    for (std::size_t i = 0; i + 1 < activeChain_.size(); ++i) {
        graph_.disconnect(activeChain_[i], activeChain_[i + 1]);
    }
    for (std::size_t i = 0; i + 1 < newChain.size(); ++i) {
        graph_.connect(newChain[i], newChain[i + 1]);
    }
    activeChain_ = std::move(newChain);
}

void InsertChain::disconnectAll() {
    for (std::size_t i = 0; i + 1 < activeChain_.size(); ++i) {
        graph_.disconnect(activeChain_[i], activeChain_[i + 1]);
    }
    activeChain_.clear();
}

std::optional<NodeId> InsertChain::addPlugin(IPluginHost& host, const PluginDescriptor& descriptor, double sampleRate,
                                              std::uint32_t maxBlockSizeFrames, std::string& outError) {
    auto pluginNode = host.instantiate(descriptor, sampleRate, maxBlockSizeFrames);
    if (!pluginNode) {
        outError = host.lastErrorMessage();
        return std::nullopt;
    }
    if (pluginNode->numInputChannels() == 0) {
        // An instrument (0 audio-input buses) has no audio to insert on: this channel's audio
        // would be silently dropped, and any real effect downstream of it would just process
        // whatever the "instrument" produces on its own (from no audio input at all). Reject with
        // a clear error instead of letting a later graph-build channel-count mismatch (or worse, a
        // null input buffer handed to a plug-in that assumes it has real audio input) surface it.
        outError = "questo plugin e' uno strumento (nessun ingresso audio), non un effetto";
        return std::nullopt;
    }

    IPluginInstance* rawInstance = pluginNode.get();
    const NodeId nodeId = graph_.addNode(std::move(pluginNode));

    PluginInsertHandle handle;
    handle.nodeId = nodeId;
    handle.instance = rawInstance;
    handle.descriptor = descriptor;
    handle.parameterValues.reserve(rawInstance->numParameters());
    for (std::size_t i = 0; i < rawInstance->numParameters(); ++i) {
        handle.parameterValues.push_back(rawInstance->parameterInfo(i).defaultValue);
    }
    inserts_.push_back(std::move(handle));
    rewire();
    return nodeId;
}

bool InsertChain::removePlugin(NodeId node) {
    const auto it = std::find_if(inserts_.begin(), inserts_.end(),
                                  [node](const PluginInsertHandle& h) { return h.nodeId == node; });
    if (it == inserts_.end()) {
        return false;
    }
    inserts_.erase(it);
    rewire();
    return true;
}

bool InsertChain::setBypassed(NodeId node, bool bypassed) {
    const auto it = std::find_if(inserts_.begin(), inserts_.end(),
                                  [node](const PluginInsertHandle& h) { return h.nodeId == node; });
    if (it == inserts_.end()) {
        return false;
    }
    it->bypassed = bypassed;
    rewire();
    return true;
}

std::optional<SetNodeParameterCommand> InsertChain::setParameterValue(NodeId node, NodeParameterId id, float value) {
    const auto it = std::find_if(inserts_.begin(), inserts_.end(),
                                  [node](const PluginInsertHandle& h) { return h.nodeId == node; });
    if (it == inserts_.end()) {
        return std::nullopt;
    }
    for (std::size_t i = 0; i < it->instance->numParameters(); ++i) {
        if (it->instance->parameterInfo(i).id == id) {
            it->parameterValues[i] = value;
            return SetNodeParameterCommand{node, id, value};
        }
    }
    return std::nullopt;
}

}
