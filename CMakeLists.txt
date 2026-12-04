cmake_minimum_required(VERSION 3.18)

# You must set ASM, otherwise CMAKE_ASM_COMPILE_OBJECT will not work on MSVC
project(counterstrikesharp C CXX ASM)

include("makefiles/shared.cmake")

set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")


add_subdirectory(libraries/spdlog)
add_subdirectory(libraries/dyncall)
add_subdirectory(libraries/zydis)
add_subdirectory(libraries/monocypher)


include("makefiles/protobuf.cmake")

set(SOURCE_FILES
    libraries/hl2sdk-cs2/public/tier0/memoverride.cpp
    libraries/hl2sdk-cs2/tier0_perproject/convar.cpp
    libraries/hl2sdk-cs2/tier0_perproject/keyvalues3.cpp
    src/mm_plugin.cpp
    src/mm_plugin.h
    libraries/hl2sdk-cs2/entity2/entitykeyvalues.cpp
    libraries/dotnet/hostfxr.h
    libraries/dotnet/coreclr_delegates.h
    src/scripting/dotnet_host.h
    src/scripting/dotnet_host.cpp
    src/core/utils.h
    src/core/globals.h
    src/core/globals.cpp
    src/core/coreconfig.h
    src/core/coreconfig.cpp
    src/core/gameconfig.h
    src/core/gameconfig.cpp
    src/core/core_gamedata.h
    src/core/core_gamedata.cpp
    src/core/gamedata_feed.h
    src/core/gamedata_feed.cpp
    src/core/sha256.h
    src/core/sha256.cpp
    src/core/http_client.h
    src/core/http_client.cpp
    src/core/log.h
    src/core/log.cpp
    src/scripting/script_engine.h
    src/scripting/script_engine.cpp
    src/core/global_listener.h
    src/scripting/callback_manager.h
    src/scripting/callback_manager.cpp
    src/core/managers/event_manager.h
    src/core/managers/event_manager.cpp
    src/core/timer_system.h
    src/core/timer_system.cpp
    src/core/tick_scheduler.h
    src/core/tick_scheduler.cpp
    src/scripting/autonative.h
    src/scripting/natives/natives_engine.cpp
    src/scripting/natives/natives_callbacks.cpp
    src/core/managers/player_manager.h
    src/core/managers/player_manager.cpp
    src/scripting/natives/natives_vector.cpp
    src/scripting/natives/natives_timers.cpp
    src/utils/virtual.h
    src/scripting/natives/natives_events.cpp
    src/core/memory.cpp
    src/core/memory.h
    src/core/managers/con_command_manager.cpp
    src/core/managers/con_command_manager.h
    src/core/managers/convar_manager.cpp
    src/core/managers/convar_manager.h
    src/scripting/natives/natives_commands.cpp
    src/scripting/natives/natives_convars.cpp
    src/core/memory_module.h
    src/core/memory_module.cpp
    src/core/signature.h
    src/core/signature.cpp
    src/core/rtti_vtable.h
    src/core/rtti_vtable.cpp
    src/core/vtable_fingerprint.h
    src/core/vtable_fingerprint.cpp
    src/core/slot_hooks.h
    src/core/slot_calls.h
    src/core/engine_server_calls.h
    src/core/engine_server_calls.cpp
    src/scripting/engine_feature_natives.h
    src/core/elf_relocations.h
    src/core/elf_relocations.cpp
    src/core/binding_resolver.h
    src/core/binding_resolver.cpp
    src/core/layouts.h
    src/core/layouts.cpp
    src/core/entity_layout.h
    src/core/entity_layout.cpp
    src/core/entity_lookup.h
    src/core/entity_lookup.cpp
    src/core/self_tests.h
    src/core/self_tests.cpp
    src/core/core_self_tests.h
    src/core/core_self_tests.cpp
    src/core/engine_features.h
    src/core/engine_features.cpp
    src/core/core_bindings.h
    src/core/core_bindings.cpp
    src/core/slot_calls.h
    src/core/verified_cvar.h
    src/core/verified_cvar.cpp
    src/core/compiled_slots.h
    src/core/compiled_slots.cpp
    src/core/sdk_static_libs.cpp
    src/core/angle_math.h
    src/core/angle_math.cpp
    src/core/tier0_shim.h
    src/core/tier0_shim.cpp
    src/core/cs2_sdk/interfaces/cgameresourceserviceserver.h
    src/core/cs2_sdk/interfaces/cs2_interfaces.h
    src/core/cs2_sdk/interfaces/cs2_interfaces.cpp
    src/core/cs2_sdk/interfaces/navphysicsinterface.h
    src/core/cs2_sdk/interfaces/navphysicsinterface.cpp
    src/core/cs2_sdk/schema.h
    src/core/cs2_sdk/schema.cpp
    src/core/dynamic_hook.cpp
    src/core/function.cpp
    src/core/function.h
    src/scripting/natives/natives_memory.cpp
    src/scripting/natives/natives_schema.cpp
    src/scripting/natives/natives_entities.cpp
    src/scripting/natives/natives_voice.cpp
    src/scripting/natives/natives_metamod.cpp
    src/scripting/natives/natives_cvariant.cpp
    src/scripting/natives/natives_cutil.cpp
    src/core/managers/entity_manager.cpp
    src/core/managers/entity_manager.h
    src/core/managers/chat_manager.cpp
    src/core/managers/chat_manager.h
    src/core/managers/server_manager.cpp
    src/core/managers/server_manager.h
    src/scripting/natives/natives_server.cpp
    src/scripting/natives/natives_usermessages.cpp
    libraries/nlohmann/json.hpp
    src/core/managers/voice_manager.cpp
    src/core/managers/voice_manager.h
    src/core/managers/usermessage_manager.cpp
    src/core/managers/usermessage_manager.h
    src/scripting/natives/natives_raytrace.cpp
    src/scripting/natives/natives_dynamichooks.cpp
    src/core/game_system.h
    src/core/game_system.cpp
    src/core/UserMessage.h
    src/core/UserMessage.cpp
    src/core/recipientfilters.h
    src/core/customhudlayout.cpp
    src/core/customhudlayout.h
    src/scripting/natives/natives_customhud.cpp
    src/scripting/natives/natives_bindings.cpp
)

