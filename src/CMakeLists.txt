add_library(daw_core INTERFACE)
target_include_directories(daw_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(daw_core INTERFACE cxx_std_20)

add_library(daw_infrastructure_threading INTERFACE)
target_include_directories(daw_infrastructure_threading INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_infrastructure_threading INTERFACE daw_core)

add_library(daw_infrastructure_memory INTERFACE)
target_include_directories(daw_infrastructure_memory INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_infrastructure_memory INTERFACE daw_core)

add_library(daw_core_clip INTERFACE)
target_include_directories(daw_core_clip INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_clip INTERFACE daw_core daw_core_warping daw_core_looping)

add_library(daw_core_midi STATIC
  core/midi/midi_quantizer.cpp
  core/midi/groove_template.cpp
)
target_include_directories(daw_core_midi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_midi PUBLIC daw_core daw_core_looping PRIVATE daw_core_warping daw_warnings)

add_library(daw_core_project INTERFACE)
target_include_directories(daw_core_project INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_project INTERFACE daw_core_clip daw_core_midi)

add_library(daw_dsp_midi STATIC
  dsp/midi/simple_synth_voice.cpp
)
target_include_directories(daw_dsp_midi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_midi PRIVATE daw_warnings)

add_library(daw_core_graph_nodes STATIC
  core/graph/nodes/gain_node.cpp
  core/graph/nodes/pan_node.cpp
  core/graph/nodes/oscillator_source_node.cpp
  core/graph/nodes/clip_player_node.cpp
  core/graph/nodes/midi_clip_player_node.cpp
  core/graph/nodes/instrument_clip_player_node.cpp
)
target_include_directories(daw_core_graph_nodes PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_graph_nodes
  PUBLIC daw_core daw_core_clip daw_core_midi
  PRIVATE daw_dsp_midi daw_warnings
)

add_library(daw_dsp_spectral STATIC
  dsp/spectral/fft.cpp
)
target_include_directories(daw_dsp_spectral PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_spectral PRIVATE daw_warnings)

add_library(daw_dsp_warping STATIC
  dsp/warping/onset_detector.cpp
  dsp/warping/bpm_estimator.cpp
)
target_include_directories(daw_dsp_warping PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(daw_dsp_warping PRIVATE daw_dsp_spectral daw_warnings)

add_library(daw_core_warping STATIC
  core/warping/warp_marker_track.cpp
)
target_include_directories(daw_core_warping PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_warping PUBLIC daw_core PRIVATE daw_warnings)

add_library(daw_dsp_timestretch STATIC
  dsp/timestretch/signalsmith_time_stretch.cpp
)
target_include_directories(daw_dsp_timestretch PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_timestretch PUBLIC daw_core_warping PRIVATE signalsmith-stretch daw_warnings)

add_library(daw_core_looping STATIC
  core/looping/loop_cursor.cpp
  core/looping/quantize.cpp
  core/looping/elastic_loop.cpp
)
target_include_directories(daw_core_looping PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_looping PUBLIC daw_core_warping PRIVATE daw_warnings)

add_library(daw_dsp_looping STATIC
  dsp/looping/loop_crossfade.cpp
)
target_include_directories(daw_dsp_looping PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_looping PRIVATE daw_warnings)

add_library(daw_core_tempo STATIC
  core/tempo/tempo_map.cpp
  core/tempo/time_signature_map.cpp
  core/tempo/metronome_scheduler.cpp
)
target_include_directories(daw_core_tempo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_tempo PUBLIC daw_core PRIVATE daw_core_looping daw_warnings)

add_library(daw_dsp_metronome STATIC
  dsp/metronome/click_synth.cpp
)
target_include_directories(daw_dsp_metronome PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_metronome PRIVATE daw_warnings)

add_library(daw_core_timeline STATIC
  core/timeline/marker_track.cpp
)
target_include_directories(daw_core_timeline PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_timeline PUBLIC daw_core PRIVATE daw_warnings)

add_library(daw_core_transport STATIC
  core/transport/transport.cpp
)
target_include_directories(daw_core_transport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_transport PUBLIC daw_core_tempo daw_core_looping PRIVATE daw_warnings)

add_library(daw_dsp_clip_plan STATIC
  dsp/clip/warp_render_plan.cpp
)
target_include_directories(daw_dsp_clip_plan PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_clip_plan PRIVATE daw_warnings)

add_library(daw_dsp_clip STATIC
  dsp/clip/clip_renderer.cpp
)
target_include_directories(daw_dsp_clip PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_clip
  PUBLIC daw_core_clip daw_core_tempo daw_dsp_timestretch
  PRIVATE daw_dsp_looping daw_dsp_clip_plan daw_warnings
)

add_library(daw_dsp_resampling STATIC
  dsp/resampling/linear_resampler.cpp
)
target_include_directories(daw_dsp_resampling PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_resampling PUBLIC daw_core_clip PRIVATE daw_warnings)

add_library(daw_infrastructure_audio_io STATIC
  infrastructure/audio_io/rt_audio_device_io.cpp
)
target_include_directories(daw_infrastructure_audio_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_infrastructure_audio_io
  PUBLIC daw_core
  PRIVATE rtaudio daw_warnings
)

add_library(daw_infrastructure_filesystem STATIC
  infrastructure/filesystem/wav_file.cpp
  infrastructure/filesystem/utf8_path.cpp
)
target_include_directories(daw_infrastructure_filesystem PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_infrastructure_filesystem PUBLIC daw_core_clip PRIVATE daw_warnings)

if (DAW_ENABLE_VST3)
  add_library(daw_infrastructure_plugin_formats_vst3 STATIC
    infrastructure/plugin_formats/vst3/vst3_plugin_host.cpp
    infrastructure/plugin_formats/vst3/vst3_plugin_instance.cpp
    infrastructure/plugin_formats/vst3/vst3_component_handler.cpp
    infrastructure/plugin_formats/vst3/vst3_plug_frame.cpp

    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/module_win32.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/plugprovider.cpp
  )

  set_source_files_properties(
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/module_win32.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/plugprovider.cpp
    PROPERTIES COMPILE_OPTIONS "/std:c++17"
  )
  target_include_directories(daw_infrastructure_plugin_formats_vst3 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(daw_infrastructure_plugin_formats_vst3
    PUBLIC daw_core
    PRIVATE sdk sdk_hosting base pluginterfaces daw_warnings
  )
endif()

add_library(daw_application STATIC
  application/audio_engine.cpp
  application/graph_engine.cpp
  application/mixer.cpp
  application/insert_chain.cpp
  application/track_builder.cpp
  application/project_builder.cpp
  application/composition_root.cpp
)
target_include_directories(daw_application PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_application
  PUBLIC daw_core daw_infrastructure_threading daw_infrastructure_memory daw_core_graph_nodes
         daw_core_project daw_core_tempo daw_core_transport daw_dsp_clip daw_dsp_timestretch
  PRIVATE daw_infrastructure_audio_io daw_warnings
)

add_executable(daw_app application/main.cpp)
target_link_libraries(daw_app PRIVATE daw_application daw_warnings)

add_library(daw_gui_pianoroll_grid STATIC
  gui/pianoroll/piano_roll_grid.cpp
)
target_include_directories(daw_gui_pianoroll_grid PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_gui_pianoroll_grid PRIVATE daw_core_warping daw_warnings)

add_library(daw_gui_arrangement_grid_snap STATIC
  gui/arrangement/grid_snap.cpp
)
target_include_directories(daw_gui_arrangement_grid_snap PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_gui_arrangement_grid_snap PUBLIC daw_core_tempo PRIVATE daw_core_warping daw_warnings)

add_library(daw_gui_arrangement_clip_kind_strategy STATIC
  gui/arrangement/clip_kind_strategy.cpp
)
target_include_directories(daw_gui_arrangement_clip_kind_strategy PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_gui_arrangement_clip_kind_strategy
  PUBLIC daw_core_clip daw_core_midi daw_core_project daw_core_tempo daw_gui_arrangement_grid_snap
  PRIVATE daw_warnings
)

add_library(daw_gui_arrangement_selection_model STATIC
  gui/arrangement/selection_model.cpp
)
target_include_directories(daw_gui_arrangement_selection_model PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_gui_arrangement_selection_model PRIVATE daw_warnings)

add_library(daw_gui_waveform_columns STATIC
  gui/waveform_editor/waveform_columns.cpp
)
target_include_directories(daw_gui_waveform_columns PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_gui_waveform_columns PRIVATE daw_warnings)

add_library(daw_gui_project_file STATIC
  gui/project/project_file.cpp
)
target_include_directories(daw_gui_project_file PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_gui_project_file
  PUBLIC daw_core_clip daw_core_midi daw_core_project daw_core_tempo
  PRIVATE daw_infrastructure_filesystem nlohmann_json::nlohmann_json daw_warnings
)

add_executable(daw_gui
  gui/pianoroll/piano_roll_view.cpp
  gui/mixer/mixer_view.cpp
  gui/waveform_editor/waveform_view.cpp
  gui/inspector/note_inspector_view.cpp
  gui/arrangement/utf8_path.cpp
  gui/arrangement/clip_editor_panel.cpp
  gui/arrangement/clipboard_controller.cpp
  gui/arrangement/engine_wiring_service.cpp
  gui/arrangement/project_io_controller.cpp
  gui/arrangement/timeline_view.cpp
  gui/arrangement/arrangement_view.cpp
  gui/common/win32_file_dialog.cpp
  gui/common/plugin_editor_window.cpp
  gui/common/synthetic_tone.cpp
  gui/backend/playback_engine.cpp
  gui/main.cpp
)
target_link_libraries(daw_gui PRIVATE
  daw_application
  daw_core_midi
  daw_gui_pianoroll_grid
  daw_gui_waveform_columns
  daw_gui_project_file
  daw_gui_arrangement_grid_snap
  daw_gui_arrangement_clip_kind_strategy
  daw_gui_arrangement_selection_model
  daw_infrastructure_audio_io
  daw_infrastructure_filesystem
  daw_dsp_clip
  daw_dsp_timestretch
  daw_dsp_resampling
  imgui
  daw_warnings
)
if (DAW_ENABLE_VST3)
  target_link_libraries(daw_gui PRIVATE daw_infrastructure_plugin_formats_vst3)
endif()
