#pragma once

#include <string>

#include "core/tempo/time_signature_map.hpp"

namespace daw::gui::arrangement {

// Whole-project state ArrangementView owns beyond the track list and TempoMap (which the
// caller owns and passes into draw()). Mirrors what gui/project/project_file.hpp's ProjectData
// saves/loads beyond the tracks and tempo map.
struct ProjectState {
    daw::core::tempo::TimeSignatureMap timeSignatureMap;
    bool loopEnabled{false};
    double loopStartSeconds{0.0};
    double loopEndSeconds{0.0};
    float swingPercent{50.0f};
    std::string currentProjectPath;
};

}
