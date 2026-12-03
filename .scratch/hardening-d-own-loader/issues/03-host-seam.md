# 03: Host seam with the Metamod host

Spec: `.scratch/hardening-d-own-loader/spec.md` (Host seam). Prefactor; no behaviour change.

**What to build:** Every Metamod-facing call in the core goes through one Host interface: factories, level start/end, console print, the KHook instance, the optional Metamod API and all-plugins-loaded. The Metamod host implements it by wrapping today's `ISmmAPI` usage:
- `mm_plugin.cpp` `GET_V_IFACE_*`, `AddListener`, level callbacks
- `globals::ismm`
- `natives_metamod.cpp` `META_FACTORY`
- `natives_engine.cpp` `GetServerFactory`/`GetEngineFactory`/`META_CONPRINT`

Afterwards no core file outside the Metamod host touches `ismm` or `META_*`.

**Blocked by:** None (can start immediately)

**Status:** ready-for-human (draft PR #42; Windows build/run unverified)

**Tier:** 1 base · must

**Size / risk:** M · low

- [x] `grep` for `ismm`, `META_`, `ISmmAPI` outside the Metamod host and the plugin entry finds nothing
- [x] Natives `META_FACTORY` and `GetValveInterface` and console print behave identically
- [x] Live: Plugin Mode boots, native test suite passes, map change fires OnMapEnd/OnMapStart as before
- [ ] Windows builds and behaves as today

## Comments

- 2026-12-03 (agent): Implemented on `hardening/d03-host-seam` (base `hardening/spec-c`), draft PR markus-wa/CounterStrikeSharp#42. `IHost` (src/core/host.h): FindInterface(Engine/Server, name, anyVersion), KHookInstance, ConsolePrint, GameDirectory, MetaFactory (null without Metamod). Core lifecycle moved to `Core` (src/core/core.cpp): host calls Start/Stop/OnLevelStart/OnLevelEnd/OnAllPluginsLoaded. mm_plugin.cpp is the Metamod host; `globals::ismm` → `globals::host`. Grep `ismm|META_|ISmmAPI` outside mm_plugin.* finds only the `META_FACTORY` native name (managed contract). Verified: container + host native builds, doctest pass, API.Tests 335 pass; live e2e Plugin Mode base vs branch: smoke 256/0/4 both, probe (MetaFactory hit/miss, GetValveInterface, PrintToConsole, OnMetamodAllPluginsLoaded, OnMapEnd→OnMapStart on changelevel) identical. Not verified: Windows build/run. Deviations: Host also has GameDirectory (utils.h used GetBaseDir); FindInterface keeps Metamod's version matching inside the host (own host must implement it); metamod_oslink.h/khook.hpp includes left for 04.
