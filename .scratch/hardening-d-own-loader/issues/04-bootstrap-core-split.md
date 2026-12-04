# 04: Bootstrap and core split

Spec: `.scratch/hardening-d-own-loader/spec.md` (Bootstrap and core split, KHook).

**What to build:** The binary the existing `.vdf` points at becomes the Bootstrap, the only code that includes Metamod headers. Its `Load()` loads the core library from the same `bin/<platform>/` directory and starts it on the Metamod host. The core build drops the Metamod include dirs. The core compiles against the KHook forwarding header with the instance pointer set by the Host, using the approach from 02. The Bootstrap's unload behaves as today's plugin unload. Plugin Mode is behaviour-identical, including hook order.

**Blocked by:** 02, 03

**Status:** resolved (PR #54, merged into `hardening/spec-d` as 1d42f541; spec PR #52 spec-d→spec-c, still open. Linux verified live; live Windows verification moved to 22)

**Tier:** 1 base · must

**Size / risk:** M · med. Library path and loading on both OSes; the Windows build must keep working.

- [x] The core target compiles without Metamod include dirs; only the Bootstrap includes `ISmmPlugin.h`
- [x] The existing `.vdf` and install layout are unchanged; an untouched server upgraded in place loads as before
- [x] Live: native test suite passes in Plugin Mode; `meta unload`/`meta load` of CounterStrikeSharp behaves as today
- [ ] Windows builds, loads and passes the smoke test in Plugin Mode (builds in CI, not run live) → moved to 22

## Comments

- 2026-12-03 (agent): Implemented on `spec-d/04-bootstrap-core-split` (base `hardening/spec-d`), draft PR markus-wa/CounterStrikeSharp#54.
  - **Bootstrap:** `counterstrikesharp.so/.dll`, the file the `.vdf` names, is now the Bootstrap (`src/mm_plugin.*`): the Metamod host plus `LoadCore`. It loads `counterstrikesharp_core.so/.dll` by absolute path from its own directory and drives `ICore` (src/core/host.h) through the core's one export, `CounterStrikeSharpCore`. The core is never unloaded.
  - **Core:** `${METAMOD_DIR}/core` include dir only on the Bootstrap target. The core keeps the KHook forwarding header and defines its own `KHook::__exported__khook`, set from `IHost::KHookInstance()` at Start. `metamod_oslink.h` includes are gone.
  - **Natives:** the core handed `InvokeNative` to managed as a function pointer (`Helpers.SetInvokeNative`); replaced in the review round below.
  - **Callers:** e2e harness and `eng/run-benchmarks.ts` install both libraries. CI packaging is unchanged (it already picks up `build/addons` / `*.dll`).
  - **Verified:** sniper-container build, doctest, tests/khook-instance 3/3, API.Tests 335, live e2e Plugin Mode smoke 257/0/4 (server stays up), CI all green including build_windows.
  - **meta unload/load:** identical to base `0cfe4f40`. After `meta unload` the server keeps ticking but prints no more console output and `quit` needs SIGKILL. Pre-existing, so a re-`meta load` can't be observed in either build: ticket 18.
  - **Not verified:** Windows load/smoke (no Windows server).
  - **Notes:** no Bootstrap↔core ABI version check yet (ticket 05's ABI constant). `CreateInterface` from interfaces.a is still exported by the core (harmless, unused).
- 2026-12-03 (agent, review round): Reviewed PR #54 on Standards, Spec and Simplicity, plus loader specifics. Fixed in 36716960:
  - The Bootstrap now pins itself (`dlopen(self, RTLD_NOLOAD|RTLD_NODELETE)` on Linux, `GET_MODULE_HANDLE_EX_FLAG_PIN` on Windows). Without that, `meta unload` really unmapped it (no GNU_UNIQUE symbols), and the never-unloaded core kept `globals::host` pointing into it, which is a latent crash on any later host native. The single binary was never unmapped, so unload behaves as before again. Checked live: both libraries stay mapped after `meta unload 1` and the server stays up.
  - Managed natives use `DllImport("counterstrikesharp_core")` again instead of the `SetInvokeNative` function-pointer handover. The already-loaded core is found by soname or module base name however it was loaded, as the single binary was. That is one concept fewer, and the API throws `DllNotFoundException` instead of crashing when used outside a server. The core now has two exports, `CounterStrikeSharpCore` and `InvokeNative`.
  - Removed the stale `#undef snprintf` workarounds for metamod_oslink.h.
  - Verified: sniper-container build, doctest, khook-instance 3/3, API.Tests 335, live e2e smoke 257/0/4, CI green including build_windows.
  - Correction to 1b1e20d6's message: on Linux the single binary stayed loaded because of GNU_UNIQUE symbols, not because of .NET.
  - For D05 (carried there): ABI version check in the Bootstrap as well as the Proxy; a version script so the core exports only its entries.
  - Open: "[ ] Windows builds, loads and passes the smoke test": builds in CI, not run live.
