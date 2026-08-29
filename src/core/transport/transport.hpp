#pragma once

#include <cstdint>

#include "core/looping/loop_cursor.hpp"
#include "core/looping/loop_region.hpp"
#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature.hpp"
#include "core/tempo/time_signature_map.hpp"

namespace daw::core::transport {

enum class TransportState {
    Stopped,
    Playing,
    Paused,
};

struct AdvanceResult {
    double windowStartSeconds{0.0};
    double windowEndSeconds{0.0};
    bool didLoop{false};
};

class Transport {
public:
    void play() noexcept { state_ = TransportState::Playing; }

    void pause() noexcept {
        if (state_ == TransportState::Playing) {
            state_ = TransportState::Paused;
        }
    }

    void stop() noexcept {
        state_ = TransportState::Stopped;
        positionSeconds_ = 0.0;
    }

    void seekToSeconds(double seconds) noexcept { positionSeconds_ = seconds > 0.0 ? seconds : 0.0; }

    [[nodiscard]] TransportState state() const noexcept { return state_; }
    [[nodiscard]] double positionSeconds() const noexcept { return positionSeconds_; }

    [[nodiscard]] double positionBeats(const daw::core::tempo::TempoMap& tempoMap) const {
        return tempoMap.secondsToBeat(positionSeconds_);
    }

    [[nodiscard]] daw::core::tempo::MusicalPosition musicalPosition(
        const daw::core::tempo::TempoMap& tempoMap, const daw::core::tempo::TimeSignatureMap& timeSigMap) const {
        return timeSigMap.beatToMusicalPosition(positionBeats(tempoMap));
    }

    void setLoopEnabled(bool enabled) noexcept { loopEnabled_ = enabled; }
    [[nodiscard]] bool loopEnabled() const noexcept { return loopEnabled_; }

    void setLoopRegion(daw::core::looping::LoopRegion region) noexcept { loopCursor_.setRegion(region); }
    [[nodiscard]] const daw::core::looping::LoopRegion& loopRegion() const noexcept { return loopCursor_.region(); }

    [[nodiscard]] AdvanceResult advance(std::uint32_t numFrames, double sampleRate,
                                         const daw::core::tempo::TempoMap& tempoMap) noexcept;

private:
    TransportState state_{TransportState::Stopped};
    double positionSeconds_{0.0};
    bool loopEnabled_{false};
    daw::core::looping::LoopCursor loopCursor_{daw::core::looping::LoopRegion{}};
};

}
