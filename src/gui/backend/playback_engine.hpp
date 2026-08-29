#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>

#include "core/clip/audio_clip.hpp"
#include "core/graph/node_id.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/project/project.hpp"
#include "core/routing/mixer_types.hpp"

namespace daw::application {
class Mixer;
struct SetNodeParameterCommand;
}

namespace daw::core::tempo {
class TempoMap;
class TimeSignatureMap;
}

namespace daw::gui::backend {

class PlaybackEngine {
public:
    PlaybackEngine();
    ~PlaybackEngine();

    PlaybackEngine(const PlaybackEngine&) = delete;
    PlaybackEngine& operator=(const PlaybackEngine&) = delete;

    [[nodiscard]] bool loadProject(const daw::core::project::Project& project,
                                    const daw::core::tempo::TempoMap& tempoMap,
                                    const daw::core::tempo::TimeSignatureMap& timeSignatureMap);

    void play();
    void stop();

    void seek(double positionSeconds);

    void setLoopEnabled(bool enabled);
    void setLoopRegion(double startSeconds, double endSeconds);

    void update();

    [[nodiscard]] bool isPlaying() const noexcept { return cachedIsPlaying_; }
    [[nodiscard]] bool isLoaded() const noexcept;
    [[nodiscard]] std::uint64_t playheadFrames() const noexcept { return cachedPlayheadFrames_; }
    [[nodiscard]] double sampleRate() const noexcept;
    [[nodiscard]] const std::string& lastError() const noexcept { return lastError_; }

    [[nodiscard]] daw::application::Mixer* mixer() noexcept;

    void postCommands(std::span<const daw::application::SetNodeParameterCommand> commands);

    [[nodiscard]] daw::core::routing::MixerChannelId addTrack(daw::core::project::TrackKind kind,
                                                                std::uint32_t numChannels, const std::string& name);

    void removeTrack(daw::core::routing::MixerChannelId channelId);

    [[nodiscard]] daw::core::graph::NodeId addAudioClipNode(daw::core::routing::MixerChannelId channelId,
                                                              daw::core::clip::AudioClip clip);

    [[nodiscard]] daw::core::graph::NodeId addMidiClipNode(daw::core::routing::MixerChannelId channelId,
                                                             daw::core::midi::MidiClip clip);

    void removeClipNode(daw::core::routing::MixerChannelId channelId, daw::core::graph::NodeId node);

    [[nodiscard]] bool commitGraphChanges();

private:
    void teardown();
    [[nodiscard]] bool openDevice(std::uint32_t numChannels);

    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::string lastError_;
    bool cachedIsPlaying_{false};
    std::uint64_t cachedPlayheadFrames_{0};
};

}
