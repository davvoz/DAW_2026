#include "core/transport/transport.hpp"

namespace daw::core::transport {

AdvanceResult Transport::advance(std::uint32_t numFrames, double sampleRate,
                                  const daw::core::tempo::TempoMap& tempoMap) noexcept {
    const double windowStart = positionSeconds_;

    if (state_ != TransportState::Playing || sampleRate <= 0.0) {
        return AdvanceResult{windowStart, windowStart, false};
    }

    const double elapsedSeconds = static_cast<double>(numFrames) / sampleRate;
    double newPositionSeconds = positionSeconds_ + elapsedSeconds;
    bool didLoop = false;

    if (loopEnabled_ && loopCursor_.region().isValid()) {
        if (loopCursor_.region().mode == daw::core::looping::LoopSyncMode::FreeSync) {
            const double wrapped = loopCursor_.wrap(newPositionSeconds);
            didLoop = wrapped < newPositionSeconds;
            newPositionSeconds = wrapped;
        } else {
            const double rawBeat = tempoMap.secondsToBeat(newPositionSeconds);
            const double wrappedBeat = loopCursor_.wrap(rawBeat);
            didLoop = wrappedBeat < rawBeat;
            newPositionSeconds = tempoMap.beatToSeconds(wrappedBeat);
        }
    }

    positionSeconds_ = newPositionSeconds;
    return AdvanceResult{windowStart, positionSeconds_, didLoop};
}

}  // namespace daw::core::transport
