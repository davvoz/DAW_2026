#include "gui/arrangement/utf8_path.hpp"

namespace daw::gui::arrangement {

std::string utf8PathStem(const std::string& utf8Path) {
    std::size_t start = utf8Path.find_last_of("/\\");
    start = (start == std::string::npos) ? 0 : start + 1;
    std::size_t end = utf8Path.find_last_of('.');
    if (end == std::string::npos || end < start) {
        end = utf8Path.size();
    }
    return utf8Path.substr(start, end - start);
}

}
