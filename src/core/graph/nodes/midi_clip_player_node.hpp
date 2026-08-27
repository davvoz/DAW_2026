#pragma once

#include <memory>

#include "core/graph/i_audio_graph_node.hpp"
#include "core/midi/midi_clip.hpp"

namespace daw::core::graph::nodes {

// Source node (no inputs) that plays a MidiClip through a small built-in
// polyphonic synth (dsp/midi/SimpleSynthVoice) — a verification instrument
// for this phase, not a definitive instrument engine (see ARCHITECTURE.md
// Fase 12, decisione 6). No VST3 instrument hosting exists yet (Fase 10
// only hosts audio-in/audio-out effects), so this is the only way to make a
// MidiClip audible today.
//
// Synced to `AudioBlockContext::transport` when it carries a valid musical
// position, otherwise free-running on an internal sample counter seeded by
// `fallbackTempoBpm` — see ARCHITECTURE.md Fase 12, decisione 5, for why:
// AudioEngine currently always passes a default TransportSnapshot (not yet
// wired to a real Transport), so a node that trusted it unconditionally
// would be silent forever in the real-hardware demo, the same latent gap
// ClipPlayerNode already has today.
//
// Assumes `clip->notes` is sorted by startBeat and playback only ever moves
// forward (no seek support this phase — the free-running fallback path
// guarantees this monotonicity; the transport-synced path inherits the same
// limitation ClipPlayerNode already has).
class MidiClipPlayerNode final : public IAudioGraphNode {
public:
    static constexpr std::uint32_t kMaxVoices = 16;

    explicit MidiClipPlayerNode(std::shared_ptr<const daw::core::midi::MidiClip> clip, double fallbackTempoBpm = 120.0);
    ~MidiClipPlayerNode() override;

    MidiClipPlayerNode(const MidiClipPlayerNode&) = delete;
    MidiClipPlayerNode& operator=(const MidiClipPlayerNode&) = delete;

    void process(const AudioBlockContext& context) noexcept override;
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 0; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return 1; }
    void setParameterRealtime(NodeParameterId, float) noexcept override {}

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace daw::core::graph::nodes
