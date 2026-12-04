#include "core/core.h"

#include <cstdio>
#include <fstream>
#include <sstream>

#include "convar.h"
#include "core/detours.h"
#include "core/coreconfig.h"
#include "core/core_bindings.h"
#include "core/core_self_tests.h"
#include "core/core_gamedata.h"
#include "core/game_system.h"
#include "core/gameconfig.h"
#include "core/global_listener.h"
#include "core/loader_status.h"
#include "core/log.h"
#ifndef _WIN32
#include "core/fast_exit.h"
#include "core/own_host.h"
#endif
#include "core/slot_binding_keys.h"
#include "core/slot_hooks.h"
#include "core/tier0_shim.h"
#include "core/verified_cvar.h"
#include "core/managers/con_command_manager.h"
#include "core/managers/entity_manager.h"
#include "core/tick_scheduler.h"
#include "core/timer_system.h"
#include "core/utils.h"
#include "entity2/entitysystem.h"
#include "engine2/igameeventsystem.h"
#include "interfaces/cs2_interfaces.h"
#include "engine2/inetworkgameserver.h"
#include "scripting/callback_manager.h"
#include "scripting/dotnet_host.h"
#include "scripting/script_engine.h"
#include "tier0/vprof.h"
#include "tier0/icommandline.h"
#include "tier0/utlstringtoken.h"

DLL_IMPORT ICommandLine* CommandLine();

counterstrikesharp::GlobalClass* counterstrikesharp::GlobalClass::head = nullptr;

// TODO: Workaround for windows, we __MUST__ have COUNTERSTRIKESHARP_API to handle it.
// like on windows it should be `extern "C" __declspec(dllexport)`, on linux it should be anything else.
DLL_EXPORT void InvokeNative(counterstrikesharp::fxNativeContext& context)
{
    if (context.nativeIdentifier == 0) return;

    if (context.nativeIdentifier != counterstrikesharp::hash_string_const("QUEUE_TASK_FOR_FRAME") &&
        context.nativeIdentifier != counterstrikesharp::hash_string_const("GET_SCHEMA_OFFSET") &&
        counterstrikesharp::globals::gameThreadId != std::this_thread::get_id())
    {
        counterstrikesharp::ScriptContextRaw scriptContext(context);
        scriptContext.ThrowNativeError("Invoked on a non-main thread");

        CSSHARP_CORE_CRITICAL("Native {:x} was invoked on a non-main thread", context.nativeIdentifier);
        return;
    }

    counterstrikesharp::ScriptEngine::InvokeNative(context);
}

// The KHook instance every hook of the core goes through (khook.hpp's forwarding functions): the Host's, set at Start
// before the first hook and never switched while hooks are live.
namespace KHook {
IKHook* __exported__khook = nullptr;
}

DLL_EXPORT counterstrikesharp::ICore* CounterStrikeSharpCore(int hostAbiVersion, int* coreAbiVersion)
{
    *coreAbiVersion = counterstrikesharp::kCoreAbiVersion;
    if (hostAbiVersion != counterstrikesharp::kCoreAbiVersion) return nullptr;
    static counterstrikesharp::Core core;
    return &core;
}

