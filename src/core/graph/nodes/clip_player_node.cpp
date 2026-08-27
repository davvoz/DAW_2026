#include "core/graph/nodes/clip_player_node.hpp"

#include <algorithm>
#include <cmath>

namespace daw::core::graph::nodes {

using daw::core::clip::AudioSampleBuffer;

ClipPlayerNode::ClipPlayerNode(std::shared_ptr<const AudioSampleBuffer> buffer, double clipStartPositionSeconds,
                                bool loop)
    : buffer_(std::move(buffer)),
      clipStartPositionSeconds_(clipStartPositionSeconds),
      loop_(loop),
      numChannels_(buffer_ ? static_cast<std::uint32_t>(buffer_->numChannels()) : 0) {}

void ClipPlayerNode::process(const AudioBlockContext& context) noexcept {
    const std::size_t totalFrames = buffer_ ? buffer_->numFrames() : 0;
    if (totalFrames == 0) {
        for (float* out : context.outputs) {
            std::fill(out, out + context.numFrames, 0.0f);
        }
        return;
    }

    // Index of frame 0 of this block within the buffer. Assumes
    // buffer_->sampleRate == context.sampleRate (decisione 6, Fase 9: no
    // resampling in this phase), so each subsequent output frame advances
    // the source index by exactly 1 — never a fractional ratio, which
    // would silently turn this into an undeclared nearest-neighbor
    // resampler.
    const double baseIndexExact =
        (context.transport.positionSeconds - clipStartPositionSeconds_) * buffer_->sampleRate;

    for (std::uint32_t frame = 0; frame < context.numFrames; ++frame) {
        const double frameIndexExact = baseIndexExact + static_cast<double>(frame);

        bool silent = frameIndexExact < 0.0;
        std::size_t sourceIndex = 0;
        if (!silent) {
            // Round to the nearest sample rather than truncating: a
            // truncating cast lands one sample short whenever
            // floating-point error pushes an exact integer position a
            // hair below it — measured as ~7% of samples reading the
            // wrong index in a typical block, audible as broadband jitter
            // noise. See ARCHITECTURE.md Fase 9 Design Review, difetto C3.
            const auto rawIndex = static_cast<std::size_t>(std::llround(frameIndexExact));
            if (loop_) {
                sourceIndex = rawIndex % totalFrames;
            } else if (rawIndex < totalFrames) {
                sourceIndex = rawIndex;
            } else {
                silent = true;
            }
        }

        for (std::uint32_t c = 0; c < numChannels_; ++c) {
            context.outputs[c][frame] = silent ? 0.0f : buffer_->channels[c][sourceIndex];
        }
    }
}

}  // namespace daw::core::graph::nodes
