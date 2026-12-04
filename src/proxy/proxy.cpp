// CounterStrikeSharp's Proxy (Proxy Mode, GLOSSARY.md; Linux): the libserver.so in
// csgo/addons/counterstrikesharp/proxy/bin/linuxsteamrt64/ that the engine loads as the game DLL when gameinfo.gi lists
// `Game csgo/addons/counterstrikesharp/proxy` above `Game csgo`. It loads the real server next to the game, passes every
// interface through unchanged, and starts the core (csgo/addons/counterstrikesharp/bin/linuxsteamrt64) on the own host
// just before the server's Init.
//
// Imports nothing but libc and libdl (no SDK, no tier0, no libstdc++: built without exceptions, RTTI and thread-safe
// statics), so neither a game update's tier0 nor a C++ runtime can keep it from loading. It hooks only three slots that
// never moved, by vtable swap, before the interface pointer leaves CreateInterface:
//   ISource2ServerConfig::Connect (IAppSystem slot 0)  the engine factory
//   ISource2Server::Init          (IAppSystem slot 3)  start the core, then the real Init
//   ISource2Server::Shutdown      (IAppSystem slot 4)  stop the core, then the real Shutdown
// (hl2sdk-cs2 public/appframework/iappsystem.h; thunks are free functions taking `this` first, the member call ABI).
//
// Fails open: when the core is missing, cannot load, has another ABI version or fails to start, the boot checker's line
// (mode none, also in the status file) and one more line say why, and the server runs on without CounterStrikeSharp.
// With -css_fail_closed on the server's command line it stops the server instead, before the real Init (Fail).
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "core/host.h"
#include "core/loader_status.h"
#include "proxy/argument_matcher.h"
#include "proxy/slot_patch.h"
#include "proxy/strip_components.h"

#define PROXY_EXPORT extern "C" __attribute__((visibility("default")))

PROXY_EXPORT void* CreateInterface(const char* name, int* returnCode);

using namespace counterstrikesharp;

