#pragma once

namespace daw::core::warping {

// Mirrors Ableton Live's named warp modes so the warp engine can pick a
// mode without knowing which concrete stretch algorithm implements it.
//
// Lives in Core, not DSP: it's a clip's own domain choice (stored on
// WarpMarkerTrack below), not an algorithm implementation detail. Moved
// here in Fase 9 from dsp/timestretch/i_time_stretch_algorithm.hpp, which
// had originally defined it — WarpMarkerTrack (Core) needed the type and
// included the DSP header just for this enum, a Core -> DSP dependency
// that violates the module diagram in ARCHITECTURE.md (DSP -> CORE only).
// dsp::timestretch::TimeStretchMode is now an alias for this type, so
// every existing call site keeps compiling unchanged (see
// ARCHITECTURE.md Fase 9 Design Review, difetto C10).
enum class WarpMode {
    Beats,
    Tones,
    Texture,
    Complex,
    ComplexPro,
};

}  // namespace daw::core::warping
