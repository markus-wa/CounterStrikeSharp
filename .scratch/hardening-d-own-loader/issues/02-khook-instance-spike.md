# 02: Spike: one KHook API, two instance sources

Spec: `.scratch/hardening-d-own-loader/spec.md` (KHook). Type: prototype.

**What to build:** Prove that the core can compile against KHook's forwarding header, with every call through one instance pointer set at runtime, and that a statically linked standalone KHook can supply that instance:
- with hidden symbols (`-fvisibility=hidden`, `--exclude-libs,ALL`)
- never shut down
- able to stack on a vtable slot and on an inline-detoured function that Metamod's KHook already hooks

If the standalone build can't supply an instance for the pointer, build and validate a thin adapter with the same API instead. Record the answer in this file.

**Blocked by:** None (can start immediately)

**Status:** resolved

**Tier:** 0 standalone · must

**Size / risk:** M · med. Unknown whether standalone KHook exposes an instance object; two-instance stacking is only inferred from source.

- [x] Minimal test binary: the same hook code runs against instance A or B, chosen at runtime
- [x] Two instances stack on the same vtable slot and the same function; both pre/post hooks fire; outer/inner order is as predicted
- [x] `nm -D` on the build shows no exported KHook symbols
- [x] Findings (works / adapter needed, plus the size of the change to the ~150 call sites) appended under ## Answer

## Comments

- Spike on `hardening/d02-khook-spike` (base `hardening/spec-c`), draft PR markus-wa/CounterStrikeSharp#43. Adds `src/core/own_khook.{h,cpp}`, `makefiles/own_khook.cmake` (static lib `css_own_khook`) and `tests/khook-instance` (standalone CMake + doctest, Linux; needs metamod-source → khook → safetyhook submodules). Not wired into the core build or CI: that's D05. All checks pass in RelWithDebInfo and Debug (GCC 16).
- Left for a live run: stacking next to real CS2Fixes/MultiAddonManager on shared slots, and whether anything calls a shared hooked target after Metamod's Disconnect (live matrix 3, tickets 06/11).

## Answer

Works, with a thin adapter. Standalone KHook exposes no IKHook object (Metamod's core has its own adapter, `core/metamod_khook.h`), so `own_khook.cpp` adds `OwnKHook` forwarding the 15 IKHook methods. Call sites: 0 of ~157 KHook references change; only where `KHook::__exported__khook` is defined and set moves into the Host.

- Naive static link misroutes: the forwarding header's inline `KHook::SetupHook` & co. and standalone KHook's real ones are the same symbols (ODR violation the linker accepts), so non-inlined forwarder calls bypass the instance pointer. -O2 inlines all of them today; -O0 reproduces it. Fix: KHook built in one TU with its namespace renamed (`#define KHook CssKHook`).
- Never shut down = SIGABRT at exit (KHook's 2 worker threads are joined only by `KHook::Shutdown`, which also frees all detours). Fix: join the threads at exit/dlclose without freeing anything.
- Hidden: `nm -DC` on the core shows no KHook/SafetyHook/Zydis symbol; needs `--exclude-libs` since KHook marks its API visibility("default").
- Stacking (vtable slot and inline detour): later-installed is outer. Metamod plugin first gives core.pre, mm.pre, orig, mm.post, core.post. Plugin unload, core inner or outer: core hooks keep firing.
- Hazard for 06: Metamod's KHook::Shutdown (on Disconnect) with the core outer silently drops the core's inline hook on that function (SafetyHook restores the bytes) and makes the next call through the shared slot SIGSEGV (deterministic). Safe only if nothing calls shared targets after Disconnect.
- For 04: the core defines its own `__exported__khook`; the pointer is set once before the first hook and never switched while hooks are live (removals route through the current pointer). For 05: link `css_own_khook` with `--exclude-libs`; cost in both modes is 2 idle worker threads and about 0.7 MB stripped.
