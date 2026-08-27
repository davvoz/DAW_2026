#pragma once

#include <cstddef>
#include <vector>

namespace daw::core::clip {

// A fully in-memory, immutable-once-built multi-channel audio buffer.
// `channels[c][frame]` is channel `c`'s sample at `frame`. No file I/O or
// streaming here — that belongs to a future Resource Manager/File System
// module (not yet phased in); this is deliberately just a data holder, the
// same role std::vector plays elsewhere in the codebase, not an algorithm.
struct AudioSampleBuffer {
    std::vector<std::vector<float>> channels;
    double sampleRate{44100.0};

    [[nodiscard]] std::size_t numChannels() const noexcept { return channels.size(); }

    [[nodiscard]] std::size_t numFrames() const noexcept {
        return channels.empty() ? 0 : channels.front().size();
    }
};

}  // namespace daw::core::clip
