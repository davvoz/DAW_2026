#pragma once

#include <memory>

#include "core/clip/audio_sample_buffer.hpp"

namespace daw::dsp::resampling {

// Converts `input` to `targetSampleRate` via linear interpolation between
// adjacent source samples: a sample-rate *conversion*, not a time-stretch —
// real-world duration and pitch are preserved (1 second of audio at the
// input rate is still ~1 second at the output rate), unlike simply
// reinterpreting the same samples at a different rate.
//
// Closes the gap documented since Fase 9 ("Nessun resampling: si assume
// sample rate nativo della clip == sample rate del motore" — decisione 16,
// ARCHITECTURE.md): `ClipPlayerNode` (core/graph/nodes/clip_player_node.hpp)
// still assumes `buffer->sampleRate == context.sampleRate`; this function is
// how a caller (see dsp::clip::prepareClipBuffer's caller,
// gui/backend/clip_playback_controller.cpp) makes that assumption true
// before rendering, regardless of what rate a loaded source file happens to
// be natively.
//
// Not band-limited (no anti-aliasing filter): linear interpolation is
// adequate for correcting a source file's native rate to the engine's own
// configured rate — a one-time offline conversion, not a mastering-grade
// SRC path. A documented, accepted limitation (see ARCHITECTURE.md), not a
// hidden one; a higher-order/windowed-sinc method is a straightforward
// drop-in replacement behind this same signature if audible aliasing is
// ever reported on real material.
//
// A no-op (returns `input` unchanged, no allocation) when `input` is null,
// has an invalid rate, or already matches `targetSampleRate`.
[[nodiscard]] std::shared_ptr<const daw::core::clip::AudioSampleBuffer> resampleToSampleRate(
    std::shared_ptr<const daw::core::clip::AudioSampleBuffer> input, double targetSampleRate);

}  // namespace daw::dsp::resampling
