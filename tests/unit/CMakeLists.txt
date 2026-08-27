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
  gui/browser/list_directory_test.cpp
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
  daw_gui_browser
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

# Fase 10: VST3 plug-in host adapter tests, using the SDK's own ADelay
# sample plug-in (public.sdk/samples/vst/adelay) as a hermetic fixture — no
# third-party .vst3 file needs to exist on the dev/CI machine. See
# ARCHITECTURE.md Fase 10 for why ADelay was picked over AGain (no VSTGUI
# dependency, and its `delay` parameter actually reaches process(), unlike
# `bypass`).
if (DAW_ENABLE_VST3)
  target_sources(daw_unit_tests PRIVATE
    infrastructure/plugin_formats/vst3/vst3_plugin_host_test.cpp
    infrastructure/plugin_formats/vst3/vst3_plugin_instance_test.cpp
  )
  target_link_libraries(daw_unit_tests PRIVATE daw_infrastructure_plugin_formats_vst3)
  # $<TARGET_FILE_DIR:adelay> (not the SDK's own SMTG_PLUGIN_PACKAGE_PATH
  # target property): that property's value itself contains an unresolved
  # nested $<CONFIG:...> generator expression, which does not get
  # re-evaluated when read back via $<TARGET_PROPERTY:...> — it bakes in
  # literally as text. TARGET_FILE_DIR is a plain, reliably-resolving
  # generator expression; the test derives the actual bundle root
  # (.../adelay.vst3) and scan directory from it in C++ instead.
  target_compile_definitions(daw_unit_tests PRIVATE
    DAW_TEST_ADELAY_MODULE_DIR="$<TARGET_FILE_DIR:adelay>"
  )
  add_dependencies(daw_unit_tests adelay)
endif()

include(GoogleTest)
gtest_discover_tests(daw_unit_tests)
