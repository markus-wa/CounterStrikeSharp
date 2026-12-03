// A KHook consumer built like the core: the forwarding header (no KHOOK_STANDALONE), every call through
// KHook::__exported__khook, hooks through the core's own wrappers (src/core/hooks.h). Built three times:
// consumer_core (+ css_own_khook), consumer_mm_plugin (a Metamod plugin such as CS2Fixes) and consumer_clash (+ an
// unrenamed standalone KHook, the naive link).
#include "core/hooks.h"
#include "targets.h"

#include <string>

#ifdef CONSUMER_OWN_KHOOK
#include "core/own_khook.h"
#endif

namespace KHook {
IKHook* __exported__khook = nullptr; // what PLUGIN_EXPOSE defines
}

#define CONSUMER_API extern "C" __attribute__((visibility("default")))

namespace {

class Consumer
{
  public:
    std::string name;
    TraceFn trace = nullptr;

    void Log(const char* what) const { trace((name + what).c_str()); }
    KHook::Return<int> SlotPre(Target*, int)
    {
        Log(".slot.pre");
        return { KHook::Action::Ignore, 0 };
    }
    KHook::Return<int> SlotPost(Target*, int)
    {
        Log(".slot.post");
        return { KHook::Action::Ignore, 0 };
    }
};

Consumer consumer;

KHook::Return<int> FunctionPre(int)
{
    consumer.Log(".function.pre");
    return { KHook::Action::Ignore, 0 };
}
KHook::Return<int> FunctionPost(int)
{
    consumer.Log(".function.post");
    return { KHook::Action::Ignore, 0 };
}

counterstrikesharp::HookSet hooks;

} // namespace

// What the Host does once at core start.
CONSUMER_API void consumer_set_instance(void* instance) { KHook::__exported__khook = static_cast<KHook::IKHook*>(instance); }

CONSUMER_API void consumer_hook(const char* name, TraceFn trace, void** vtable, int index, void* function)
{
    consumer.name = name;
    consumer.trace = trace;
    hooks.AddGlobalIndex<Target, int, int>(index, vtable, &consumer, &Consumer::SlotPre, &Consumer::SlotPost);
    hooks.AddFunction<int, int>(function, &FunctionPre, &FunctionPost);
}

CONSUMER_API void consumer_unhook() { hooks.Clear(); }

#ifdef CONSUMER_OWN_KHOOK
CONSUMER_API void* consumer_own_instance() { return counterstrikesharp::OwnKHookInstance(); }
#endif
