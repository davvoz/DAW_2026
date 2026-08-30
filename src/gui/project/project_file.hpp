#pragma once

#include <string>
#include <vector>

#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"
#include "gui/arrangement/arrangement_view.hpp"

namespace daw::gui::project {

// The full editable state of an arrangement, as it is saved to / loaded from a .dawproj file.
// Audio clips are not embedded: only the wav file path they were loaded from (ArrangementClip::sourcePath)
// is saved, and re-loaded from disk on open.
struct ProjectData {
    std::string name{"Untitled"};
    std::vector<daw::gui::arrangement::ArrangementTrack> tracks;
    daw::core::tempo::TempoMap tempoMap;
    daw::core::tempo::TimeSignatureMap timeSignatureMap;
    bool loopEnabled{false};
    double loopStartSeconds{0.0};
    double loopEndSeconds{0.0};
    float swingPercent{50.0f};
};

struct ProjectIoResult {
    bool success{false};
    std::string errorMessage;
    // Non-fatal issues found while loading (e.g. a clip whose source wav could not be reloaded).
    // The project still loads; the caller should surface these to the user rather than silently
    // dropping them.
    std::vector<std::string> warnings;
};

[[nodiscard]] ProjectIoResult saveProjectFile(const std::string& path, const ProjectData& data);
[[nodiscard]] ProjectIoResult loadProjectFile(const std::string& path, ProjectData& outData);

}
