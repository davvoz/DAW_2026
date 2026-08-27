#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace daw::infrastructure::memory {

class AudioBufferPool;

// RAII handle for a buffer acquired from an AudioBufferPool. Move-only:
// returns its slot to the pool on destruction. A default-constructed,
// moved-from, or "pool exhausted" handle is empty — callers must check
// valid()/operator bool() before using it, exactly like an empty
// std::optional.
class PooledBuffer {
public:
    PooledBuffer() noexcept = default;
    ~PooledBuffer() { release(); }

    PooledBuffer(const PooledBuffer&) = delete;
    PooledBuffer& operator=(const PooledBuffer&) = delete;

    PooledBuffer(PooledBuffer&& other) noexcept { *this = std::move(other); }
    PooledBuffer& operator=(PooledBuffer&& other) noexcept {
        if (this != &other) {
            release();
            pool_ = other.pool_;
            slotIndex_ = other.slotIndex_;
            data_ = other.data_;
            other.pool_ = nullptr;
        }
        return *this;
    }

    [[nodiscard]] bool valid() const noexcept { return pool_ != nullptr; }
    explicit operator bool() const noexcept { return valid(); }

    [[nodiscard]] std::span<float> samples() noexcept { return data_; }
    [[nodiscard]] std::span<const float> samples() const noexcept { return data_; }

private:
    friend class AudioBufferPool;
    PooledBuffer(AudioBufferPool* pool, std::uint32_t slotIndex, std::span<float> data) noexcept
        : pool_(pool), slotIndex_(slotIndex), data_(data) {}

    void release() noexcept;

    AudioBufferPool* pool_{nullptr};
    std::uint32_t slotIndex_{0};
    std::span<float> data_;
};

// Fixed-size pool of preallocated float buffers, each `bufferCapacityFrames`
// samples long. All allocation happens in the constructor, off the audio
// thread; acquire() afterwards never allocates.
//
// Realtime-safety invariant: acquire() and PooledBuffer's release-on-
// destruction are only ever called from a single thread — the audio thread
// — which is why the free list below is a plain, unsynchronized stack
// rather than a lock-free structure (there is no concurrency to guard
// against yet). If a future phase needs a second thread — e.g. offline or
// background rendering — to draw from the same pool, this class must be
// revisited; it is not safe for that today.
class AudioBufferPool {
public:
    AudioBufferPool(std::size_t bufferCapacityFrames, std::size_t numBuffers)
        : bufferCapacityFrames_(bufferCapacityFrames), storage_(bufferCapacityFrames * numBuffers) {
        freeSlots_.reserve(numBuffers);
        for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(numBuffers); ++i) {
            freeSlots_.push_back(i);
        }
    }

    // Returns an empty PooledBuffer if the pool is exhausted; never
    // allocates. Callers must treat exhaustion as "skip this block", never
    // as a reason to allocate a fallback buffer.
    [[nodiscard]] PooledBuffer acquire() noexcept {
        if (freeSlots_.empty()) {
            return PooledBuffer{};
        }
        const std::uint32_t slot = freeSlots_.back();
        freeSlots_.pop_back();
        float* base = storage_.data() + (static_cast<std::size_t>(slot) * bufferCapacityFrames_);
        return PooledBuffer{this, slot, std::span<float>(base, bufferCapacityFrames_)};
    }

    [[nodiscard]] std::size_t numFreeBuffers() const noexcept { return freeSlots_.size(); }
    [[nodiscard]] std::size_t capacityFrames() const noexcept { return bufferCapacityFrames_; }

private:
    friend class PooledBuffer;
    void releaseSlot(std::uint32_t slot) noexcept { freeSlots_.push_back(slot); }

    std::size_t bufferCapacityFrames_;
    std::vector<float> storage_;
    std::vector<std::uint32_t> freeSlots_;
};

inline void PooledBuffer::release() noexcept {
    if (pool_ != nullptr) {
        pool_->releaseSlot(slotIndex_);
        pool_ = nullptr;
    }
}

}  // namespace daw::infrastructure::memory
