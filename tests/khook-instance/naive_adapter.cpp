// The naive own instance (negative control): unrenamed standalone KHook plus Metamod's adapter, linked into a
// forwarding-header consumer. See src/core/own_khook.cpp for why this misroutes.
#include "metamod_khook.h"

extern "C" __attribute__((visibility("default"))) void* consumer_own_instance()
{
    static auto* instance = new KHookImpl();
    return static_cast<KHook::IKHook*>(instance);
}
