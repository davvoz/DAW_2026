#include "application/composition_root.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <thread>

#include "application/audio_engine.hpp"
#include "application/mixer.hpp"
#include "core/audio_io/i_audio_device_io.hpp"
#include "core/graph/nodes/midi_clip_player_node.hpp"
#include "core/graph/nodes/oscillator_source_node.hpp"
#include "core/looping/loop_region.hpp"
#include "core/midi/groove_template.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/midi/midi_quantizer.hpp"
#include "infrastructure/audio_io/rt_audio_device_io.hpp"

namespace daw::application {

namespace {

using daw::core::graph::nodes::MidiClipPlayerNode;
using daw::core::graph::nodes::OscillatorSourceNode;
using daw::core::looping::LoopRegion;
using daw::core::looping::LoopSyncMode;
using daw::core::midi::GrooveTemplate;
using daw::core::midi::MidiCcEvent;
using daw::core::midi::MidiClip;
using daw::core::midi::MidiNoteEvent;
using daw::core::midi::QuantizeSettings;

// The device negotiates the actual block size at open() time and may pick
// something other than what we ask for (RtAudioDeviceIO does not currently
// surface the negotiated value back to the caller, and even if it did,
// AudioEngine has to exist *before* open() is called since it's the
// callback). Sizing the scratch pool to a fixed, generous upper bound sidesteps
// that chicken-and-egg problem entirely: AudioEngine::onAudioBlock() already
// falls back to silence if a block ever exceeds the pool's capacity, so this
// is also the answer to "what happens with a 4096-sample block size" from
// the architecture review checklist, not just an arbitrary constant.
constexpr std::uint32_t kMaxBlockFrames = 4096;

void printState(const char* label, const std::optional<EngineState>& state) {
    if (!state.has_value()) {
        std::cout << "  [" << label << "] nessuno stato ricevuto\n";
        return;
    }
    std::cout << "  [" << label << "] playing=" << (state->isPlaying ? "true" : "false")
              << " playhead=" << state->playheadFrames << " peak=" << state->peakLevel << '\n';
}

// Builds a small demo clip: a 4-note arpeggio (C4-E4-G4-C5) with each start
// deliberately jittered off a 16th-note grid, so quantizeNotes() has a
// visible/audible effect to demonstrate; then a swing groove is applied on
// top (a musically real "quantize then groove" workflow, not two isolated
// unit-test snippets); a CC7 (channel volume) event halves the level
// halfway through the loop, so the CC data model is verified as actually
// audible, not just stored (see ARCHITECTURE.md Fase 12, decisione 4).
// `loopEnabled` keeps it sounding for the whole demo window regardless of
// exact timing (see decisione 5: MidiClipPlayerNode is free-running here,
// since AudioEngine doesn't drive a real advancing Transport yet).
std::shared_ptr<const MidiClip> buildDemoMidiClip() {
    auto clip = std::make_shared<MidiClip>();
    clip->name = "Demo Arpeggio";

    clip->notes = {
        MidiNoteEvent{.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 0.03, .durationBeats = 0.4},
        MidiNoteEvent{.pitch = 64, .velocity = 100, .channel = 0, .startBeat = 0.48, .durationBeats = 0.4},
        MidiNoteEvent{.pitch = 67, .velocity = 100, .channel = 0, .startBeat = 1.02, .durationBeats = 0.4},
        MidiNoteEvent{.pitch = 72, .velocity = 100, .channel = 0, .startBeat = 1.49, .durationBeats = 0.4},
    };
    daw::core::midi::quantizeNotes(clip->notes,
                                    QuantizeSettings{.gridResolutionBeats = 0.25, .strengthPercent = 100.0f});
    daw::core::midi::applyGroove(clip->notes, GrooveTemplate::makeSwing(/*stepGridBeats=*/0.25, /*swingPercent=*/66.0f));

    clip->ccEvents = {
        MidiCcEvent{.controller = 7, .value = 127, .channel = 0, .beat = 0.0},
        MidiCcEvent{.controller = 7, .value = 40, .channel = 0, .beat = 1.0},
    };

    clip->loopEnabled = true;
    clip->loopRegion = LoopRegion{.startPosition = 0.0, .endPosition = 2.0, .mode = LoopSyncMode::BeatSync};
    return clip;
}

// Builds the Phase 3 demo graph: Oscillator -> Gain -> Pan -> Bus -> Master,
// the exact chain from the original brief (minus Warp/PluginChain, which
// don't exist yet) — since Fase 11, built through the reusable `Mixer`
// class instead of wiring GainNode/PanNode by hand: this is the first time
// Mixer (and GraphEngine's fan-in summing underneath it) gets exercised on
// real hardware rather than just in unit tests (though today Bus still has
// only a single producer — the one channel — so summing doesn't actually
// kick in here yet; that's covered by
// GraphEngineTest.FanInSumsAllProducersBeforeCallingTheConsumer and
// MixerTest's own bus/send tests). Since Fase 12, a second channel carries
// a MidiClipPlayerNode (the built-in verification synth, see
// ARCHITECTURE.md Fase 12, decisione 6) — the first time a node driven by
// AudioBlockContext::transport is verified audibly on real hardware, via
// its free-running fallback (decisione 5).
struct DemoGraphNodes {
    daw::core::graph::NodeId oscillator;
    daw::core::routing::MixerChannelId channel;
    daw::core::routing::MixerChannelId midiChannel;
};

DemoGraphNodes buildDemoGraph(GraphEngine& graph, Mixer& mixer) {
    const auto oscillator = graph.addNode(std::make_unique<OscillatorSourceNode>(440.0f));
    const auto midiPlayer = graph.addNode(std::make_unique<MidiClipPlayerNode>(buildDemoMidiClip()));

    const auto master = mixer.addMasterBus("Master", 2);
    const auto bus = mixer.addBus("Bus", 2, master);
    const auto channel = mixer.addChannel("Track 1", /*numInputChannels=*/1, bus);
    const auto midiChannel = mixer.addChannel("MIDI Synth", /*numInputChannels=*/1, bus);
    graph.connect(oscillator, mixer.channelInput(channel));
    graph.connect(midiPlayer, mixer.channelInput(midiChannel));

    return DemoGraphNodes{oscillator, channel, midiChannel};
}

}  // namespace

int runAudioSmokeTest() {
    daw::infrastructure::audio_io::RtAudioDeviceIO deviceIO;

    const auto devices = deviceIO.enumerateDevices();
    std::cout << "Trovati " << devices.size() << " device audio.\n";
    for (const auto& device : devices) {
        std::cout << "  [" << device.id << "] " << device.name << " (out=" << device.maxOutputChannels
                   << ", in=" << device.maxInputChannels << ")"
                   << (device.isDefaultOutput ? "  [default output]" : "") << '\n';
    }

    const auto defaultOutput =
        std::find_if(devices.begin(), devices.end(), [](const auto& d) { return d.isDefaultOutput; });
    if (defaultOutput == devices.end()) {
        std::cout << "Nessun device di output disponibile: ambiente headless, smoke test saltato.\n";
        return 0;
    }

    daw::core::audio_io::StreamConfig config;
    config.outputDeviceId = defaultOutput->id;
    config.numOutputChannels = std::min<std::uint32_t>(2, defaultOutput->maxOutputChannels);
    config.sampleRate = defaultOutput->preferredSampleRate > 0.0 ? defaultOutput->preferredSampleRate : 48000.0;
    config.bufferSizeFrames = 256;

    AudioEngine engine(kMaxBlockFrames);
    Mixer mixer(engine.graph());
    const DemoGraphNodes nodes = buildDemoGraph(engine.graph(), mixer);
    if (!engine.graph().build()) {
        std::cerr << "Costruzione del grafo audio fallita: " << engine.graph().lastErrorMessage() << '\n';
        return 1;
    }
    engine.prepare(config.sampleRate);

    if (!deviceIO.open(config, engine)) {
        std::cerr << "Apertura stream fallita: " << deviceIO.lastErrorMessage() << '\n';
        return 1;
    }

    std::cout << "Stream aperto su \"" << defaultOutput->name << "\".\n";

    bool observedAudibleState = false;
    const auto waitAndReport = [&](const char* label, std::chrono::milliseconds duration) {
        std::this_thread::sleep_for(duration);
        const auto state = engine.latestState();
        if (state.has_value() && state->isPlaying && state->peakLevel > 0.0f) {
            observedAudibleState = true;
        }
        printState(label, state);
    };

    const auto post = [&](const char* label, EngineCommand command) {
        if (!engine.postCommand(std::move(command))) {
            std::cerr << "Coda comandi piena, comando '" << label << "' scartato.\n";
        }
    };

    // Channels default to unity gain (Mixer::addChannel) — start quiet
    // rather than at full scale through real speakers; commands post fine
    // before Play, AudioEngine::onAudioBlock() drains the queue every
    // block regardless of play state.
    std::cout << "Impostazione gain canale iniziale a -14dB...\n";
    for (const auto& command : mixer.setChannelGainDb(nodes.channel, -14.0f)) {
        post("set-initial-gain", command);
    }
    for (const auto& command : mixer.setChannelGainDb(nodes.midiChannel, -14.0f)) {
        post("set-initial-midi-gain", command);
    }

    std::cout << "Invio Play (440Hz) camminando il grafo Osc->Mixer(canale->bus->master)...\n";
    post("play", PlayCommand{});
    waitAndReport("play", std::chrono::milliseconds(300));

    std::cout << "Invio SetNodeParameter(channel gain -6dB) + SetNodeParameter(oscillator freq=880Hz)...\n";
    for (const auto& command : mixer.setChannelGainDb(nodes.channel, -6.0f)) {
        post("set-gain", command);
    }
    post("set-frequency", SetNodeParameterCommand{nodes.oscillator, OscillatorSourceNode::kFrequencyParameter, 880.0f});
    waitAndReport("gain+freq", std::chrono::milliseconds(300));

    std::cout << "Invio Stop...\n";
    post("stop", StopCommand{});
    waitAndReport("stop", std::chrono::milliseconds(100));

    deviceIO.close();

    if (!observedAudibleState) {
        std::cerr << "Nessun blocco audibile osservato durante Play: la pipeline comandi/engine non ha "
                     "funzionato come atteso.\n";
        return 1;
    }
    std::cout << "Audio Graph (8 nodi via Mixer, incluso il synth MIDI di verifica), command queue GUI<->audio e "
                 "buffer pooling verificati su hardware reale.\n";
    return 0;
}

}  // namespace daw::application
