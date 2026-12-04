using System;
using System.Linq;
using CounterStrikeSharp.API;
using CounterStrikeSharp.API.Core;
using CounterStrikeSharp.API.Modules.Commands;
using CounterStrikeSharp.API.Modules.Memory;

namespace CoexistenceTestPlugin;

/// <summary>
/// End-to-end fixture for CounterStrikeSharp next to Metamod plugins (eng/e2e/cases/coexistence.sh). The server command
/// <c>css_coexist_probe LABEL [block]</c> prints the GameFrame ticks CounterStrikeSharp has seen, then sends itself as a
/// client command through IServerGameClients::ClientCommand's vtable slot (where every KHook instance's hook sits) for
/// an empty player slot. CounterStrikeSharp's ClientCommand hook prints when it passes the command to this plugin, which
/// returns Handled for <c>block</c> (so the hook supersedes the call), and the next GameFrame post hook prints once.
/// Metamod plugins hooking the same slots (tests/mm-fixture) print theirs, so the order of the lines shows whose hooks
/// are outer. Printed with <see cref="Server.PrintToConsole"/>, the channel Metamod plugins print to.
/// </summary>
public class CoexistenceTestPlugin : BasePlugin
{
    private const string Command = "css_coexist_probe";

    public override string ModuleName => "Coexistence Test";
    public override string ModuleVersion => "v1.0.0";

    private FunctionReference? _callback;
    private long _ticks;
    private bool _traceTick;
    private bool _sending;
    private bool _block;

    public override void Load(bool hotReload)
    {
        RegisterListener<Listeners.OnTick>(() =>
        {
            _ticks++;
            if (!_traceTick) return;
            _traceTick = false;
            Print("GameFrame post (CounterStrikeSharp)");
        });
        _callback = FunctionReference.Create((int slot, IntPtr commandInfo) => OnCommand(commandInfo));
        NativeAPI.AddCommand(Command, "Sends itself as a client command through the ClientCommand vtable slot", true,
            (int)ConCommandFlags.FCVAR_LINKED_CONCOMMAND, _callback);
    }

    public override void Unload(bool hotReload)
    {
        if (_callback != null) NativeAPI.RemoveCommand(Command, _callback);
    }

    private HookResult OnCommand(IntPtr commandInfo)
    {
        if (_sending)
        {
            Print($"ClientCommand pre (CounterStrikeSharp){(_block ? ", returning Handled" : "")}");
            return _block ? HookResult.Handled : HookResult.Continue;
        }

        var label = NativeAPI.CommandGetArgCount(commandInfo) > 1 ? NativeAPI.CommandGetArgByIndex(commandInfo, 1) : "-";
        _block = NativeAPI.CommandGetArgCount(commandInfo) > 2 && NativeAPI.CommandGetArgByIndex(commandInfo, 2) == "block";
        Print($"probe {label}: ticks {_ticks}, HostMode {Server.HostMode}, IsMetamodLoaded {Server.IsMetamodLoaded}");

        // An empty slot: the game ignores a command from a slot with no player, so only hooks see it.
        var slot = Enumerable.Range(0, Server.MaxPlayers).Reverse().FirstOrDefault(s => Utilities.GetPlayerFromSlot(s) == null, -1);
        var gameClients = ValveInterface.ServerGameClients.Pointer;
        var clientCommand = VirtualFunction.CreateVoid<IntPtr, int, IntPtr>(gameClients, GameData.GetOffset("IServerGameClients::ClientCommand"));
        _traceTick = true;
        _sending = true;
        try
        {
            clientCommand(gameClients, slot, commandInfo);
        }
        finally
        {
            _sending = false;
        }

        Print($"probe {label} done");
        return HookResult.Handled;
    }

    private static void Print(string line) => Server.PrintToConsole($"[Coexist] {line}");
}
