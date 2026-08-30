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

    // Tracks whether the previous process() call's end position abuts this call's start position
    // (within kContinuityEpsilonBeats). The transport only advances continuously while playing
    // without a seek; a stop, a seek, or a restart from the top breaks that continuity, and any
    // notes left sustaining from before must be cut instead of ringing indefinitely or being
    // silently skipped. Note *scheduling* itself no longer depends on this: it is recomputed from
    // the transport's current beat every block (see process()), rather than resuming from a
    // monotonically-advancing index that could never rewind on seek/stop/replay.
    bool hasProcessedBlock{false};
    double lastBlockEndBeat{0.0};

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
        impl_->hasProcessedBlock = false;
        return;
    }

    const MidiClip& clip = *impl_->clip;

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
        impl_->hasProcessedBlock = false;
        return;
    }

    const double beatsPerSample = (tempoBpm / 60.0) / context.sampleRate;
    const double blockEndBeat = blockStartBeat + static_cast<double>(context.numFrames) * beatsPerSample;

    const double localBlockStartBeat = blockStartBeat - clip.startPositionBeats;
    const double localBlockEndBeat = blockEndBeat - clip.startPositionBeats;

    // A stop, a seek, or a restart from the top makes this block's start beat discontinuous with
    // where the previous block left off. Whatever was mid-sustain from before no longer applies to
    // the new position, so cut it instead of leaving it to ring forever (seek backwards, since the
    // note-off check below only fires once voiceOffBeat is behind us) or silently vanish later.
    constexpr double kContinuityEpsilonBeats = 1e-6;
    const bool discontinuous =
        !impl_->hasProcessedBlock || std::abs(blockStartBeat - impl_->lastBlockEndBeat) > kContinuityEpsilonBeats;
    if (discontinuous) {
        for (std::uint32_t v = 0; v < kMaxVoices; ++v) {
            if (impl_->voiceOffScheduled[v]) {
                impl_->voices[v].noteOff();
                impl_->voiceOffScheduled[v] = false;
            }
        }
    }

    for (std::uint32_t v = 0; v < kMaxVoices; ++v) {
        if (impl_->voiceOffScheduled[v] && impl_->voiceOffBeat[v] < localBlockEndBeat) {
            impl_->voices[v].noteOff();
            impl_->voiceOffScheduled[v] = false;
        }
    }

    std::array<std::uint32_t, kMaxVoices> startOffset{};
    startOffset.fill(0);

    // The next note to trigger and the current loop iteration are derived fresh from the
    // transport's beat position every block (via binary search on clip.notes, which callers keep
    // sorted by startBeat) instead of resuming from state left over by the previous block. That is
    // what lets this stay correct across a seek or a stop/replay: unlike a monotonically-advancing
    // index, this can't get stranded past the notes it already fired when the transport jumps
    // backward, nor stay silent forever waiting for an index that will never come back around.
    const bool looping = clip.loopEnabled && clip.loopRegion.isValid() && clip.loopRegion.length() > 0.0;
    double loopIterationOffsetBeats = 0.0;
    double searchBeat = localBlockStartBeat;
    if (looping && localBlockStartBeat > 0.0) {
        const double loopLengthBeats = clip.loopRegion.length();
        loopIterationOffsetBeats = std::floor(localBlockStartBeat / loopLengthBeats) * loopLengthBeats;
        searchBeat = localBlockStartBeat - loopIterationOffsetBeats;
    }

    auto nextNoteIt = std::lower_bound(clip.notes.begin(), clip.notes.end(), searchBeat,
                                        [](const MidiNoteEvent& note, double beat) { return note.startBeat < beat; });
    std::size_t nextNoteIndex = static_cast<std::size_t>(nextNoteIt - clip.notes.begin());

    while (nextNoteIndex < clip.notes.size()) {
        const MidiNoteEvent& note = clip.notes[nextNoteIndex];
        const double noteBeat = note.startBeat + loopIterationOffsetBeats;
        if (noteBeat >= localBlockEndBeat) {
            break;
        }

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

        ++nextNoteIndex;
        if (nextNoteIndex >= clip.notes.size() && looping) {
            nextNoteIndex = 0;
            loopIterationOffsetBeats += clip.loopRegion.length();
        }
    }

    impl_->hasProcessedBlock = true;
    impl_->lastBlockEndBeat = blockEndBeat;

    for (std::uint32_t v = 0; v < kMaxVoices; ++v) {
        if (impl_->voices[v].isActive()) {
            const std::uint32_t offset = startOffset[v];
            std::span<float> segment(out + offset, context.numFrames - offset);
            impl_->voices[v].render(segment, context.sampleRate);
        }
    }

    const auto ccValue = daw::core::midi::ccValueAtBeat(clip.ccEvents, 7, 0,
                                                          localBlockStartBeat);
    const float ccGain = ccValue.has_value() ? static_cast<float>(*ccValue) / 127.0f : 1.0f;
    if (ccGain != 1.0f) {
        for (std::uint32_t i = 0; i < context.numFrames; ++i) {
            out[i] *= ccGain;
        }
    }

    impl_->freeRunningSamplePosition += context.numFrames;
}

}
