#include "infrastructure/threading/spsc_ring_buffer.hpp"

#include <atomic>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

namespace daw::infrastructure::threading {
namespace {

TEST(SpscRingBufferTest, PopOnEmptyReturnsNullopt) {
    SpscRingBuffer<int> buffer(4);
    EXPECT_FALSE(buffer.pop().has_value());
}

TEST(SpscRingBufferTest, PushThenPopRoundTrips) {
    SpscRingBuffer<int> buffer(4);
    ASSERT_TRUE(buffer.push(42));
    const auto value = buffer.pop();
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(*value, 42);
}

TEST(SpscRingBufferTest, PreservesFifoOrder) {
    SpscRingBuffer<int> buffer(8);
    for (int i = 0; i < 5; ++i) {
        ASSERT_TRUE(buffer.push(i));
    }
    for (int i = 0; i < 5; ++i) {
        const auto value = buffer.pop();
        ASSERT_TRUE(value.has_value());
        EXPECT_EQ(*value, i);
    }
}

TEST(SpscRingBufferTest, PushFailsWhenFull) {
    SpscRingBuffer<int> buffer(4);  // capacity() == 3 usable slots
    EXPECT_EQ(buffer.capacity(), 3u);
    ASSERT_TRUE(buffer.push(1));
    ASSERT_TRUE(buffer.push(2));
    ASSERT_TRUE(buffer.push(3));
    EXPECT_FALSE(buffer.push(4));
}

TEST(SpscRingBufferTest, RoundsCapacityUpToPowerOfTwo) {
    SpscRingBuffer<int> buffer(5);
    EXPECT_EQ(buffer.capacity(), 7u);  // rounds to 8, minus 1 sentinel slot
}

TEST(SpscRingBufferTest, ConcurrentProducerConsumerDeliversEveryItemInOrder) {
    constexpr int kItemCount = 200'000;
    SpscRingBuffer<int> buffer(1024);

    std::thread producer([&] {
        for (int i = 0; i < kItemCount; ++i) {
            while (!buffer.push(i)) {
                std::this_thread::yield();
            }
        }
    });

    std::vector<int> received;
    received.reserve(kItemCount);
    int expectedNext = 0;
    while (expectedNext < kItemCount) {
        if (const auto value = buffer.pop()) {
            received.push_back(*value);
            ++expectedNext;
        }
    }

    producer.join();

    ASSERT_EQ(received.size(), static_cast<std::size_t>(kItemCount));
    for (int i = 0; i < kItemCount; ++i) {
        EXPECT_EQ(received[static_cast<std::size_t>(i)], i);
    }
}

}  // namespace
}  // namespace daw::infrastructure::threading
