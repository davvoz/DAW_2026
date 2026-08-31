#pragma once

#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"

namespace daw::gui::arrangement {

// Read-only context every snap-to-grid computation needs, bundled so call sites pass one
// reference instead of threading tempoMap/timeSignatureMap/enabled separately through every
// drag, seek, and clip-creation handler.
struct SnapContext {
    const daw::core::tempo::TempoMap& tempoMap;
    const daw::core::tempo::TimeSignatureMap& timeSignatureMap;
    bool enabled{true};
};

// Grid resolution (in beats) at a given beat position, derived from the active time
// signature's denominator -- a finer signature (e.g. 7/16) yields a finer grid.
[[nodiscard]] double gridResolutionBeatsAt(double beats, const daw::core::tempo::TimeSignatureMap& timeSignatureMap);

[[nodiscard]] double snapSecondsToGrid(double seconds, const SnapContext& snap);
[[nodiscard]] double snapBeatsToGrid(double beats, const SnapContext& snap);

}
