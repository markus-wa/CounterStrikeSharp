// Stand-in for metamod.2.cs2.so's KHook: standalone KHook linked as Metamod's core/AMBuilder does, one instance per
// plugin through Metamod's own adapter (core/metamod_khook.h), handed out like ISmmAPI::GetDetourInterface.
#include "metamod_khook.h"

#define FAKE_MM_API extern "C" __attribute__((visibility("default")))

FAKE_MM_API void* fake_mm_detour_interface()
{
    static auto* instance = new KHookImpl();
    return static_cast<KHook::IKHook*>(instance);
}

// mm_UnloadMetamod (core/metamod.cpp), on ISource2ServerConfig::Disconnect.
FAKE_MM_API void fake_mm_shutdown() { KHook::Shutdown(); }
