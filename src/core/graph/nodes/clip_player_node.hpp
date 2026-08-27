#pragma once

#include <memory>

#include "core/clip/audio_sample_buffer.hpp"
#include "core/graph/i_audio_graph_node.hpp"

namespace daw::core::graph::nodes {

// Source node (no inputs) that plays a pre-rendered clip buffer (see
// dsp/clip/clip_renderer.hpp), reading it purely by
// AudioBlockContext::transport.positionSeconds. No warping, no
// ITimeStretchAlgorithm, no WarpMarkerTrack/TempoMap access here — all of
// that already happened offline when the buffer was prepared (Fase 9,
// decisione 1/2): this node's whole job is "index into an array", which is
// why it can be realtime-safe despite playing a warped clip.
//
// Channel count is fixed at construction from the buffer's own channel
// count. Assumes buffer->sampleRate == the engine's sampleRate (no
// resampling in this phase — decisione 6).
class ClipPlayerNode final : public IAudioGraphNode {
public:
    // `loop`: if true, reads `buffer` indefinitely by wrapping the read
    // index modulo buffer->numFrames() once playback reaches
    // clipStartPositionSeconds (the loop content, including its crossfaded
    // seam, is already fully baked into `buffer` — see clip_renderer.cpp).
    // If false, plays `buffer` once and outputs silence past its end.
    ClipPlayerNode(std::shared_ptr<const daw::core::clip::AudioSampleBuffer> buffer, double clipStartPositionSeconds,
                    bool loop);

    void process(const AudioBlockContext& context) noexcept override;
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 0; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return numChannels_; }
    void setParameterRealtime(NodeParameterId, float) noexcept override {}

private:
    std::shared_ptr<const daw::core::clip::AudioSampleBuffer> buffer_;
    double clipStartPositionSeconds_;
    bool loop_;
    std::uint32_t numChannels_;
};

}  // namespace daw::core::graph::nodes
