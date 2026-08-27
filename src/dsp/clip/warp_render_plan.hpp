#pragma once

#include <cstddef>
#include <functional>
#include <vector>

namespace daw::dsp::clip {

// One chunk of a warp render: read input[inputStart, inputEnd) and produce
// output[outputStart, outputEnd).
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

// Pure, audio-free index planning for a warp render: given the stretch
// algorithm's latency characteristics and a monotonic output-frame ->
// input-frame time-map, computes the seek length and the sequence of
// (output range, input range) chunks a caller should feed through
// seek()/process()/finish() (see i_time_stretch_algorithm.hpp).
//
// Extracted as its own standalone, unit-testable function (Fase 9 Design
// Review, fifth pass, difetti C20/C21/C22 — see ARCHITECTURE.md) after
// three consecutive review rounds found real bugs in this exact
// arithmetic that survived because every prior test exercised it only
// indirectly, through real DSP output ("is the RMS above some threshold"
// instead of "is this integer the right integer"). This function has no
// dependency on ITimeStretchAlgorithm or any audio buffer — it can be
// tested with nothing but arithmetic.
//
// `mapOutputToInput(outputFrame)` must be monotonically non-decreasing
// (true for any well-formed WarpMarkerTrack mapping: audio never plays
// backward). Chunk input ranges are clamped to never move backward even if
// the map or a caller-supplied `mapOutputToInput` briefly isn't (a defense
// -in-depth safety net, not the primary fix for a badly-sized seek — see
// the `seekFrames` computation, which uses the map's own local slope at
// the start of the render specifically so this clamp should never engage
// in practice).
[[nodiscard]] RenderPlan planWarpRender(std::size_t outputTotalFrames, std::size_t inputLatency,
                                         std::size_t outputLatency, std::size_t interval,
                                         const std::function<double(double)>& mapOutputToInput);

}  // namespace daw::dsp::clip
