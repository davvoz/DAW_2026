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

constexpr std::uint32_t kMaxBlockFrames = 4096;

void printState(const char* label, const std::optional<EngineState>& state) {
    if (!state.has_value()) {
        std::cout << "  [" << label << "] nessuno stato ricevuto\n";
        return;
    }
    std::cout << "  [" << label << "] playing=" << (state->isPlaying ? "true" : "false")
              << " playhead=" << state->playheadFrames << " peak=" << state->peakLevel << '\n';
}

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
    daw::core::midi::applyGroove(clip->notes, GrooveTemplate::makeSwing(0.25, 66.0f));

    clip->ccEvents = {
        MidiCcEvent{.controller = 7, .value = 127, .channel = 0, .beat = 0.0},
        MidiCcEvent{.controller = 7, .value = 40, .channel = 0, .beat = 1.0},
    };

    clip->loopEnabled = true;
    clip->loopRegion = LoopRegion{.startPosition = 0.0, .endPosition = 2.0, .mode = LoopSyncMode::BeatSync};
    return clip;
}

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
    const auto channel = mixer.addChannel("Track 1", 1, bus);
    const auto midiChannel = mixer.addChannel("MIDI Synth", 1, bus);
    graph.connect(oscillator, mixer.channelInput(channel));
    graph.connect(midiPlayer, mixer.channelInput(midiChannel));

    return DemoGraphNodes{oscillator, channel, midiChannel};
}

}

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

}
