// Ticket D02 spike: the core's KHook calls go through one instance pointer, which either Metamod's KHook or
// CounterStrikeSharp's own (src/core/own_khook.cpp) can fill, and the two instances stack on one target.
//
// In-process tests share one set of loaded libraries; exit-time behaviour runs in a child process (this binary,
// re-run with --scenario NAME), because fork() would copy KHook's state without its worker threads.
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest.h>
#include <khook.hpp> // forwarding mode: only for the KHook::IKHook type
#include "targets.h"

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <spawn.h>
#include <stdexcept>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <vector>

namespace {

std::vector<std::string> trace;
void Trace(const char* what) { trace.emplace_back(what); }
using Trace_t = std::vector<std::string>;

template <int N> struct TargetN : Target
{
    int Slot(int x) override
    {
        Trace("orig.slot");
        return x + N;
    }
};
template <int N> __attribute__((noinline)) int TargetFunction(int x)
{
    Trace("orig.function");
    return x * 2 + N;
}

__attribute__((noinline)) int CallSlot(Target* target, int x)
{
    asm volatile("" : "+r"(target)); // no devirtualization
    return target->Slot(x);
}
__attribute__((noinline)) int CallFunction(int (*function)(int), int x)
{
    asm volatile("" : "+r"(function));
    return function(x);
}

// One hooked vtable slot and one inline-detoured function.
struct Case
{
    Target* target;
    void** vtable;
    int (*function)(int);
    int n;

    // The calls' trace, ending in "wrong return" if the chain lost the original's return value.
    Trace_t Slot()
    {
        trace.clear();
        if (CallSlot(target, 1) != 1 + n) trace.emplace_back("wrong return");
        return trace;
    }
    Trace_t Function()
    {
        trace.clear();
        if (CallFunction(function, 1) != 2 + n) trace.emplace_back("wrong return");
        return trace;
    }
};
template <int N> Case MakeCase()
{
    static TargetN<N> target;
    return { &target, *reinterpret_cast<void***>(&target), &TargetFunction<N>, N };
}

// Whether instance's own state has a detour on both targets of c.
bool Knows(KHook::IKHook* instance, const Case& c)
{
    return instance->FindOriginalVirtual(c.vtable, kSlotIndex) != c.vtable[kSlotIndex] &&
           instance->FindOriginal(reinterpret_cast<void*>(c.function)) != reinterpret_cast<void*>(c.function);
}

void* Open(const char* path, int flags)
{
    void* handle = dlopen(path, RTLD_NOW | flags);
    if (!handle) throw std::runtime_error(dlerror());
    return handle;
}
template <class F> F Sym(void* handle, const char* name)
{
    auto* symbol = dlsym(handle, name);
    if (!symbol) throw std::runtime_error(std::string("missing ") + name);
    return reinterpret_cast<F>(symbol);
}

struct Consumer
{
    void (*set_instance)(void*);
    void (*hook)(const char*, TraceFn, void**, int, void*);
    void (*unhook)();
    void* (*own_instance)() = nullptr;

    explicit Consumer(void* h)
        : set_instance(Sym<decltype(set_instance)>(h, "consumer_set_instance")), hook(Sym<decltype(hook)>(h, "consumer_hook")),
          unhook(Sym<decltype(unhook)>(h, "consumer_unhook"))
    {
        if (dlsym(h, "consumer_own_instance")) own_instance = Sym<decltype(own_instance)>(h, "consumer_own_instance");
    }
    void Hook(const char* name, const Case& c) { hook(name, &Trace, c.vtable, kSlotIndex, reinterpret_cast<void*>(c.function)); }
};

// The process as Proxy Mode under Metamod sees it. RTLD_GLOBAL is the worst case for symbol interposition.
struct World
{
    void* mmHandle = Open(FAKE_MM_PATH, RTLD_GLOBAL);
    KHook::IKHook* metamod = static_cast<KHook::IKHook*>(Sym<void* (*)()>(mmHandle, "fake_mm_detour_interface")());
    void (*mmShutdown)() = Sym<void (*)()>(mmHandle, "fake_mm_shutdown");
    Consumer plugin{ Open(CONSUMER_MM_PLUGIN_PATH, RTLD_GLOBAL) };
    Consumer core{ Open(CONSUMER_CORE_PATH, RTLD_GLOBAL) };
    KHook::IKHook* own = static_cast<KHook::IKHook*>(core.own_instance());

