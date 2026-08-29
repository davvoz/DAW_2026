#pragma once

#include <string>
#include <vector>

#include "core/project/track.hpp"

namespace daw::core::project {

struct Project {
    std::string name{"Untitled"};
    std::vector<Track> tracks;
};

}
