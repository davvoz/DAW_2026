#pragma once

#include <cstdint>
#include <string>

#include "core/plugin_host/i_plugin_instance.hpp"

struct HWND__;
using HWND = HWND__*;

namespace daw::gui::common {

// Hosts a plugin's native editor GUI (IPluginInstance::attachEditor()) in its own top-level Win32
// window. Knows nothing about VST3 -- works against any IPluginInstance. Not copyable or
// movable: it owns a live HWND plus attach/detach state on the wrapped instance, so instances of
// this class are meant to sit fixed in a container (e.g. a map keyed by node id) rather than be
// passed around.
class PluginEditorWindow {
public:
    PluginEditorWindow() = default;
    ~PluginEditorWindow();

    PluginEditorWindow(const PluginEditorWindow&) = delete;
    PluginEditorWindow& operator=(const PluginEditorWindow&) = delete;
    PluginEditorWindow(PluginEditorWindow&&) = delete;
    PluginEditorWindow& operator=(PluginEditorWindow&&) = delete;

    // Opens the editor window for `instance`, or brings it to the foreground if already open.
    // Returns false if the instance has no editor or attaching failed.
    bool open(daw::core::plugin_host::IPluginInstance& instance, const std::string& title);

    void close();

    [[nodiscard]] bool isOpen() const noexcept { return hwnd_ != nullptr; }

    // Public only so the .cpp's window-class registration can take its address as the WNDPROC;
    // not part of the class's intended API otherwise.
    static std::intptr_t __stdcall wndProc(HWND hwnd, unsigned int message, std::uintptr_t wParam,
                                            std::intptr_t lParam);

private:
    HWND hwnd_{nullptr};
    daw::core::plugin_host::IPluginInstance* instance_{nullptr};
};

}
