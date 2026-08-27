#pragma once

#include <string>

namespace daw::gui::common {

// Native "Open" WAV dialog, shared by every tab that lets the user pick a
// source file (Clip Editor, Arrangement view). No parent HWND (this app
// runs in the console subsystem, see src/CMakeLists.txt) — a minor cosmetic
// gap, not a functional one. Originally duplicated per call site (Clip
// Editor, then the old fixed-slot Track tab); factored out once a third
// call site (the Arrangement view) needed the same ~20 lines.
[[nodiscard]] std::string openWavFileDialog();

}  // namespace daw::gui::common
