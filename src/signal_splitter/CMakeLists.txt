# SPDX-License-Identifier: AGPL-3.0-only
foreach(target IN ITEMS mod_signal_splitter mod_signal_sum mod_midi_splitter mod_midi_sum)
    add_library(${target} SHARED Library.cpp)
    target_link_libraries(${target} PRIVATE WinJACKNexus::Common WinJACKNexus::Node
                          WinJACKNexus::Audio WinJACKNexus::UI Qt6::Widgets)
    wjn_configure_shared_target(${target} WJN_NODE_IMPLEMENTATION)
    target_compile_definitions(${target} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    foreach(configuration IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(${target} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${configuration} "${WJN_OUTPUT_DIR}/nodes/signal_splitter")
    endforeach()
endforeach()
target_compile_definitions(mod_signal_sum PRIVATE WJN_SIGNAL_SUM=1)
target_compile_definitions(mod_midi_splitter PRIVATE WJN_MIDI=1)
target_compile_definitions(mod_midi_sum PRIVATE WJN_MIDI=1 WJN_SIGNAL_SUM=1)
