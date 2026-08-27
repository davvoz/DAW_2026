#pragma once

#include <string>
#include <vector>

#include "core/project/track.hpp"

namespace daw::core::project {

// The top-level container: a named list of Tracks, all sharing one project
// timeline (see ARCHITECTURE.md, "Arrangement view unificata"). Pure domain
// data, same header-only/no-algorithm treatment as Track itself —
// application::buildProject is what turns one into real graph/mixer wiring,
// one Mixer channel per track, all routed to the same master bus.
//
// Track order in `tracks` is also mixer-channel order: buildProject() calls
// application::buildTrack() once per track in this vector's order, and
// Mixer::addChannel() appends sequentially, so `tracks[i]` and
// `mixer.channels()[i]` always refer to the same track after a build — a
// GUI can rely on this to map a track row to its channel id without needing
// a separate lookup table.
struct Project {
    std::string name{"Untitled"};
    std::vector<Track> tracks;
};

}  // namespace daw::core::project
