#pragma once

#include <filesystem>
#include <string>

namespace daw::infrastructure::filesystem {

// Converts a UTF-8 encoded path (as returned by this project's Win32 file dialogs, and used
// throughout the project file format) into a std::filesystem::path without going through the
// CRT's narrow-string codepage conversion -- on MSVC that conversion uses the ANSI codepage, not
// UTF-8, so building a std::filesystem::path directly from a UTF-8 std::string containing
// non-ASCII bytes silently opens the wrong file (or fails to open at all) on Windows.
[[nodiscard]] std::filesystem::path toNativePath(const std::string& utf8Path);

// The mirror of toNativePath: converts a native path back into a UTF-8 std::string for storage in
// the project file format, without going through the CRT's ANSI-codepage narrow conversion.
[[nodiscard]] std::string toUtf8String(const std::filesystem::path& path);

}
