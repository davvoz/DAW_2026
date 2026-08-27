#include "application/graph_engine.hpp"

#include <algorithm>
#include <cstring>

namespace daw::application {

using daw::core::graph::AudioBlockContext;
using daw::core::graph::GraphSnapshot;
using daw::core::graph::GraphStep;
using daw::core::graph::IAudioGraphNode;
using daw::core::graph::NodeId;
using daw::core::graph::NodeParameterId;
using daw::infrastructure::memory::PooledBuffer;

GraphEngine::GraphEngine(std::uint32_t maxFramesPerBlock)
    : bufferPool_(maxFramesPerBlock, kMaxTotalOutputBuffers + kMaxChannelsPerStep) {
    // Reserved once, up front, so addNode()'s push_back never reallocates
    // afterwards — routeParameterCommand() (audio thread) indexes into this
    // vector concurrently with addNode() (writer thread), and a
    // reallocation mid-read would be a data race (see routeParameterCommand()'s
    // own comment).
    nodes_.reserve(kMaxNodesEverAllocated);
    stepOutputBuffers_.reserve(kMaxTotalOutputBuffers);
    stepBufferRange_.reserve(kMaxSteps);
    mixBufferScratch_.reserve(kMaxChannelsPerStep);
    inputPointerScratch_.reserve(kMaxChannelsPerStep);
    outputPointerScratch_.reserve(kMaxChannelsPerStep);
}

NodeId GraphEngine::addNode(std::unique_ptr<IAudioGraphNode> node) {
    if (nodes_.size() >= kMaxNodesEverAllocated) {
        lastError_ = "node capacity exhausted for this session";
        // Returns an id one past the last valid slot: every consumer
        // (connect()/disconnect() just store it in edges_, build() and
        // routeParameterCommand() both bounds-check against the current
        // count) treats an out-of-range id as stale and ignores it, so
        // this never dereferences anything invalid — see class comment.
        return static_cast<NodeId>(nodes_.size());
    }
    nodes_.push_back(std::move(node));
    publishedNodeCount_.store(static_cast<std::uint32_t>(nodes_.size()), std::memory_order_release);
    return static_cast<NodeId>(nodes_.size() - 1);
}

void GraphEngine::connect(NodeId from, NodeId to) { edges_.emplace_back(from, to); }

void GraphEngine::disconnect(NodeId from, NodeId to) {
    const auto it = std::find(edges_.begin(), edges_.end(), std::pair{from, to});
    if (it != edges_.end()) {
        edges_.erase(it);
    }
}

void GraphEngine::setMaster(NodeId master) {
    master_ = master;
    masterSet_ = true;
}

void GraphEngine::prepare(double sampleRate) noexcept { sampleRate_ = sampleRate; }

bool GraphEngine::build() {
    lastError_.clear();
    const auto n = static_cast<std::uint32_t>(nodes_.size());

    if (!masterSet_ || static_cast<std::uint32_t>(master_) >= n) {
        lastError_ = "no valid master node set";
        return false;
    }

    // Reverse adjacency (to -> its producers), used below to find every
    // node with a path to the master. Edges referencing an out-of-range
    // index (e.g. one obtained from an addNode() call that hit the fixed
    // capacity limit, see addNode()) are silently skipped rather than
    // indexing out of bounds.
    std::vector<std::vector<std::uint32_t>> reverseAdjacency(n);
    for (const auto& [from, to] : edges_) {
        const auto fromIdx = static_cast<std::uint32_t>(from);
        const auto toIdx = static_cast<std::uint32_t>(to);
        if (fromIdx >= n || toIdx >= n) {
            continue;
        }
        reverseAdjacency[toIdx].push_back(fromIdx);
    }

    // Only nodes with a path to the master are part of the live graph — a
    // node an edit disconnected (see disconnect()) is left out here,
    // however long ago it was added, rather than erased from `nodes_` (see
    // class comment). This BFS's producer-closure property is also why the
    // channel-count validation below never needs to special-case an edge
    // into a reachable node from an unreachable one: it cannot happen — any
    // producer of a reachable node is added to `reachable` right here.
    std::vector<bool> reachable(n, false);
    std::vector<std::uint32_t> reachableOrder;
    std::vector<std::uint32_t> queue{static_cast<std::uint32_t>(master_)};
    reachable[static_cast<std::uint32_t>(master_)] = true;
    for (std::size_t cursor = 0; cursor < queue.size(); ++cursor) {
        const std::uint32_t current = queue[cursor];
        reachableOrder.push_back(current);
        for (std::uint32_t producer : reverseAdjacency[current]) {
            if (!reachable[producer]) {
                reachable[producer] = true;
                queue.push_back(producer);
            }
        }
    }

    const auto reachableCount = static_cast<std::uint32_t>(reachableOrder.size());
    if (reachableCount > kMaxSteps) {
        lastError_ = "graph exceeds the fixed step limit";
        return false;
    }

    std::vector<std::uint32_t> inDegree(n, 0);
    std::vector<std::vector<std::uint32_t>> adjacency(n);
    for (const auto& [from, to] : edges_) {
        const auto fromIdx = static_cast<std::uint32_t>(from);
        const auto toIdx = static_cast<std::uint32_t>(to);
        if (fromIdx >= n || toIdx >= n || !reachable[fromIdx] || !reachable[toIdx]) {
            continue;
        }
        adjacency[fromIdx].push_back(toIdx);
        ++inDegree[toIdx];
    }

    std::vector<std::uint32_t> ready;
    for (std::uint32_t node : reachableOrder) {
        if (inDegree[node] == 0) {
            ready.push_back(node);
        }
    }

    std::vector<std::uint32_t> order;
    order.reserve(reachableCount);
    for (std::size_t cursor = 0; cursor < ready.size(); ++cursor) {
        const std::uint32_t current = ready[cursor];
        order.push_back(current);
        for (std::uint32_t next : adjacency[current]) {
            if (--inDegree[next] == 0) {
                ready.push_back(next);
            }
        }
    }

    if (order.size() != reachableCount) {
        lastError_ = "cycle detected in audio graph";
        return false;
    }

    std::vector<std::uint32_t> stepIndexForNode(n, 0);  // only meaningful for reachable entries
    for (std::uint32_t i = 0; i < order.size(); ++i) {
        stepIndexForNode[order[i]] = i;
    }

    std::vector<GraphStep> steps(order.size());
    for (std::uint32_t i = 0; i < order.size(); ++i) {
        IAudioGraphNode* node = nodes_[order[i]].get();
        steps[i].node = node;
        steps[i].numOutputChannels = node->numOutputChannels();
    }
    for (const auto& [from, to] : edges_) {
        const auto fromIdx = static_cast<std::uint32_t>(from);
        const auto toIdx = static_cast<std::uint32_t>(to);
        if (fromIdx >= n || toIdx >= n || !reachable[fromIdx] || !reachable[toIdx]) {
            continue;
        }
        steps[stepIndexForNode[toIdx]].inputStepIndices.push_back(stepIndexForNode[fromIdx]);
    }

    for (std::uint32_t i = 0; i < order.size(); ++i) {
        IAudioGraphNode* node = nodes_[order[i]].get();
        const auto& inputIndices = steps[i].inputStepIndices;
        if (inputIndices.empty()) {
            if (node->numInputChannels() != 0) {
                lastError_ = "node expects input channels but has no incoming connection";
                return false;
            }
            continue;
        }
        if (node->numInputChannels() == 0) {
            lastError_ = "node has an incoming connection but accepts no input";
            return false;
        }
        for (std::uint32_t producerStep : inputIndices) {
            if (steps[producerStep].numOutputChannels != node->numInputChannels()) {
                lastError_ = "channel count mismatch between connected nodes";
                return false;
            }
        }
    }

    GraphSnapshot& target = publisher_.writerSlot();
    target.steps = std::move(steps);
    target.masterStepIndex = static_cast<int>(stepIndexForNode[static_cast<std::uint32_t>(master_)]);
    publisher_.publish();
    return true;
}

void GraphEngine::routeParameterCommand(NodeId nodeId, NodeParameterId parameterId, float value) noexcept {
    const auto index = static_cast<std::size_t>(nodeId);
    if (index >= publishedNodeCount_.load(std::memory_order_acquire)) {
        return;
    }
    nodes_[index]->setParameterRealtime(parameterId, value);
}

void GraphEngine::writeSilence(std::span<float* const> outputs, std::uint32_t numFrames) noexcept {
    for (float* channel : outputs) {
        std::memset(channel, 0, static_cast<std::size_t>(numFrames) * sizeof(float));
    }
}

void GraphEngine::processBlock(std::span<float* const> outputs, std::uint32_t numFrames,
                                const daw::core::graph::TransportSnapshot& transport) noexcept {
    const GraphSnapshot& snapshot = publisher_.read();

    stepOutputBuffers_.clear();  // returns every buffer from the previous block to the pool
    stepBufferRange_.clear();

    if (snapshot.steps.empty() || snapshot.masterStepIndex < 0 || snapshot.steps.size() > kMaxSteps ||
        numFrames > bufferPool_.capacityFrames()) {
        writeSilence(outputs, numFrames);
        return;
    }

    bool ok = true;
    for (std::size_t stepIndex = 0; ok && stepIndex < snapshot.steps.size(); ++stepIndex) {
        const GraphStep& step = snapshot.steps[stepIndex];

        inputPointerScratch_.clear();
        const auto numProducers = static_cast<std::uint32_t>(step.inputStepIndices.size());
        if (numProducers == 1) {
            const auto [prodOffset, prodCount] = stepBufferRange_[step.inputStepIndices[0]];
            for (std::uint32_t c = 0; c < prodCount; ++c) {
                inputPointerScratch_.push_back(stepOutputBuffers_[prodOffset + c].samples().data());
            }
        } else if (numProducers > 1) {
            const auto [firstOffset, firstCount] = stepBufferRange_[step.inputStepIndices[0]];
            mixBufferScratch_.clear();
            for (std::uint32_t c = 0; c < firstCount && ok; ++c) {
                PooledBuffer buffer = bufferPool_.acquire();
                if (!buffer) {
                    ok = false;
                    break;
                }
                std::memcpy(buffer.samples().data(), stepOutputBuffers_[firstOffset + c].samples().data(),
                            static_cast<std::size_t>(numFrames) * sizeof(float));
                mixBufferScratch_.push_back(std::move(buffer));
            }
            if (!ok) {
                break;
            }
            for (std::size_t p = 1; p < step.inputStepIndices.size(); ++p) {
                const auto [prodOffset, prodCount] = stepBufferRange_[step.inputStepIndices[p]];
                for (std::uint32_t c = 0; c < prodCount && c < firstCount; ++c) {
                    float* mix = mixBufferScratch_[c].samples().data();
                    const float* src = stepOutputBuffers_[prodOffset + c].samples().data();
                    for (std::uint32_t frame = 0; frame < numFrames; ++frame) {
                        mix[frame] += src[frame];
                    }
                }
            }
            for (std::uint32_t c = 0; c < firstCount; ++c) {
                inputPointerScratch_.push_back(mixBufferScratch_[c].samples().data());
            }
        }

        const auto offset = static_cast<std::uint32_t>(stepOutputBuffers_.size());
        if (offset + step.numOutputChannels > kMaxTotalOutputBuffers) {
            ok = false;
            break;
        }

        outputPointerScratch_.clear();
        for (std::uint32_t c = 0; c < step.numOutputChannels; ++c) {
            PooledBuffer buffer = bufferPool_.acquire();
            if (!buffer) {
                ok = false;
                break;
            }
            outputPointerScratch_.push_back(buffer.samples().data());
            stepOutputBuffers_.push_back(std::move(buffer));
        }
        if (!ok) {
            break;
        }
        stepBufferRange_.emplace_back(offset, step.numOutputChannels);

        AudioBlockContext context;
        context.inputs = std::span<const float* const>(inputPointerScratch_.data(), inputPointerScratch_.size());
        context.outputs = std::span<float* const>(outputPointerScratch_.data(), outputPointerScratch_.size());
        context.numFrames = numFrames;
        context.sampleRate = sampleRate_;
        context.transport = transport;
        step.node->process(context);

        // mixBufferScratch_ (if this step had >1 producer) only needs to
        // survive until process() has read it above — release it now
        // rather than leaving it checked out from the pool until the next
        // multi-producer step happens to clear it. Without this, a graph
        // with more than one bus would hold the first bus's mix buffers
        // for the rest of the block, eating into the fixed pool budget for
        // no reason (a real -- if minor -- finding from the Phase 3 design
        // review, see ARCHITECTURE.md).
        mixBufferScratch_.clear();
    }

    if (!ok) {
        writeSilence(outputs, numFrames);
        return;
    }

    const auto [masterOffset, masterCount] = stepBufferRange_[static_cast<std::size_t>(snapshot.masterStepIndex)];
    const auto channelsToCopy = std::min<std::uint32_t>(masterCount, static_cast<std::uint32_t>(outputs.size()));
    for (std::uint32_t c = 0; c < channelsToCopy; ++c) {
        std::memcpy(outputs[c], stepOutputBuffers_[masterOffset + c].samples().data(),
                    static_cast<std::size_t>(numFrames) * sizeof(float));
    }
    for (std::uint32_t c = channelsToCopy; c < outputs.size(); ++c) {
        std::memset(outputs[c], 0, static_cast<std::size_t>(numFrames) * sizeof(float));
    }
}

}  // namespace daw::application