namespace counterstrikesharp {

static ScriptCallback* on_activate_callback;
static ScriptCallback* on_map_end_callback;
static ScriptCallback* on_metamod_all_plugins_loaded_callback;
static ScriptCallback* on_all_plugins_loaded_callback;

// The tier0 shim resolved every row at load: refuses start, naming each missing symbol, before any tier0 call.
static bool Tier0Complete(IHost& host, char* error, size_t maxlen)
{
    const std::string& missing = tier0::Boot().missing;
    if (missing.empty()) return true;
    // The caller's error buffer (Metamod's) cuts the line after one or two symbols: then the console gets all of it.
    if (missing.size() >= maxlen) host.ConsolePrint((missing + "\n").c_str());
    snprintf(error, maxlen, "%s", missing.c_str());
    return false;
}

bool Core::StartOnOwnHost(const ProxyServices& services, char* error, size_t maxlen)
{
#ifdef _WIN32
    snprintf(error, maxlen, "Proxy Mode is not supported on Windows yet"); // shortcut: Linux only, until the Windows Proxy (ticket 13)
    return false;
#else
    if (!Tier0Complete(OwnHost(services), error, maxlen)) return false;
    ResetOwnWritePath(services);
    if (!Start(OwnHost(services), error, maxlen)) return false;
    HookOwnLevelEvents(*this);
    return true;
#endif
}

void Core::AttachMetamod(IHost* metamodHost)
{
    m_allPluginsLoaded.SetMetamodAttached(metamodHost != nullptr);
#ifndef _WIN32 // the own host is Linux only, and so is the Proxy that makes the Bootstrap call this
    SetOwnHostMetamod(metamodHost);
#endif
}

// The boot checker: how the core was loaded and why, as one log line (a warning too on a wrong gameinfo.gi line order)
// and the status file. Reads gameinfo.gi, never writes it.
static void ReportLoaderStatus(IHost& host)
{
    const bool proxyMode = host.Mode() == HostMode::Proxy, metamodLoaded = host.IsMetamodLoaded();
    std::ifstream file(utils::GameDirectory() + "/gameinfo.gi", std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    const GameinfoLine line = file.is_open() ? ParseGameinfo(text.str().c_str()) : GameinfoLine::Unknown;
    const char* reason = LoaderReason(proxyMode, metamodLoaded, line);
    const int proxyAbiVersion = proxyMode ? kCoreAbiVersion : 0; // the Proxy only starts a core of its own version
    const LoaderStatus status{ proxyMode ? "proxy" : "plugin", metamodLoaded, line, reason, proxyAbiVersion, kCoreAbiVersion };
    char message[1024];
    FormatLoaderStatus(status, message, sizeof(message));
    CSSHARP_CORE_INFO("{}", message);
    if (const char* warning = LoaderWarning(line)) CSSHARP_CORE_WARN("{}", warning);
    const std::string root = utils::GetRootDirectory();
    if (!WriteLoaderStatus(root.c_str(), status)) CSSHARP_CORE_WARN("Could not write {}/{}", root, kLoaderStatusFile);
}

bool Core::Start(IHost& host, char* error, size_t maxlen)
{
    if (m_running)
    {
        snprintf(error, maxlen, "CounterStrikeSharp is already running in this process (Proxy and Plugin Mode at once, or loaded again?)");
        return false;
    }
    if (m_stopped)
    {
        snprintf(error, maxlen, "CounterStrikeSharp was stopped and cannot start again in this process; restart the server instead");
        return false;
    }
    if (!Tier0Complete(host, error, maxlen)) return false;
    KHook::__exported__khook = host.KHookInstance();
    struct LoadGuard
    {
        bool succeeded = false;
        ~LoadGuard()
        {
            if (!succeeded)
            {
                StopGamedataPoll();
                HookSet::ClearAll();
                DynamicHook::ShutdownAll();
            }
        }
    } guard;
    try
    {
        globals::host = &host;
        globals::gameThreadId = std::this_thread::get_id();

        Log::Init();

        CSSHARP_CORE_INFO("Initializing with command line: {}", CommandLine()->GetCmdLine());
        const char* basePath = CommandLine()->ParmValue(CUtlStringToken("+css_basepath"), "/addons/counterstrikesharp");

        const auto find = [&]<class T>(T*& out, CreateInterfaceFn factory, const char* name, bool anyVersion) {
            out = static_cast<T*>(FindInterface(factory, name, anyVersion));
            if (!out && error && maxlen) snprintf(error, maxlen, "Could not find interface: %s", name);
            return out != nullptr;
        };
        const CreateInterfaceFn Engine = host.EngineFactory(), Server = host.ServerFactory();
        constexpr bool current = false, any = true;
        if (!find(globals::engineServer2, Engine, SOURCE2ENGINETOSERVER_INTERFACE_VERSION, current) ||
            !find(globals::engine, Engine, INTERFACEVERSION_VENGINESERVER, current) ||
            !find(globals::cvars, Engine, CVAR_INTERFACE_VERSION, current) ||
            !find(g_pGameResourceServiceServer, Engine, GAMERESOURCESERVICESERVER_INTERFACE_VERSION, current) ||
            !find(globals::server, Server, INTERFACEVERSION_SERVERGAMEDLL, any) ||
            !find(globals::serverGameClients, Server, INTERFACEVERSION_SERVERGAMECLIENTS, any) ||
            !find(globals::networkServerService, Engine, NETWORKSERVERSERVICE_INTERFACE_VERSION, any) ||
            !find(globals::schemaSystem, Engine, SCHEMASYSTEM_INTERFACE_VERSION, any) ||
            !find(globals::gameEventSystem, Engine, GAMEEVENTSYSTEM_INTERFACE_VERSION, any) ||
            !find(globals::engineServiceManager, Engine, ENGINESERVICEMGR_INTERFACE_VERSION, any) ||
            !find(globals::networkMessages, Engine, NETWORKMESSAGES_INTERFACE_VERSION, any) ||
            !find(globals::gameEntities, Server, SOURCE2GAMEENTITIES_INTERFACE_VERSION, any))
            return false;
        g_pCVar = globals::cvars;
        g_pSource2GameEntities = globals::gameEntities;
        interfaces::pGameResourceServiceServer = (CGameResourceService*)g_pGameResourceServiceServer;

        if (utils::RelativeDirectory(std::string(basePath)) == "NotFound")
        {
            CSSHARP_CORE_ERROR("Invalid base path: {}", basePath);
            return false;
        }
        CSSHARP_CORE_INFO("Current root directory: {}", utils::GetRootDirectory());
        // In Proxy Mode under Metamod, the Bootstrap has handed Metamod's API over before this start.
        ReportLoaderStatus(host);

        auto coreconfig_path = std::string(utils::ConfigsDirectory() + "/core");
        globals::coreConfig = new CCoreConfig(coreconfig_path);
        char coreconfig_error[255] = "";

        if (!globals::coreConfig->Init(coreconfig_error, sizeof(coreconfig_error)))
        {
            CSSHARP_CORE_ERROR("Could not read \'{}\'. Error: {}", coreconfig_path, coreconfig_error);
            return false;
        }

        CSSHARP_CORE_INFO("CoreConfig loaded.");

        std::string gamedata_error;
        if (!LoadCoreGamedata(gamedata_error))
        {
            CSSHARP_CORE_ERROR("{}", gamedata_error);
            return false;
        }

        globals::Initialize();
        bindings::ResolveCoreBindings();
        // From here on every ICvar call (ours and the SDK's ConVar/ConCommand code) goes through verified slots.
        ICvar* const verifiedCvar = bindings::VerifiedCvar(globals::cvars);
        g_pCVar = verifiedCvar;
        // Before anything registers a ConVar or command, or builds KeyValues; the others report on the first frame or entity.
        bindings::RunBootSelfTests(verifiedCvar);
        globals::InitializeHooks();

        CSSHARP_CORE_INFO("Globals loaded.");

        CALL_GLOBAL_LISTENER(OnAllInitialized());

        on_activate_callback = globals::callbackManager.CreateCallback("OnMapStart");
        on_map_end_callback = globals::callbackManager.CreateCallback("OnMapEnd");
        on_metamod_all_plugins_loaded_callback = globals::callbackManager.CreateCallback("OnMetamodAllPluginsLoaded");
        on_all_plugins_loaded_callback = globals::callbackManager.CreateCallback("OnAllPluginsLoaded");
        StartGamedataPoll();

        // By the slot index the boot Vtable Check verified. Disabled game-frame: no ticks, timers or frame tasks; the
        // server keeps running and the startup report names the failed Binding.
        if (bindings::ShouldRegisterHooks(bindings::features::GameFrame, "GameFrame hook"))
            HookSlot(m_hooks, SlotMethod{ bindings::slots::ISource2Server_GameFrame, &IServerGameDLL::GameFrame }, globals::server, this,
                     nullptr, &Core::Hook_GameFrame);
        // Never-moved interfaces, hooked by verified slot index too. Disabled startup: no entity system or OnMapStart;
        // disabled loop-mode: game event hooks registered before the game loop are never flushed (game-events needs it).
        if (bindings::ShouldRegisterHooks(bindings::features::Startup, "StartupServer hook"))
            HookSlot(m_hooks, SlotMethod{ bindings::slots::INetworkServerService_StartupServer, &INetworkServerService::StartupServer },
                     globals::networkServerService, this, nullptr, &Core::Hook_StartupServer);
        if (bindings::ShouldRegisterHooks(bindings::features::LoopMode, "loop mode hooks"))
        {
            HookSlot(m_hooks, SlotMethod{ bindings::slots::IEngineServiceMgr_RegisterLoopMode, &IEngineServiceMgr::RegisterLoopMode },
                     globals::engineServiceManager, this, &Core::Hook_RegisterLoopMode, nullptr);
            HookSlot(m_hooks, SlotMethod{ bindings::slots::IEngineServiceMgr_FindService, &IEngineServiceMgr::FindService },
                     globals::engineServiceManager, this, nullptr, &Core::Hook_FindService);
        }

        // Gated with the CGameEventManager_Init hook in globals::InitializeHooks (which logs when game events are disabled).
        if (bindings::IsEngineFeatureAvailable(bindings::features::GameEvents))
            HookSlotVTable(
                m_hooks, SlotMethod{ bindings::slots::IGameEventManager2_LoadEventsFromFile, &IGameEventManager2::LoadEventsFromFile },
                reinterpret_cast<void**>(bindings::GetBindingAddress("CGameEventManager")), this, &Core::Hook_LoadEventsFromFile, nullptr);

#ifndef _WIN32
        // Before .NET starts, so that its exit handlers (ProcessExit, the managed log flush) run before the fast exit.
        if (!InstallFastExit()) CSSHARP_CORE_WARN("Could not install the fast exit at quit: the server may hang at quit");
#endif

        // .NET failing to start is fatal (ADR-0002): CounterStrikeSharp refuses to load. Undo what the managers registered
        // with the engine; the guard removes every hook. Before the game system, which cannot be taken out again.
        if (!globals::dotnetManager.Initialize())
        {
            CSSHARP_CORE_ERROR("Failed to initialize .NET runtime, CounterStrikeSharp will not load");
            CALL_GLOBAL_LISTENER(OnShutdown());
            snprintf(error, maxlen, "Failed to initialize .NET runtime");
            return false;
        }

        // A disabled cssharp.server/game-system-events is reported with the other Engine Features, not here.
        if (InitGameSystems())
        {
            CSSHARP_CORE_INFO("Initialized GameSystem.");
        }

        CSSHARP_CORE_INFO("Hooks added.");

        // Used by Metamod Console Commands. The SDK aborts the process if a registration fails, so on a disabled
        // add-command (its ICvar Slot Bindings) our own console commands are not registered.
        g_pCVar = verifiedCvar;
        if (bindings::IsEngineFeatureAvailable(bindings::features::AddCommand))
            ConVar_Register(FCVAR_RELEASE | FCVAR_CLIENT_CAN_EXECUTE | FCVAR_GAMEDLL);
        else
            CSSHARP_CORE_WARN("{}, not registering core console commands", bindings::DescribeUnavailable(bindings::features::AddCommand));

        guard.succeeded = true;
        m_running = true;
        return true;
    }
    catch (const std::exception& exception)
    {
        snprintf(error, maxlen, "Failed to initialize CounterStrikeSharp hooks: %s", exception.what());
        return false;
    }
}

KHook::Return<void>
Core::Hook_StartupServer(INetworkServerService* hookThis, const GameSessionConfiguration_t& config, ISource2WorldSession*, const char*)
{
    globals::entitySystem = GameEntitySystem();
    if (bindings::ShouldRegisterHooks(bindings::features::EntityLifecycleEvents, "entity listener"))
        globals::entitySystem->AddListenerEntity(&globals::entityManager.entityListener);

    globals::timerSystem.OnStartupServer();

    // Null while cssharp.server/global-vars is disabled: the map name is unknown, the entity system still starts.
    const auto* globalVars = globals::getGlobalVars();
    on_activate_callback->ScriptContext().Reset();
    on_activate_callback->ScriptContext().Push(globalVars ? globalVars->mapname.ToCStr() : "");
    on_activate_callback->Execute();
    return { KHook::Action::Ignore };
}

bool Core::CanStop(char* error, size_t maxlen)
{
    // While the server runs, either signal holds: the game system is registered from Start until the engine shuts it down
    // with the server (CGameSystem::Shutdown), and `meta unload` is a console command inside our DispatchConCommand hook,
    // whose removal in Stop would wait for that very call to return.
    // shortcut: with cssharp.server/game-system-events and cssharp.commands/console-dispatch both disabled neither holds, so
    // `meta unload` stops the core while the server runs (Start refuses it again); refuse on another signal once one exists.
    if (!CGameSystem::sm_Factory && !globals::conCommandManager.IsDispatching()) return true;
    snprintf(error, maxlen, "CounterStrikeSharp cannot be unloaded while the server runs; restart the server instead");
    return false;
}

void Core::Stop()
{
    CSSHARP_CORE_INFO("Stopping CounterStrikeSharp");
    m_running = false;
    m_stopped = true;
    StopGamedataPoll();
    HookSet::ClearAll();
    globals::ShutdownHooks();
    DynamicHook::ShutdownAll();
    {
        CALL_GLOBAL_LISTENER(OnShutdown());
    }

    globals::callbackManager.ReleaseCallback(on_activate_callback);
    globals::callbackManager.ReleaseCallback(on_map_end_callback);
    globals::callbackManager.ReleaseCallback(on_metamod_all_plugins_loaded_callback);
    globals::callbackManager.ReleaseCallback(on_all_plugins_loaded_callback);
#ifndef _WIN32
    ArmFastExit();
#endif
}

void Core::OnAllPluginsLoaded()
{
    // Not running: the Bootstrap forwards Metamod's call also when the Proxy failed open.
    if (!m_running || !m_allPluginsLoaded.Call()) return;
    /* This is where we'd do stuff that relies on the mod or other plugins
     * being initialized (for example, cvars added and events registered).
     */
    // The managed OnMetamodAllPluginsLoaded listener and its alias OnAllPluginsLoaded.
    for (auto* callback : { on_metamod_all_plugins_loaded_callback, on_all_plugins_loaded_callback })
    {
        callback->ScriptContext().Reset();
        callback->Execute();
    }

    if (globals::entityManager.Func_OnTakeDamage)
    {
        globals::entityManager.Func_OnTakeDamage->AddHook(&OnTakeDamageProxy);
    }
}

KHook::Return<void> Core::Hook_GameFrame(IServerGameDLL* hookThis, bool simulating, bool bFirstTick, bool bLastTick)
{
    /**
     * simulating:
     * ***********
     * true  | game is ticking
     * false | game is not ticking
     */
    // VPROF_BUDGET("CS#::Hook_GameFrame", "CS# On Frame");
    DynamicHook::CollectRetired();
    bindings::RunFrameSelfTests(simulating);
    globals::timerSystem.OnGameFrame(simulating);

    // Tick-scheduled tasks need the tick count: none run while cssharp.server/global-vars is disabled.
    const auto* globalVars = globals::getGlobalVars();
    if (globalVars == nullptr) return { KHook::Action::Ignore };
    auto callbacks = globals::tickScheduler.getCallbacks(globalVars->tickcount);
    if (callbacks.size() > 0)
    {
        CSSHARP_CORE_TRACE("Executing frame specific tasks of size: {0} on tick number {1}", callbacks.size(), globalVars->tickcount);

        for (auto& callback : callbacks)
        {
            callback();
        }
    }
    return { KHook::Action::Ignore };
}

// Potentially might not work
void Core::OnLevelStart(const char* pMapName)
{
    CSSHARP_CORE_TRACE("name={0},mapname={1}", "LevelInit", pMapName);

    m_has_level_initialized = true;
}

KHook::Return<void> Core::Hook_RegisterLoopMode(IEngineServiceMgr* hookThis,
                                                const char* pszLoopModeName,
                                                ILoopModeFactory* pLoopModeFactory,
                                                void** ppGlobalPointer)
{
    if (strcmp(pszLoopModeName, "game") == 0)
    {
        if (!globals::gameLoopInitialized) globals::gameLoopInitialized = true;

        CALL_GLOBAL_LISTENER(OnGameLoopInitialized());
    }
    return { KHook::Action::Ignore };
}

KHook::Return<IEngineService*> Core::Hook_FindService(IEngineServiceMgr* hookThis, const char* serviceName)
{
    return { KHook::Action::Ignore };
}

KHook::Return<int> Core::Hook_LoadEventsFromFile(IGameEventManager2* hookThis, const char* filename, bool bSearchAll)
{
    ExecuteOnce(globals::gameEventManager = hookThis);

    return { KHook::Action::Ignore, 0 };
}

void Core::OnLevelEnd()
{
    CSSHARP_CORE_TRACE("name={0}", "LevelShutdown");

    if (!m_has_level_initialized)
    {
        return;
    }

    m_has_level_initialized = false;

    if (on_map_end_callback && on_map_end_callback->GetFunctionCount())
    {
        on_map_end_callback->ScriptContext().Reset();
        on_map_end_callback->Execute();
    }
}

} // namespace counterstrikesharp
