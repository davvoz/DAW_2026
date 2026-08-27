#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace daw::core::graph {

// Wait-free single-writer/single-reader triple buffer.
//
// Why not `std::atomic<std::shared_ptr<T>>`: it is not guaranteed lock-free
// on mainstream standard library implementations (the control block's
// refcount is typically protected by an internal spinlock), which would
// violate the "no mutex in the audio callback" constraint. This class
// instead hands each side (writer and reader) permanent, exclusive ownership
// of one of three preallocated slots, and uses a single atomic index+flag to
// hand the third slot back and forth. No allocation and no lock on either
// side after construction.
//
// Intended use: the writer is the thread that rebuilds the audio graph
// (Phase 3); the reader is the real-time audio thread. `T` should be cheap
// to default-construct and mutate in place (e.g. a struct of preallocated
// node pointers), not something that allocates in its normal lifecycle.
template <typename T>
class TripleBufferPublisher {
public:
    TripleBufferPublisher() = default;

    // Writer-thread-only. Mutable reference to the slot the writer currently
    // owns; safe to mutate freely between calls to publish().
    [[nodiscard]] T& writerSlot() noexcept { return slots_[writeIndex_]; }

    // Writer-thread-only. Publishes the current writer slot so the next
    // read() sees it, and reclaims whichever slot the reader is no longer
    // interested in for the next write.
    void publish() noexcept {
        const auto published = static_cast<std::uint8_t>(writeIndex_ | kDirtyBit);
        const std::uint8_t previous = middleSlot_.exchange(published, std::memory_order_acq_rel);
        writeIndex_ = previous & kIndexMask;
    }

    // Reader-thread-only (realtime-safe): wait-free, no allocation, bounded
    // number of atomic operations. Returns the most recently published slot.
    [[nodiscard]] const T& read() noexcept {
        const std::uint8_t current = middleSlot_.load(std::memory_order_acquire);
        if ((current & kDirtyBit) != 0) {
            const auto candidate = static_cast<std::uint8_t>(readIndex_);
            const std::uint8_t previous = middleSlot_.exchange(candidate, std::memory_order_acq_rel);
            readIndex_ = previous & kIndexMask;
        }
        return slots_[readIndex_];
    }

private:
    static constexpr std::uint8_t kIndexMask = 0b011;
    static constexpr std::uint8_t kDirtyBit = 0b100;

    static_assert(std::atomic<std::uint8_t>::is_always_lock_free,
                  "TripleBufferPublisher requires a lock-free std::atomic<uint8_t>");

    std::array<T, 3> slots_{};
    std::uint8_t writeIndex_{0};
    std::uint8_t readIndex_{2};
    std::atomic<std::uint8_t> middleSlot_{1};
};

}  // namespace daw::core::graph
