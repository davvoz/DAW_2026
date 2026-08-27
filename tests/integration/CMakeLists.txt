# Cross-layer tests exercising more than one component together (as
# opposed to tests/unit, which mirrors src/ one component at a time). First
# occupant: Fase 10's VST3-plug-in-as-a-real-graph-node proof — see
# docs/ARCHITECTURE.md folder structure and Fase 10 Design Review.
if (DAW_ENABLE_VST3)
  add_executable(daw_integration_tests
    vst3_graph_integration_test.cpp
  )
  target_include_directories(daw_integration_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
  target_link_libraries(daw_integration_tests PRIVATE
    daw_application
    daw_infrastructure_plugin_formats_vst3
    GTest::gtest_main
    daw_warnings
  )
  # See tests/unit/CMakeLists.txt for why TARGET_FILE_DIR is used instead of
  # the SDK's own SMTG_PLUGIN_PACKAGE_PATH property.
  target_compile_definitions(daw_integration_tests PRIVATE
    DAW_TEST_ADELAY_MODULE_DIR="$<TARGET_FILE_DIR:adelay>"
  )
  add_dependencies(daw_integration_tests adelay)

  include(GoogleTest)
  gtest_discover_tests(daw_integration_tests)
endif()
