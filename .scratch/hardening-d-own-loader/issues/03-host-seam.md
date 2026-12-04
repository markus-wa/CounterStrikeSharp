# 03: Host seam with the Metamod host

Spec: `.scratch/hardening-d-own-loader/spec.md` (Host seam). Prefactor; no behaviour change.

**What to build:** Every Metamod-facing call in the core goes through one Host interface: factories, level start/end, console print, the KHook instance, the optional Metamod API and all-plugins-loaded. The Metamod host implements it by wrapping today's `ISmmAPI` usage:
- `mm_plugin.cpp` `GET_V_IFACE_*`, `AddListener`, level callbacks
- `globals::ismm`
- `natives_metamod.cpp` `META_FACTORY`
- `natives_engine.cpp` `GetServerFactory`/`GetEngineFactory`/`META_CONPRINT`

Afterwards no core file outside the Metamod host touches `ismm` or `META_*`.

**Blocked by:** None (can start immediately)

**Status:** resolved (PR #46, supersedes #42, merged into `hardening/spec-d` as 938a534d; spec PR #52 spec-d→spec-c, still open. Linux verified live; live Windows verification moved to 22)

**Tier:** 1 base · must

**Size / risk:** M · low

- [x] `grep` for `ismm`, `META_`, `ISmmAPI` outside the Metamod host and the plugin entry finds nothing
- [x] Natives `META_FACTORY` and `GetValveInterface` and console print behave identically
- [x] Live: Plugin Mode boots, native test suite passes, map change fires OnMapEnd/OnMapStart as before
- [ ] Windows builds and behaves as today (builds in CI, not run live) → moved to 22

## Comments

- 2026-12-03 (agent): Implemented on `hardening/d03-host-seam` (base `hardening/spec-c`), draft PR markus-wa/CounterStrikeSharp#42. `IHost` (src/core/host.h): FindInterface(Engine/Server, name, anyVersion), KHookInstance, ConsolePrint, GameDirectory, MetaFactory (null without Metamod). Core lifecycle moved to `Core` (src/core/core.cpp): host calls Start/Stop/OnLevelStart/OnLevelEnd/OnAllPluginsLoaded. mm_plugin.cpp is the Metamod host; `globals::ismm` → `globals::host`. Grep `ismm|META_|ISmmAPI` outside mm_plugin.* finds only the `META_FACTORY` native name (managed contract). Verified: container + host native builds, doctest pass, API.Tests 335 pass; live e2e Plugin Mode base vs branch: smoke 256/0/4 both, probe (MetaFactory hit/miss, GetValveInterface, PrintToConsole, OnMetamodAllPluginsLoaded, OnMapEnd→OnMapStart on changelevel) identical. Not verified: Windows build/run. Deviations: Host also has GameDirectory (utils.h used GetBaseDir); FindInterface keeps Metamod's version matching inside the host (own host must implement it); metamod_oslink.h/khook.hpp includes left for 04.
- 2026-12-03 (agent, review round): PR markus-wa/CounterStrikeSharp#46 (branch `spec-d/03-host-seam`, base `hardening/spec-d`, supersedes #42), fix 6e441347. Merged into `hardening/spec-d`. Reviewed on Standards, Spec and Simplicity. Fixed:
  - IHost now supplies raw engine and server factories. The core owns the interface version search (`FindInterface` in src/core/host.cpp, Metamod's VInterfaceMatch rules, doctested), so the own host in 05 gets it for free. Deviation: Metamod loops forever on a name without a 3-digit version; the port tries it once.
  - `GetValveInterface` throws on an invalid interface type (before: uninitialized factory, UB).
  - GLOSSARY gains the Loading section; Host now lists the game directory and the optional Metamod API (mirrored into `hardening/plan`).
  - Kept: `GameDirectory()` on the Host (needed before Gamedata is read, so it can't go through a Slot Binding). Added to the spec's Host list.
  - Left for 04: the Metamod includes (`metamod_oslink.h`, `<khook.hpp>`) and the core's own `__exported__khook` definition.
  - Verified: sniper build, doctest and API.Tests 335 pass. Live e2e Plugin Mode: smoke 256/0/4. The probe confirms GetValveInterface (including the newer-version search), MetaFactory hit/miss, console print, OnMetamodAllPluginsLoaded, and OnMapEnd→OnMapStart on changelevel.
  - CI green including build_windows (build_linux needed one rerun for a registry pull flake).
  - Open: "[ ] Windows builds and behaves as today": builds in CI, not run live.
