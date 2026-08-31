add_executable(daw_unit_tests
  threading/spsc_ring_buffer_test.cpp
  core/graph/graph_snapshot_publisher_test.cpp
  core/graph/nodes/gain_node_test.cpp
  core/graph/nodes/pan_node_test.cpp
  core/graph/nodes/oscillator_source_node_test.cpp
  core/warping/warp_marker_track_test.cpp
  core/looping/loop_region_test.cpp
  core/looping/loop_cursor_test.cpp
  core/looping/quantize_test.cpp
  core/looping/elastic_loop_test.cpp
  core/tempo/tempo_map_test.cpp
  core/tempo/time_signature_map_test.cpp
  core/tempo/metronome_scheduler_test.cpp
  core/timeline/marker_track_test.cpp
  core/transport/transport_test.cpp
  core/graph/nodes/clip_player_node_test.cpp
  core/graph/nodes/midi_clip_player_node_test.cpp
  core/midi/midi_clip_test.cpp
  core/midi/midi_quantizer_test.cpp
  core/midi/groove_template_test.cpp
  infrastructure/memory/audio_buffer_pool_test.cpp
  application/audio_engine_test.cpp
  application/graph_engine_test.cpp
  application/mixer_test.cpp
  application/track_builder_test.cpp
  application/project_builder_test.cpp
  dsp/spectral/fft_test.cpp
  dsp/warping/onset_detector_test.cpp
  dsp/warping/bpm_estimator_test.cpp
  dsp/timestretch/signalsmith_time_stretch_test.cpp
  dsp/looping/loop_crossfade_test.cpp
  dsp/metronome/click_synth_test.cpp
  dsp/clip/clip_renderer_test.cpp
  dsp/clip/warp_render_plan_test.cpp
  dsp/resampling/linear_resampler_test.cpp
  dsp/midi/simple_synth_voice_test.cpp
  gui/pianoroll/piano_roll_grid_test.cpp
  gui/waveform_editor/waveform_columns_test.cpp
  gui/project/project_file_test.cpp
  gui/arrangement/grid_snap_test.cpp
  gui/arrangement/clip_kind_strategy_test.cpp
  gui/arrangement/selection_model_test.cpp
  infrastructure/filesystem/wav_file_test.cpp
)
target_include_directories(daw_unit_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(daw_unit_tests PRIVATE
  daw_core
  daw_core_graph_nodes
  daw_core_warping
  daw_core_looping
  daw_core_tempo
  daw_core_timeline
  daw_core_transport
  daw_core_clip
  daw_core_project
  daw_core_midi
  daw_dsp_clip
  daw_dsp_clip_plan
  daw_dsp_midi
  daw_gui_pianoroll_grid
  daw_gui_waveform_columns
  daw_gui_project_file
  daw_gui_arrangement_grid_snap
  daw_gui_arrangement_clip_kind_strategy
  daw_gui_arrangement_selection_model
  daw_infrastructure_filesystem
  daw_infrastructure_threading
  daw_infrastructure_memory
  daw_dsp_spectral
  daw_dsp_warping
  daw_dsp_timestretch
  daw_dsp_looping
  daw_dsp_metronome
  daw_dsp_resampling
  daw_application
  GTest::gtest_main
  daw_warnings
)

if (DAW_ENABLE_VST3)
  target_sources(daw_unit_tests PRIVATE
    infrastructure/plugin_formats/vst3/vst3_plugin_host_test.cpp
    infrastructure/plugin_formats/vst3/vst3_plugin_instance_test.cpp
    application/insert_chain_test.cpp
    core/graph/nodes/instrument_clip_player_node_test.cpp
  )
  target_link_libraries(daw_unit_tests PRIVATE daw_infrastructure_plugin_formats_vst3)

  target_compile_definitions(daw_unit_tests PRIVATE
    DAW_TEST_ADELAY_MODULE_DIR="$<TARGET_FILE_DIR:adelay>"
    DAW_TEST_MDA_VST3_MODULE_DIR="$<TARGET_FILE_DIR:mda-vst3>"
  )
  add_dependencies(daw_unit_tests adelay)

  # vst3sdk's CMake gives the built binary inside the .vst3 bundle a Debug-postfixed name
  # (e.g. mda-vst3d.vst3), but the SDK's own module loader requires the binary's name to exactly
  # match the outer bundle folder name (mda-vst3.vst3) -- so a fresh Debug build of this example
  # plug-in cannot actually be loaded as-is. Copy it under the name the loader expects. Uses
  # add_custom_command(OUTPUT ...) + a target, not add_custom_command(TARGET mda-vst3 POST_BUILD),
  # because mda-vst3 is defined in a different (vendored) CMakeLists.txt directory.
  # OUTPUT paths in add_custom_command() can't use a $<TARGET_FILE...> generator expression
  # (CMake needs the output location resolvable without waiting on that target's own generate-time
  # info), so the destination is spelled out using the same VST3/<Config>/<name>.vst3/Contents/...
  # layout every plug-in in this build already lands in, instead of deriving it from the target.
  set(MDA_VST3_FIXED_BINARY
      "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/mda-vst3.vst3/Contents/x86_64-win/mda-vst3.vst3")
  add_custom_command(
    OUTPUT "${MDA_VST3_FIXED_BINARY}"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:mda-vst3>" "${MDA_VST3_FIXED_BINARY}"
    DEPENDS mda-vst3
    COMMENT "Copying mda-vst3 binary to the bundle-name-matching filename the VST3 module loader expects"
  )
  add_custom_target(mda_vst3_fixed_binary DEPENDS "${MDA_VST3_FIXED_BINARY}")
  add_dependencies(daw_unit_tests mda_vst3_fixed_binary)
endif()

include(GoogleTest)
gtest_discover_tests(daw_unit_tests)
