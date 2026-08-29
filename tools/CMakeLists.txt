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
