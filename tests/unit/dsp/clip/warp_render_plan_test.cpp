#include "dsp/clip/warp_render_plan.hpp"

#include <gtest/gtest.h>

namespace daw::dsp::clip {
namespace {

TEST(WarpRenderPlanTest, ShortOutputStillProducesAtLeastOneChunk) {
    // Fase 9 Design Review, fifth pass, difetto C21: an earlier version
    // subtracted `interval` from outputTotalFrames unconditionally, so a
    // render shorter than one interval produced finalOutputIndex == 0 —
    // the process() loop never ran, and the whole clip came out of
    // finish() alone (a bare tail-drain, not a real render — the direct
    // cause of short warped clips rendering silent or badly attenuated).
    constexpr std::size_t interval = 1323;  // ~30ms @ 44.1kHz, Complex mode
    constexpr std::size_t outputTotalFrames = 500;  // shorter than one interval
    const auto identity = [](double outputFrame) { return outputFrame; };

    const RenderPlan plan = planWarpRender(outputTotalFrames, 2646, 2646, interval, identity);

    ASSERT_FALSE(plan.chunks.empty()) << "no process() chunk was planned for a short render";
    EXPECT_EQ(plan.chunks.front().outputStart, 0u);
    EXPECT_EQ(plan.chunks.back().outputEnd, outputTotalFrames);
}

TEST(WarpRenderPlanTest, ChunksCoverTheWholeOutputRangeExactlyOnce) {
    constexpr std::size_t interval = 1323;
    constexpr std::size_t outputTotalFrames = 44100;  // 1s: several chunks plus a finish tail
    const auto identity = [](double outputFrame) { return outputFrame; };

    const RenderPlan plan = planWarpRender(outputTotalFrames, 2646, 2646, interval, identity);

    ASSERT_FALSE(plan.chunks.empty());
    EXPECT_EQ(plan.chunks.front().outputStart, 0u);
    for (std::size_t i = 1; i < plan.chunks.size(); ++i) {
        EXPECT_EQ(plan.chunks[i].outputStart, plan.chunks[i - 1].outputEnd) << "gap or overlap at chunk " << i;
    }
    EXPECT_EQ(plan.chunks.back().outputEnd + plan.finishOutputFrames, outputTotalFrames);
}

TEST(WarpRenderPlanTest, InputRangesNeverMoveBackwardOrGapAcrossChunks) {
    // Fase 9 Design Review, fifth pass, difetto C22: an earlier version
    // sized the initial seek on the render's *average* ratio; whenever the
    // map's local ratio at the very start differed from that average (an
    // ordinary case: a clip that starts slow and speeds up to compensate),
    // the first chunk's computed inputIndex could fall *before* the seek
    // length, silently re-consuming already-fed source material.
    constexpr std::size_t interval = 1323;
    constexpr std::size_t outputTotalFrames = 4 * 44100;
    // Starts 8x slower than its eventual pace, then speeds up: local ratio
    // at output=0 is far from the render's average ratio.
    const auto decelerateThenAccelerate = [](double outputFrame) -> double {
        constexpr double breakpoint = 44100.0;  // 1s in
        if (outputFrame <= breakpoint) {
            return outputFrame * 8.0;
        }
        return breakpoint * 8.0 + (outputFrame - breakpoint) * 0.5;
    };

    const RenderPlan plan = planWarpRender(outputTotalFrames, 2646, 2646, interval, decelerateThenAccelerate);

    ASSERT_FALSE(plan.chunks.empty());
    for (const auto& chunk : plan.chunks) {
        EXPECT_LE(chunk.inputStart, chunk.inputEnd);
    }
    for (std::size_t i = 1; i < plan.chunks.size(); ++i) {
        EXPECT_EQ(plan.chunks[i].inputStart, plan.chunks[i - 1].inputEnd)
            << "input range moved backward or left a gap at chunk " << i;
    }
}

TEST(WarpRenderPlanTest, EmptyOutputProducesNoChunks) {
    const auto identity = [](double outputFrame) { return outputFrame; };
    const RenderPlan plan = planWarpRender(0, 2646, 2646, 1323, identity);
    EXPECT_TRUE(plan.chunks.empty());
    EXPECT_EQ(plan.seekFrames, 0u);
}

TEST(WarpRenderPlanTest, SeekLengthReflectsInputLatencyPlusLocalRatioTimesOutputLatency) {
    constexpr std::size_t inputLatency = 2646;
    constexpr std::size_t outputLatency = 2646;
    constexpr std::size_t interval = 1323;
    // Identity ratio: local ratio at start == 1.0, so seekFrames should be
    // exactly inputLatency + 1.0*outputLatency.
    const auto identity = [](double outputFrame) { return outputFrame; };
    const RenderPlan plan = planWarpRender(44100, inputLatency, outputLatency, interval, identity);
    EXPECT_EQ(plan.seekFrames, inputLatency + outputLatency);
}

}  // namespace
}  // namespace daw::dsp::clip
