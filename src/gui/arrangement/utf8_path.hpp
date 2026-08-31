#pragma once

#include <string>

namespace daw::gui::arrangement {

// std::filesystem::path's narrow-string conversions go through the CRT's ANSI codepage on
// MSVC, not UTF-8: round-tripping a UTF-8 path (as returned by the Win32 file dialogs in
// gui/common/win32_file_dialog.cpp) through path::string() corrupts any non-ASCII byte, and the
// corrupted label can later make nlohmann::json::dump() throw when the project is saved. Deriving
// the filename stem with plain string operations on the UTF-8 bytes sidesteps that conversion.
[[nodiscard]] std::string utf8PathStem(const std::string& utf8Path);

}
