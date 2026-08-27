# Dependencies are added when the phase that uses them begins (see
# docs/ARCHITECTURE.md, section "Dependency management"), not all at once.
# Phase 1 needs: GoogleTest (unit tests) and RtAudio (audio device I/O smoke
# test / real use starts in Phase 2).

include(FetchContent)

FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.15.2
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

FetchContent_Declare(
  rtaudio
  GIT_REPOSITORY https://github.com/thestk/rtaudio.git
  GIT_TAG 6.0.1
)
set(RTAUDIO_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(rtaudio)

# Phase 5: default ITimeStretchAlgorithm implementation (header-only, MIT).
FetchContent_Declare(
  signalsmith_stretch
  GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
  GIT_TAG main
)
FetchContent_MakeAvailable(signalsmith_stretch)

# GLFW + Dear ImGui: used by tools/gui_debug (ad-hoc debug tool) and, since
# Fase 14, by the real src/gui/ (daw_gui) — no longer gated behind
# DAW_BUILD_GUI_DEBUG, since that option only controls whether the ad-hoc
# debug tool itself gets built (see tools/CMakeLists.txt), not whether this
# dependency is needed at all.
FetchContent_Declare(
  glfw
  GIT_REPOSITORY https://github.com/glfw/glfw.git
  GIT_TAG 3.4
)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.91.5
)
FetchContent_MakeAvailable(imgui)

# Dear ImGui does not ship its own CMakeLists.txt; build the core library
# plus the GLFW+OpenGL3 backend directly from the fetched sources. Defined
# here (not in tools/CMakeLists.txt, where it originally lived) because
# src/gui/ (Fase 14) now needs it too, and src/ is processed before tools/.
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui PUBLIC
  ${imgui_SOURCE_DIR}
  ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui PUBLIC glfw opengl32)

# Phase 10: VST3 SDK (GPLv3 branch — accepted, see ARCHITECTURE.md Fase 10;
# statically linking it makes the whole daw_app binary GPL-bound, not just
# the plugin-hosting module). FetchContent rather than the git submodule
# ARCHITECTURE.md originally specified in Fase 1 — explicit project decision
# (Fase 10) for consistency with every other dependency here, at the cost of
# updating that earlier decision.
#
# SMTG_ENABLE_VST3_PLUGIN_EXAMPLES/SMTG_ENABLE_VSTGUI_SUPPORT stay at the
# SDK's own defaults (ON) rather than being pared down to just the one
# sample plug-in this project's tests actually need (`adelay`, a small
# effect with no GUI dependency of its own): the SDK's ~20 example
# plug-ins are glob-added by its own build (see
# public.sdk/samples/vst/CMakeLists.txt -> smtg_add_subdirectories()),
# with no per-plugin opt-out, and several of them assume VSTGUI is
# available (return() early with a hard error otherwise, in some cases
# referencing SDK-internal CMake functions defined only in that same
# tree). Building the SDK's own well-tested default configuration is a
# slower one-time build cost, but avoids re-deriving those internal
# CMake scoping/variable dependencies ourselves — not worth the risk for
# a test-only fixture.
if (DAW_ENABLE_VST3)
  FetchContent_Declare(
    vst3sdk
    GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
    GIT_TAG v3.8.0_build_66
  )
  set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)  # Steinberg's own validator/editorhost tools: not needed, we host plugins ourselves
  set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)  # don't symlink test-only sample plugins into the machine's real, shared VST3 folder
  # Both default ON and run as a post-build step on every sample plug-in;
  # root cause turned out to be the exact same bundle/inner-file name
  # mismatch fixed below (DEBUG_POSTFIX on `adelay`) — Steinberg's own
  # validator.exe LoadLibrary()s the mis-cased path before that fix
  # existed. Left off anyway: our own tests are the real validation for
  # this project, not Steinberg's reference tool, and there's no reason to
  # pay for running it on the ~20 other sample plug-ins we don't use.
  set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
  set(SMTG_CREATE_MODULE_INFO OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(vst3sdk)

  # This project's global CMAKE_DEBUG_POSTFIX ("d", inherited as a side
  # effect of GoogleTest's and RtAudio's own CMakeLists.txt — neither of
  # which this project's own CMake sets directly) collides with
  # smtg_target_make_plugin_package(): that macro sets OUTPUT_NAME to the
  # plain package name ("adelay") for the file *inside* the bundle
  # (Contents/x86_64-win/adelay.vst3), but never clears DEBUG_POSTFIX on
  # the target — so a Debug build actually links "adelayd.vst3" inside a
  # bundle folder still named "adelay.vst3" outside. VST3::Hosting::Module
  # assumes those two names match and fails to LoadLibrary() the module as
  # a result. Clearing DEBUG_POSTFIX on just the one plug-in target this
  # project's tests actually load restores that assumption without
  # patching vendored SDK source.
  if (TARGET adelay)
    set_target_properties(adelay PROPERTIES DEBUG_POSTFIX "")
  endif()
endif()
