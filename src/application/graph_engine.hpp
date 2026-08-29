#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/graph/graph_snapshot.hpp"
#include "core/graph/graph_snapshot_publisher.hpp"
#include "core/graph/i_audio_graph_node.hpp"
#include "core/graph/node_id.hpp"
#include "infrastructure/memory/audio_buffer_pool.hpp"

namespace daw::application {

class GraphEngine {
public:
    explicit GraphEngine(std::uint32_t maxFramesPerBlock);

    [[nodiscard]] daw::core::graph::NodeId addNode(std::unique_ptr<daw::core::graph::IAudioGraphNode> node);

    void connect(daw::core::graph::NodeId from, daw::core::graph::NodeId to);

    void disconnect(daw::core::graph::NodeId from, daw::core::graph::NodeId to);

    void setMaster(daw::core::graph::NodeId master);

    void prepare(double sampleRate) noexcept;

    [[nodiscard]] bool build();
    [[nodiscard]] std::string lastErrorMessage() const { return lastError_; }

    void routeParameterCommand(daw::core::graph::NodeId nodeId, daw::core::graph::NodeParameterId parameterId,
                                float value) noexcept;

    void processBlock(std::span<float* const> outputs, std::uint32_t numFrames,
                       const daw::core::graph::TransportSnapshot& transport) noexcept;

private:
    static constexpr std::uint32_t kMaxSteps = 64;
    static constexpr std::uint32_t kMaxTotalOutputBuffers = 128;
    static constexpr std::uint32_t kMaxChannelsPerStep = 8;

    static constexpr std::uint32_t kMaxNodesEverAllocated = 65536;

    void writeSilence(std::span<float* const> outputs, std::uint32_t numFrames) noexcept;

    std::vector<std::unique_ptr<daw::core::graph::IAudioGraphNode>> nodes_;

    std::atomic<std::uint32_t> publishedNodeCount_{0};
    std::vector<std::pair<daw::core::graph::NodeId, daw::core::graph::NodeId>> edges_;
    daw::core::graph::NodeId master_{};
    bool masterSet_{false};
    double sampleRate_{48000.0};
    std::string lastError_;

    daw::core::graph::TripleBufferPublisher<daw::core::graph::GraphSnapshot> publisher_;
    daw::infrastructure::memory::AudioBufferPool bufferPool_;

    std::vector<daw::infrastructure::memory::PooledBuffer> stepOutputBuffers_;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> stepBufferRange_;
    std::vector<daw::infrastructure::memory::PooledBuffer> mixBufferScratch_;
    std::vector<float*> inputPointerScratch_;
    std::vector<float*> outputPointerScratch_;
};

}
