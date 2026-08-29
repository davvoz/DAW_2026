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

  target_compile_definitions(daw_integration_tests PRIVATE
    DAW_TEST_ADELAY_MODULE_DIR="$<TARGET_FILE_DIR:adelay>"
  )
  add_dependencies(daw_integration_tests adelay)

  include(GoogleTest)
  gtest_discover_tests(daw_integration_tests)
endif()
