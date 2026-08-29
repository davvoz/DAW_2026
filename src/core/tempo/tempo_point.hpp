#pragma once

namespace daw::core::tempo {

enum class TempoCurveType {
    Jump,
    Ramp,
};

struct TempoPoint {
    double beatPosition{0.0};
    double bpm{120.0};
    TempoCurveType curveToNext{TempoCurveType::Jump};
};

}
