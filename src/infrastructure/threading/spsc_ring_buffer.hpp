#pragma once

#include <atomic>
#include <cstddef>
#include <optional>
#include <type_traits>
#include <vector>

namespace daw::infrastructure::threading {

// Single-producer/single-consumer, fixed-capacity, lock-free ring buffer.
// Capacity is rounded up to a power of two at construction (the only place
// this class allocates). Used for GUI<->audio-thread messaging in both
// directions: whichever side is the audio thread, push() and pop() are both
// realtime-safe as long as T itself is (the static_assert below enforces
// the nothrow-movable half of that contract at compile time).
template <typename T>
class SpscRingBuffer {
public:
    static_assert(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T>,
                  "SpscRingBuffer<T> requires a nothrow-movable T to stay realtime-safe");

    explicit SpscRingBuffer(std::size_t minCapacity)
        : capacity_(roundUpToPowerOfTwo(minCapacity)), mask_(capacity_ - 1), buffer_(capacity_) {}

    // Producer-thread-only. Returns false if the buffer is full.
    [[nodiscard]] bool push(T value) noexcept {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t nextHead = (head + 1) & mask_;
        if (nextHead == tail_.load(std::memory_order_acquire)) {
            return false;  // full
        }
        buffer_[head] = std::move(value);
        head_.store(nextHead, std::memory_order_release);
        return true;
    }

    // Consumer-thread-only. Returns std::nullopt if the buffer is empty.
    [[nodiscard]] std::optional<T> pop() noexcept {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) {
            return std::nullopt;  // empty
        }
        T value = std::move(buffer_[tail]);
        tail_.store((tail + 1) & mask_, std::memory_order_release);
        return value;
    }

    // Usable capacity: one slot is always kept empty to distinguish full from empty.
    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_ - 1; }

private:
    static std::size_t roundUpToPowerOfTwo(std::size_t value) {
        std::size_t power = 2;
        while (power < value) {
            power *= 2;
        }
        return power;
    }

    std::size_t capacity_;
    std::size_t mask_;
    std::vector<T> buffer_;

    // Separate cache lines: producer only writes head_/reads tail_, consumer
    // only writes tail_/reads head_. Sharing a line between the two atomics
    // would make every push() invalidate the cache line pop() just read
    // (false sharing) even though the two threads never touch the same field.
    alignas(64) std::atomic<std::size_t> head_{0};
    alignas(64) std::atomic<std::size_t> tail_{0};
};

}  // namespace daw::infrastructure::threading
