// CounterStrikeSharp's own KHook instance: Metamod's standalone KHook, built into this one TU.
//
// The core compiles against KHook's forwarding header, which defines KHook::SetupHook & co. as inline functions that
// call through KHook::__exported__khook. Standalone KHook defines the very same symbols as real functions, so linking
// it into the core as-is (an ODR violation the linker accepts) keeps the real ones and silently routes every forwarder
// call the compiler did not inline past the instance pointer (tests/khook-instance shows it at -O0). Renaming KHook's
// namespace for this TU makes that impossible.
//
// Standalone KHook exposes no IKHook object (Metamod's core supplies its own adapter, core/metamod_khook.h), so this TU
// adds one: OwnKHook forwards each IKHook method to the renamed free function.
//
// KHook starts two worker threads at static init and joins them only in KHook::Shutdown, which also frees every detour.
// The own instance is never shut down (Metamod's KHook may chain through its detours), so StopWorkers joins the
// threads at exit or dlclose instead; otherwise std::thread's destructor calls std::terminate. Being defined after
// detour.cpp's threads in this TU, it is destroyed before them.
#define KHOOK_STANDALONE
#define KHook CssKHook
#include "detour.cpp"
#include "ranges.cpp"

#include "core/own_khook.h"

namespace KHook {
namespace {

class OwnKHook final : public IKHook
{
  public:
    HookID_t SetupHook(void* function,
                       void* context,
                       void* removed_function,
                       void* pre,
                       void* post,
                       void* make_return,
                       void* make_call_original,
                       unsigned int stack_size,
                       bool async) override
    {
        return KHook::SetupHook(function, context, removed_function, pre, post, make_return, make_call_original, stack_size, async);
    }
    HookID_t SetupVirtualHook(void** vtable,
                              int index,
                              void* context,
                              void* removed_function,
                              void* pre,
                              void* post,
                              void* make_return,
                              void* make_call_original,
                              unsigned int stack_size,
                              bool async) override
    {
        return KHook::SetupVirtualHook(vtable, index, context, removed_function, pre, post, make_return, make_call_original, stack_size,
                                       async);
    }
    void RemoveHook(HookID_t id, bool async, void (*hook_removal_fn)(HookID_t, void*), void* context) override
    {
        KHook::RemoveHook(id, async, hook_removal_fn, context);
    }
    void* GetContextPtr() override { return KHook::GetContextPtr(); }
    void* GetOriginalFunction() override { return KHook::GetOriginalFunction(); }
    void* GetOriginalValuePtr() override { return KHook::GetOriginalValuePtr(); }
    void* GetOverrideValuePtr() override { return KHook::GetOverrideValuePtr(); }
    void* GetCurrentValuePtr(bool pop) override { return KHook::GetCurrentValuePtr(pop); }
    void DestroyReturnValue() override { KHook::DestroyReturnValue(); }
    void* FindOriginal(void* function) override { return KHook::FindOriginal(function); }
    void* FindOriginalVirtual(void** vtable, int index) override { return KHook::FindOriginalVirtual(vtable, index); }
    void* DoRecall(Action action, void* ptr_to_return, std::size_t return_size, void* init_op, void* deinit_op) override
    {
        return KHook::DoRecall(action, ptr_to_return, return_size, init_op, deinit_op);
    }
    void
    SaveReturnValue(Action action, void* ptr_to_return, std::size_t return_size, void* init_op, void* deinit_op, bool original) override
    {
        KHook::SaveReturnValue(action, ptr_to_return, return_size, init_op, deinit_op, original);
    }
    void* LookupSignature(void* start, std::size_t size, const char* signature) override
    {
        return KHook::LookupSignature(start, size, signature);
    }
    bool WasOriginalFunctionSkipped() override { return KHook::WasOriginalFunctionSkipped(); }
};

struct StopWorkers
{
    ~StopWorkers()
    {
        g_terminate_worker = true;
        if (g_insert_thread.joinable()) g_insert_thread.join();
        if (g_delete_thread.joinable()) g_delete_thread.join();
    }
} stopWorkers;

} // namespace
} // namespace KHook

namespace counterstrikesharp {

void* OwnKHookInstance()
{
    static auto* instance = new KHook::OwnKHook(); // leaked: see the header comment
    return static_cast<KHook::IKHook*>(instance);
}

} // namespace counterstrikesharp
