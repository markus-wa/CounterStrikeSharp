#include "core/own_host.h"

#include <dlfcn.h>
#include <cstdio>
#include <string>

#include "core/own_khook.h"

namespace counterstrikesharp {
namespace {

class OwnHostImpl final : public IHost
{
  public:
    explicit OwnHostImpl(const ProxyServices& services)
        : m_engineFactory(services.engineFactory), m_serverFactory(services.serverFactory), m_gameDirectory(services.gameDirectory)
    {
    }

    CreateInterfaceFn EngineFactory() override { return m_engineFactory; }
    CreateInterfaceFn ServerFactory() override { return m_serverFactory; }
    KHook::IKHook* KHookInstance() override { return static_cast<KHook::IKHook*>(OwnKHookInstance()); }

    void ConsolePrint(const char* message) override
    {
        using MsgFn = void (*)(const char* format, ...);
        static const auto msg = [] {
            void* tier0 = dlopen("libtier0.so", RTLD_NOW | RTLD_NOLOAD);
            return tier0 ? reinterpret_cast<MsgFn>(dlsym(tier0, "Msg")) : nullptr;
        }();
        if (msg) msg("%s", message);
        else
            fputs(message, stdout);
    }

    const char* GameDirectory() override { return m_gameDirectory.c_str(); }

    // shortcut: no Metamod API in Proxy Mode yet, so MetaFactory finds nothing; the Bootstrap hands it over in ticket 06.
    void* MetaFactory(const char*) override { return nullptr; }

  private:
    CreateInterfaceFn m_engineFactory;
    CreateInterfaceFn m_serverFactory;
    std::string m_gameDirectory;
};

} // namespace

IHost& OwnHost(const ProxyServices& services)
{
    static auto* host = new OwnHostImpl(services); // leaked: see the header
    return *host;
}

} // namespace counterstrikesharp
