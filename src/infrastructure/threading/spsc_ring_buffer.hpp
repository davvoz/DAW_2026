#pragma once

#include <atomic>
#include <cstddef>
#include <optional>
#include <type_traits>
#include <vector>

namespace daw::infrastructure::threading {

template <typename T>
class SpscRingBuffer {
public:
    static_assert(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T>,
                  "SpscRingBuffer<T> requires a nothrow-movable T to stay realtime-safe");

    explicit SpscRingBuffer(std::size_t minCapacity)
        : capacity_(roundUpToPowerOfTwo(minCapacity)), mask_(capacity_ - 1), buffer_(capacity_) {}

    [[nodiscard]] bool push(T value) noexcept {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t nextHead = (head + 1) & mask_;
        if (nextHead == tail_.load(std::memory_order_acquire)) {
            return false;
        }
        buffer_[head] = std::move(value);
        head_.store(nextHead, std::memory_order_release);
        return true;
    }

    [[nodiscard]] std::optional<T> pop() noexcept {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) {
            return std::nullopt;
        }
        T value = std::move(buffer_[tail]);
        tail_.store((tail + 1) & mask_, std::memory_order_release);
        return value;
    }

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

    alignas(64) std::atomic<std::size_t> head_{0};
    alignas(64) std::atomic<std::size_t> tail_{0};
};

}
