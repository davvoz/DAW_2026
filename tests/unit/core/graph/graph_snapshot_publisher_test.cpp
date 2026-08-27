#include "core/graph/graph_snapshot_publisher.hpp"

#include <atomic>
#include <thread>

#include <gtest/gtest.h>

namespace daw::core::graph {
namespace {

TEST(TripleBufferPublisherTest, ReadBeforeAnyPublishReturnsDefaultConstructedValue) {
    TripleBufferPublisher<int> publisher;
    EXPECT_EQ(publisher.read(), 0);
}

TEST(TripleBufferPublisherTest, PublishedValueIsVisibleToReader) {
    TripleBufferPublisher<int> publisher;
    publisher.writerSlot() = 7;
    publisher.publish();
    EXPECT_EQ(publisher.read(), 7);
}

TEST(TripleBufferPublisherTest, MultiplePublishesBeforeAnyReadExposeOnlyTheLatest) {
    TripleBufferPublisher<int> publisher;
    for (int i = 1; i <= 5; ++i) {
        publisher.writerSlot() = i;
        publisher.publish();
    }
    EXPECT_EQ(publisher.read(), 5);
}

TEST(TripleBufferPublisherTest, WriterAndReaderNeverObserveTornOrOutOfRangeState) {
    // Regression guard for the wait-free swap: with a real writer and reader
    // thread racing, read() must always return one of the values the writer
    // actually published, never a torn/garbage struct.
    struct Payload {
        int a{0};
        int b{0};  // invariant: b == a * 2
    };

    TripleBufferPublisher<Payload> publisher;
    std::atomic<bool> stop{false};

    std::thread writer([&] {
        for (int i = 1; i <= 100'000 && !stop.load(std::memory_order_relaxed); ++i) {
            publisher.writerSlot() = Payload{i, i * 2};
            publisher.publish();
        }
        stop.store(true, std::memory_order_relaxed);
    });

    int observations = 0;
    while (!stop.load(std::memory_order_relaxed) || observations == 0) {
        const Payload& value = publisher.read();
        EXPECT_EQ(value.b, value.a * 2);
        ++observations;
        if (stop.load(std::memory_order_relaxed)) {
            break;
        }
    }

    writer.join();
    EXPECT_GT(observations, 0);
}

}  // namespace
}  // namespace daw::core::graph
