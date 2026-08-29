#pragma once

#include <memory>

#include "core/clip/audio_clip.hpp"
#include "core/clip/audio_sample_buffer.hpp"
#include "core/tempo/tempo_map.hpp"
#include "dsp/timestretch/i_time_stretch_algorithm.hpp"

namespace daw::dsp::clip {

[[nodiscard]] std::shared_ptr<const daw::core::clip::AudioSampleBuffer> prepareClipBuffer(
    const daw::core::clip::AudioClip& clip, daw::dsp::timestretch::ITimeStretchAlgorithm& stretchAlgorithm,
    const daw::core::tempo::TempoMap* tempoMap);

}
