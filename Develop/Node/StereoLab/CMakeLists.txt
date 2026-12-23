# SPDX-License-Identifier: AGPL-3.0-only
add_library(mod_stereo_lab SHARED Module.cpp StereoLab.hpp Panel.cpp Views.cpp)
wjn_configure_shared_target(mod_stereo_lab WJN_NODE_IMPLEMENTATION)
target_link_libraries(mod_stereo_lab PRIVATE WinJACKNexus::Node WinJACKNexus::UI Qt6::Widgets)
target_compile_definitions(mod_stereo_lab PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(mod_stereo_lab PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
set_target_properties(mod_stereo_lab PROPERTIES AUTOMOC ON)
foreach(config IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(mod_stereo_lab PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${config} "${WJN_OUTPUT_DIR}/nodes/stereo_lab")
endforeach()
add_custom_command(TARGET mod_stereo_lab POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/locate" "$<TARGET_FILE_DIR:mod_stereo_lab>/locate"
    VERBATIM)