add_library(${PROJECT_NAME} SHARED ${SOURCE_FILES} ${NATIVES_SOURCES} ${CONVERSIONS_SOURCES} ${CONVERSIONS_HEADERS})

target_include_directories(
    ${PROJECT_NAME}
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/cs2_sdk
)

if(LINUX)
    include("makefiles/linux.base.cmake")
    target_sources(${PROJECT_NAME} PRIVATE src/core/tier0_linux.cpp src/core/tier0_own.h src/core/tier0_own.cpp)
    # Instead of the SDK's entitysystem.cpp and entityidentity.cpp: no listener or pooled-string code, and entity
    # identities read through the derived entity layouts (src/core/entity_lookup.h).
    target_sources(${PROJECT_NAME} PRIVATE src/core/entity_system_linux.cpp)
    set_target_properties(${PROJECT_NAME} PROPERTIES
                          PREFIX ""
                          LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/addons/counterstrikesharp/bin/linuxsteamrt64"
    )
elseif(WIN32)
    include("makefiles/windows.base.cmake")
    # shortcut: Windows still compiles the SDK's entity listener and pooled-string code (its hard-coded listener-vector
    # layout and tier0's CAtomicMutex) and its entity name lookup over the compiled CEntityIdentity (CEntityKeyValues::
    # GetEHandle of a name), until Windows signatures for the engine's listener functions are verified live.
    target_sources(${PROJECT_NAME} PRIVATE libraries/hl2sdk-cs2/entity2/entitysystem.cpp libraries/hl2sdk-cs2/entity2/entityidentity.cpp)
    set_target_properties(${PROJECT_NAME} PROPERTIES
                          PREFIX ""
                          LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/addons/counterstrikesharp/bin/win64"
    )
endif()

# Libraries
target_link_libraries(${PROJECT_NAME} ${COUNTER_STRIKE_SHARP_LINK_LIBRARIES} Protobufs zydis monocypher)

# The Gamedata Feed seq this release was built against (core/core_gamedata.cpp): boot rejects a lower seq even when the
# Gamedata cache holds no accepted index. Release builds pass -DCSSHARP_GAMEDATA_SEQ_FLOOR=<seq>.
set(CSSHARP_GAMEDATA_SEQ_FLOOR 0 CACHE STRING "Lowest Gamedata Feed seq this build accepts")
target_compile_definitions(${PROJECT_NAME} PRIVATE CSSHARP_GAMEDATA_SEQ_FLOOR=${CSSHARP_GAMEDATA_SEQ_FLOOR}ULL)

add_custom_command(
    TARGET ${PROJECT_NAME} PRE_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_SOURCE_DIR}/configs ${CMAKE_BINARY_DIR}
)

option(COUNTERSTRIKESHARP_BUILD_TESTS "Build the native unit tests in tests/native" OFF)
if(COUNTERSTRIKESHARP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests/native)
endif()
