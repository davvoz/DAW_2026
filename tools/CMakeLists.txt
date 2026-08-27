# Ad-hoc developer tools, deliberately outside src/ and its phase-by-phase
# architecture (see docs/ARCHITECTURE.md, "Dependency management"). These
# link against the real Core/DSP/Application libraries to exercise them
# visually/audibly while a phase is still in review, but are not themselves
# part of any phase's deliverable and are not held to the same design-review
# bar as src/. The `imgui` target itself is defined in cmake/Dependencies.cmake,
# shared with src/gui/ (the real GUI, Fase 14) since both need it.

# Fase 9 debug tool: loads/renders a synthetic clip through the real
# ClipPlayerNode/GraphEngine/prepareClipBuffer/RtAudioDeviceIO path so it
# can be seen and heard, not just unit-tested. See tools/gui_debug/main.cpp.
add_executable(daw_gui_debug gui_debug/main.cpp)
target_link_libraries(daw_gui_debug PRIVATE
  daw_application
  daw_core_graph_nodes
  daw_core_clip
  daw_core_tempo
  daw_dsp_clip
  daw_dsp_timestretch
  daw_infrastructure_audio_io
  daw_infrastructure_filesystem
  imgui
  daw_warnings
)
