#include "gui/browser/list_directory.hpp"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace daw::gui::browser {

namespace {

std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool matchesExtension(const std::filesystem::path& path, std::span<const std::string> extensions) {
    if (extensions.empty()) {
        return true;
    }
    const std::string ext = toLowerAscii(path.extension().string());
    return std::any_of(extensions.begin(), extensions.end(),
                        [&](const std::string& allowed) { return toLowerAscii(allowed) == ext; });
}

}  // namespace

std::vector<DirectoryEntry> listDirectory(const std::filesystem::path& directory,
                                            std::span<const std::string> extensions) {
    std::error_code ec;
    if (!std::filesystem::is_directory(directory, ec) || ec) {
        return {};
    }

    std::vector<DirectoryEntry> directories;
    std::vector<DirectoryEntry> files;
    for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
        if (ec) {
            break;
        }
        if (entry.is_directory()) {
            directories.push_back(DirectoryEntry{entry.path().filename().string(), true});
        } else if (entry.is_regular_file() && matchesExtension(entry.path(), extensions)) {
            files.push_back(DirectoryEntry{entry.path().filename().string(), false});
        }
    }

    const auto byNameCaseInsensitive = [](const DirectoryEntry& a, const DirectoryEntry& b) {
        return toLowerAscii(a.name) < toLowerAscii(b.name);
    };
    std::sort(directories.begin(), directories.end(), byNameCaseInsensitive);
    std::sort(files.begin(), files.end(), byNameCaseInsensitive);

    std::vector<DirectoryEntry> result;
    const std::filesystem::path parent = directory.parent_path();
    if (!parent.empty() && parent != directory) {
        result.push_back(DirectoryEntry{"..", true});
    }
    result.insert(result.end(), directories.begin(), directories.end());
    result.insert(result.end(), files.begin(), files.end());
    return result;
}

}  // namespace daw::gui::browser
