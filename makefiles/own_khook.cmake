# css_own_khook: CounterStrikeSharp's own KHook instance (src/core/own_khook.cpp), a static library built from
# Metamod's standalone KHook and its SafetyHook (submodule libraries/metamod-source, recursive), on the vendored Zydis.
#
# Link it with -Wl,--exclude-libs,ALL or with its archive's file name (css_own_khook.a where CMAKE_STATIC_LIBRARY_PREFIX
# is empty, as in the core's build; libcss_own_khook.a otherwise): KHook marks its API visibility("default"), so only
# that keeps the core from exporting it.
# shortcut: Linux only, add the Windows sources (os.windows.cpp, /EHsc) with the Windows Proxy (ticket 13).
set(CSSHARP_KHOOK_DIR ${CMAKE_CURRENT_LIST_DIR}/../libraries/metamod-source/third_party/khook)
set(CSSHARP_SAFETYHOOK_DIR ${CSSHARP_KHOOK_DIR}/third_party/safetyhook)

if(NOT TARGET zydis)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../libraries/zydis ${CMAKE_BINARY_DIR}/zydis)
endif()

set(CSSHARP_SAFETYHOOK_SOURCES
    ${CSSHARP_SAFETYHOOK_DIR}/src/allocator.cpp
    ${CSSHARP_SAFETYHOOK_DIR}/src/easy.cpp
    ${CSSHARP_SAFETYHOOK_DIR}/src/inline_hook.cpp
    ${CSSHARP_SAFETYHOOK_DIR}/src/mid_hook.cpp
    ${CSSHARP_SAFETYHOOK_DIR}/src/utility.cpp
    ${CSSHARP_SAFETYHOOK_DIR}/src/vmt_hook.cpp
    ${CSSHARP_SAFETYHOOK_DIR}/src/os.linux.cpp
)

add_library(css_own_khook STATIC ${CMAKE_CURRENT_LIST_DIR}/../src/core/own_khook.cpp ${CSSHARP_SAFETYHOOK_SOURCES})
target_include_directories(css_own_khook PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/../src
    ${CSSHARP_KHOOK_DIR}/include
    ${CSSHARP_KHOOK_DIR}/src
    ${CSSHARP_SAFETYHOOK_DIR}/include
)
find_package(Threads REQUIRED) # KHook's worker threads; glibc < 2.34 (Steam Runtime sniper) keeps them in libpthread
target_link_libraries(css_own_khook PRIVATE zydis Threads::Threads)
set_target_properties(css_own_khook PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)
