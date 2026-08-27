#pragma once

#include "application/graph_engine.hpp"
#include "application/mixer.hpp"
#include "core/project/track.hpp"
#include "core/routing/mixer_types.hpp"
#include "core/tempo/tempo_map.hpp"
#include "dsp/timestretch/i_time_stretch_algorithm.hpp"

namespace daw::application {

// Creates a Mixer channel for `track` (named after it, routed into
// `destination`) and wires one ClipPlayerNode per clip (TrackKind::Audio,
// channel sized to track.numChannels) or one MidiClipPlayerNode per clip
// (TrackKind::Midi, channel forced mono — see the .cpp) into that channel's
// input — no new graph node type needed to make this work for either kind.
// `dsp::clip::prepareClipBuffer()` (Fase 9)
// already produces a buffer with silence outside the clip's own
// [startPositionSeconds, startPositionSeconds + duration) range whenever
// loop is false, and ClipPlayerNode (core/graph/nodes/clip_player_node.hpp)
// already outputs silence before its own start and (for a non-looping
// clip) past its own end; GraphEngine already sums every producer wired
// into the same consumer before calling it (Fase 3, decision 3 — the same
// mechanism a Mixer bus already relies on for its own channels). Put
// together, N clips on one track already play correctly, including
// silence in the gaps between them, through nothing more than N
// ClipPlayerNodes fanned into one Mixer channel — a track needed no DSP
// mechanism of its own, only this composition.
//
// Every clip is rendered through the same `stretchAlgorithm`/`tempoMap`
// (dsp::clip::prepareClipBuffer, Fase 9); `tempoMap` may be null exactly
// when prepareClipBuffer allows it (falls back to the clip's own unwarped
// source — see clip_renderer.hpp).
//
// A track with no clips yet still builds a valid, silent channel (a
// placeholder ClipPlayerNode with an empty buffer) — a GraphEngine channel
// input always expects at least one producer, and an empty track is an
// ordinary reachable state, not an error.
//
// Every clip's rendered buffer must end up with exactly `track.numChannels`
// channels (e.g. don't mix a mono source clip into a `numChannels == 2`
// track) — no format conversion happens here. A mismatch is not caught by
// this function: GraphEngine::build() rejects it cleanly afterwards (a
// connected producer/consumer pair disagreeing on channel count is already
// a documented build() failure, see graph_engine.hpp), never a crash or
// silent corruption, but also not a helpful *specific* error pointing at
// this clip — an accepted, documented gap for this first cut, not a
// silent one.
//
// Setup-thread-only, same contract as GraphEngine::addNode/connect and
// Mixer's own addChannel/addBus/addSend: call before GraphEngine::build().
[[nodiscard]] daw::core::routing::MixerChannelId buildTrack(const daw::core::project::Track& track,
                                                              daw::core::routing::MixerBusId destination,
                                                              GraphEngine& graph, Mixer& mixer,
                                                              daw::dsp::timestretch::ITimeStretchAlgorithm& stretchAlgorithm,
                                                              const daw::core::tempo::TempoMap* tempoMap);

}  // namespace daw::application
