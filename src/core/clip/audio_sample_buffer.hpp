#pragma once

#include <cstddef>
#include <vector>

namespace daw::core::clip {

struct AudioSampleBuffer {
    std::vector<std::vector<float>> channels;
    double sampleRate{44100.0};

    [[nodiscard]] std::size_t numChannels() const noexcept { return channels.size(); }

    [[nodiscard]] std::size_t numFrames() const noexcept {
        return channels.empty() ? 0 : channels.front().size();
    }
};

}