    World() { plugin.set_instance(metamod); } // Metamod's PLUGIN_SAVEVARS
};
World& TheWorld()
{
    static World* world = new World(); // never torn down in-process: Metamod's KHook would abort at exit
    return *world;
}

// Hook removal is asynchronous (KHook's delete thread).
Trace_t WaitForSlotTrace(Case& c, const Trace_t& expected)
{
    Trace_t got;
    for (int i = 0; i < 400; i++)
    {
        got = c.Slot();
        if (got == expected) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return got;
}

const Trace_t kOrigSlot{ "orig.slot" };
const Trace_t kOrigFunction{ "orig.function" };

// Exit-time scenarios, run in a child process.
int RunScenario(const std::string& name)
{
    if (name == "core-dlclose")
    {
        // Plugin Mode's meta unload: the core (with its unused own KHook) is dlclosed, then the server goes on.
        // The real core has STB_GNU_UNIQUE symbols, which make glibc keep it mapped untouched; consumer_core is built
        // without them (CMakeLists.txt), so this really unloads it and runs StopWorkers. Exit code 5: still mapped.
        void* core = Open(CONSUMER_CORE_PATH, RTLD_LOCAL);
        dlclose(core);
        return dlopen(CONSUMER_CORE_PATH, RTLD_NOW | RTLD_NOLOAD) ? 5 : 0;
    }
    auto& w = TheWorld();
    if (name == "metamod-khook-exit")
    {
        // A KHook copy that is never shut down: its worker threads are still joinable at exit.
        std::exit(0);
    }
    auto c = MakeCase<90>();
    w.plugin.Hook("mm", c);
    w.core.set_instance(w.own);
    w.core.Hook("core", c);
    c.Slot();
    c.Function();
    if (name == "own-khook-exit")
    {
        w.mmShutdown(); // Metamod shuts its KHook down on Disconnect; the own instance never is
        std::exit(0);
    }
    if (name == "metamod-shutdown-then-function")
    {
        w.mmShutdown();
        // Metamod's SafetyHook restored the function's original bytes over the core's outer detour.
        std::_Exit(c.Function() == kOrigFunction ? 0 : 3);
    }
    if (name == "metamod-shutdown-then-slot")
    {
        w.mmShutdown();
        c.Slot(); // the slot holds the core's detour, whose original is Metamod's freed detour
        std::_Exit(0);
    }
    return 2;
}

std::string self;
int SpawnScenario(const char* name)
{
    pid_t pid;
    const char* argv[] = { self.c_str(), "--scenario", name, nullptr };
    REQUIRE(posix_spawn(&pid, self.c_str(), nullptr, nullptr, const_cast<char**>(argv), environ) == 0);
    int status = 0;
    waitpid(pid, &status, 0);
    return status;
}

} // namespace

TEST_CASE("the same hook code runs against Metamod's or the own instance, chosen at runtime")
{
    auto& w = TheWorld();
    REQUIRE(w.metamod != nullptr);
    REQUIRE(w.own != nullptr);
    CHECK(w.metamod != w.own);

    auto viaMetamod = MakeCase<1>();
    w.core.set_instance(w.metamod);
    w.core.Hook("core", viaMetamod);
    CHECK(Knows(w.metamod, viaMetamod));
    CHECK_FALSE(Knows(w.own, viaMetamod));
    CHECK(viaMetamod.Slot() == Trace_t{ "core.slot.pre", "orig.slot", "core.slot.post" });
    CHECK(viaMetamod.Function() == Trace_t{ "core.function.pre", "orig.function", "core.function.post" });
    w.core.unhook();
    CHECK(WaitForSlotTrace(viaMetamod, kOrigSlot) == kOrigSlot);

    auto viaOwn = MakeCase<2>();
    w.core.set_instance(w.own);
    w.core.Hook("core", viaOwn);
    CHECK(Knows(w.own, viaOwn));
    CHECK_FALSE(Knows(w.metamod, viaOwn));
    CHECK(viaOwn.Slot() == Trace_t{ "core.slot.pre", "orig.slot", "core.slot.post" });
    CHECK(viaOwn.Function() == Trace_t{ "core.function.pre", "orig.function", "core.function.post" });
    w.core.unhook();
    CHECK(WaitForSlotTrace(viaOwn, kOrigSlot) == kOrigSlot);
}

TEST_CASE("two instances stack on one vtable slot and one function; the later one is outer")
{
    auto& w = TheWorld();
    w.core.set_instance(w.own);

    // Proxy Mode under Metamod: Metamod plugins hook in Load(), before the core starts.
    auto proxyOrder = MakeCase<3>();
    w.plugin.Hook("mm", proxyOrder);
    w.core.Hook("core", proxyOrder);
    CHECK(Knows(w.metamod, proxyOrder));
    CHECK(Knows(w.own, proxyOrder));
    CHECK(proxyOrder.Slot() == Trace_t{ "core.slot.pre", "mm.slot.pre", "orig.slot", "mm.slot.post", "core.slot.post" });
    CHECK(proxyOrder.Function() ==
          Trace_t{ "core.function.pre", "mm.function.pre", "orig.function", "mm.function.post", "core.function.post" });

    // A Metamod plugin loaded after the core (meta load) is outer.
    auto lateOrder = MakeCase<4>();
    w.core.Hook("core", lateOrder);
    w.plugin.Hook("mm", lateOrder);
    CHECK(lateOrder.Slot() == Trace_t{ "mm.slot.pre", "core.slot.pre", "orig.slot", "core.slot.post", "mm.slot.post" });
    CHECK(lateOrder.Function() ==
          Trace_t{ "mm.function.pre", "core.function.pre", "orig.function", "core.function.post", "mm.function.post" });

    // meta unload of the Metamod plugin leaves the core's hooks working, inner or outer.
    w.plugin.unhook();
    const Trace_t coreOnly{ "core.slot.pre", "orig.slot", "core.slot.post" };
    CHECK(WaitForSlotTrace(proxyOrder, coreOnly) == coreOnly);
    CHECK(proxyOrder.Function() == Trace_t{ "core.function.pre", "orig.function", "core.function.post" });
    CHECK(WaitForSlotTrace(lateOrder, coreOnly) == coreOnly);
    CHECK(lateOrder.Function() == Trace_t{ "core.function.pre", "orig.function", "core.function.post" });
    w.core.unhook();
}

TEST_CASE("negative control: unrenamed standalone KHook in the core misroutes calls past the instance pointer")
{
    auto& w = TheWorld();
    Consumer clash{ Open(CONSUMER_CLASH_PATH, RTLD_LOCAL) };
    auto* naive = static_cast<KHook::IKHook*>(clash.own_instance());

    auto c = MakeCase<5>();
    clash.set_instance(w.metamod); // Plugin Mode: should hook through Metamod's instance
    clash.Hook("clash", c);
    CHECK_FALSE(Knows(w.metamod, c)); // ...but Metamod's KHook never saw the hook
    CHECK(Knows(naive, c)); // the core's local KHook took it
}

TEST_CASE("exit: a KHook that is never shut down aborts; the own instance exits and unloads cleanly")
{
    int status = SpawnScenario("metamod-khook-exit");
    CHECK(WIFSIGNALED(status));
    CHECK(WTERMSIG(status) == SIGABRT); // std::thread's destructor on a joinable worker: std::terminate

    status = SpawnScenario("own-khook-exit");
    CHECK(WIFEXITED(status));
    CHECK(WEXITSTATUS(status) == 0);

    status = SpawnScenario("core-dlclose");
    CHECK(WIFEXITED(status));
    CHECK(WEXITSTATUS(status) == 0);
}

TEST_CASE("Metamod's KHook::Shutdown under the core's outer hooks: function hook lost, slot call crashes")
{
    // Observed, not desired: what follows if anything calls a shared target after Metamod's Disconnect (Proxy Mode).
    // Pinned as the hazard ticket 06 must avoid: nothing may call a shared target after Disconnect.
    int status = SpawnScenario("metamod-shutdown-then-function");
    CHECK(WIFEXITED(status));
    CHECK(WEXITSTATUS(status) == 0); // the core's function hook is gone, silently (exit code 3: it survived)

    status = SpawnScenario("metamod-shutdown-then-slot");
    CHECK(WIFSIGNALED(status));
    CHECK(WTERMSIG(status) == SIGSEGV);
}

int main(int argc, char** argv)
{
    self = argv[0];
    if (argc == 3 && std::strcmp(argv[1], "--scenario") == 0) return RunScenario(argv[2]);
    doctest::Context context(argc, argv);
    int result = context.run();
    std::_Exit(result); // skip exit-time teardown: the in-process Metamod stand-in is never shut down
}