namespace {

constexpr int kConnectSlot = 0;
constexpr int kInitSlot = 3;
constexpr int kShutdownSlot = 4;
constexpr int kInitOk = 1; // InitReturnVal_t INIT_OK

char g_coreDirectory[PATH_MAX]; // .../csgo/addons/counterstrikesharp/bin/linuxsteamrt64
char g_gameDirectory[PATH_MAX]; // .../csgo
CreateInterfaceFn g_serverFactory;
CreateInterfaceFn g_engineFactory;
ICore* g_core;
int g_coreAbiVersion; // the core's, once its entry answered
bool g_coreStartTried;
SlotPatch g_connect, g_init, g_shutdown;

// One line on stderr and, through tier0's Msg (loaded long before the game DLL), in the server console and its log.
void Log(const char* format, ...)
{
    char line[1024];
    const int prefix = snprintf(line, sizeof(line), "[CounterStrikeSharp] ");
    va_list args;
    va_start(args, format);
    vsnprintf(line + prefix, sizeof(line) - prefix, format, args);
    va_end(args);

    using MsgFn = void (*)(const char* format, ...);
    void* tier0 = dlopen("libtier0.so", RTLD_NOW | RTLD_NOLOAD);
    const auto msg = tier0 ? reinterpret_cast<MsgFn>(dlsym(tier0, "Msg")) : nullptr;
    fprintf(stderr, "%s\n", line);
    if (msg) msg("%s\n", line);
}

// Loads the real server once: csgo/bin/linuxsteamrt64/libserver.so, by absolute path derived from the Proxy's own
// location (never the working directory). Then pins the Proxy, whose thunks may stay in the server's vtables, and only
// then: Metamod's loader unloads a game DLL candidate that serves no interface (it falls back to the next `Game` path,
// Plugin Mode), and a Bootstrap takes a loaded Proxy for Proxy Mode.
bool LoadServer()
{
    if (g_serverFactory) return true;

    Dl_info self{};
    char path[PATH_MAX], cwd[PATH_MAX];
    if (!dladdr(reinterpret_cast<void*>(&LoadServer), &self) || !self.dli_fname)
    {
        Log("Proxy Mode: could not locate the Proxy library");
        return false;
    }
    const int length = self.dli_fname[0] == '/'
                           ? snprintf(path, sizeof(path), "%s", self.dli_fname)
                           : snprintf(path, sizeof(path), "%s/%s", getcwd(cwd, sizeof(cwd)) ? cwd : ".", self.dli_fname);
    if (length >= static_cast<int>(sizeof(path)))
    {
        Log("Proxy Mode: the Proxy's path is too long: %s", self.dli_fname);
        return false;
    }

    // <csgo>/addons/counterstrikesharp/proxy/bin/linuxsteamrt64/libserver.so; the core is in
    // <csgo>/addons/counterstrikesharp/bin/linuxsteamrt64 (shorter than path, which went through proxy/ too).
    snprintf(g_coreDirectory, sizeof(g_coreDirectory), "%s", path);
    snprintf(g_gameDirectory, sizeof(g_gameDirectory), "%s", path);
    if (!StripComponents(g_coreDirectory, 4) || !StripComponents(g_gameDirectory, 6))
    {
        Log("Proxy Mode: the Proxy is not in csgo/addons/<name>/proxy/bin/linuxsteamrt64: %s", path);
        return false;
    }
    strcat(g_coreDirectory, "/bin/linuxsteamrt64");
    // Shorter than path, which went through linuxsteamrt64/libserver.so already.
    char server[PATH_MAX];
    if (snprintf(server, sizeof(server), "%s/bin/linuxsteamrt64/libserver.so", g_gameDirectory) >= static_cast<int>(sizeof(server)))
        return false;
    void* lib = dlopen(server, RTLD_NOW);
    const auto factory = lib ? reinterpret_cast<CreateInterfaceFn>(dlsym(lib, "CreateInterface")) : nullptr;
    if (!factory || factory == &CreateInterface)
    {
        Log("Proxy Mode: could not load the game server %s: %s", server,
            !lib      ? dlerror()
            : factory ? "it is the Proxy itself"
                      : "it has no CreateInterface");
        if (factory) dlclose(lib); // the reference this dlopen added to the Proxy
        return false;
    }
    dlopen(path, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
    g_serverFactory = factory;
    return true;
}

// Feeds the process's own command line to matcher, as the Proxy imports nothing from tier0 (its CommandLine()) and
// parses no config files. False with errno when it cannot be read.
bool ReadArguments(ArgumentMatcher& matcher)
{
    FILE* file = fopen("/proc/self/cmdline", "re");
    if (!file) return false;
    for (int c; (c = getc(file)) != EOF;)
        matcher.Feed(static_cast<char>(c));
    fclose(file);
    return true;
}

// Whether the server was launched with -css_fail_closed.
bool FailClosed()
{
    ArgumentMatcher matcher("-css_fail_closed");
    if (ReadArguments(matcher)) return matcher.Found();
    Log("Proxy Mode: could not read /proc/self/cmdline (%s), -css_fail_closed is not checked", strerror(errno));
    return false;
}

// The boot checker's line and status file (core/loader_status.h) for a core that does not run, in the core's root
// directory (<csgo>/addons/counterstrikesharp, or +css_basepath's), so there is one status file. What the core would
// add (Metamod loaded, the gameinfo.gi line) stays unknown: the Proxy parses no files.
void ReportFailure(const char* reason)
{
    const LoaderStatus status{ "none", -1, GameinfoLine::Unknown, reason, kCoreAbiVersion, g_coreAbiVersion };
    char line[1024], basePath[PATH_MAX] = "/addons/counterstrikesharp", root[PATH_MAX];
    FormatLoaderStatus(status, line, sizeof(line));
    Log("%s", line);
    ArgumentMatcher matcher("+css_basepath", basePath, sizeof(basePath));
    ReadArguments(matcher);
    if (snprintf(root, sizeof(root), "%s%s%s", g_gameDirectory, basePath[0] == '/' ? "" : "/", basePath) >=
            static_cast<int>(sizeof(root)) ||
        !WriteLoaderStatus(root, status))
        Log("Proxy Mode: could not write %s/%s", root, kLoaderStatusFile);
}

// CounterStrikeSharp will not run: by default the server runs on without it (fail open). With -css_fail_closed (a
// tournament never runs a match without its plugins) the server stops before the real Init, with exit code 1. Like the
// core's FailMode crash: no destructors or exit handlers, the process is mid load and the game's teardown is not safe.
void Fail(const char* reason)
{
    ReportFailure(reason);
    if (!FailClosed()) return Log("Proxy Mode: CounterStrikeSharp is not loaded, the server runs without it: %s", reason);
    Log("Proxy Mode: CounterStrikeSharp is not loaded and -css_fail_closed is set, stopping the server: %s", reason);
    fflush(nullptr);
    _exit(1);
}

bool MakeWritable(void** slot)
{
    const auto page = static_cast<uintptr_t>(sysconf(_SC_PAGESIZE));
    return mprotect(reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(slot) & ~(page - 1)), page, PROT_READ | PROT_WRITE) == 0;
}

void Patch(SlotPatch& patch, void* iface, int index, void* thunk)
{
    void** vtable = *static_cast<void***>(iface);
    if (patch.slot) return;
    if (!MakeWritable(&vtable[index]))
    {
        char reason[64];
        snprintf(reason, sizeof(reason), "could not make vtable slot %d writable", index);
        return Fail(reason);
    }
    patch.Install(vtable, index, thunk);
}

void Restore(SlotPatch& patch)
{
    if (patch.slot && MakeWritable(patch.slot)) patch.Restore();
}

void StartCore()
{
    char path[PATH_MAX], error[512];
    if (snprintf(path, sizeof(path), "%s/counterstrikesharp_core.so", g_coreDirectory) >= static_cast<int>(sizeof(path)))
        return Fail("the core's path is too long");
    // Never unloaded, also after a failed start (as in Plugin Mode): it may have started threads or the .NET runtime.
    void* lib = dlopen(path, RTLD_NOW);
    if (!lib)
    {
        snprintf(error, sizeof(error), "could not load the core: %s", dlerror());
        return Fail(error);
    }
    const auto entry = reinterpret_cast<CoreEntryFn>(dlsym(lib, "CounterStrikeSharpCore"));
    if (!entry)
    {
        snprintf(error, sizeof(error), "%.400s has no CounterStrikeSharpCore export", path);
        return Fail(error);
    }
    ICore* core = GetCore(entry, error, sizeof(error), &g_coreAbiVersion);
    if (!core) return Fail(error);
    if (!g_engineFactory) return Fail("the engine never called ISource2ServerConfig::Connect");

    const ProxyServices services{ g_engineFactory, g_serverFactory, g_gameDirectory };
    if (!core->StartOnOwnHost(services, error, sizeof(error)))
    {
        char reason[sizeof(error) + 64];
        snprintf(reason, sizeof(reason), "the core failed to start: %s", error[0] ? error : "see its log");
        return Fail(reason);
    }
    g_core = core;
    Log("Proxy Mode: CounterStrikeSharp core started (ABI version %d)", kCoreAbiVersion);
}

bool Connect(void* self, CreateInterfaceFn factory)
{
    g_engineFactory = factory;
    const auto original = reinterpret_cast<bool (*)(void*, CreateInterfaceFn)>(g_connect.original);
    Restore(g_connect);
    return original(self, factory);
}

int Init(void* self)
{
    const auto original = reinterpret_cast<int (*)(void*)>(g_init.original);
    Restore(g_init);
    // Once, also when the slot could not be restored (another hooker on top keeps calling this thunk).
    const bool first = !g_coreStartTried;
    if (first)
    {
        g_coreStartTried = true;
        StartCore();
    }
    const int result = original(self);
    // As Metamod notifies its plugins: after the server's Init succeeded, once. Under Metamod the core waits for the
    // Bootstrap's call too (AllPluginsLoadedGate), which comes after this one.
    if (first && g_core && result == kInitOk) g_core->OnAllPluginsLoaded();
    return result;
}

void Shutdown(void* self)
{
    const auto original = reinterpret_cast<void (*)(void*)>(g_shutdown.original);
    Restore(g_shutdown);
    if (g_core)
    {
        g_core->Stop();
        g_core = nullptr;
        Log("Proxy Mode: CounterStrikeSharp core stopped");
    }
    original(self);
}

} // namespace

