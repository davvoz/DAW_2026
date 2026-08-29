#include "dsp/clip/warp_render_plan.hpp"

#include <algorithm>
#include <cmath>

namespace daw::dsp::clip {

RenderPlan planWarpRender(std::size_t outputTotalFrames, std::size_t inputLatency, std::size_t outputLatency,
                           std::size_t interval, const std::function<double(double)>& mapOutputToInput) {
    RenderPlan plan;
    if (outputTotalFrames == 0 || interval == 0) {
        return plan;
    }

    const double inputAtZero = mapOutputToInput(0.0);
    const double inputAtOneInterval = mapOutputToInput(static_cast<double>(interval));
    const double localStartRatio = (inputAtOneInterval - inputAtZero) / static_cast<double>(interval);
    const double seekFramesExact =
        static_cast<double>(inputLatency) + std::max(0.0, localStartRatio) * static_cast<double>(outputLatency);
    plan.seekFrames = static_cast<std::size_t>(std::llround(std::max(0.0, seekFramesExact)));

    const std::size_t finalOutputIndex =
        outputTotalFrames > interval ? outputTotalFrames - interval : outputTotalFrames;

    std::size_t previousInputIndex = plan.seekFrames;
    std::size_t outputIndex = 0;
    while (outputIndex < finalOutputIndex) {
        const std::size_t chunkOutputFrames = std::min(interval, finalOutputIndex - outputIndex);
        const std::size_t newOutputIndex = outputIndex + chunkOutputFrames;

        const double outputPos = static_cast<double>(newOutputIndex) + static_cast<double>(outputLatency);
        const double inputPosExact = mapOutputToInput(outputPos);
        auto inputIndex = static_cast<std::size_t>(std::llround(std::max(0.0, inputPosExact))) + inputLatency;

        inputIndex = std::max(inputIndex, previousInputIndex);

        plan.chunks.push_back(RenderChunk{outputIndex, newOutputIndex, previousInputIndex, inputIndex});

        previousInputIndex = inputIndex;
        outputIndex = newOutputIndex;
    }

    plan.finishOutputFrames = outputTotalFrames - finalOutputIndex;
    return plan;
}

}
