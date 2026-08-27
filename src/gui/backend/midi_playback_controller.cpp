#include "gui/backend/midi_playback_controller.hpp"

#include <algorithm>
#include <utility>

#include "application/mixer.hpp"
#include "core/graph/nodes/midi_clip_player_node.hpp"
#include "infrastructure/audio_io/rt_audio_device_io.hpp"

namespace daw::gui::backend {

using daw::application::AudioEngine;
using daw::application::Mixer;
using daw::application::PlayCommand;
using daw::application::SetNodeParameterCommand;
using daw::application::StopCommand;
using daw::core::graph::nodes::MidiClipPlayerNode;
using daw::core::midi::MidiClip;
using daw::infrastructure::audio_io::RtAudioDeviceIO;

namespace {
// Same reasoning as composition_root.cpp: sized to a generous upper bound
// since the device negotiates the actual block size at open() time.
constexpr std::uint32_t kMaxBlockFrames = 4096;
}  // namespace

MidiPlaybackController::MidiPlaybackController() = default;

MidiPlaybackController::~MidiPlaybackController() {
    teardown();
}

void MidiPlaybackController::teardown() {
    if (deviceIO_ && deviceIO_->isOpen()) {
        deviceIO_->close();
    }
    deviceIO_.reset();
    mixer_.reset();
    engine_.reset();
    isPlaying_ = false;
}

bool MidiPlaybackController::play(const MidiClip& clip) {
    teardown();

    deviceIO_ = std::make_unique<RtAudioDeviceIO>();
    const auto devices = deviceIO_->enumerateDevices();
    const auto defaultOutput =
        std::find_if(devices.begin(), devices.end(), [](const auto& d) { return d.isDefaultOutput; });
    if (defaultOutput == devices.end()) {
        lastError_ = "Nessun device di output disponibile.";
        deviceIO_.reset();
        return false;
    }

    daw::core::audio_io::StreamConfig config;
    config.outputDeviceId = defaultOutput->id;
    config.numOutputChannels = std::min<std::uint32_t>(2, defaultOutput->maxOutputChannels);
    config.sampleRate = defaultOutput->preferredSampleRate > 0.0 ? defaultOutput->preferredSampleRate : 48000.0;
    config.bufferSizeFrames = 256;

    engine_ = std::make_unique<AudioEngine>(kMaxBlockFrames);
    mixer_ = std::make_unique<Mixer>(engine_->graph());

    // MidiClipPlayerNode requires notes sorted by startBeat (its scheduling
    // cursor assumes this); the piano roll view intentionally does NOT keep
    // clip.notes sorted during interactive editing (sorting mid-drag would
    // silently reassign which note an in-progress drag is attached to,
    // since the view addresses notes by vector index for the duration of a
    // drag — see ARCHITECTURE.md Fase 14). Sorting happens once, here, at
    // the play-time snapshot boundary instead.
    MidiClip clipSnapshot = clip;
    std::stable_sort(clipSnapshot.notes.begin(), clipSnapshot.notes.end(),
                      [](const auto& a, const auto& b) { return a.startBeat < b.startBeat; });

    const auto midiPlayer = engine_->graph().addNode(
        std::make_unique<MidiClipPlayerNode>(std::make_shared<const MidiClip>(std::move(clipSnapshot))));

    const auto master = mixer_->addMasterBus("Master", 2);
    const auto channel = mixer_->addChannel("Piano Roll", /*numInputChannels=*/1, master);
    engine_->graph().connect(midiPlayer, mixer_->channelInput(channel));

    if (!engine_->graph().build()) {
        lastError_ = "Costruzione del grafo fallita: " + engine_->graph().lastErrorMessage();
        teardown();
        return false;
    }
    engine_->prepare(config.sampleRate);

    if (!deviceIO_->open(config, *engine_)) {
        lastError_ = "Apertura stream fallita: " + deviceIO_->lastErrorMessage();
        teardown();
        return false;
    }

    if (!engine_->postCommand(PlayCommand{})) {
        lastError_ = "Coda comandi piena, Play scartato.";
        teardown();
        return false;
    }
    isPlaying_ = true;
    lastError_.clear();
    return true;
}

void MidiPlaybackController::stop() {
    if (engine_) {
        // Queue-full here is harmless: teardown() closes the stream right
        // after regardless, which stops output either way.
        [[maybe_unused]] const bool posted = engine_->postCommand(StopCommand{});
    }
    teardown();
}

void MidiPlaybackController::postCommands(std::span<const SetNodeParameterCommand> commands) {
    if (!engine_) {
        return;
    }
    for (const auto& command : commands) {
        [[maybe_unused]] const bool posted = engine_->postCommand(command);
    }
}

}  // namespace daw::gui::backend
