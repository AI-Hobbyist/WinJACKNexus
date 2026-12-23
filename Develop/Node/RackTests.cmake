# SPDX-License-Identifier: AGPL-3.0-only
add_executable(wjn_rack_view_tests RackViewTests.cpp)
target_include_directories(wjn_rack_view_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/src/patchbay/mod/include ${PROJECT_SOURCE_DIR}/src/native_fx/include)
target_compile_definitions(wjn_rack_view_tests PRIVATE WJN_NODE_IMPLEMENTATION WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(wjn_rack_view_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(wjn_rack_view_tests PRIVATE WinJACKNexus::UI WinJACKNexus::Audio
    WinJACKNexus::Node WinJACKNexus::Common mod_patchbay patchbay_core control_deck control_deck_state
    WinJACKNexus::MeterbridgeUiModel Qt6::Widgets Qt6::Test)
set_target_properties(wjn_rack_view_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY_RELEASE "${WJN_OUTPUT_DIR}")
add_dependencies(wjn_rack_view_tests mod_signal_splitter mod_signal_sum mod_midi_splitter mod_midi_sum
    mod_compressor mod_parametric_eq mod_reverb mod_stereo_lab)
add_test(NAME rack_view_patching COMMAND wjn_rack_view_tests
    "${PROJECT_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/rack-images")
add_test(NAME rack_stereo_lab COMMAND wjn_rack_view_tests
    "${PROJECT_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/rack-images" --stereo-lab)
set_tests_properties(rack_view_patching rack_stereo_lab PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows")
set_property(TEST rack_view_patching rack_stereo_lab PROPERTY ENVIRONMENT_MODIFICATION
    "PATH=path_list_prepend:${WJN_OUTPUT_DIR}"
    "PATH=path_list_prepend:C:/Qt/6.10.3/msvc2022_64/bin")

add_executable(wjn_rack_signal_tests RackSignalTests.cpp
    ${PROJECT_SOURCE_DIR}/src/patchbay/mod/src/RackMigration.cpp)
target_include_directories(wjn_rack_signal_tests PRIVATE ${PROJECT_SOURCE_DIR}/src/patchbay/mod/include)
target_compile_definitions(wjn_rack_signal_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(wjn_rack_signal_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(wjn_rack_signal_tests PRIVATE WinJACKNexus::UI WinJACKNexus::Common
    patchbay_core Qt6::Widgets)
set_target_properties(wjn_rack_signal_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY_RELEASE "${WJN_OUTPUT_DIR}")
add_dependencies(wjn_rack_signal_tests mod_signal_splitter mod_signal_sum mod_midi_splitter mod_midi_sum)
add_test(NAME rack_signal_processing COMMAND wjn_rack_signal_tests)
set_property(TEST rack_signal_processing PROPERTY ENVIRONMENT_MODIFICATION
    "PATH=path_list_prepend:${WJN_OUTPUT_DIR}"
    "PATH=path_list_prepend:C:/Qt/6.10.3/msvc2022_64/bin")
