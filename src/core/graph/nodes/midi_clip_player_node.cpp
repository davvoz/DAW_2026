#include "core/graph/nodes/midi_clip_player_node.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/midi/midi_pitch.hpp"
#include "dsp/midi/simple_synth_voice.hpp"

namespace daw::core::graph::nodes {

using daw::core::midi::MidiClip;
using daw::core::midi::MidiNoteEvent;
using daw::dsp::midi::SimpleSynthVoice;

struct MidiClipPlayerNode::Impl {
    std::shared_ptr<const MidiClip> clip;
    double fallbackTempoBpm;

    std::int64_t freeRunningSamplePosition{0};
    std::size_t nextNoteIndex{0};
    double loopIterationOffsetBeats{0.0};

    std::array<SimpleSynthVoice, kMaxVoices> voices{};
    std::array<double, kMaxVoices> voiceOffBeat{};
    std::array<bool, kMaxVoices> voiceOffScheduled{};
    std::size_t stealCursor{0};
};

MidiClipPlayerNode::MidiClipPlayerNode(std::shared_ptr<const MidiClip> clip, double fallbackTempoBpm)
    : impl_(std::make_unique<Impl>()) {
    impl_->clip = std::move(clip);
    impl_->fallbackTempoBpm = fallbackTempoBpm;
    impl_->voiceOffScheduled.fill(false);
}

MidiClipPlayerNode::~MidiClipPlayerNode() = default;

void MidiClipPlayerNode::process(const AudioBlockContext& context) noexcept {
    float* out = context.outputs[0];
    std::fill(out, out + context.numFrames, 0.0f);

    if (!impl_->clip || context.numFrames == 0 || context.sampleRate <= 0.0) {
        impl_->freeRunningSamplePosition += context.numFrames;
        return;
    }

    const MidiClip& clip = *impl_->clip;

    // Transport-synced when the caller supplies a valid musical position
    // (the correct path once a real Transport is wired in); otherwise
    // free-running on our own sample counter so this node is still audible
    // today, when AudioEngine always passes a default TransportSnapshot —
    // see ARCHITECTURE.md Fase 12, decisione 5.
    double tempoBpm;
    double blockStartBeat;
    if (context.transport.musicalPositionValid && context.transport.tempoValid) {
        tempoBpm = context.transport.tempoBpm;
        blockStartBeat = context.transport.positionQuarterNotes;
    } else {
        tempoBpm = impl_->fallbackTempoBpm;
        blockStartBeat =
            (static_cast<double>(impl_->freeRunningSamplePosition) / context.sampleRate) * (tempoBpm / 60.0);
    }
    if (tempoBpm <= 0.0) {
        impl_->freeRunningSamplePosition += context.numFrames;
        return;
    }

    const double beatsPerSample = (tempoBpm / 60.0) / context.sampleRate;
    const double blockEndBeat = blockStartBeat + static_cast<double>(context.numFrames) * beatsPerSample;

    // Clip-local coordinates, so clip.notes[i].startBeat compares directly.
    const double localBlockStartBeat = blockStartBeat - clip.startPositionBeats;
    const double localBlockEndBeat = blockEndBeat - clip.startPositionBeats;

    // 1. Release voices whose scheduled off-beat has arrived this block
    // (block granularity — the release ramp is gradual, so this is far
    // less audible than sample-accurate onset would be; see decisione 5).
    for (std::uint32_t v = 0; v < kMaxVoices; ++v) {
        if (impl_->voiceOffScheduled[v] && impl_->voiceOffBeat[v] < localBlockEndBeat) {
            impl_->voices[v].noteOff();
            impl_->voiceOffScheduled[v] = false;
        }
    }

    // 2. Trigger new notes, sample-accurate onset within the block.
    std::array<std::uint32_t, kMaxVoices> startOffset{};
    startOffset.fill(0);

    while (impl_->nextNoteIndex < clip.notes.size()) {
        const MidiNoteEvent& note = clip.notes[impl_->nextNoteIndex];
        const double noteBeat = note.startBeat + impl_->loopIterationOffsetBeats;
        if (noteBeat >= localBlockEndBeat) {
            break;
        }
        // clip.lengthBeats, when set, is a hard trigger cutoff: notes are
        // sorted by startBeat, so once one falls at/after it every
        // remaining note does too (this is a break, not a skip-and-
        // continue). Already-triggered notes still ring out to their own
        // note.durationBeats — same block-granularity, no-hard-cut
        // convention this node already applies at a loop boundary (see
        // decisione 5/6, class comment).
        if (clip.lengthBeats.has_value() && noteBeat >= *clip.lengthBeats) {
            break;
        }

        std::uint32_t slot = kMaxVoices;
        for (std::uint32_t v = 0; v < kMaxVoices; ++v) {
            if (!impl_->voices[v].isActive()) {
                slot = v;
                break;
            }
        }
        if (slot == kMaxVoices) {
            // No free voice: steal deterministically (round-robin), no
            // perceptual heuristic — acceptable for a verification synth
            // with generous polyphony (decisione 5).
            slot = static_cast<std::uint32_t>(impl_->stealCursor % kMaxVoices);
            ++impl_->stealCursor;
        }

        std::uint32_t sampleOffset = 0;
        const double sampleOffsetExact = (noteBeat - localBlockStartBeat) / beatsPerSample;
        if (sampleOffsetExact > 0.0) {
            const double clamped = std::min(sampleOffsetExact, static_cast<double>(context.numFrames - 1));
            sampleOffset = static_cast<std::uint32_t>(std::llround(clamped));
        }

        const float velocityGain = static_cast<float>(note.velocity) / 127.0f;
        impl_->voices[slot].noteOn(daw::core::midi::midiNoteToFrequencyHz(note.pitch), velocityGain);
        startOffset[slot] = sampleOffset;
        impl_->voiceOffBeat[slot] = noteBeat + note.durationBeats;
        impl_->voiceOffScheduled[slot] = true;

        ++impl_->nextNoteIndex;
        if (impl_->nextNoteIndex >= clip.notes.size() && clip.loopEnabled && clip.loopRegion.isValid()) {
            impl_->nextNoteIndex = 0;
            impl_->loopIterationOffsetBeats += clip.loopRegion.length();
        }
    }

    // 3. Render every active voice from its (possibly mid-block) start offset.
    for (std::uint32_t v = 0; v < kMaxVoices; ++v) {
        if (impl_->voices[v].isActive()) {
            const std::uint32_t offset = startOffset[v];
            std::span<float> segment(out + offset, context.numFrames - offset);
            impl_->voices[v].render(segment, context.sampleRate);
        }
    }

    // 4. CC7 (channel volume) as a block-granularity gain — no sample-
    // accurate automation this phase (decisione 4, Fase 13's job).
    const auto ccValue = daw::core::midi::ccValueAtBeat(clip.ccEvents, /*controller=*/7, /*channel=*/0,
                                                          localBlockStartBeat);
    const float ccGain = ccValue.has_value() ? static_cast<float>(*ccValue) / 127.0f : 1.0f;
    if (ccGain != 1.0f) {
        for (std::uint32_t i = 0; i < context.numFrames; ++i) {
            out[i] *= ccGain;
        }
    }

    impl_->freeRunningSamplePosition += context.numFrames;
}

}  // namespace daw::core::graph::nodes
