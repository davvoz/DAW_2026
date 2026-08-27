#pragma once

#include <filesystem>
#include <optional>

namespace daw::gui::browser {

// Embedded WAV file browser for the Clip Editor tab (Fase 14, quarta
// parte) — complements, doesn't replace, the native "Load WAV..." dialog.
// Click a directory (or "..") to navigate into it; double-click a .wav
// file to pick it.
class FileBrowserView {
public:
    explicit FileBrowserView(std::filesystem::path startDirectory);

    // Draws the panel. Returns the path of a file double-clicked this
    // frame, or nullopt. Call between ImGui::NewFrame() and
    // ImGui::Render(), inside an active ImGui window.
    [[nodiscard]] std::optional<std::filesystem::path> draw();

private:
    std::filesystem::path currentDirectory_;
};

}  // namespace daw::gui::browser
