# Native unit tests (doctest).
#
# Links only pure sources from src/ (no SDK, Metamod or .NET), so it builds in
# seconds without submodules. Two ways to build it:
#
#   standalone:  cmake -S tests/native -B build-tests && cmake --build build-tests
#                cd build-tests && ctest --output-on-failure
#   in the plugin tree (opt-in, off by default):
#                cmake -DCOUNTERSTRIKESHARP_BUILD_TESTS=ON .. && cmake --build . && ctest
#
# New pure sources (e.g. the Binding resolver) go in CSSHARP_TESTED_SOURCES and
# new test files in CSSHARP_TEST_SOURCES. Also builds the offline Gamedata
# generator (gamedata-generator, Linux only); see tooling/gamedata-generator/main.cpp.
# Real-build tests (archive_test.cpp) read ~/dev/cs2-builds (or $CSSHARP_BUILD_ARCHIVE)
# and skip what is absent; tier0_archive_test.cpp also reads $CSSHARP_TIER0_STUBS.
cmake_minimum_required(VERSION 3.18)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(counterstrikesharp_native_tests C CXX)
    set(CMAKE_CXX_STANDARD 20)
endif()

enable_testing()

set(CSSHARP_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)

# Production sources under test. Only add files that compile without the SDK.
set(CSSHARP_TESTED_SOURCES
    ${CSSHARP_ROOT}/src/core/tick_scheduler.cpp
    ${CSSHARP_ROOT}/src/core/signature.cpp
    ${CSSHARP_ROOT}/src/core/binding_resolver.cpp
    ${CSSHARP_ROOT}/src/core/layouts.cpp
    ${CSSHARP_ROOT}/src/core/entity_layout.cpp
    ${CSSHARP_ROOT}/src/core/self_tests.cpp
    ${CSSHARP_ROOT}/src/core/engine_features.cpp
    ${CSSHARP_ROOT}/src/core/rtti_vtable.cpp
    ${CSSHARP_ROOT}/src/core/vtable_fingerprint.cpp
    ${CSSHARP_ROOT}/src/core/elf_relocations.cpp
    ${CSSHARP_ROOT}/src/core/http_client.cpp
    ${CSSHARP_ROOT}/src/core/sha256.cpp
    ${CSSHARP_ROOT}/src/core/gamedata_feed.cpp
    ${CSSHARP_ROOT}/src/core/angle_math.cpp
    ${CSSHARP_ROOT}/src/core/tier0_shim.cpp
    ${CSSHARP_ROOT}/src/core/tier0_own.cpp
    ${CSSHARP_ROOT}/src/core/host.cpp
)

set(CSSHARP_TEST_SOURCES
    main.cpp
    tick_scheduler_test.cpp
    signature_test.cpp
    binding_resolver_test.cpp
    engine_features_test.cpp
    rtti_vtable_test.cpp
    vtable_fingerprint_test.cpp
    slot_binding_test.cpp
    isource2server_test.cpp
    icvar_bindings_test.cpp
    server_game_clients_test.cpp
    never_moved_test.cpp
    real_binary_test.cpp
    engine_server_test.cpp
    contract_test.cpp
    kill_switch_test.cpp
    http_client_test.cpp
    gamedata_feed_test.cpp
    angle_math_test.cpp
    tier0_shim_test.cpp
    tier0_utl_test.cpp
    layouts_test.cpp
    entity_layout_test.cpp
    self_tests_test.cpp
    host_test.cpp
    slot_patch_test.cpp
    strip_components_test.cpp
    argument_matcher_test.cpp
    loader_status_test.cpp
)

# Vendored x86-64 decoder (plain files, no submodule); the plugin tree may have added it already.
if(NOT TARGET zydis)
    add_subdirectory(${CSSHARP_ROOT}/libraries/zydis ${CMAKE_CURRENT_BINARY_DIR}/zydis)
endif()
# Vendored Ed25519 (Gamedata Feed signatures).
if(NOT TARGET monocypher)
    add_subdirectory(${CSSHARP_ROOT}/libraries/monocypher ${CMAKE_CURRENT_BINARY_DIR}/monocypher)
endif()

# The offline Gamedata generator (tooling/gamedata-generator) is built here too: it shares the fingerprint core with
# the boot-time Vtable Check, and its library is tested here. It reads Linux ELF images, so Linux only.
set(CSSHARP_GENERATOR_DIR ${CSSHARP_ROOT}/tooling/gamedata-generator)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND CSSHARP_TESTED_SOURCES ${CSSHARP_GENERATOR_DIR}/build_archive.cpp ${CSSHARP_GENERATOR_DIR}/generator.cpp)
    list(APPEND CSSHARP_TEST_SOURCES generator_test.cpp archive_test.cpp icvar_archive_test.cpp game_class_slot_archive_test.cpp
         never_moved_archive_test.cpp contract_archive_test.cpp tier0_archive_test.cpp)
endif()

add_executable(native_tests ${CSSHARP_TEST_SOURCES} ${CSSHARP_TESTED_SOURCES})
# The real-transport tests run a local cpp-httplib server on a thread.
find_package(Threads REQUIRED)
target_link_libraries(native_tests PRIVATE zydis monocypher Threads::Threads ${CMAKE_DL_LIBS})

# The fast exit at quit (Linux) pins the library it is in, so it is tested from one, as the core is.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_library(css_fast_exit_test SHARED ${CSSHARP_ROOT}/src/core/fast_exit.cpp)
    target_include_directories(css_fast_exit_test PRIVATE ${CSSHARP_ROOT}/src)
    target_sources(native_tests PRIVATE fast_exit_test.cpp)
    target_link_libraries(native_tests PRIVATE css_fast_exit_test dl)
endif()

target_include_directories(native_tests PRIVATE
    ${CSSHARP_ROOT}/src
    ${CSSHARP_ROOT}/libraries/doctest
    ${CSSHARP_ROOT}/libraries # vendored single headers only (nlohmann/json.hpp); no submodules
    ${CSSHARP_GENERATOR_DIR}
)

target_compile_definitions(native_tests PRIVATE
    CSSHARP_GAMEDATA_PATH="${CSSHARP_ROOT}/configs/addons/counterstrikesharp/gamedata/gamedata.json"
    CSSHARP_SCHEMA_DUMP_PATH="${CSSHARP_ROOT}/managed/CounterStrikeSharp.SchemaGen/Schema/server.json"
    CSSHARP_FEED_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/gamedata-feed"
)

add_test(NAME native_tests COMMAND native_tests)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(gamedata-generator
        ${CSSHARP_GENERATOR_DIR}/main.cpp
        ${CSSHARP_GENERATOR_DIR}/build_archive.cpp
        ${CSSHARP_GENERATOR_DIR}/generator.cpp
        ${CSSHARP_ROOT}/src/core/binding_resolver.cpp
        ${CSSHARP_ROOT}/src/core/layouts.cpp
        ${CSSHARP_ROOT}/src/core/signature.cpp
        ${CSSHARP_ROOT}/src/core/rtti_vtable.cpp
        ${CSSHARP_ROOT}/src/core/vtable_fingerprint.cpp
        ${CSSHARP_ROOT}/src/core/elf_relocations.cpp
    )
    target_link_libraries(gamedata-generator PRIVATE zydis)
    target_include_directories(gamedata-generator PRIVATE ${CSSHARP_ROOT}/src ${CSSHARP_ROOT}/libraries ${CSSHARP_GENERATOR_DIR})
endif()
