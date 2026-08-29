#pragma once

#include <cstdint>
#include <vector>

#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::graph {

struct GraphStep {
    IAudioGraphNode* node{nullptr};

    std::vector<std::uint32_t> inputStepIndices;

    std::uint32_t numOutputChannels{0};
};

struct GraphSnapshot {
    std::vector<GraphStep> steps;
    int masterStepIndex{-1};
};

}
