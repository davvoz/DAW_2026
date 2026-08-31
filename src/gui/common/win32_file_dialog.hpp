#pragma once

#include <string>

namespace daw::gui::common {

[[nodiscard]] std::string openWavFileDialog();

// Both return an empty string if the user cancels.
[[nodiscard]] std::string openProjectFileDialog();
[[nodiscard]] std::string saveProjectFileDialog();

// Returns an empty string if the user cancels.
[[nodiscard]] std::string openFolderDialog();

}
