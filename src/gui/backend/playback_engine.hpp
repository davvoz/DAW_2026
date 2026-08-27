#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>

#include "core/project/project.hpp"

namespace daw::application {
class Mixer;
struct SetNodeParameterCommand;
}  // namespace daw::application

namespace daw::core::tempo {
class TempoMap;
class TimeSignatureMap;
}

namespace daw::gui::backend {

// The single shared playback engine for the whole GUI app (post-Fase 14 —
// see ARCHITECTURE.md, "motore unico"). Before this class existed, each tab
// (Piano Roll, Clip Editor, Track) built and owned its own private
// AudioEngine/GraphEngine and RtAudioDeviceIO, so only one could ever hold
// the audio device at a time. With exactly one PlaybackEngine shared by the
// whole app, there is structurally nothing left to exclude: loading a new
// project always replaces whatever was loaded before, the same way opening
// a new document replaces the old one in any single-document editor.
//
// GraphEngine::addNode()/build() are setup-thread-only, not safe to call
// on a running graph (Fase 3) — there is still no live "push this edit
// into the running graph" path. loadProject() tears down whatever was
// loaded before and builds a fresh AudioEngine from the new content; edits
// made while playing are heard only after the next load.
//
// Two-step lifecycle: loadProject() builds the graph and opens the audio
// device (ready, silent); play()/stop()/seek() post commands through the
// running AudioEngine's real Transport (post-Fase 14 — see ARCHITECTURE.md
// 20decies) to actually control output.
//
// loadMidiClip()/loadAudioClip()/loadTrack() — single-content convenience
// loaders that predate the unified Arrangement view — were removed in the
// same increment that made every GUI surface (Piano Roll, Clip Editor)
// build through loadProject() exclusively (see ARCHITECTURE.md,
// "Arrangement view unificata"): once nothing called them anymore, keeping
// them would have been exactly the kind of debt this project has
// consistently deleted on sight (see 20undecies for the same treatment of
// the three old playback controllers).
class PlaybackEngine {
public:
    PlaybackEngine();
    ~PlaybackEngine();

    PlaybackEngine(const PlaybackEngine&) = delete;
    PlaybackEngine& operator=(const PlaybackEngine&) = delete;

    // Tears down any previously loaded content and opens the default
    // output device fresh. Resamples every clip of every track first if
    // needed, then builds via application::buildProject: one Mixer channel
    // per track, all summed on one master bus. Returns false (lastError()
    // set) on failure; any previous playback is stopped and torn down
    // either way.
    //
    // `tempoMap`/`timeSignatureMap` are copied into the freshly-built
    // AudioEngine's own tempoMap()/timeSignatureMap() before the device
    // opens (see .cpp) — the step that actually makes AudioEngine's real
    // Transport advance at, and every hosted node/plugin see, the project's
    // real tempo and time signature rather than AudioEngine's own 120
    // BPM/4-4 defaults.
    [[nodiscard]] bool loadProject(const daw::core::project::Project& project,
                                    const daw::core::tempo::TempoMap& tempoMap,
                                    const daw::core::tempo::TimeSignatureMap& timeSignatureMap);

    void play();
    void stop();
    // Jumps the transport directly to `positionSeconds`, whether currently
    // playing or stopped (posts AudioEngine's SeekCommand). No-op if nothing
    // is loaded.
    void seek(double positionSeconds);

    // Enables/disables loop playback and sets the loop region (in project
    // seconds), both live — no rebuild needed, same as seek(). Posts
    // AudioEngine's SetLoopEnabledCommand/SetLoopRegionCommand, which drive
    // core::transport::Transport's own loop wrapping directly. No-op if
    // nothing is loaded. Because loadProject() always builds a fresh
    // AudioEngine (see this class's own doc comment), a rebuild resets loop
    // state to disabled/empty — callers that want looping to survive a
    // rebuild must re-apply it afterward, the same way they already
    // re-apply seek()+play() to resume playback (see
    // ArrangementView::rebuild()).
    void setLoopEnabled(bool enabled);
    void setLoopRegion(double startSeconds, double endSeconds);

    // Call once per GUI frame (not audio-thread-related): caches the
    // latest published engine state so isPlaying()/playheadFrames() give a
    // single consistent snapshot for the rest of the frame, instead of
    // each accessor separately draining AudioEngine::latestState() (which
    // is destructive — only the newest value survives each drain).
    void update();

    [[nodiscard]] bool isPlaying() const noexcept { return cachedIsPlaying_; }
    [[nodiscard]] bool isLoaded() const noexcept;
    [[nodiscard]] std::uint64_t playheadFrames() const noexcept { return cachedPlayheadFrames_; }
    [[nodiscard]] double sampleRate() const noexcept;
    [[nodiscard]] const std::string& lastError() const noexcept { return lastError_; }

    // Non-null only right after a successful loadProject() call — a view
    // reads current state from it and builds SetNodeParameterCommands to
    // pass to postCommands().
    [[nodiscard]] daw::application::Mixer* mixer() noexcept;

    // Posts each command through the running AudioEngine's queue. No-op
    // (each post silently dropped, same "stale command" convention as
    // GraphEngine::routeParameterCommand()) if nothing is loaded.
    void postCommands(std::span<const daw::application::SetNodeParameterCommand> commands);

private:
    void teardown();
    [[nodiscard]] bool openDevice(std::uint32_t numChannels);

    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::string lastError_;
    bool cachedIsPlaying_{false};
    std::uint64_t cachedPlayheadFrames_{0};
};

}  // namespace daw::gui::backend
