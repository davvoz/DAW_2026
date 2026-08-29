#include "dsp/clip/warp_render_plan.hpp"

#include <gtest/gtest.h>

namespace daw::dsp::clip {
namespace {

TEST(WarpRenderPlanTest, ShortOutputStillProducesAtLeastOneChunk) {

    constexpr std::size_t interval = 1323;
    constexpr std::size_t outputTotalFrames = 500;
    const auto identity = [](double outputFrame) { return outputFrame; };

    const RenderPlan plan = planWarpRender(outputTotalFrames, 2646, 2646, interval, identity);

    ASSERT_FALSE(plan.chunks.empty()) << "no process() chunk was planned for a short render";
    EXPECT_EQ(plan.chunks.front().outputStart, 0u);
    EXPECT_EQ(plan.chunks.back().outputEnd, outputTotalFrames);
}

TEST(WarpRenderPlanTest, ChunksCoverTheWholeOutputRangeExactlyOnce) {
    constexpr std::size_t interval = 1323;
    constexpr std::size_t outputTotalFrames = 44100;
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

    constexpr std::size_t interval = 1323;
    constexpr std::size_t outputTotalFrames = 4 * 44100;

    const auto decelerateThenAccelerate = [](double outputFrame) -> double {
        constexpr double breakpoint = 44100.0;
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

    const auto identity = [](double outputFrame) { return outputFrame; };
    const RenderPlan plan = planWarpRender(44100, inputLatency, outputLatency, interval, identity);
    EXPECT_EQ(plan.seekFrames, inputLatency + outputLatency);
}

}
}
