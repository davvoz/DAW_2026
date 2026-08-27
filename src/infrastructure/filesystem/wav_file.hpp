#pragma once

#include <string>

#include "core/clip/audio_sample_buffer.hpp"

namespace daw::infrastructure::filesystem {

// Minimal RIFF/WAVE reader: PCM 8/16/24/32-bit and IEEE float32, any
// channel count, including the WAVE_FORMAT_EXTENSIBLE header most DAWs
// write for >16-bit/multichannel files. Deliberately self-contained (no
// new FetchContent dependency) — loading something real to audition/warp,
// not a general-purpose file library. Originally tools/gui_debug's own
// loadWavFile (Fase 9); moved here (Fase 14) so it's shared, real
// infrastructure rather than a debug-tool-only copy, and testable to the
// same standard as the rest of src/.
[[nodiscard]] bool loadWavFile(const std::string& path, daw::core::clip::AudioSampleBuffer& outBuffer,
                                std::string& error);

}  // namespace daw::infrastructure::filesystem
