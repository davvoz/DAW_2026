#include "gui/backend/playback_engine.hpp"

#include <algorithm>
#include <memory>
#include <utility>

#include "application/audio_engine.hpp"
#include "application/mixer.hpp"
#include "core/clip/audio_sample_buffer.hpp"
#include "core/graph/nodes/clip_player_node.hpp"
#include "core/graph/nodes/midi_clip_player_node.hpp"
#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"
#include "dsp/clip/clip_renderer.hpp"
#include "dsp/resampling/linear_resampler.hpp"
#include "dsp/timestretch/signalsmith_time_stretch.hpp"
#include "infrastructure/audio_io/rt_audio_device_io.hpp"

namespace daw::gui::backend {

using daw::application::AudioEngine;
using daw::application::Mixer;
using daw::application::PlayCommand;
using daw::application::SeekCommand;
using daw::application::SetLoopEnabledCommand;
using daw::application::SetLoopRegionCommand;
using daw::application::SetNodeParameterCommand;
using daw::application::StopCommand;
using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::graph::NodeId;
using daw::core::graph::nodes::ClipPlayerNode;
using daw::core::graph::nodes::MidiClipPlayerNode;
using daw::core::midi::MidiClip;
using daw::core::project::Project;
using daw::core::project::TrackKind;
using daw::core::routing::MixerBusId;
using daw::core::routing::MixerChannelId;
using daw::core::tempo::TempoMap;
using daw::core::tempo::TimeSignatureMap;
using daw::dsp::timestretch::SignalsmithTimeStretch;
using daw::infrastructure::audio_io::RtAudioDeviceIO;

namespace {
// Same reasoning as composition_root.cpp: sized to a generous upper bound
// since the device negotiates the actual block size at open() time.
constexpr std::uint32_t kMaxBlockFrames = 4096;
// Fixed rather than device-preferred: loadProject() may need to resample
// source material to this engine's own rate first (see
// dsp::resampling::resampleToSampleRate, ARCHITECTURE.md 20septies), which
// needs one fixed target known in advance.
constexpr double kSampleRate = 44100.0;
}  // namespace

namespace {
// Bookkeeping for one track's Mixer channel, enough for addAudioClipNode()/
// addMidiClipNode()/removeClipNode() to keep the channel's GainNode always
// build()-safe (at least one producer) without the caller needing to track
// any of this itself. `placeholderNode` is created once, in addTrack(), and
// toggled connected/disconnected as numClipsWired crosses 0 — never
// recreated (see GraphEngine's own "a node is never destroyed, only
// disconnected" design, application/graph_engine.hpp).
struct TrackWiring {
    MixerChannelId channelId{};
    NodeId placeholderNode{};
    std::uint32_t numClipsWired{0};
};
}  // namespace

struct PlaybackEngine::Impl {
    std::unique_ptr<AudioEngine> engine;
    std::unique_ptr<Mixer> mixer;
    std::unique_ptr<RtAudioDeviceIO> deviceIO;
    // Set once by loadProject() (addMasterBus()'s return value), stable for
    // the rest of this engine instance's life — every addTrack() routes to
    // it.
    MixerBusId masterBus{};
    // Indexed by MixerChannelId (ids are sequential, same "index is id"
    // convention as Mixer's own channels_) — one entry per track ever
    // added via addTrack(), whether at loadProject() time or later via a
    // live edit (loadProject() itself is built entirely out of the same
    // addTrack()/add*ClipNode() calls, see loadProject()'s own comment, so
    // there is only ever one wiring path to keep consistent).
    std::vector<TrackWiring> trackWiring;
};

PlaybackEngine::PlaybackEngine() : impl_(std::make_unique<Impl>()) {}

PlaybackEngine::~PlaybackEngine() { teardown(); }

void PlaybackEngine::teardown() {
    if (impl_->deviceIO && impl_->deviceIO->isOpen()) {
        impl_->deviceIO->close();
    }
    impl_->deviceIO.reset();
    impl_->mixer.reset();
    impl_->engine.reset();
    impl_->trackWiring.clear();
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
    // Before this, AudioEngine kept its own default tempoMap_ (120 BPM
    // constant, TempoMap's own default) forever: nothing ever copied the
    // project's real tempo into it, so the BPM/time-signature toolbar
    // controls edited a map that was only ever passed to buildProject() for
    // structural, build-time use — never the one Transport::advance() and
    // TransportSnapshot actually read from every block. See
    // AudioEngine::tempoMap()/timeSignatureMap()'s own comments.
    impl_->engine->tempoMap() = tempoMap;
    impl_->engine->timeSignatureMap() = timeSignatureMap;
    impl_->mixer = std::make_unique<Mixer>(impl_->engine->graph());
    // Fixed stereo master, same reasoning as kSampleRate above: every track
    // defaults to numChannels==2, and this engine's own device is always
    // opened stereo (see openDevice() below) — a per-track channel count
    // that disagrees is a documented, cleanly-rejected GraphEngine::build()
    // failure, not something this engine tries to reconcile.
    constexpr std::uint32_t kMasterChannels = 2;
    impl_->masterBus = impl_->mixer->addMasterBus("Master", kMasterChannels);

    // Built entirely out of the same addTrack()/addAudioClipNode()/
    // addMidiClipNode() calls a live edit uses (see their own comments) —
    // there is only one wiring path, so trackWiring stays consistent
    // whether a track arrived at initial load or from a later edit. This is
    // also what used to be application::buildProject()/buildTrack() (Fase
    // 3-9); those free functions are still around, independently tested,
    // for whatever future use wants "wire a whole Project in one non-live
    // pass" as a library call, but nothing in this engine calls them
    // anymore.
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
    }

