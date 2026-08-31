#include "gui/backend/playback_engine.hpp"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <unordered_map>
#include <utility>

#include "application/audio_engine.hpp"
#include "application/insert_chain.hpp"
#include "application/mixer.hpp"
#include "core/clip/audio_sample_buffer.hpp"
#include "core/graph/nodes/clip_player_node.hpp"
#include "core/graph/nodes/instrument_clip_player_node.hpp"
#include "core/graph/nodes/midi_clip_player_node.hpp"
#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"
#include "dsp/clip/clip_renderer.hpp"
#include "dsp/resampling/linear_resampler.hpp"
#include "dsp/timestretch/signalsmith_time_stretch.hpp"
#include "infrastructure/audio_io/rt_audio_device_io.hpp"
#include "infrastructure/plugin_formats/vst3/vst3_plugin_host.hpp"

namespace daw::gui::backend {

using daw::application::AudioEngine;
using daw::application::InsertChain;
using daw::application::Mixer;
using daw::application::PlayCommand;
using daw::application::PluginInsertHandle;
using daw::application::SeekCommand;
using daw::application::SetLoopEnabledCommand;
using daw::application::SetLoopRegionCommand;
using daw::application::SetNodeParameterCommand;
using daw::application::StopCommand;
using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::graph::NodeId;
using daw::core::graph::NodeParameterId;
using daw::core::graph::nodes::ClipPlayerNode;
using daw::core::graph::nodes::InstrumentClipPlayerNode;
using daw::core::graph::nodes::MidiClipPlayerNode;
using daw::core::midi::MidiClip;
using daw::core::plugin_host::PluginDescriptor;
using daw::core::project::Project;
using daw::core::project::TrackKind;
using daw::core::routing::MixerBusId;
using daw::core::routing::MixerChannelId;
using daw::core::tempo::TempoMap;
using daw::core::tempo::TimeSignatureMap;
using daw::dsp::timestretch::SignalsmithTimeStretch;
using daw::infrastructure::audio_io::RtAudioDeviceIO;
using daw::infrastructure::plugin_formats::vst3::Vst3PluginHost;

namespace {

constexpr std::uint32_t kMaxBlockFrames = 4096;

constexpr double kSampleRate = 44100.0;
}

namespace {

struct TrackWiring {
    MixerChannelId channelId{};
    NodeId placeholderNode{};
    std::uint32_t numClipsWired{0};
    TrackKind kind{TrackKind::Audio};
};

std::optional<std::filesystem::path> environmentSubdirectory(const char* variableName, const char* subpath) {
    char* value = nullptr;
    std::size_t unusedLength = 0;
    if (_dupenv_s(&value, &unusedLength, variableName) != 0 || value == nullptr) {
        return std::nullopt;
    }
    std::filesystem::path result = std::filesystem::path(value) / subpath;
    std::free(value);
    return result;
}

// The two standard, well-known VST3 install locations on Windows -- scanning them automatically
// on startup is what makes plugins show up without the user ever having to know a "scan" step
// exists. The per-user one needs no admin rights to install into, unlike the machine-wide one.
// Vst3PluginHost::scan() already tolerates a missing/inaccessible directory (returns empty), so
// no existence check is needed here.
std::vector<std::filesystem::path> standardVst3Directories() {
    std::vector<std::filesystem::path> directories;
    if (const auto machineWide = environmentSubdirectory("CommonProgramFiles", "VST3"); machineWide.has_value()) {
        directories.push_back(*machineWide);
    } else {
        directories.emplace_back("C:/Program Files/Common Files/VST3");
    }
    if (const auto perUser = environmentSubdirectory("LOCALAPPDATA", "Programs/Common/VST3"); perUser.has_value()) {
        directories.push_back(*perUser);
    }
    return directories;
}
}

struct PlaybackEngine::Impl {
    std::unique_ptr<AudioEngine> engine;
    std::unique_ptr<Mixer> mixer;
    std::unique_ptr<RtAudioDeviceIO> deviceIO;

    MixerBusId masterBus{};

    std::vector<TrackWiring> trackWiring;
    std::vector<InsertChain> insertChains;

