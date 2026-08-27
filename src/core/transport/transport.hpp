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

// Result of one Transport::advance() call: the block's position window
// (already resolved through any loop wrap) and whether a wrap occurred.
// Deliberately does not carry the pre-wrap raw end position — see
// ARCHITECTURE.md Fase 8, decisione 5: a future MetronomeNode wanting to
// split click scheduling around a mid-block loop point can recompute that
// boundary itself from loopRegion() + a TempoMap, which is not something
// Transport needs to precompute speculatively today.
struct AdvanceResult {
    double windowStartSeconds{0.0};
    double windowEndSeconds{0.0};
    bool didLoop{false};
};

// Project playhead: play/pause/stop, sample-accurate per-block advance, and
// loop wrapping. Canonical position is kept in seconds (decisione 1 di Fase
// 8): a block's duration (numFrames/sampleRate) is always exact in seconds
// regardless of tempo, so accumulating position in beat-space under a
// variable TempoMap would compound rounding error every block. Beat-space
// views (positionBeats, musicalPosition) are derived on demand via a
// TempoMap/TimeSignatureMap supplied by the caller — Transport does not own
// either, the same "take domain data by parameter, don't own it" pattern
// already used by computeElasticLoopStretchRatio (Fase 6).
//
// advance() is realtime-safe (no allocation, no lock) and is meant to run
// once per audio block once a real consumer exists (Fase 9+); play/pause/
// stop/seek are infrequent, discrete user-triggered events, also made
// allocation-free for consistency though not yet wired to a command queue.
//
// Not yet thread-safe for concurrent use: today every caller is expected to
// be a single thread (a test, or later a single audio-thread driver). Once
// GUI-triggered play()/pause()/setLoopRegion() need to run concurrently
// with advance() on the audio thread (Fase 9+), they must go through the
// same lock-free command queue already used for AudioEngine (Fase 2)
// rather than mutating this object's state directly from another thread —
// same single-writer assumption already documented on LoopCursor::setRegion
// (Fase 6).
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

    // Jumps the playhead directly to `seconds`. Negative values clamp to 0:
    // unlike internal computations, this is a system boundary (a GUI seek
    // bar, a future project-load position) and must not accept nonsensical
    // input.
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

    // Advances the playhead by one audio block. No-op (returns a
    // zero-length window at the current position) unless state() ==
    // Playing, or if sampleRate <= 0. When looping is enabled and the
    // advance crosses the loop's end, wraps according to loopRegion().mode
    // — see ARCHITECTURE.md Fase 8, decisione 3.
    [[nodiscard]] AdvanceResult advance(std::uint32_t numFrames, double sampleRate,
                                         const daw::core::tempo::TempoMap& tempoMap) noexcept;

private:
    TransportState state_{TransportState::Stopped};
    double positionSeconds_{0.0};
    bool loopEnabled_{false};
    daw::core::looping::LoopCursor loopCursor_{daw::core::looping::LoopRegion{}};
};

}  // namespace daw::core::transport
