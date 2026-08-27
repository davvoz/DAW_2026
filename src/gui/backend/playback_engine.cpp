#include "gui/backend/playback_engine.hpp"

#include <algorithm>

#include "application/audio_engine.hpp"
#include "application/mixer.hpp"
#include "application/project_builder.hpp"
#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"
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
using daw::core::project::Project;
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

struct PlaybackEngine::Impl {
    std::unique_ptr<AudioEngine> engine;
    std::unique_ptr<Mixer> mixer;
    std::unique_ptr<RtAudioDeviceIO> deviceIO;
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
    // built by application::buildProject defaults to numChannels==2, and
    // this engine's own device is always opened stereo (see openDevice()
    // below) — a per-track channel count that disagrees is a documented,
    // cleanly-rejected GraphEngine::build() failure (see track_builder.hpp),
    // not something this engine tries to reconcile.
    constexpr std::uint32_t kMasterChannels = 2;
    const auto master = impl_->mixer->addMasterBus("Master", kMasterChannels);

    // See ARCHITECTURE.md 20nonies/20septies: every clip is resampled
    // before buildProject(), applied to every track in the project.
    Project resampledProject = project;
    for (auto& track : resampledProject.tracks) {
        for (auto& clip : track.clips) {
            if (clip.source && clip.source->sampleRate != kSampleRate) {
                clip.source = daw::dsp::resampling::resampleToSampleRate(clip.source, kSampleRate);
            }
        }
        // MidiClipPlayerNode requires notes sorted by startBeat (its
        // scheduling cursor assumes this); the Arrangement view's embedded
        // Piano Roll intentionally does NOT keep clip.notes sorted during
        // interactive editing (sorting mid-drag would silently reassign
        // which note an in-progress drag is attached to, since the view
        // addresses notes by vector index for the duration of a drag — see
        // ARCHITECTURE.md Fase 14). Sorting happens once, here, at the
        // load-time snapshot boundary instead.
        for (auto& midiClip : track.midiClips) {
            std::stable_sort(midiClip.notes.begin(), midiClip.notes.end(),
                              [](const auto& a, const auto& b) { return a.startBeat < b.startBeat; });
        }
    }

    SignalsmithTimeStretch stretch;
    daw::application::buildProject(resampledProject, master, impl_->engine->graph(), *impl_->mixer, stretch,
                                    &tempoMap);

    if (!impl_->engine->graph().build()) {
        lastError_ = "Costruzione del grafo fallita: " + impl_->engine->graph().lastErrorMessage();
        teardown();
        return false;
    }
    return openDevice(kMasterChannels);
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
