#include "core/graph/nodes/instrument_clip_player_node.hpp"

#include <algorithm>
#include <cmath>

namespace daw::core::graph::nodes {

using daw::core::midi::MidiClip;
using daw::core::midi::MidiNoteEvent;
using daw::core::plugin_host::IPluginInstance;

InstrumentClipPlayerNode::InstrumentClipPlayerNode(std::shared_ptr<const MidiClip> clip,
                                                     std::unique_ptr<IPluginInstance> instrument,
                                                     std::uint32_t maxBlockFrames, double fallbackTempoBpm)
    : clip_(std::move(clip)),
      instrument_(std::move(instrument)),
      fallbackTempoBpm_(fallbackTempoBpm),
      instrumentOutputChannels_(instrument_ ? std::max<std::uint32_t>(1, instrument_->numOutputChannels()) : 1) {
    scratchBuffer_.assign(static_cast<std::size_t>(instrumentOutputChannels_) * maxBlockFrames, 0.0f);
    scratchChannelPointers_.resize(instrumentOutputChannels_);
    for (std::uint32_t c = 0; c < instrumentOutputChannels_; ++c) {
        scratchChannelPointers_[c] = scratchBuffer_.data() + static_cast<std::size_t>(c) * maxBlockFrames;
    }
}

InstrumentClipPlayerNode::~InstrumentClipPlayerNode() = default;

void InstrumentClipPlayerNode::setParameterRealtime(NodeParameterId id, float value) noexcept {
    if (instrument_) {
        instrument_->setParameterRealtime(id, value);
    }
}

void InstrumentClipPlayerNode::allNotesOff(std::int32_t sampleOffset) noexcept {
    for (TrackedNote& tracked : trackedNotes_) {
        if (tracked.active) {
            instrument_->pushNoteOff(tracked.pitch, 0.0f, sampleOffset);
            tracked.active = false;
        }
    }
}

void InstrumentClipPlayerNode::process(const AudioBlockContext& context) noexcept {
    float* out = context.outputs[0];
    std::fill(out, out + context.numFrames, 0.0f);

    if (!clip_ || !instrument_ || context.numFrames == 0 || context.sampleRate <= 0.0) {
        freeRunningSamplePosition_ += context.numFrames;
        hasProcessedBlock_ = false;
        return;
    }

    const MidiClip& clip = *clip_;

    double tempoBpm;
    double blockStartBeat;
    if (context.transport.musicalPositionValid && context.transport.tempoValid) {
        tempoBpm = context.transport.tempoBpm;
        blockStartBeat = context.transport.positionQuarterNotes;
    } else {
        tempoBpm = fallbackTempoBpm_;
        blockStartBeat = (static_cast<double>(freeRunningSamplePosition_) / context.sampleRate) * (tempoBpm / 60.0);
    }
    if (tempoBpm <= 0.0) {
        freeRunningSamplePosition_ += context.numFrames;
        hasProcessedBlock_ = false;
        return;
    }

    const double beatsPerSample = (tempoBpm / 60.0) / context.sampleRate;
    const double blockEndBeat = blockStartBeat + static_cast<double>(context.numFrames) * beatsPerSample;

    const double localBlockStartBeat = blockStartBeat - clip.startPositionBeats;
    const double localBlockEndBeat = blockEndBeat - clip.startPositionBeats;

    // Mirrors MidiClipPlayerNode's discontinuity handling: a seek/stop/restart cuts whatever was
    // sustaining instead of leaving it to ring or vanish silently. See
    // core/graph/nodes/midi_clip_player_node.cpp for the identical reasoning.
    constexpr double kContinuityEpsilonBeats = 1e-6;
    const bool discontinuous =
        !hasProcessedBlock_ || std::abs(blockStartBeat - lastBlockEndBeat_) > kContinuityEpsilonBeats;
    if (discontinuous) {
        allNotesOff(0);
    }

    for (TrackedNote& tracked : trackedNotes_) {
        if (tracked.active && tracked.offBeat < localBlockEndBeat) {
            instrument_->pushNoteOff(tracked.pitch, 0.0f, 0);
            tracked.active = false;
        }
    }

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

        std::int32_t sampleOffset = 0;
        const double sampleOffsetExact = (noteBeat - localBlockStartBeat) / beatsPerSample;
        if (sampleOffsetExact > 0.0) {
            const double clamped = std::min(sampleOffsetExact, static_cast<double>(context.numFrames - 1));
            sampleOffset = static_cast<std::int32_t>(std::llround(clamped));
        }

        TrackedNote* slot = nullptr;
        for (TrackedNote& tracked : trackedNotes_) {
            if (!tracked.active) {
                slot = &tracked;
                break;
            }
        }

        const float velocityGain = static_cast<float>(note.velocity) / 127.0f;
        instrument_->pushNoteOn(note.pitch, velocityGain, sampleOffset);
        if (slot != nullptr) {
            slot->active = true;
            slot->pitch = note.pitch;
            slot->offBeat = noteBeat + note.durationBeats;
        }
        // If every tracking slot is full, the note-on is still sent to the instrument (it will
        // sound), but this node loses track of when to release it -- an accepted simplification
        // for kMaxTrackedNotes=32 simultaneous notes; the instrument's own voice limit is
        // typically lower anyway.

        ++nextNoteIndex;
        if (nextNoteIndex >= clip.notes.size() && looping) {
            nextNoteIndex = 0;
            loopIterationOffsetBeats += clip.loopRegion.length();
        }
    }

    hasProcessedBlock_ = true;
    lastBlockEndBeat_ = blockEndBeat;

    AudioBlockContext instrumentContext;
    instrumentContext.inputs = std::span<const float* const>();
    instrumentContext.outputs =
        std::span<float* const>(scratchChannelPointers_.data(), scratchChannelPointers_.size());
    instrumentContext.numFrames = context.numFrames;
    instrumentContext.sampleRate = context.sampleRate;
    instrumentContext.transport = context.transport;
    instrument_->process(instrumentContext);

    const float mixScale = 1.0f / static_cast<float>(instrumentOutputChannels_);
    for (std::uint32_t c = 0; c < instrumentOutputChannels_; ++c) {
        const float* channel = scratchChannelPointers_[c];
        for (std::uint32_t i = 0; i < context.numFrames; ++i) {
            out[i] += channel[i] * mixScale;
        }
    }

    freeRunningSamplePosition_ += context.numFrames;
}

}
