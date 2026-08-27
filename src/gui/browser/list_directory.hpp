#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace daw::gui::browser {

struct DirectoryEntry {
    std::string name;
    bool isDirectory{false};
};

// Lists `directory`'s immediate children for a file browser panel: a ".."
// entry first (if `directory` has a navigable parent), then directories,
// then files — each group sorted alphabetically, case-insensitively.
// Regular files are kept only if their extension (case-insensitive) is in
// `extensions` (each entry like ".wav"); an empty `extensions` keeps every
// file. Pure filesystem-reading logic, no ImGui dependency, so it stays
// testable without a display — same principle as piano_roll_grid.hpp/
// waveform_columns.hpp (Fase 14).
//
// Returns an empty vector if `directory` doesn't exist or isn't a
// directory.
[[nodiscard]] std::vector<DirectoryEntry> listDirectory(const std::filesystem::path& directory,
                                                          std::span<const std::string> extensions);

}  // namespace daw::gui::browser
