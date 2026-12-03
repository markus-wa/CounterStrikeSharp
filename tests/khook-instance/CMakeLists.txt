# Ticket D02 spike: one KHook API, two instance sources (Linux x86-64).
#
# Needs the submodule libraries/metamod-source with third_party/khook and its third_party/safetyhook:
#   git submodule update --init libraries/metamod-source
#   git -C libraries/metamod-source submodule update --init third_party/khook
#   git -C libraries/metamod-source/third_party/khook submodule update --init third_party/safetyhook
#   cmake -S tests/khook-instance -B build-khook && cmake --build build-khook && ctest --test-dir build-khook -V
#
# Libraries, all loaded by khook_instance_tests:
#   fake_metamod        Metamod's KHook as metamod.2.cs2.so links it, handing out Metamod's IKHook adapter
#   consumer_mm_plugin  a Metamod plugin (CS2Fixes) on Metamod's instance
#   consumer_core       the core: forwarding header + css_own_khook, linked like the core will be
#   consumer_clash      negative control: the naive link (unrenamed standalone KHook in the core)
cmake_minimum_required(VERSION 3.18)
project(khook_instance_tests C CXX)
set(CMAKE_CXX_STANDARD 20)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
enable_testing()

set(CSSHARP_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
include(${CSSHARP_ROOT}/makefiles/own_khook.cmake)
set(METAMOD_CORE_DIR ${CSSHARP_ROOT}/libraries/metamod-source/core)

# Standalone KHook as Metamod's core/AMBuilder builds it: unrenamed, KHOOK_EXPORT.
add_library(mm_style_khook STATIC ${CSSHARP_KHOOK_DIR}/src/detour.cpp ${CSSHARP_KHOOK_DIR}/src/ranges.cpp
                                  ${CSSHARP_SAFETYHOOK_SOURCES})
target_compile_definitions(mm_style_khook PRIVATE KHOOK_STANDALONE KHOOK_EXPORT)
target_include_directories(mm_style_khook PRIVATE ${CSSHARP_KHOOK_DIR}/include ${CSSHARP_SAFETYHOOK_DIR}/include)
target_link_libraries(mm_style_khook PRIVATE zydis Threads::Threads)
set_target_properties(mm_style_khook PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)

# The core's compile flags (makefiles/linux.base.cmake).
function(core_like target)
    target_include_directories(${target} PRIVATE ${CSSHARP_ROOT}/src ${CSSHARP_KHOOK_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(${target} PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
endfunction()

add_library(fake_metamod SHARED fake_metamod.cpp)
target_compile_definitions(fake_metamod PRIVATE KHOOK_STANDALONE KHOOK_EXPORT)
target_include_directories(fake_metamod PRIVATE ${CSSHARP_KHOOK_DIR}/include ${METAMOD_CORE_DIR})
target_link_libraries(fake_metamod PRIVATE mm_style_khook)
target_link_options(fake_metamod PRIVATE -Wl,--exclude-libs,ALL) # Metamod's AMBuildScript
set_target_properties(fake_metamod PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

add_library(consumer_mm_plugin SHARED consumer.cpp)
core_like(consumer_mm_plugin)

add_library(consumer_core SHARED consumer.cpp)
core_like(consumer_core)
target_compile_definitions(consumer_core PRIVATE CONSUMER_OWN_KHOOK)
target_link_libraries(consumer_core PRIVATE css_own_khook)
target_link_options(consumer_core PRIVATE -Wl,--exclude-libs,ALL)
# No STB_GNU_UNIQUE symbols (Debug emits some), so the core-dlclose scenario really unloads it.
target_compile_options(consumer_core PRIVATE $<$<CXX_COMPILER_ID:GNU>:-fno-gnu-unique>)
target_compile_options(css_own_khook PRIVATE $<$<CXX_COMPILER_ID:GNU>:-fno-gnu-unique>)

add_library(consumer_clash SHARED consumer.cpp naive_adapter.cpp)
core_like(consumer_clash)
set_source_files_properties(naive_adapter.cpp PROPERTIES COMPILE_DEFINITIONS "KHOOK_STANDALONE;KHOOK_EXPORT")
target_include_directories(consumer_clash PRIVATE ${METAMOD_CORE_DIR})
target_link_libraries(consumer_clash PRIVATE mm_style_khook) # no --exclude-libs: also the nm check's positive control
# At -O2 GCC inlines every forwarder in this small consumer (and, today, in the Release core), so the misroute only
# shows where a forwarder stays out of line: Debug builds, or any call site the inliner declines.
target_compile_options(consumer_clash PRIVATE -O0)

add_executable(khook_instance_tests main.cpp)
target_include_directories(khook_instance_tests PRIVATE ${CSSHARP_ROOT}/libraries/doctest ${CSSHARP_KHOOK_DIR}/include
                                                        ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(khook_instance_tests PRIVATE
    FAKE_MM_PATH="$<TARGET_FILE:fake_metamod>"
    CONSUMER_MM_PLUGIN_PATH="$<TARGET_FILE:consumer_mm_plugin>"
    CONSUMER_CORE_PATH="$<TARGET_FILE:consumer_core>"
    CONSUMER_CLASH_PATH="$<TARGET_FILE:consumer_clash>"
)
# libpthread loaded at startup, as in the game server: before glibc 2.34 (Steam Runtime sniper), libstdc++ binds
# pthread_create weakly at startup, so KHook's worker threads in a dlopened library would call null otherwise.
target_link_libraries(khook_instance_tests PRIVATE ${CMAKE_DL_LIBS} Threads::Threads)
target_link_options(khook_instance_tests PRIVATE -Wl,--no-as-needed)
add_dependencies(khook_instance_tests fake_metamod consumer_mm_plugin consumer_core consumer_clash)
add_test(NAME khook_instance_tests COMMAND khook_instance_tests)

# The core exports no KHook, SafetyHook or Zydis symbol, so Metamod's KHook can never bind to the own one (and the
# naive link, without --exclude-libs, does export them: proof the check sees them).
set(EXPORTED_HOOK_SYMBOLS "nm -DC --defined-only \"$1\" | grep -Ei 'khook|safetyhook|zydis'")
add_test(NAME core_exports_no_khook_symbols
         COMMAND sh -c "! ${EXPORTED_HOOK_SYMBOLS}" sh $<TARGET_FILE:consumer_core>)
add_test(NAME naive_link_exports_khook_symbols
         COMMAND sh -c "${EXPORTED_HOOK_SYMBOLS}" sh $<TARGET_FILE:consumer_clash>)
