#pragma once

namespace daw::core::tempo {

// How BPM interpolates between this point and the next one in a TempoMap.
// Jump: constant at this point's bpm until the next point (a hard tempo
// change). Ramp: bpm varies linearly with beat position between this point
// and the next (a smooth tempo automation curve) — see ARCHITECTURE.md
// Fase 7, decisione 2 for why linear-in-beat rather than linear-in-time.
enum class TempoCurveType {
    Jump,
    Ramp,
};

// One breakpoint in a TempoMap. `beatPosition` is in beats (1.0 beat = one
// quarter note, the convention shared with WarpMarkerTrack and the Loop
// Engine). `curveToNext` is meaningless for the last point in a map (there
// is no next point to interpolate towards).
struct TempoPoint {
    double beatPosition{0.0};
    double bpm{120.0};
    TempoCurveType curveToNext{TempoCurveType::Jump};
};

}  // namespace daw::core::tempo
