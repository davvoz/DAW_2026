#pragma once

#include <memory>
#include <span>
#include <string>

#include "application/audio_engine.hpp"
#include "core/midi/midi_clip.hpp"

namespace daw::application {
class Mixer;
}  // namespace daw::application

namespace daw::infrastructure::audio_io {
class RtAudioDeviceIO;
}

namespace daw::gui::backend {

// Owns the whole playback stack (AudioEngine/Mixer/MidiClipPlayerNode/
// RtAudioDeviceIO) for the Piano Roll + Mixer view (Fase 14 — see
// ARCHITECTURE.md). Originally PianoRollAudioController, then
// PlaybackController; renamed again once ClipPlaybackController (Fase 14,
// terza parte) was added — a second, differently-shaped playback backend
// (bare GraphEngine + manual playhead, no Mixer, no AudioEngine) made the
// generic name ambiguous. GraphEngine::addNode()/build() are documented
// setup-thread-only, not safe to call while a stream is open — so there is
// no live "push this edit into the running graph" path. play() always
// tears down any previous stack and builds a fresh one from a snapshot
// (copy) of the clip passed in; edits made while playing are heard only
// after stop() then play() again (decisione 1).
//
// Mixer *parameter* changes (gain/pan/mute/solo) are a different story:
// Mixer::setChannelGainDb() etc. return SetNodeParameterCommand, posted
// through the already-open AudioEngine::postCommand() queue — the same
// lock-free realtime command mechanism used everywhere else in this
// project (Fase 2/3), not a new synchronization primitive. So, unlike note
// editing, mixer() is safe to read from and post commands to while
// isPlaying() is true (see ARCHITECTURE.md Fase 14, seconda parte).
class MidiPlaybackController {
public:
    MidiPlaybackController();
    ~MidiPlaybackController();

    MidiPlaybackController(const MidiPlaybackController&) = delete;
    MidiPlaybackController& operator=(const MidiPlaybackController&) = delete;

    // Rebuilds and opens the audio stream from a snapshot of `clip`. Returns
    // false (with lastError() set) if no output device is available or the
    // stream fails to open; any previous playback is stopped either way.
    [[nodiscard]] bool play(const daw::core::midi::MidiClip& clip);
    void stop();

    [[nodiscard]] bool isPlaying() const noexcept { return isPlaying_; }
    [[nodiscard]] const std::string& lastError() const noexcept { return lastError_; }

    // Non-null only while isPlaying() — the Mixer built by the current
    // play() call, for a view to read current state from and to build
    // SetNodeParameterCommands against (post them via postCommands()).
    [[nodiscard]] daw::application::Mixer* mixer() noexcept { return isPlaying_ ? mixer_.get() : nullptr; }

    // Posts each command through the running AudioEngine's queue. No-op
    // (each post silently dropped, same "stale command" convention as
    // GraphEngine::routeParameterCommand()) if not currently playing.
    void postCommands(std::span<const daw::application::SetNodeParameterCommand> commands);

private:
    void teardown();

    std::unique_ptr<daw::application::AudioEngine> engine_;
    std::unique_ptr<daw::application::Mixer> mixer_;
    std::unique_ptr<daw::infrastructure::audio_io::RtAudioDeviceIO> deviceIO_;
    bool isPlaying_{false};
    std::string lastError_;
};

}  // namespace daw::gui::backend
