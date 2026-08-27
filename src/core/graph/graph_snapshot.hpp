#pragma once

#include <cstdint>
#include <vector>

#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::graph {

// One entry in the topologically-sorted processing plan built by
// GraphEngine::build() (application layer, Phase 3). `node` is a
// non-owning pointer: GraphEngine owns every node for its entire lifetime
// (see ARCHITECTURE.md decision 2 — node removal is explicitly out of
// scope until a later phase), so the pointer is always valid for as long as
// any GraphSnapshot referencing it could still be in use.
struct GraphStep {
    IAudioGraphNode* node{nullptr};

    // Indices (into GraphSnapshot::steps) of every step that feeds this
    // one's input. Zero producers means a source node (no input); more than
    // one means the engine sums them into a single input before calling
    // process() — see ARCHITECTURE.md decision 3 for why summing is the
    // engine's job, not the node's.
    std::vector<std::uint32_t> inputStepIndices;

    std::uint32_t numOutputChannels{0};
};

// Immutable processing plan for one audio graph topology, published through
// a daw::core::graph::TripleBufferPublisher<GraphSnapshot> (Fase 1,
// unchanged) so the audio thread can pick up a new topology without a lock.
// `steps` is already in topological order: producers always appear before
// their consumers.
struct GraphSnapshot {
    std::vector<GraphStep> steps;
    int masterStepIndex{-1};  // index into `steps`, or -1 if no master is set yet
};

}  // namespace daw::core::graph
