// A first-party Metamod plugin for eng/e2e/cases/coexistence.sh: it stands in for Metamod plugins such as CS2Fixes,
// hooking the slots CounterStrikeSharp hooks too (ISource2Server::GameFrame, IServerGameClients::ClientCommand) through
// Metamod's KHook, and prints each hook it runs for a `css_coexist_*` client command and the frame after it. The case
// reads the order of these lines and CounterStrikeSharp's to tell whose hooks are outer.

#include <ISmmPlugin.h>
#include <engine2/isource2server.h>

#include <cstring>

PLUGIN_GLOBALVARS();

namespace {

class Fixture final : public ISmmPlugin, public IMetamodListener
{
  public:
    Fixture()
        : m_gameFrame(&IServerGameDLL::GameFrame, this, &Fixture::GameFramePre, &Fixture::GameFramePost),
          m_clientCommand(&IServerGameClients::ClientCommand, this, &Fixture::ClientCommandPre, &Fixture::ClientCommandPost)
    {
    }

    bool Load(PluginId id, ISmmAPI* ismm, char* error, size_t maxlen, bool late) override
    {
        PLUGIN_SAVEVARS();
        GET_V_IFACE_ANY(GetServerFactory, m_server, IServerGameDLL, INTERFACEVERSION_SERVERGAMEDLL);
        GET_V_IFACE_ANY(GetServerFactory, m_clients, IServerGameClients, INTERFACEVERSION_SERVERGAMECLIENTS);
        ismm->AddListener(this, this);
        m_gameFrame.Add(m_server);
        m_clientCommand.Add(m_clients);
        META_CONPRINTF("[MMFixture] Load (late %d): hooked GameFrame (slot %d) and ClientCommand (slot %d)\n", late,
                       KHook::GetVtableIndex(&IServerGameDLL::GameFrame), KHook::GetVtableIndex(&IServerGameClients::ClientCommand));
        return true;
    }

    bool Unload(char* error, size_t maxlen) override
    {
        m_gameFrame.Remove(m_server);
        m_clientCommand.Remove(m_clients);
        META_CONPRINTF("[MMFixture] Unload\n");
        return true;
    }

    void OnLevelInit(const char* map, const char*, const char*, const char*, bool, bool) override
    {
        META_CONPRINTF("[MMFixture] OnLevelInit %s\n", map);
    }

    void OnLevelShutdown() override { META_CONPRINTF("[MMFixture] OnLevelShutdown\n"); }

    KHook::Return<void> GameFramePre(IServerGameDLL*, bool, bool, bool)
    {
        ++m_frames;
        if (m_traceFrame) META_CONPRINTF("[MMFixture] GameFrame pre\n");
        return { KHook::Action::Ignore };
    }

    KHook::Return<void> GameFramePost(IServerGameDLL*, bool, bool, bool)
    {
        if (m_traceFrame) META_CONPRINTF("[MMFixture] GameFrame post\n");
        m_traceFrame = false;
        return { KHook::Action::Ignore };
    }

    KHook::Return<void> ClientCommandPre(IServerGameClients*, CPlayerSlot slot, const CCommand& args)
    {
        if (IsProbe(args))
        {
            META_CONPRINTF("[MMFixture] ClientCommand pre %s (slot %d, frames %lu)\n", args.GetCommandString(), slot.Get(), m_frames);
            m_traceFrame = true;
        }
        return { KHook::Action::Ignore };
    }

    KHook::Return<void> ClientCommandPost(IServerGameClients*, CPlayerSlot slot, const CCommand& args)
    {
        if (IsProbe(args)) META_CONPRINTF("[MMFixture] ClientCommand post %s\n", args.GetCommandString());
        return { KHook::Action::Ignore };
    }

    const char* GetAuthor() override { return "CounterStrikeSharp"; }
    const char* GetName() override { return "CSS MM Fixture"; }
    const char* GetDescription() override { return "End-to-end test fixture (eng/e2e/cases/coexistence.sh)"; }
    const char* GetURL() override { return "https://github.com/roflmuffin/CounterStrikeSharp"; }
    const char* GetLicense() override { return "GNU GPLv3"; }
    const char* GetVersion() override { return "1.0.0"; }
    const char* GetDate() override { return __DATE__; }
    const char* GetLogTag() override { return "MMFIXTURE"; }

  private:
    static bool IsProbe(const CCommand& args) { return args.ArgC() > 0 && strncmp(args.Arg(0), "css_coexist_", 12) == 0; }

    IServerGameDLL* m_server = nullptr;
    IServerGameClients* m_clients = nullptr;
    unsigned long m_frames = 0;
    bool m_traceFrame = false;
    KHook::Virtual<IServerGameDLL, void, bool, bool, bool> m_gameFrame;
    KHook::Virtual<IServerGameClients, void, CPlayerSlot, const CCommand&> m_clientCommand;
};

Fixture g_fixture;

} // namespace

PLUGIN_EXPOSE(Fixture, g_fixture);
