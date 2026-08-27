#include "gui/backend/clip_playback_controller.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <span>

#include "application/graph_engine.hpp"
#include "core/audio_io/i_audio_device_io.hpp"
#include "core/graph/nodes/clip_player_node.hpp"
#include "core/graph/nodes/gain_node.hpp"
#include "core/tempo/tempo_map.hpp"
#include "dsp/clip/clip_renderer.hpp"
#include "dsp/timestretch/signalsmith_time_stretch.hpp"
#include "infrastructure/audio_io/rt_audio_device_io.hpp"

namespace daw::gui::backend {

using daw::application::GraphEngine;
using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::graph::nodes::ClipPlayerNode;
using daw::core::graph::nodes::GainNode;
using daw::core::tempo::TempoMap;
using daw::dsp::timestretch::SignalsmithTimeStretch;
using daw::infrastructure::audio_io::RtAudioDeviceIO;

namespace {
constexpr double kSampleRate = 44100.0;

// Same pattern as tools/gui_debug/main.cpp's DebugAudioCallback: no real
// Transport drives ClipPlayerNode here, so this callback tracks its own
// playhead and writes it into a TransportSnapshot every block. Realtime-safe
// (relaxed atomics only, no allocation/lock), same contract every other
// IAudioCallback in this codebase follows.
class ManualPlayheadCallback final : public daw::core::audio_io::IAudioCallback {
public:
    explicit ManualPlayheadCallback(GraphEngine& graphEngine) : graphEngine_(graphEngine) {}

    void onAudioBlock(std::span<float* const> outputs, std::uint32_t numFrames) noexcept override {
        if (!playing_.load(std::memory_order_relaxed)) {
            for (float* channel : outputs) {
                std::fill(channel, channel + numFrames, 0.0f);
            }
            return;
        }
        const auto frames = playheadFrames_.load(std::memory_order_relaxed);
        daw::core::graph::TransportSnapshot transport;
        transport.positionSeconds = static_cast<double>(frames) / kSampleRate;
        graphEngine_.processBlock(outputs, numFrames, transport);
        playheadFrames_.fetch_add(numFrames, std::memory_order_relaxed);
    }

    void play() noexcept {
        playheadFrames_.store(0, std::memory_order_relaxed);
        playing_.store(true, std::memory_order_relaxed);
    }
    void stop() noexcept {
        playing_.store(false, std::memory_order_relaxed);
        playheadFrames_.store(0, std::memory_order_relaxed);
    }
    [[nodiscard]] std::uint64_t playheadFrames() const noexcept {
        return playheadFrames_.load(std::memory_order_relaxed);
    }
    [[nodiscard]] bool isPlaying() const noexcept { return playing_.load(std::memory_order_relaxed); }

private:
    GraphEngine& graphEngine_;
    std::atomic<std::uint64_t> playheadFrames_{0};
    std::atomic<bool> playing_{false};
};
}  // namespace

struct ClipPlaybackController::Impl {
    std::unique_ptr<GraphEngine> graphEngine;
    std::unique_ptr<ManualPlayheadCallback> callback;
    std::unique_ptr<RtAudioDeviceIO> deviceIO;
};

ClipPlaybackController::ClipPlaybackController() : impl_(std::make_unique<Impl>()) {}

ClipPlaybackController::~ClipPlaybackController() {
    stop();
    if (impl_->deviceIO && impl_->deviceIO->isOpen()) {
        impl_->deviceIO->close();
    }
}

bool ClipPlaybackController::render(const AudioClip& clip, const TempoMap& tempoMap, float gainDb) {
    stop();
    if (impl_->deviceIO && impl_->deviceIO->isOpen()) {
        impl_->deviceIO->close();
    }
    impl_->callback.reset();
    impl_->graphEngine.reset();
    lastError_.clear();

    SignalsmithTimeStretch stretch;
    renderedBuffer_ = daw::dsp::clip::prepareClipBuffer(clip, stretch, &tempoMap);
    if (!renderedBuffer_ || renderedBuffer_->numChannels() == 0) {
        lastError_ = "Render fallito: nessun canale nel buffer risultante.";
        return false;
    }
    const auto numChannels = static_cast<std::uint32_t>(renderedBuffer_->numChannels());

    impl_->graphEngine = std::make_unique<GraphEngine>(2048);
    auto clipNode = std::make_unique<ClipPlayerNode>(renderedBuffer_, 0.0, clip.loopEnabled);
    auto gainNode = std::make_unique<GainNode>(numChannels, std::pow(10.0f, gainDb / 20.0f));
    const auto clipId = impl_->graphEngine->addNode(std::move(clipNode));
    const auto gainId = impl_->graphEngine->addNode(std::move(gainNode));
    impl_->graphEngine->connect(clipId, gainId);
    impl_->graphEngine->setMaster(gainId);
    impl_->graphEngine->prepare(kSampleRate);
    if (!impl_->graphEngine->build()) {
        lastError_ = "Costruzione del grafo fallita: " + impl_->graphEngine->lastErrorMessage();
        impl_->graphEngine.reset();
        return false;
    }

    impl_->callback = std::make_unique<ManualPlayheadCallback>(*impl_->graphEngine);
    impl_->deviceIO = std::make_unique<RtAudioDeviceIO>();

    daw::core::audio_io::StreamConfig config;
    config.numOutputChannels = numChannels;
    config.sampleRate = kSampleRate;
    config.bufferSizeFrames = 512;
    for (const auto& device : impl_->deviceIO->enumerateDevices()) {
        if (device.isDefaultOutput) {
            config.outputDeviceId = device.id;
            break;
        }
    }

    if (!impl_->deviceIO->open(config, *impl_->callback)) {
        lastError_ = "Apertura stream fallita: " + impl_->deviceIO->lastErrorMessage();
        impl_->deviceIO.reset();
        impl_->callback.reset();
        return false;
    }
    return true;
}

void ClipPlaybackController::play() {
    if (impl_->callback) {
        impl_->callback->play();
    }
}

void ClipPlaybackController::stop() {
    if (impl_->callback) {
        impl_->callback->stop();
    }
}

bool ClipPlaybackController::isPlaying() const noexcept {
    return impl_->callback && impl_->callback->isPlaying();
}

bool ClipPlaybackController::isDeviceOpen() const noexcept { return impl_->deviceIO && impl_->deviceIO->isOpen(); }

std::uint64_t ClipPlaybackController::playheadFrames() const noexcept {
    return impl_->callback ? impl_->callback->playheadFrames() : 0;
}

double ClipPlaybackController::sampleRate() const noexcept { return kSampleRate; }

}  // namespace daw::gui::backend
