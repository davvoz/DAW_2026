#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "core/clip/audio_clip.hpp"
#include "core/clip/audio_sample_buffer.hpp"

namespace daw::core::tempo {
class TempoMap;
}

namespace daw::gui::backend {

// Plays back an AudioClip (warp/loop baked offline via prepareClipBuffer,
// Fase 9) for the Clip Editor (Fase 14, terza parte). Unlike
// MidiPlaybackController, this does NOT go through AudioEngine: ClipPlayerNode
// reads context.transport.positionSeconds directly and has no free-running
// fallback (unlike MidiClipPlayerNode, Fase 12) — and AudioEngine always
// passes a default (frozen at 0) TransportSnapshot. So this controller
// drives a bare GraphEngine with its own IAudioCallback that advances a
// playhead manually, exactly the pattern tools/gui_debug/main.cpp
// (DebugAudioCallback) already used and proved — adapted here to a
// render()/play()/stop() class API instead of free functions/lambdas.
//
// Two-step lifecycle, matching gui_debug's own proven flow: render() bakes
// the clip, builds the graph, and opens the audio device (ready, silent);
// play()/stop() just start/stop output. Gain is fixed at render() time —
// GraphEngine::routeParameterCommand() is documented audio-thread-only, and
// without an AudioEngine command queue in front of it there's no safe way
// to expose it as a live slider (same limitation gui_debug already
// accepts, not a new one introduced here).
class ClipPlaybackController {
public:
    ClipPlaybackController();
    ~ClipPlaybackController();

    ClipPlaybackController(const ClipPlaybackController&) = delete;
    ClipPlaybackController& operator=(const ClipPlaybackController&) = delete;

    // Bakes `clip` (prepareClipBuffer), builds a
    // ClipPlayerNode -> GainNode -> master graph, and opens the default
    // output device. Returns false (lastError() set) on failure; any
    // previous render/playback is stopped and torn down either way.
    [[nodiscard]] bool render(const daw::core::clip::AudioClip& clip, const daw::core::tempo::TempoMap& tempoMap,
                               float gainDb);

    // No-op if render() hasn't succeeded (device not open).
    void play();
    void stop();

    [[nodiscard]] bool isPlaying() const noexcept;
    [[nodiscard]] bool isDeviceOpen() const noexcept;
    [[nodiscard]] std::uint64_t playheadFrames() const noexcept;
    [[nodiscard]] double sampleRate() const noexcept;

    [[nodiscard]] std::shared_ptr<const daw::core::clip::AudioSampleBuffer> renderedBuffer() const noexcept {
        return renderedBuffer_;
    }
    [[nodiscard]] const std::string& lastError() const noexcept { return lastError_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::shared_ptr<const daw::core::clip::AudioSampleBuffer> renderedBuffer_;
    std::string lastError_;
};

}  // namespace daw::gui::backend
