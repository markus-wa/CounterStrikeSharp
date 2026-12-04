# 26: After meta force_unload, quit crashes in Core::~Core's hook teardown

Spec: `.scratch/hardening-d-own-loader/spec.md`. Found by ticket 25 (report `tmp/d25-report.md`). Follows ticket 18 (force_unload is the unsupported path) and ticket 20's 139 note.

**What to build:** After `meta force_unload` of CounterStrikeSharp, `Stop` is skipped (since D18), so `m_hooks` still holds hooks when `static Core core` (function-local static in `CounterStrikeSharpCore`, core.cpp:73) is destroyed in `exit()`. Its `VirtualHook<ISource2Server,…>` destructor calls `KHook::Virtual<…>::~Virtual` on the KHook instance Metamod already freed, so the server exits 139 at quit, every time (5/5, base and with D25). Make that teardown never touch freed hook state at exit. Candidate: never destroy Core (`static Core& core = *new Core;`), the same way ticket 25 handles the ConCommands. Or skip the hook teardown when the plugin was dropped. D23's fast exit does not cover this path (it is never armed without Stop).

**Blocked by:** None

**Status:** in-progress (draft PR markus-wa/CounterStrikeSharp#96 into `hardening/spec-d`; not in hardening.3, Markus)

**Tier:** later (found during the work)

**Size / risk:** S · low. Unsupported path (D18). Check that a normal quit still runs Stop's teardown (Stop, not the destructor, removes the hooks), and that a refused `meta unload` and a failed Start are unchanged.

- [ ] force_unload then quit exits without 139 (Plugin Mode; Proxy Mode if force_unload applies there)
- [ ] Normal quit, refused `meta unload`, failed Start unchanged
- [ ] meta-unload.sh: force_unload's quit is checked, not only noted, once it is clean

## Comments

- 2026-12-04 (main): Created from ticket 25's report. After `meta force_unload`, `static Core core`'s destructor runs at exit, then `KHook::Virtual::~Virtual` on the KHook instance Metamod already freed, which crashes (139). Candidate fix: `static Core& core = *new Core;`. Draft PR #96 (`spec-d/26-core-teardown-after-force-unload`) opened into `hardening/spec-d`. Decided: not in hardening.3 (force_unload is the unsupported path, ticket 18); hardening.3 lists exit after force_unload as a known limit.
