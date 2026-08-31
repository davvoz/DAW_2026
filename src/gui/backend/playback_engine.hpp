#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "application/insert_chain.hpp"
#include "core/clip/audio_clip.hpp"
#include "core/graph/node_id.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/plugin_host/i_plugin_host.hpp"
#include "core/project/project.hpp"
#include "core/routing/mixer_types.hpp"
#include "gui/arrangement/i_clip_wiring_engine.hpp"

namespace daw::application {
class Mixer;
struct SetNodeParameterCommand;
}

namespace daw::core::tempo {
class TempoMap;
class TimeSignatureMap;
}

namespace daw::gui::backend {

class PlaybackEngine final : public daw::gui::arrangement::IClipWiringEngine {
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
                                                              daw::core::clip::AudioClip clip) override;

    [[nodiscard]] daw::core::graph::NodeId addMidiClipNode(daw::core::routing::MixerChannelId channelId,
                                                             daw::core::midi::MidiClip clip) override;

    // Like addMidiClipNode(), but plays the clip through a hosted VST3 instrument instead of the
    // built-in synth. Fails (returns a default NodeId and sets lastError()) if the descriptor
    // doesn't resolve to an instrument-shaped plugin (numInputChannels() != 0).
    [[nodiscard]] daw::core::graph::NodeId addInstrumentClipNode(
        daw::core::routing::MixerChannelId channelId, daw::core::midi::MidiClip clip,
        const daw::core::plugin_host::PluginDescriptor& instrumentDescriptor) override;

    [[nodiscard]] std::optional<daw::core::project::TrackKind> trackKind(
        daw::core::routing::MixerChannelId channelId) const;

    // Resolves the live instrument instance backing a node previously returned by
    // addInstrumentClipNode(), or nullptr if nodeId isn't (or is no longer) an instrument node --
    // e.g. a plain built-in-synth MIDI clip has no plugin instance to return.
    [[nodiscard]] daw::core::plugin_host::IPluginInstance* pluginInstance(daw::core::graph::NodeId nodeId) const;

    void removeClipNode(daw::core::routing::MixerChannelId channelId, daw::core::graph::NodeId node);

    [[nodiscard]] bool commitGraphChanges();

    void scanPlugins(const std::filesystem::path& directory);
    [[nodiscard]] std::span<const daw::core::plugin_host::PluginDescriptor> availablePlugins() const noexcept {
        return availablePlugins_;
    }

    [[nodiscard]] std::optional<daw::core::graph::NodeId> addPluginInsert(
        daw::core::routing::MixerChannelId channelId, const daw::core::plugin_host::PluginDescriptor& descriptor);
    bool removePluginInsert(daw::core::routing::MixerChannelId channelId, daw::core::graph::NodeId node);
    bool setPluginBypassed(daw::core::routing::MixerChannelId channelId, daw::core::graph::NodeId node,
                            bool bypassed);
    void setPluginParameter(daw::core::routing::MixerChannelId channelId, daw::core::graph::NodeId node,
                             daw::core::graph::NodeParameterId id, float value);

    [[nodiscard]] std::span<const daw::application::PluginInsertHandle> pluginInserts(
        daw::core::routing::MixerChannelId channelId) const;

private:
    void teardown();
    [[nodiscard]] bool openDevice(std::uint32_t numChannels);

    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::string lastError_;
    bool cachedIsPlaying_{false};
    std::uint64_t cachedPlayheadFrames_{0};

    std::unique_ptr<daw::core::plugin_host::IPluginHost> pluginHost_;
    std::vector<daw::core::plugin_host::PluginDescriptor> availablePlugins_;
};

}
