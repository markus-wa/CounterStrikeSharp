# css_mm_fixture: a first-party Metamod plugin that hooks GameFrame and ClientCommand through Metamod's KHook, for
# eng/e2e/cases/coexistence.sh (see css_mm_fixture.cpp). Linux only; built and staged by eng/e2e/run.sh, which installs it
# with --mm-fixture. Not part of the release.
#
#   cmake -S tests/mm-fixture -B build-mm-fixture -G Ninja && cmake --build build-mm-fixture
cmake_minimum_required(VERSION 3.18)
project(css_mm_fixture CXX)
set(CMAKE_CXX_STANDARD 20)

set(CSSHARP_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(SDK ${CSSHARP_ROOT}/libraries/hl2sdk-cs2)
set(METAMOD ${CSSHARP_ROOT}/libraries/metamod-source)

# The SDK's interface headers include network_connection.pb.h (for an enum only, so nothing links libprotobuf).
set(PROTO_OUT ${CMAKE_CURRENT_BINARY_DIR}/proto)
file(MAKE_DIRECTORY ${PROTO_OUT})
add_custom_command(OUTPUT ${PROTO_OUT}/network_connection.pb.h
    COMMAND ${SDK}/devtools/bin/linux/protoc --proto_path=${SDK}/common -I ${SDK}/thirdparty/protobuf-3.21.8/src
        --cpp_out=${PROTO_OUT} network_connection.proto
    DEPENDS ${SDK}/common/network_connection.proto)

add_library(css_mm_fixture SHARED css_mm_fixture.cpp ${PROTO_OUT}/network_connection.pb.h)
target_include_directories(css_mm_fixture PRIVATE ${PROTO_OUT} ${SDK}/thirdparty/protobuf-3.21.8/src
    ${SDK} ${SDK}/common ${SDK}/public ${SDK}/public/engine ${SDK}/public/mathlib ${SDK}/public/tier0 ${SDK}/public/tier1
    ${SDK}/public/entity2 ${SDK}/public/game/server ${SDK}/game/shared ${SDK}/game/server
    ${METAMOD}/core ${METAMOD}/third_party/khook/include)
target_compile_definitions(css_mm_fixture PRIVATE META_IS_SOURCE2 _LINUX POSIX LINUX GNUC COMPILER_GCC PLATFORM_64BITS
    _GLIBCXX_USE_CXX11_ABI=0 stricmp=strcasecmp _stricmp=strcasecmp _strnicmp=strncasecmp strnicmp=strncasecmp
    _snprintf=snprintf _vsnprintf=vsnprintf _alloca=alloca strcmpi=strcasecmp)
target_compile_options(css_mm_fixture PRIVATE -fPIC -Wno-invalid-offsetof -Wno-non-virtual-dtor -Wno-overloaded-virtual)
target_link_libraries(css_mm_fixture ${SDK}/lib/linux64/libtier0.so ${SDK}/lib/linux64/interfaces.a)
set_target_properties(css_mm_fixture PROPERTIES PREFIX "")
