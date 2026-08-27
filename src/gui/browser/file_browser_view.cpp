#include "gui/browser/file_browser_view.hpp"

#include <string>
#include <vector>

#include <imgui.h>

#include "gui/browser/list_directory.hpp"

namespace daw::gui::browser {

FileBrowserView::FileBrowserView(std::filesystem::path startDirectory) : currentDirectory_(std::move(startDirectory)) {}

std::optional<std::filesystem::path> FileBrowserView::draw() {
    ImGui::TextWrapped("%s", currentDirectory_.string().c_str());
    ImGui::Separator();

    std::optional<std::filesystem::path> pickedFile;

    ImGui::BeginChild("file_browser_list", ImVec2(0, 0), ImGuiChildFlags_Border);
    const std::vector<std::string> extensions{".wav"};
    for (const DirectoryEntry& entry : listDirectory(currentDirectory_, extensions)) {
        if (entry.isDirectory) {
            const std::string label = "[" + entry.name + "]";
            if (ImGui::Selectable(label.c_str())) {
                currentDirectory_ =
                    entry.name == ".." ? currentDirectory_.parent_path() : currentDirectory_ / entry.name;
            }
        } else {
            if (ImGui::Selectable(entry.name.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick)) {
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    pickedFile = currentDirectory_ / entry.name;
                }
            }
        }
    }
    ImGui::EndChild();

    return pickedFile;
}

}  // namespace daw::gui::browser