    // Raw, non-owning pointers into instrument nodes GraphEngine owns -- same "stable across
    // nodes_ growth" reasoning as PluginInsertHandle::instance, captured here (rather than looked
    // up from the graph later) because GraphEngine exposes no lookup-by-id. Cleared on teardown()
    // along with everything else the graph owns.
    std::unordered_map<std::uint32_t, daw::core::plugin_host::IPluginInstance*> instrumentInstances;
};

PlaybackEngine::PlaybackEngine()
    : impl_(std::make_unique<Impl>()), pluginHost_(std::make_unique<Vst3PluginHost>()) {
    for (const auto& directory : standardVst3Directories()) {
        scanPlugins(directory);
    }
}

PlaybackEngine::~PlaybackEngine() { teardown(); }

void PlaybackEngine::teardown() {
    if (impl_->deviceIO && impl_->deviceIO->isOpen()) {
        impl_->deviceIO->close();
    }
    impl_->deviceIO.reset();
    impl_->mixer.reset();
    impl_->insertChains.clear();
    impl_->engine.reset();
    impl_->trackWiring.clear();
    impl_->instrumentInstances.clear();
    cachedIsPlaying_ = false;
    cachedPlayheadFrames_ = 0;
}

bool PlaybackEngine::openDevice(std::uint32_t numChannels) {
    impl_->deviceIO = std::make_unique<RtAudioDeviceIO>();
    const auto devices = impl_->deviceIO->enumerateDevices();
    const auto defaultOutput =
        std::find_if(devices.begin(), devices.end(), [](const auto& d) { return d.isDefaultOutput; });
    if (defaultOutput == devices.end()) {
        lastError_ = "Nessun device di output disponibile.";
        teardown();
        return false;
    }

    daw::core::audio_io::StreamConfig config;
    config.outputDeviceId = defaultOutput->id;
    config.numOutputChannels = numChannels;
    config.sampleRate = kSampleRate;
    config.bufferSizeFrames = 512;

    impl_->engine->prepare(kSampleRate);
    if (!impl_->deviceIO->open(config, *impl_->engine)) {
        lastError_ = "Apertura stream fallita: " + impl_->deviceIO->lastErrorMessage();
        teardown();
        return false;
    }
    lastError_.clear();
    return true;
}

bool PlaybackEngine::loadProject(const Project& project, const TempoMap& tempoMap,
                                  const TimeSignatureMap& timeSignatureMap) {
    teardown();
    impl_->engine = std::make_unique<AudioEngine>(kMaxBlockFrames);

    impl_->engine->tempoMap() = tempoMap;
    impl_->engine->timeSignatureMap() = timeSignatureMap;
    impl_->mixer = std::make_unique<Mixer>(impl_->engine->graph());

    constexpr std::uint32_t kMasterChannels = 2;
    impl_->masterBus = impl_->mixer->addMasterBus("Master", kMasterChannels);

    for (const auto& track : project.tracks) {
        const MixerChannelId channelId = addTrack(track.kind, track.numChannels, track.name);
        if (track.kind == TrackKind::Midi) {
            for (const auto& clip : track.midiClips) {
                [[maybe_unused]] const NodeId nodeId = addMidiClipNode(channelId, clip);
            }
        } else {
            for (const auto& clip : track.clips) {
                [[maybe_unused]] const NodeId nodeId = addAudioClipNode(channelId, clip);
            }
        }
        for (const auto& insert : track.insertChain) {
            const auto nodeId = addPluginInsert(channelId, insert.descriptor);
            if (nodeId.has_value() && insert.bypassed) {
                setPluginBypassed(channelId, *nodeId, true);
            }
        }
    }

    if (impl_->trackWiring.empty()) {

        auto placeholderBuffer = std::make_shared<AudioSampleBuffer>();
        placeholderBuffer->channels.resize(kMasterChannels);
        auto placeholder = std::make_unique<ClipPlayerNode>(std::move(placeholderBuffer), 0.0, false);
        const NodeId placeholderId = impl_->engine->graph().addNode(std::move(placeholder));
        const auto& masterBus = impl_->mixer->buses()[static_cast<std::uint32_t>(impl_->masterBus)];
        impl_->engine->graph().connect(placeholderId, masterBus.gainNodeId);
    }

    if (!commitGraphChanges()) {
        teardown();
        return false;
    }
    return openDevice(kMasterChannels);
}

MixerChannelId PlaybackEngine::addTrack(daw::core::project::TrackKind kind, std::uint32_t numChannels,
                                         const std::string& name) {
    if (!impl_->engine || !impl_->mixer) {
        return static_cast<MixerChannelId>(0);
    }

    const std::uint32_t channelInputChannels = kind == TrackKind::Midi ? 1u : numChannels;
    const MixerChannelId channelId = impl_->mixer->addChannel(name, channelInputChannels, impl_->masterBus);

    auto placeholderBuffer = std::make_shared<AudioSampleBuffer>();
    placeholderBuffer->channels.resize(channelInputChannels);
    auto placeholder = std::make_unique<ClipPlayerNode>(std::move(placeholderBuffer), 0.0, false);
    const NodeId placeholderId = impl_->engine->graph().addNode(std::move(placeholder));
    impl_->engine->graph().connect(placeholderId, impl_->mixer->channelInput(channelId));

    impl_->trackWiring.push_back(TrackWiring{channelId, placeholderId, 0, kind});

    const auto& masterBus = impl_->mixer->buses()[static_cast<std::uint32_t>(impl_->masterBus)];
    impl_->insertChains.emplace_back(impl_->engine->graph(), impl_->mixer->channelOutput(channelId),
                                      masterBus.gainNodeId);
    return channelId;
}

void PlaybackEngine::removeTrack(MixerChannelId channelId) {
    if (!impl_->engine || !impl_->mixer) {
        return;
    }
    const auto idx = static_cast<std::uint32_t>(channelId);
    if (idx < impl_->insertChains.size()) {
        impl_->insertChains[idx].disconnectAll();
    }
}

NodeId PlaybackEngine::addAudioClipNode(MixerChannelId channelId, AudioClip clip) {
    if (!impl_->engine || !impl_->mixer) {
        return NodeId{};
    }

    if (clip.source && clip.source->sampleRate != kSampleRate) {
        clip.source = daw::dsp::resampling::resampleToSampleRate(clip.source, kSampleRate);
    }
    SignalsmithTimeStretch stretch;
    auto buffer = daw::dsp::clip::prepareClipBuffer(clip, stretch, &impl_->engine->tempoMap());
    auto node = std::make_unique<ClipPlayerNode>(std::move(buffer), clip.startPositionSeconds, clip.loopEnabled);
    const NodeId nodeId = impl_->engine->graph().addNode(std::move(node));
    impl_->engine->graph().connect(nodeId, impl_->mixer->channelInput(channelId));

    TrackWiring& wiring = impl_->trackWiring.at(static_cast<std::uint32_t>(channelId));
    if (wiring.numClipsWired == 0) {
        impl_->engine->graph().disconnect(wiring.placeholderNode, impl_->mixer->channelInput(channelId));
    }
    ++wiring.numClipsWired;
    return nodeId;
}

NodeId PlaybackEngine::addMidiClipNode(MixerChannelId channelId, MidiClip clip) {
    if (!impl_->engine || !impl_->mixer) {
        return NodeId{};
    }

    std::stable_sort(clip.notes.begin(), clip.notes.end(),
                      [](const auto& a, const auto& b) { return a.startBeat < b.startBeat; });
    auto node = std::make_unique<MidiClipPlayerNode>(std::make_shared<const MidiClip>(std::move(clip)));
    const NodeId nodeId = impl_->engine->graph().addNode(std::move(node));
    impl_->engine->graph().connect(nodeId, impl_->mixer->channelInput(channelId));

    TrackWiring& wiring = impl_->trackWiring.at(static_cast<std::uint32_t>(channelId));
    if (wiring.numClipsWired == 0) {
        impl_->engine->graph().disconnect(wiring.placeholderNode, impl_->mixer->channelInput(channelId));
    }
    ++wiring.numClipsWired;
    return nodeId;
}

NodeId PlaybackEngine::addInstrumentClipNode(MixerChannelId channelId, MidiClip clip,
                                              const PluginDescriptor& instrumentDescriptor) {
    if (!impl_->engine || !impl_->mixer || !pluginHost_) {
        return NodeId{};
    }

    auto instrument = pluginHost_->instantiate(instrumentDescriptor, kSampleRate, kMaxBlockFrames);
    if (!instrument || instrument->numInputChannels() != 0) {
        lastError_ = instrument ? "Il plugin richiede input audio: non e' uno strumento."
                                 : "Impossibile caricare lo strumento: " + pluginHost_->lastErrorMessage();
        return NodeId{};
    }

    daw::core::plugin_host::IPluginInstance* rawInstrument = instrument.get();

    std::stable_sort(clip.notes.begin(), clip.notes.end(),
                      [](const auto& a, const auto& b) { return a.startBeat < b.startBeat; });
    auto node = std::make_unique<InstrumentClipPlayerNode>(std::make_shared<const MidiClip>(std::move(clip)),
                                                             std::move(instrument), kMaxBlockFrames);
    const NodeId nodeId = impl_->engine->graph().addNode(std::move(node));
    impl_->engine->graph().connect(nodeId, impl_->mixer->channelInput(channelId));

    impl_->instrumentInstances[static_cast<std::uint32_t>(nodeId)] = rawInstrument;

    TrackWiring& wiring = impl_->trackWiring.at(static_cast<std::uint32_t>(channelId));
    if (wiring.numClipsWired == 0) {
        impl_->engine->graph().disconnect(wiring.placeholderNode, impl_->mixer->channelInput(channelId));
    }
    ++wiring.numClipsWired;
    return nodeId;
}

std::optional<daw::core::project::TrackKind> PlaybackEngine::trackKind(MixerChannelId channelId) const {
    const auto idx = static_cast<std::uint32_t>(channelId);
    if (idx >= impl_->trackWiring.size()) {
        return std::nullopt;
    }
    return impl_->trackWiring[idx].kind;
}

daw::core::plugin_host::IPluginInstance* PlaybackEngine::pluginInstance(NodeId nodeId) const {
    const auto it = impl_->instrumentInstances.find(static_cast<std::uint32_t>(nodeId));
    return it != impl_->instrumentInstances.end() ? it->second : nullptr;
}

void PlaybackEngine::removeClipNode(MixerChannelId channelId, NodeId node) {
    if (!impl_->engine || !impl_->mixer) {
        return;
    }
    impl_->engine->graph().disconnect(node, impl_->mixer->channelInput(channelId));
    TrackWiring& wiring = impl_->trackWiring.at(static_cast<std::uint32_t>(channelId));
    if (wiring.numClipsWired > 0 && --wiring.numClipsWired == 0) {
        impl_->engine->graph().connect(wiring.placeholderNode, impl_->mixer->channelInput(channelId));
    }
}

bool PlaybackEngine::commitGraphChanges() {
    if (!impl_->engine) {
        lastError_ = "Nessun progetto caricato.";
        return false;
    }
    if (!impl_->engine->graph().build()) {
        lastError_ = "Costruzione del grafo fallita: " + impl_->engine->graph().lastErrorMessage();
        return false;
    }
    lastError_.clear();
    return true;
}

void PlaybackEngine::play() {
    if (impl_->engine) {
        [[maybe_unused]] const bool posted = impl_->engine->postCommand(PlayCommand{});
    }
}

void PlaybackEngine::stop() {
    if (impl_->engine) {
        [[maybe_unused]] const bool posted = impl_->engine->postCommand(StopCommand{});
    }
}

void PlaybackEngine::seek(double positionSeconds) {
    if (impl_->engine) {
        [[maybe_unused]] const bool posted = impl_->engine->postCommand(SeekCommand{positionSeconds});
    }
}

void PlaybackEngine::setLoopEnabled(bool enabled) {
    if (impl_->engine) {
        [[maybe_unused]] const bool posted = impl_->engine->postCommand(SetLoopEnabledCommand{enabled});
    }
}

void PlaybackEngine::setLoopRegion(double startSeconds, double endSeconds) {
    if (impl_->engine) {
        [[maybe_unused]] const bool posted = impl_->engine->postCommand(SetLoopRegionCommand{startSeconds, endSeconds});
    }
}

void PlaybackEngine::update() {
    if (!impl_->engine) {
        cachedIsPlaying_ = false;
        cachedPlayheadFrames_ = 0;
        return;
    }
    if (const auto state = impl_->engine->latestState(); state.has_value()) {
        cachedIsPlaying_ = state->isPlaying;
        cachedPlayheadFrames_ = state->playheadFrames;
    }
}

bool PlaybackEngine::isLoaded() const noexcept { return impl_->deviceIO && impl_->deviceIO->isOpen(); }

double PlaybackEngine::sampleRate() const noexcept { return kSampleRate; }

Mixer* PlaybackEngine::mixer() noexcept { return impl_->mixer.get(); }

void PlaybackEngine::postCommands(std::span<const SetNodeParameterCommand> commands) {
    if (!impl_->engine) {
        return;
    }
    for (const auto& command : commands) {
        [[maybe_unused]] const bool posted = impl_->engine->postCommand(command);
    }
}

void PlaybackEngine::scanPlugins(const std::filesystem::path& directory) {
    if (!pluginHost_) {
        return;
    }
    // Accumulate across calls (standard folder at startup, then any folder the user scans by
    // hand) instead of replacing: a later scan of a second folder must not make plugins found in
    // the first one disappear from the list.
    for (auto& descriptor : pluginHost_->scan(directory)) {
        const bool alreadyKnown =
            std::any_of(availablePlugins_.begin(), availablePlugins_.end(), [&descriptor](const auto& existing) {
                return existing.uniqueId == descriptor.uniqueId && existing.path == descriptor.path;
            });
        if (!alreadyKnown) {
            availablePlugins_.push_back(std::move(descriptor));
        }
    }
}

std::optional<NodeId> PlaybackEngine::addPluginInsert(MixerChannelId channelId, const PluginDescriptor& descriptor) {
    if (!impl_->engine || !impl_->mixer || !pluginHost_) {
        return std::nullopt;
    }
    const auto idx = static_cast<std::uint32_t>(channelId);
    if (idx >= impl_->insertChains.size()) {
        return std::nullopt;
    }

    std::string error;
    const auto nodeId =
        impl_->insertChains[idx].addPlugin(*pluginHost_, descriptor, kSampleRate, kMaxBlockFrames, error);
    if (!nodeId.has_value()) {
        lastError_ = "Impossibile caricare il plugin: " + error;
        return std::nullopt;
    }
    if (!commitGraphChanges()) {
        // The graph rejected the new wiring (e.g. a channel-count mismatch between the plugin and
        // the channel) -- back out and rebuild so the audio graph stays in a valid, buildable state.
        impl_->insertChains[idx].removePlugin(*nodeId);
        [[maybe_unused]] const bool rebuilt = commitGraphChanges();
        return std::nullopt;
    }
    return nodeId;
}

bool PlaybackEngine::removePluginInsert(MixerChannelId channelId, NodeId node) {
    if (!impl_->engine) {
        return false;
    }
    const auto idx = static_cast<std::uint32_t>(channelId);
    if (idx >= impl_->insertChains.size() || !impl_->insertChains[idx].removePlugin(node)) {
        return false;
    }
    return commitGraphChanges();
}

bool PlaybackEngine::setPluginBypassed(MixerChannelId channelId, NodeId node, bool bypassed) {
    if (!impl_->engine) {
        return false;
    }
    const auto idx = static_cast<std::uint32_t>(channelId);
    if (idx >= impl_->insertChains.size() || !impl_->insertChains[idx].setBypassed(node, bypassed)) {
        return false;
    }
    return commitGraphChanges();
}

void PlaybackEngine::setPluginParameter(MixerChannelId channelId, NodeId node, NodeParameterId id, float value) {
    if (!impl_->engine) {
        return;
    }
    const auto idx = static_cast<std::uint32_t>(channelId);
    if (idx >= impl_->insertChains.size()) {
        return;
    }
    if (const auto command = impl_->insertChains[idx].setParameterValue(node, id, value); command.has_value()) {
        postCommands(std::span<const SetNodeParameterCommand>(&*command, 1));
    }
}

std::span<const PluginInsertHandle> PlaybackEngine::pluginInserts(MixerChannelId channelId) const {
    const auto idx = static_cast<std::uint32_t>(channelId);
    if (idx >= impl_->insertChains.size()) {
        return {};
    }
    return impl_->insertChains[idx].inserts();
}

}
