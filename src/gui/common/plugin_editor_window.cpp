#include "gui/common/plugin_editor_window.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "infrastructure/filesystem/utf8_path.hpp"

namespace daw::gui::common {

using daw::core::plugin_host::IPluginInstance;

namespace {

constexpr wchar_t kWindowClassName[] = L"DawPluginEditorWindow";

void ensureWindowClassRegistered() {
    static bool registered = false;
    if (registered) {
        return;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = reinterpret_cast<WNDPROC>(&PluginEditorWindow::wndProc);
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // IDC_ARROW, spelled out for the W API
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = kWindowClassName;
    RegisterClassExW(&wc);
    registered = true;
}

}

PluginEditorWindow::~PluginEditorWindow() { close(); }

bool PluginEditorWindow::open(IPluginInstance& instance, const std::string& title) {
    if (hwnd_ != nullptr) {
        SetForegroundWindow(hwnd_);
        return true;
    }
    if (!instance.hasEditor()) {
        return false;
    }

    ensureWindowClassRegistered();

    const bool resizable = instance.editorCanResize();
    DWORD style = WS_OVERLAPPEDWINDOW;
    if (!resizable) {
        style &= ~static_cast<DWORD>(WS_THICKFRAME | WS_MAXIMIZEBOX);
    }

    const std::wstring wideTitle = daw::infrastructure::filesystem::toNativePath(title).wstring();

    HWND hwnd = CreateWindowExW(0, kWindowClassName, wideTitle.c_str(), style, CW_USEDEFAULT, CW_USEDEFAULT, 400, 300,
                                 nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (hwnd == nullptr) {
        return false;
    }
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    const auto size = instance.attachEditor(hwnd);
    if (!size.has_value()) {
        DestroyWindow(hwnd);
        return false;
    }

    RECT rect{0, 0, static_cast<LONG>(size->width), static_cast<LONG>(size->height)};
    AdjustWindowRectEx(&rect, style, FALSE, 0);
    SetWindowPos(hwnd, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top, SWP_NOMOVE | SWP_NOZORDER);

    hwnd_ = hwnd;
    instance_ = &instance;

    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    return true;
}

void PluginEditorWindow::close() {
    if (hwnd_ == nullptr) {
        return;
    }
    if (instance_ != nullptr) {
        instance_->detachEditor();
    }
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
    instance_ = nullptr;
}

std::intptr_t __stdcall PluginEditorWindow::wndProc(HWND hwnd, unsigned int message, std::uintptr_t wParam,
                                                      std::intptr_t lParam) {
    auto* self = reinterpret_cast<PluginEditorWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (message) {
        case WM_CLOSE:
            if (self != nullptr) {
                self->close();
            } else {
                DestroyWindow(hwnd);
            }
            return 0;
        case WM_SIZE:
            if (self != nullptr && self->instance_ != nullptr && self->instance_->editorCanResize()) {
                self->instance_->resizeEditor(LOWORD(lParam), HIWORD(lParam));
            }
            return 0;
        default:
            return DefWindowProcW(hwnd, message, static_cast<WPARAM>(wParam), static_cast<LPARAM>(lParam));
    }
}

}
