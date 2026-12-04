# 05: Proxy Mode without Metamod (tracer, Linux)

Spec: `.scratch/hardening-d-own-loader/spec.md` (Proxy, Host seam, KHook).

**What to build:** End-to-end Proxy Mode on a server with no Metamod.
- **Proxy:** `addons/counterstrikesharp/bin/linuxsteamrt64/libserver.so`, importing only libc/libdl.
  - Exports `CreateInterface` as pure pass-through, and loads the real server by an absolute path derived from its own location.
  - Hooks `ISource2ServerConfig` slot 0 and `ISource2Server` slots 3/4 (Init, Shutdown) before returning the interface, with compare-before-restore.
- **Core start in the Init thunk:** load the core by absolute path, check the ABI version, start it on the own host (factories from the Proxy, console print via dynamic tier0 `Msg`, own statically linked hidden KHook that is never freed), then call the real Init.
- **Failure:** fail open with one loud log line.
- **Double-load guard:** the Proxy exports a symbol; the core refuses a second start.

**Blocked by:** 01, 04

**Status:** resolved (PR #57, merged into `hardening/spec-d` as f5098f9b; spec PR #52 spec-d→spec-c, still open)

**Tier:** 1 base · must

**Size / risk:** M–L · med. Needs live validation; the first time CounterStrikeSharp owns process loading.

- [x] `nm -D --undefined-only` on the Proxy shows only libc/libdl symbols
- [x] Live, gameinfo with only `Game csgo/addons/counterstrikesharp` (+ `Game csgo`): server boots, GameFrame ticks (timers fire), a managed plugin loads and runs a command
- [x] Proxy slot restore unit-tested with two stacked fake hookers, restored in either order
- [x] Core with a wrong ABI version or missing: server runs vanilla, one clear log line
- [x] Plugin Mode unaffected; Windows build unaffected (CI build_windows; Windows `StartOnOwnHost` returns "not supported yet" until 13)

## Comments

- 2026-12-03 (agent): Carried from D01–D04 reviews:
  - The Bootstrap↔core ABI constant is checked on both sides: in the Bootstrap too, not only in the Proxy (today a mixed install mismatches the `ICore` vtable silently). `ICore` guards against a second Start.
  - A version script so the core exports only `CounterStrikeSharpCore` and `InvokeNative` (today it also exports `CreateInterface` and the interfaces.a/mathlib globals).
  - Keep `Threads::Threads` on `css_own_khook`, and link the core with `--exclude-libs` (ALL or `libcss_own_khook.a`).
  - Add `tests/khook-instance` to CI (not wired anywhere yet).
- 2026-12-03 (agent): Implemented on `spec-d/05-proxy-mode-tracer` (base `hardening/spec-d` 1d42f541), draft PR markus-wa/CounterStrikeSharp#57.
  - **Proxy** `src/proxy/proxy.cpp` → `addons/counterstrikesharp/bin/linuxsteamrt64/libserver.so` (moved to `addons/counterstrikesharp/proxy/…` by 06, install layout A). C-driver link, `-fno-exceptions -fno-rtti -fno-threadsafe-statics`, `--no-undefined`, no SONAME; NEEDED libc.so.6 + libdl.so.2 only. Loads the real server by absolute path derived from its own path, pins itself, passes `CreateInterface` through.
  - **Hooks:** IS2SConfig slot 0 (Connect), IS2Server slots 3 (Init) and 4 (Shutdown) before returning the pointer; `SlotPatch` (`src/proxy/slot_patch.h`) restores only while the slot holds the thunk. Init thunk: dlopen core, `GetCore` ABI check, `StartOnOwnHost`, real Init, then `OnAllPluginsLoaded` on INIT_OK (Metamod's DLLInit_Post timing). Shutdown thunk: core `Stop`, then real Shutdown.
  - **Fail open:** one line `[CounterStrikeSharp] Proxy Mode: CounterStrikeSharp is not loaded, the server runs without it: <reason>`.
  - **ABI:** `kCoreAbiVersion` (host.h). Entry `CounterStrikeSharpCore(int hostAbiVersion, int* coreAbiVersion)`: the core refuses another host version; `GetCore` (Bootstrap and Proxy) refuses another core version, incl. a pre-check core that writes none.
  - **Double-load guard:** the Proxy exports `CounterStrikeSharpProxyCore()`; `Core::Start` refuses while running (before touching the KHook pointer).
  - **Own host** `src/core/own_host.cpp` (Linux): Proxy factories, game dir from the Proxy, tier0 `Msg` via dlsym, `OwnKHookInstance()`, MetaFactory null. The core links `css_own_khook` with `--exclude-libs` (+ Threads); no KHook/SafetyHook/Zydis exports.
  - **CI build_linux:** `tests/khook-instance`; Proxy NEEDED/undefined check; core no-KHook export check. **e2e:** `--gameinfo plugin|proxy`, `--install FILE:PATH`, case `eng/e2e/cases/proxy-mode.sh` (boot, core missing, ABI-999 stub).
  - **Verified** (sniper container): doctest 200 pass (+4 slot restore incl. both orders and Metamod-style unconditional restore, +3 ABI); khook-instance 3/3; e2e Plugin Mode smoke 257/0/4 (= base); Proxy Mode without Metamod smoke 257/0/4; core missing and ABI 999 fail open, server stays up; quit exit 0.
  - **Deviations:** Shutdown is slot 4 (`IAppSystem::Shutdown`; the spec's "slot 5" is PreShutdown, spec fixed). Windows: `StartOnOwnHost` returns "not supported yet" (13).
  - **Left for later tickets:** level events in Proxy Mode and all-plugins-loaded ordering (07), MetaFactory handover (06), status file (09), `-css_fail_closed` (10), packaging docs (12). Cost in Plugin Mode: the core carries the own KHook (2 idle worker threads, ~0.7 MB).
- 2026-12-03 (agent, review round): PR markus-wa/CounterStrikeSharp#57, fix 7ec8f847. Merged into `hardening/spec-d` (merge f5098f9b); spec PR #52 spec-d→spec-c.
  - Fixed:
    - The core no longer exports the SDK's `CreateInterface` and interfaces/mathlib globals (`--exclude-libs,interfaces.a:mathlib.a`, 644 → 258 exports, checked in CI). Instead of the carried "version script", tier0-shared symbols (memoverride operator new/delete, old-ABI std::string members) stay exported, because hiding them changes the core's bindings in both modes.
    - The fail-open line goes to stderr and tier0 `Msg`. All-plugins-loaded fires once even if a stacked hooker calls Init twice.
    - The Shutdown thunk logs "core stopped" and `proxy-mode.sh` asserts it, so slot 4 is checked live on every run.
    - The `CounterStrikeSharpProxyCore` comment now says a Bootstrap tests its presence.
  - Slots verified on 1.42.0.1 libserver: IAppSystem is slots 0..10, Init 3, Shutdown 4, PreShutdown 5. The spec's "3/5" was a typo (fixed in the spec; ticket 13 uses 4). The slots stay hard-coded (spec story 24); Metamod's loader compiles the same 0/3.
  - Correction for 06: Metamod loads plugins in DLLInit_Pre, from its Init thunk, which is outer. So under Metamod the Bootstrap's `Load()` runs before the Proxy starts the core, and the marker is still null then: the Bootstrap must test the export's presence, not its value (spec fixed).
  - Install layout: decided by Markus 2026-12-03 as layout A (own `proxy/` folder, line `Game csgo/addons/counterstrikesharp/proxy`), implemented in 06.
  - Live: Plugin Mode 257/0/4. Proxy Mode without Metamod 257/0/4, plus core missing and ABI 999 fail open. Quit exit 0. CI green.
  - Contracts frozen: entry `CounterStrikeSharpCore(int hostAbi, int* coreAbi)`, marker export `CounterStrikeSharpProxyCore`, `kCoreAbiVersion` (1 here, 2 after 06).
- 2026-12-03 (agent): Live bug found in 06: Metamod's loader names the game DLL `…/linuxsteamrt64//libserver.so`, and the Proxy's path stripping counted the empty component, so under Metamod it failed to load the server. Fixed in PR #59 (repeated slashes count as one separator; the Proxy pins itself only once it serves the real server).
