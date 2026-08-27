#include "infrastructure/memory/audio_buffer_pool.hpp"

#include <gtest/gtest.h>

namespace daw::infrastructure::memory {
namespace {

TEST(AudioBufferPoolTest, AcquireReturnsBufferOfRequestedCapacity) {
    AudioBufferPool pool(/*bufferCapacityFrames=*/128, /*numBuffers=*/2);
    PooledBuffer buffer = pool.acquire();
    ASSERT_TRUE(buffer.valid());
    EXPECT_EQ(buffer.samples().size(), 128u);
}

TEST(AudioBufferPoolTest, AcquireReducesFreeCount) {
    AudioBufferPool pool(64, 3);
    EXPECT_EQ(pool.numFreeBuffers(), 3u);
    PooledBuffer buffer = pool.acquire();
    EXPECT_EQ(pool.numFreeBuffers(), 2u);
}

TEST(AudioBufferPoolTest, ReleaseOnScopeExitReturnsSlotToPool) {
    AudioBufferPool pool(64, 1);
    {
        PooledBuffer buffer = pool.acquire();
        EXPECT_EQ(pool.numFreeBuffers(), 0u);
    }
    EXPECT_EQ(pool.numFreeBuffers(), 1u);
}

TEST(AudioBufferPoolTest, ExhaustedPoolReturnsInvalidBufferInsteadOfAllocating) {
    AudioBufferPool pool(64, 1);
    PooledBuffer first = pool.acquire();
    ASSERT_TRUE(first.valid());

    PooledBuffer second = pool.acquire();
    EXPECT_FALSE(second.valid());
    EXPECT_FALSE(static_cast<bool>(second));
}

TEST(AudioBufferPoolTest, MoveTransfersOwnershipWithoutDoubleRelease) {
    AudioBufferPool pool(64, 1);
    PooledBuffer first = pool.acquire();
    ASSERT_TRUE(first.valid());

    PooledBuffer second = std::move(first);
    EXPECT_FALSE(first.valid());   // moved-from is empty
    EXPECT_TRUE(second.valid());
    EXPECT_EQ(pool.numFreeBuffers(), 0u);  // still checked out, just by `second`

    second = PooledBuffer{};  // drop it explicitly
    EXPECT_EQ(pool.numFreeBuffers(), 1u);
}

TEST(AudioBufferPoolTest, DifferentAcquisitionsDoNotAlias) {
    AudioBufferPool pool(16, 2);
    PooledBuffer a = pool.acquire();
    PooledBuffer b = pool.acquire();
    ASSERT_TRUE(a.valid());
    ASSERT_TRUE(b.valid());

    a.samples()[0] = 1.0f;
    b.samples()[0] = 2.0f;
    EXPECT_FLOAT_EQ(a.samples()[0], 1.0f);
    EXPECT_FLOAT_EQ(b.samples()[0], 2.0f);
}

}  // namespace
}  // namespace daw::infrastructure::memory
