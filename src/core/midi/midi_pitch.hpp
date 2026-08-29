#pragma once

#include <cmath>
#include <cstdint>

namespace daw::core::midi {

[[nodiscard]] inline float midiNoteToFrequencyHz(std::uint8_t note) noexcept {
    return 440.0f * std::pow(2.0f, (static_cast<float>(note) - 69.0f) / 12.0f);
}

}
