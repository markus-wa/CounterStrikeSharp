# CounterStrikeSharp

A .NET plugin framework for Counter-Strike 2 dedicated servers. A native core, loaded as a Metamod plugin (Plugin Mode) or through its own Proxy (Proxy Mode), binds to the game binaries; managed plugins use the API it exposes.

## Game binding

**Gamedata**:
The per-OS table of signatures and offsets that tells CounterStrikeSharp where game functions and vtable slots are in the current CS2 build.
_Avoid_: config, sigs file

**Binding**:
One Gamedata entry resolved against the game binary: a signature, an offset, a vtable slot, or a schema field. A struct layout checked by a Layout Check is a Binding too. It either resolves or fails.
_Avoid_: sig (for the concept), gamedata entry, address

**Slot Binding**:
A Binding whose value is a vtable slot index of a method we hook or call, on an engine interface or a game class.
_Avoid_: vfunc offset, hook index (not every Gamedata "offset" is a Slot Binding; some are struct field offsets)

**Vtable Check**:
The boot-time verification of a class's live vtable against the expected fingerprints of the slots we use.
_Avoid_: size check; not a Layout Check (that is about struct layouts)

**Layout Check**:
The boot-time verification of an engine struct layout CounterStrikeSharp relies on outside the schema fields: its value read from the schema system, or confirmed by a self-test. A layout that can't be derived or fails its self-test fails its Binding with the failure reason `LayoutMismatch`, which disables only the Engine Features that depend on it.
_Avoid_: struct check, size check

**Heal**:
A Slot Binding resolved at a different index than Gamedata states, because its expected fingerprint window matched exactly once nearby. Reported with its evidence; never written back to Gamedata at runtime.
_Avoid_: auto-fix, fallback

**Engine Feature**:
A named piece of CounterStrikeSharp functionality that depends on one or more Bindings, and is either available or disabled as a whole. Examples: ClientPrint, entity output hooks, take-damage hooks.
_Avoid_: capability (that means plugin-to-plugin services), feature (bare)

**Resolution Report**:
The immutable record of how every Binding resolved against one CS2 build: which resolved, where, and why the others failed. Engine Feature availability is read from it.
_Avoid_: gamedata status, binding state

**Required Engine Feature**:
An Engine Feature a plugin declares it cannot run without; if it is disabled, that plugin does not load.
_Avoid_: dependency (ambiguous with plugin dependencies)

**Gamedata Feed**:
The signed, build-keyed source of Gamedata that CounterStrikeSharp fetches at boot: an index signed by the maintainers, listing one Gamedata Snapshot per CS2 build and OS.
_Avoid_: auto-updater, CDN, gamedata server

**Gamedata Snapshot**:
The complete Gamedata for one CS2 build (by `SourceRevision`) and one OS, as published in the Gamedata Feed. Immutable; never a delta.
_Avoid_: gamedata update, patch. One accepted exception: the public listener `OnGamedataUpdateAvailable` (spec C) keeps that name because it is a plugin-facing API named by the spec. Read it as "a newer Gamedata Snapshot for this build is available"; don't use "gamedata update" anywhere else.

**Kill Switch**:
A deliberate entry in the Gamedata Feed that disables one Binding (blank value) or one Engine Feature (by id, with a reason) on a build, so a known crash becomes "feature off" without a release.
_Avoid_: blacklist, disable flag

**Game update**:
A new CS2 build shipped by Valve. It may move or remove things Bindings point at.
_Avoid_: patch (ambiguous with binary patches)

## Loading

**Host**:
What CounterStrikeSharp's core runs on: the provider of engine and server factories, level start/end, console output, the game directory, the KHook instance and, when Metamod is reachable, its API (`MetaFactory`). One of two kinds per process: the Metamod host or the own host.
_Avoid_: platform, environment

**Plugin Mode**:
CounterStrikeSharp loaded by Metamod as a Metamod plugin, using Metamod's KHook. The default install, and how CounterStrikeSharp has always loaded.
_Avoid_: Metamod mode, legacy mode

**Proxy Mode**:
CounterStrikeSharp loaded through its own Proxy as the game DLL, using its own KHook. Opted into with one `gameinfo.gi` line (`Game csgo/addons/counterstrikesharp/proxy`); works with or without Metamod installed.
_Avoid_: standalone (ambiguous: Proxy Mode may run alongside Metamod), own-loader mode

**Proxy**:
CounterStrikeSharp's `libserver.so`/`server.dll` that sits where the engine (or Metamod's loader) expects the game DLL, loads the real server and the core, and passes every interface through unchanged. Lives in its own folder, `addons/counterstrikesharp/proxy/bin/<platform>/`, so the `Game` line's search path holds no other CounterStrikeSharp binary.
_Avoid_: loader (Metamod's loader is also a loader), shim (that is the tier0 shim)

**Bootstrap**:
The thin Metamod plugin shipped with CounterStrikeSharp. In Plugin Mode it loads the core; in Proxy Mode it only hands Metamod's API (and all-plugins-loaded) to the core the Proxy runs, so `MetaFactory` works. The only code that includes Metamod headers.
_Avoid_: shim (that is the tier0 shim), stub

**tier0 shim**:
The core's in-tree definitions of the tier0 symbols it uses (Linux), one table row each: own code, or a trampoline resolved once at load by `dlsym` against the already-loaded `libtier0.so` by its name or alternative names, with own code as the fallback where one exists. The core has no `NEEDED` entry on `libtier0.so`. A missing row without a fallback makes the core refuse to start, naming the symbol. The term as in ADR-0007 and the code (`tier0_shim.h`).
_Avoid_: tier0 wrapper, tier0 stubs; "shim" alone (never for the Proxy or the Bootstrap)
