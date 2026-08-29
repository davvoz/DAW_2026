#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace daw::core::graph {

template <typename T>
class TripleBufferPublisher {
public:
    TripleBufferPublisher() = default;

    [[nodiscard]] T& writerSlot() noexcept { return slots_[writeIndex_]; }

    void publish() noexcept {
        const auto published = static_cast<std::uint8_t>(writeIndex_ | kDirtyBit);
        const std::uint8_t previous = middleSlot_.exchange(published, std::memory_order_acq_rel);
        writeIndex_ = previous & kIndexMask;
    }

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

}
