#include "infrastructure/filesystem/utf8_path.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace daw::infrastructure::filesystem {

std::filesystem::path toNativePath(const std::string& utf8Path) {
#ifdef _WIN32
    if (utf8Path.empty()) {
        return {};
    }
    const int wideLen = MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, nullptr, 0);
    if (wideLen <= 0) {
        return std::filesystem::path(utf8Path);
    }
    std::wstring wide(static_cast<std::size_t>(wideLen - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, wide.data(), wideLen);
    return std::filesystem::path(wide);
#else
    return std::filesystem::path(utf8Path);
#endif
}

}
