#pragma once

#include <cstddef>
#include <functional>
#include <vector>

namespace daw::dsp::clip {

struct RenderChunk {
    std::size_t outputStart{0};
    std::size_t outputEnd{0};
    std::size_t inputStart{0};
    std::size_t inputEnd{0};
};

struct RenderPlan {
    std::size_t seekFrames{0};
    std::vector<RenderChunk> chunks;
    std::size_t finishOutputFrames{0};
};

[[nodiscard]] RenderPlan planWarpRender(std::size_t outputTotalFrames, std::size_t inputLatency,
                                         std::size_t outputLatency, std::size_t interval,
                                         const std::function<double(double)>& mapOutputToInput);

}