    if (impl_->trackWiring.empty()) {
        // No track ended up wired at all (an empty project — the common
        // case now that ArrangementView always bootstraps through this
        // path with zero tracks, see its own ensureEngineLoaded()) — the
        // master bus's GainNode still expects `kMasterChannels` of input
        // from *something*, same reasoning as addTrack()'s own per-track
        // placeholder. Wired directly to master rather than through a
        // Mixer channel: there is no track here to own it.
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
    // A Midi track's only producer (MidiClipPlayerNode) is hard-mono (its
    // built-in verification synth) — sizing the channel to `numChannels`
    // (meaningful for Audio tracks only) would build a channel expecting
    // stereo input from a mono producer. Mixer::addChannel already
    // auto-adds a PanNode for a 1-input-channel channel, which is exactly
    // what routes a mono synth into a stereo master.
    const std::uint32_t channelInputChannels = kind == TrackKind::Midi ? 1u : numChannels;
    const MixerChannelId channelId = impl_->mixer->addChannel(name, channelInputChannels, impl_->masterBus);

    // A Mixer channel's input is always a GainNode, and GraphEngine::
    // build() rejects a node that expects input channels but has zero
    // incoming connections — a freshly-added, still-empty track needs its
    // channel to build cleanly from the start. This placeholder stays
    // connected only while the track has zero real clips (see
    // addAudioClipNode()/addMidiClipNode()/removeClipNode()); it is never
    // destroyed, only disconnected/reconnected, so no second placeholder is
    // ever allocated for the same track.
    auto placeholderBuffer = std::make_shared<AudioSampleBuffer>();
    placeholderBuffer->channels.resize(channelInputChannels);
    auto placeholder = std::make_unique<ClipPlayerNode>(std::move(placeholderBuffer), 0.0, false);
    const NodeId placeholderId = impl_->engine->graph().addNode(std::move(placeholder));
    impl_->engine->graph().connect(placeholderId, impl_->mixer->channelInput(channelId));

    impl_->trackWiring.push_back(TrackWiring{channelId, placeholderId, 0});
    return channelId;
}

void PlaybackEngine::removeTrack(MixerChannelId channelId) {
    if (!impl_->engine || !impl_->mixer) {
        return;
    }
    const auto& masterBus = impl_->mixer->buses()[static_cast<std::uint32_t>(impl_->masterBus)];
    impl_->engine->graph().disconnect(impl_->mixer->channelOutput(channelId), masterBus.gainNodeId);
}

NodeId PlaybackEngine::addAudioClipNode(MixerChannelId channelId, AudioClip clip) {
    if (!impl_->engine || !impl_->mixer) {
        return NodeId{};
    }
    // See ARCHITECTURE.md 20nonies/20septies: every clip is resampled to
    // this engine's own sample rate before it can be played.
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
    // MidiClipPlayerNode requires notes sorted by startBeat (its scheduling
    // cursor assumes this); the Arrangement view's embedded Piano Roll
    // intentionally does NOT keep clip.notes sorted during interactive
    // editing (sorting mid-drag would silently reassign which note an
    // in-progress drag is attached to, since the view addresses notes by
    // vector index for the duration of a drag — see ARCHITECTURE.md Fase
    // 14). Sorting happens once, here, at the point a clip is actually
    // wired into the graph.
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

}  // namespace daw::gui::backend