// The game DLL's only export the engine (or Metamod's loader) asks for: every request goes to the real server unchanged.
PROXY_EXPORT void* CreateInterface(const char* name, int* returnCode)
{
    if (!LoadServer())
    {
        if (returnCode) *returnCode = 1; // IFACE_FAILED
        return nullptr;
    }
    void* iface = g_serverFactory(name, returnCode);
    if (!iface) return iface;
    if (strncmp(name, "Source2ServerConfig", 19) == 0)
    {
        Patch(g_connect, iface, kConnectSlot, reinterpret_cast<void*>(&Connect));
    }
    else if (strncmp(name, "Source2Server", 13) == 0 && name[13] >= '0' && name[13] <= '9')
    {
        Patch(g_init, iface, kInitSlot, reinterpret_cast<void*>(&Init));
        Patch(g_shutdown, iface, kShutdownSlot, reinterpret_cast<void*>(&Shutdown));
    }
    return iface;
}

// The double-load guard's marker: its presence on a loaded Proxy (dlopen RTLD_NOLOAD + dlsym) means Proxy Mode, since a
// Proxy stays loaded only once it serves the real server (LoadServer), and the Bootstrap (mm_plugin.cpp) then hands the
// core Metamod's API instead of starting it. Its value is the core the Proxy runs, or null while it runs none: also while
// Metamod loads its plugins, since Metamod's loader thunk is outer and runs them before this Init thunk, so a Bootstrap
// tests presence, not the value.
PROXY_EXPORT ICore* CounterStrikeSharpProxyCore() { return g_core; }
