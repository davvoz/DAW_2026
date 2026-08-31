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

std::string toUtf8String(const std::filesystem::path& path) {
#ifdef _WIN32
    const std::wstring wide = path.wstring();
    if (wide.empty()) {
        return {};
    }
    const int narrowLen = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (narrowLen <= 0) {
        return path.string();
    }
    std::string result(static_cast<std::size_t>(narrowLen - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, result.data(), narrowLen, nullptr, nullptr);
    return result;
#else
    return path.string();
#endif
}

}
