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

    // Seek length: sized on the map's own *local* slope at the very start
    // of the render (a numerical derivative over one interval), not the
    // render's average ratio. An earlier version used the average ratio,
    // which for any clip whose local speed at the start differs from its
    // overall average (an ordinary case: a clip that starts slow and
    // speeds up) undersized the seek — starving the first chunk of input
    // and forcing its input range to be clamped, silently duplicating
    // already-consumed source material on the next chunk (difetto C22).
    const double inputAtZero = mapOutputToInput(0.0);
    const double inputAtOneInterval = mapOutputToInput(static_cast<double>(interval));
    const double localStartRatio = (inputAtOneInterval - inputAtZero) / static_cast<double>(interval);
    const double seekFramesExact =
        static_cast<double>(inputLatency) + std::max(0.0, localStartRatio) * static_cast<double>(outputLatency);
    plan.seekFrames = static_cast<std::size_t>(std::llround(std::max(0.0, seekFramesExact)));

    // Leave roughly one interval of output for finish() to drain — unless
    // the whole render is shorter than that, in which case *everything*
    // goes through process() and finish() only drains a (possibly zero)
    // remainder. An earlier version always subtracted `interval`, which
    // for outputTotalFrames <= interval produced finalOutputIndex == 0:
    // the process() loop below never ran at all, and the entire clip came
    // out of finish() alone — a bare tail-drain, not a real render
    // (difetto C21, the direct cause of "short clips are silent").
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
        // Safety net, not the primary fix (see class comment): never let
        // the input range move backward.
        inputIndex = std::max(inputIndex, previousInputIndex);

        plan.chunks.push_back(RenderChunk{outputIndex, newOutputIndex, previousInputIndex, inputIndex});

        previousInputIndex = inputIndex;
        outputIndex = newOutputIndex;
    }

    plan.finishOutputFrames = outputTotalFrames - finalOutputIndex;
    return plan;
}

}  // namespace daw::dsp::clip
