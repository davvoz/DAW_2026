# Header-only: pure interfaces/value types, no dependency besides std.
add_library(daw_core INTERFACE)
target_include_directories(daw_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(daw_core INTERFACE cxx_std_20)

# Header-only: lock-free primitives shared by any GUI<->audio boundary.
add_library(daw_infrastructure_threading INTERFACE)
target_include_directories(daw_infrastructure_threading INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_infrastructure_threading INTERFACE daw_core)

# Header-only: RT-safe preallocated buffer pooling, no allocation after construction.
add_library(daw_infrastructure_memory INTERFACE)
target_include_directories(daw_infrastructure_memory INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_infrastructure_memory INTERFACE daw_core)

# Clip domain data (Fase 9): AudioSampleBuffer, AudioClip. Header-only, same
# category as daw_core — pure data, no algorithm. INTERFACE so the link
# requirement for AudioClip's WarpMarkerTrack/LoopRegion members (their
# compiled symbols) propagates to any consumer.
add_library(daw_core_clip INTERFACE)
target_include_directories(daw_core_clip INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_clip INTERFACE daw_core daw_core_warping daw_core_looping)

# MIDI domain data (Fase 12): MidiNoteEvent/MidiCcEvent/MidiClip, note
# quantization, groove templates. PUBLIC daw_core_looping: MidiClip's own
# public header exposes LoopRegion as a member. PRIVATE daw_core_warping:
# midi_quantizer.cpp reuses WarpMarkerTrack::snapToGrid() internally (see
# ARCHITECTURE.md Fase 12, decisione 2) but that dependency isn't part of
# quantizeNotes()'s own public signature.
add_library(daw_core_midi STATIC
  core/midi/midi_quantizer.cpp
  core/midi/groove_template.cpp
)
target_include_directories(daw_core_midi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_midi PUBLIC daw_core daw_core_looping PRIVATE daw_core_warping daw_warnings)

# Track/Project (post-Fase 14): a named group of placed AudioClips or
# MidiClips (TrackKind-discriminated) plus a Project container of Tracks —
# pure domain data, same header-only/INTERFACE treatment as daw_core_clip
# above (no algorithm of its own; application::buildTrack/buildProject, in
# daw_application, are what turn these into real graph/mixer wiring).
# PUBLIC daw_core_midi since "Arrangement view unificata": Track::midiClips
# appears in this target's own public header (track.hpp).
add_library(daw_core_project INTERFACE)
target_include_directories(daw_core_project INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_project INTERFACE daw_core_clip daw_core_midi)

# Built-in verification synth voice (Fase 12): sine oscillator + AR
# envelope, driven by MidiClipPlayerNode. DSP, not Core — same independence
# from Core/MIDI types already applied to loop_crossfade/click_synth (takes
# frequency/velocity directly, not a MidiNoteEvent).
add_library(daw_dsp_midi STATIC
  dsp/midi/simple_synth_voice.cpp
)
target_include_directories(daw_dsp_midi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_midi PRIVATE daw_warnings)

# Built-in audio graph nodes (Gain, Pan, Oscillator source, ClipPlayer,
# MidiClipPlayer). Kept separate from daw_core so daw_core stays "pure
# interfaces" as documented in ARCHITECTURE.md; these are concrete
# Core-domain implementations that happen to have a .cpp, not ports. PUBLIC
# on daw_core_clip/daw_core_midi: ClipPlayerNode/MidiClipPlayerNode take
# AudioSampleBuffer/MidiClip by shared_ptr in their own public headers.
# PRIVATE on daw_dsp_midi: MidiClipPlayerNode's built-in verification synth
# (SimpleSynthVoice) is a pimpl'd implementation detail, same pattern as
# Vst3PluginInstance (Fase 10).
add_library(daw_core_graph_nodes STATIC
  core/graph/nodes/gain_node.cpp
  core/graph/nodes/pan_node.cpp
  core/graph/nodes/oscillator_source_node.cpp
  core/graph/nodes/clip_player_node.cpp
  core/graph/nodes/midi_clip_player_node.cpp
)
target_include_directories(daw_core_graph_nodes PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_graph_nodes
  PUBLIC daw_core daw_core_clip daw_core_midi
  PRIVATE daw_dsp_midi daw_warnings
)

# Self-contained radix-2 FFT (no external dependency — see ARCHITECTURE.md
# Fase 4, decisione 1). Shared by Warping (this phase) and, from Fase 5, the
# Time Stretch phase vocoder — hence its own target rather than living
# inside daw_dsp_warping.
add_library(daw_dsp_spectral STATIC
  dsp/spectral/fft.cpp
)
target_include_directories(daw_dsp_spectral PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_spectral PRIVATE daw_warnings)

# Offline analysis: onset/transient detection (spectral flux) and BPM
# estimation (autocorrelation). Not realtime-safe by design (Fase 4).
add_library(daw_dsp_warping STATIC
  dsp/warping/onset_detector.cpp
  dsp/warping/bpm_estimator.cpp
)
target_include_directories(daw_dsp_warping PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# daw_dsp_spectral is PRIVATE: FFT is an implementation detail of
# onset_detector.cpp, not part of OnsetDetector's/BpmEstimator's public
# headers, so consumers of daw_dsp_warping shouldn't get it transitively.
target_link_libraries(daw_dsp_warping PRIVATE daw_dsp_spectral daw_warnings)

# WarpMarkerTrack: domain data (Core), not a signal-processing algorithm —
# see ARCHITECTURE.md Fase 4, decisione 4.
add_library(daw_core_warping STATIC
  core/warping/warp_marker_track.cpp
)
target_include_directories(daw_core_warping PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_warping PUBLIC daw_core PRIVATE daw_warnings)

# Default ITimeStretchAlgorithm implementation (Fase 5). signalsmith-stretch
# is PRIVATE: isolated behind a pimpl in SignalsmithTimeStretch, same
# principle already applied to RtAudio in daw_infrastructure_audio_io.
# PUBLIC on daw_core_warping since Fase 9: TimeStretchMode is now an alias
# for the WarpMode enum defined there (see i_time_stretch_algorithm.hpp),
# which appears in this target's own public header.
add_library(daw_dsp_timestretch STATIC
  dsp/timestretch/signalsmith_time_stretch.cpp
)
target_include_directories(daw_dsp_timestretch PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_timestretch PUBLIC daw_core_warping PRIVATE signalsmith-stretch daw_warnings)

# Loop domain logic (Fase 6): abstract beat/second positions, no dependency
# on Tempo Map (doesn't exist yet) — see ARCHITECTURE.md. PUBLIC on
# daw_core_warping because elastic_loop.hpp's public interface takes a
# WarpMarkerTrack.
add_library(daw_core_looping STATIC
  core/looping/loop_cursor.cpp
  core/looping/quantize.cpp
  core/looping/elastic_loop.cpp
)
target_include_directories(daw_core_looping PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_looping PUBLIC daw_core_warping PRIVATE daw_warnings)

# Loop crossfade (Fase 6): real signal processing on buffers — DSP, not
# Core, same distinction already applied to OnsetDetector/BpmEstimator.
add_library(daw_dsp_looping STATIC
  dsp/looping/loop_crossfade.cpp
)
target_include_directories(daw_dsp_looping PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_looping PRIVATE daw_warnings)

# Tempo domain logic (Fase 7): TempoMap (beat<->seconds, Jump/Ramp curves),
# TimeSignatureMap (bar/beat/tick), and metronome click scheduling. PRIVATE
# on daw_core_looping: metronome_scheduler.cpp reuses nextQuantizedBeat()
# internally but that dependency isn't part of daw_core_tempo's own public
# headers.
add_library(daw_core_tempo STATIC
  core/tempo/tempo_map.cpp
  core/tempo/time_signature_map.cpp
  core/tempo/metronome_scheduler.cpp
)
target_include_directories(daw_core_tempo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_tempo PUBLIC daw_core PRIVATE daw_core_looping daw_warnings)

# Metronome click synthesis (Fase 7): realtime-safe DSP, no dependency on
# Core's tempo types (takes sampleRate/accent directly) — same independence
# already applied to loop_crossfade.
add_library(daw_dsp_metronome STATIC
  dsp/metronome/click_synth.cpp
)
target_include_directories(daw_dsp_metronome PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_metronome PRIVATE daw_warnings)

# Timeline markers (Fase 8): named beat positions, purely for navigation —
# no relation to the beat<->seconds math (that stays in daw_core_tempo).
add_library(daw_core_timeline STATIC
  core/timeline/marker_track.cpp
)
target_include_directories(daw_core_timeline PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_timeline PUBLIC daw_core PRIVATE daw_warnings)

# Transport/playhead (Fase 8): combines TempoMap (Fase 7) and LoopCursor
# (Fase 6) for the first time — both appear in Transport's own public
# headers (advance()/musicalPosition() take them by reference), hence
# PUBLIC.
add_library(daw_core_transport STATIC
  core/transport/transport.cpp
)
target_include_directories(daw_core_transport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_core_transport PUBLIC daw_core_tempo daw_core_looping PRIVATE daw_warnings)

# Offline clip warp rendering (Fase 9): the only place
# ITimeStretchAlgorithm is ever called from (see
# Pure, audio-free index planning for a warp render (Fase 9 Design Review,
# fifth pass): no dependency on Core/DSP audio types at all, deliberately —
# so its arithmetic (the exact thing three review rounds found bugs in) can
# be unit-tested without instantiating any DSP library. See
# warp_render_plan.hpp.
add_library(daw_dsp_clip_plan STATIC
  dsp/clip/warp_render_plan.cpp
)
target_include_directories(daw_dsp_clip_plan PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_clip_plan PRIVATE daw_warnings)

# i_time_stretch_algorithm.hpp's own documented boundary), plus a one-time
# crossfade bake for looping clips. PUBLIC on daw_core_clip/daw_core_tempo/
# daw_dsp_timestretch: all three appear in prepareClipBuffer()'s own public
# signature. PRIVATE on daw_dsp_looping/daw_dsp_clip_plan: implementation
# details of the .cpp, not part of prepareClipBuffer()'s own signature.
add_library(daw_dsp_clip STATIC
  dsp/clip/clip_renderer.cpp
)
target_include_directories(daw_dsp_clip PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_clip
  PUBLIC daw_core_clip daw_core_tempo daw_dsp_timestretch
  PRIVATE daw_dsp_looping daw_dsp_clip_plan daw_warnings
)

# Sample-rate conversion (post-Fase 14): closes the "nessun resampling" gap
# documented since Fase 9 (decisione 16). Deliberately independent of
# daw_dsp_clip — a caller resamples clip.source to the engine's rate
# *before* building the AudioClip passed to prepareClipBuffer(), so this
# stays a small, standalone, separately-testable utility, the same
# separation-of-concerns already applied to loop_crossfade/warp_render_plan.
add_library(daw_dsp_resampling STATIC
  dsp/resampling/linear_resampler.cpp
)
target_include_directories(daw_dsp_resampling PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_dsp_resampling PUBLIC daw_core_clip PRIVATE daw_warnings)

# RtAudio adapter for core::audio_io::IAudioDeviceIO. RtAudio itself is
# PRIVATE: it is an implementation detail of this target, not something
# consumers of daw_infrastructure_audio_io should ever need to include.
add_library(daw_infrastructure_audio_io STATIC
  infrastructure/audio_io/rt_audio_device_io.cpp
)
target_include_directories(daw_infrastructure_audio_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_infrastructure_audio_io
  PUBLIC daw_core
  PRIVATE rtaudio daw_warnings
)

# Fase 14: minimal self-contained RIFF/WAVE reader (PCM 8/16/24/32-bit +
# float32). Originally tools/gui_debug's own loadWavFile (Fase 9); moved
# here so it's shared, real infrastructure — both tools/gui_debug and
# src/gui/ (the Clip Editor) use it — rather than a debug-tool-only copy,
# and testable to the same standard as the rest of src/.
add_library(daw_infrastructure_filesystem STATIC
  infrastructure/filesystem/wav_file.cpp
)
target_include_directories(daw_infrastructure_filesystem PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_infrastructure_filesystem PUBLIC daw_core_clip PRIVATE daw_warnings)

# Fase 10: VST3 SDK adapter for core::plugin_host::IPluginHost/IPluginInstance.
# Built on the SDK's own hosting helpers (Module/PlugProvider/HostApplication)
# rather than a hand-rolled COM implementation — see ARCHITECTURE.md Fase 10,
# decisione 3. The SDK targets are PRIVATE: implementation detail, same
# pattern already used for RtAudio/signalsmith-stretch above.
if (DAW_ENABLE_VST3)
  add_library(daw_infrastructure_plugin_formats_vst3 STATIC
    infrastructure/plugin_formats/vst3/vst3_plugin_host.cpp
    infrastructure/plugin_formats/vst3/vst3_plugin_instance.cpp
    infrastructure/plugin_formats/vst3/vst3_component_handler.cpp
    # The SDK's own `sdk_hosting` CMake target (public.sdk/source/vst/hosting/
    # CMakeLists.txt, via SMTG_VST3_SDK.cmake) does not compile
    # module_win32.cpp or plugprovider.cpp — Steinberg only compiles those
    # directly into their own sample tools (validator, editorhost, ...), not
    # into a reusable library. Compiled here instead of there, since this is
    # the actual reusable adapter that needs them.
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/module_win32.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/plugprovider.cpp
  )
  # module_win32.cpp uses std::filesystem::path::u8string()/u8path() the
  # pre-C++20 way (expects std::string); C++20 changed those to
  # std::u8string, which this project's own global -std:c++20 (set at the
  # repo root) turns into a hard compile error for this one vendored file.
  # The VST3 SDK's own CMake builds every one of its targets as C++17 (see
  # e.g. adelay's target_compile_features) — matching that here, for these
  # two vendored files only, is a compatibility fix, not a downgrade of any
  # of this project's own code.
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

# Composition root: wires concrete adapters behind Core ports. Nothing above
# this layer is allowed to name a concrete adapter type directly. AudioEngine
# and GraphEngine are PUBLIC because tests exercise them directly, with no
# real audio device.
add_library(daw_application STATIC
  application/audio_engine.cpp
  application/graph_engine.cpp
  application/mixer.cpp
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

# Fase 14 (scope ridotto): coordinate math del piano roll, pure e senza
# dipendenza da ImGui — separata dal rendering proprio per restare
# testabile (stesso principio di dsp/clip/warp_render_plan.hpp, Fase 9).
# PRIVATE daw_core_warping: usa WarpMarkerTrack::snapToGrid() solo
# internamente, non nel proprio header pubblico.
add_library(daw_gui_pianoroll_grid STATIC
  gui/pianoroll/piano_roll_grid.cpp
)
target_include_directories(daw_gui_pianoroll_grid PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_gui_pianoroll_grid PRIVATE daw_core_warping daw_warnings)

# Fase 14, terza parte: waveform min/max downsampling, pure and ImGui-free
# for the same reason as daw_gui_pianoroll_grid above — ported from
# tools/gui_debug/main.cpp's drawWaveformLine().
add_library(daw_gui_waveform_columns STATIC
  gui/waveform_editor/waveform_columns.cpp
)
target_include_directories(daw_gui_waveform_columns PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_gui_waveform_columns PRIVATE daw_warnings)

# Fase 14, quarta parte: directory listing for the embedded file browser,
# pure and ImGui-free for the same reason as the two targets above.
add_library(daw_gui_browser STATIC
  gui/browser/list_directory.cpp
)
target_include_directories(daw_gui_browser PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(daw_gui_browser PRIVATE daw_warnings)

# Fase 14 (scope ridotto) + Arrangement view unificata (post-Fase 14): piano
# roll + mixer view + clip/waveform editor + inspector + browser +
# arrangement, la prima GUI reale sotto src/gui/ (a differenza di
# tools/gui_debug, ad-hoc e fuori dall'architettura a fasi — vedi
# tools/CMakeLists.txt). Vedi ARCHITECTURE.md Fase 14 e "Arrangement view
# unificata" per lo scope e le decisioni.
add_executable(daw_gui
  gui/pianoroll/piano_roll_view.cpp
  gui/mixer/mixer_view.cpp
  gui/waveform_editor/waveform_view.cpp
  gui/inspector/note_inspector_view.cpp
  gui/browser/file_browser_view.cpp
  gui/arrangement/arrangement_view.cpp
  gui/common/win32_file_dialog.cpp
  gui/common/synthetic_tone.cpp
  gui/backend/playback_engine.cpp
  gui/main.cpp
)
target_link_libraries(daw_gui PRIVATE
  daw_application
  daw_core_midi
  daw_gui_pianoroll_grid
  daw_gui_waveform_columns
  daw_gui_browser
  daw_infrastructure_audio_io
  daw_infrastructure_filesystem
  daw_dsp_clip
  daw_dsp_timestretch
  daw_dsp_resampling
  imgui
  daw_warnings
)
