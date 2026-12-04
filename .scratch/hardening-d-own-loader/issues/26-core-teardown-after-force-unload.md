# 26: After meta force_unload, quit crashes in Core::~Core's hook teardown

Spec: `.scratch/hardening-d-own-loader/spec.md`. Found by ticket 25 (report `tmp/d25-report.md`). Follows ticket 18 (force_unload is the unsupported path) and ticket 20's 139 note.

**What to build:** After `meta force_unload` of CounterStrikeSharp, `Stop` is skipped (since D18), so `m_hooks` still holds hooks when `static Core core` (function-local static in `CounterStrikeSharpCore`, core.cpp:74) is destroyed in `exit()`. Its `VirtualHook<ISource2Server,…>` destructor calls `KHook::Virtual<…>::~Virtual` on the KHook instance Metamod already freed, so the server exits 139 at quit, every time (5/5, base and with D25). Make that teardown never touch freed hook state at exit. Candidate: never destroy Core (`static Core& core = *new Core;`), the same way ticket 25 handles the ConCommands. Or skip the hook teardown when the plugin was dropped. D23's fast exit does not cover this path (it is never armed without Stop).

**Blocked by:** None

**Status:** resolved (PR #96, merged into `hardening/spec-d` as f3322bc9, forwarded to `hardening/release-abcde` 48eec5f5; in `v1.0.381-hardening.4`)

**Tier:** later (found during the work)

**Size / risk:** S · low. Unsupported path (D18). Check that a normal quit still runs Stop's teardown (Stop, not the destructor, removes the hooks), and that a refused `meta unload` and a failed Start are unchanged.

- [x] force_unload then quit exits without 139 (Plugin Mode; Proxy Mode if force_unload applies there)
- [x] Normal quit, refused `meta unload`, failed Start unchanged
- [x] meta-unload.sh: force_unload's quit is checked, not only noted, once it is clean

## Comments

- 2026-12-04 (main): Created from ticket 25's report. After `meta force_unload`, `static Core core`'s destructor runs at exit, then `KHook::Virtual::~Virtual` on the KHook instance Metamod already freed, which crashes (139). Candidate fix: `static Core& core = *new Core;`. Draft PR #96 (`spec-d/26-core-teardown-after-force-unload`) opened into `hardening/spec-d`. Decided: not in hardening.3 (force_unload is the unsupported path, ticket 18); hardening.3 lists exit after force_unload as a known limit.
- 2026-12-04 (agent): Fixed on `spec-d/26-core-teardown-after-force-unload`, draft PR markus-wa/CounterStrikeSharp#96 (head f2da0a53). Report `tmp/d26-report.md`.
  - Fix (S): `HookSet::~HookSet` releases its hooks instead of removing them. Every HookSet is static or leaked (Core, the global managers, customHudLayout, initializationHooks, the leaked LevelEvents), so it runs only at exit. By then Stop (or a failed Start's guard) has already emptied it through `HookSet::ClearAll`, except after `meta force_unload`, where the hooks sit on the KHook instance Metamod freed.
  - Not the ticket's candidate: never destroying Core alone only moves the crash. A gdb run on that variant (`*new Core`) segfaulted in the next static teardown: `~CCSCustomHudLayout` → `VirtualHook<ISource2GameClients,…>::~VirtualHook`.
  - Proxy Mode: force_unload of the Bootstrap only detaches it. The core's hooks are on its own KHook instance, so the Proxy still stops the core at server Shutdown and the fast exit is armed: exit 0 (2/2).
  - meta-unload.sh: the force_unload quit now has to exit 0. A hang (137) stays a note, because the fast exit is never armed on that path (fast_exit.h's shortcut).
  - Verified: gdb force_unload Plugin Mode exit 0 3/3 (SIGSEGV 0); Proxy under Metamod 2/2; plain Plugin and Proxy quits 0 (no destructor at exit, fast exit); sniper doctest 225/0 (32 skipped), khook-instance 3/3 + 3/3; suite.sh --lanes 2 meta-unload, fail-mode, coexistence, level-lifecycle all 0; fatal.sh (failed Start); CI green.
  - Found, not this change: fatal.sh ".NET fails to start" (Plugin Mode) quits with 139 here and on recent spec-d builds (8b486430, d8662e64); earlier builds 0. Its HookSets are empty, so the destructor change doesn't touch it. Candidate follow-up (S, med).
- 2026-12-04 (main): Resolved, in hardening.4. #96 merged into `hardening/spec-d` as f3322bc9, forwarded to `hardening/release-abcde` 48eec5f5.
  - Fix: `HookSet::~HookSet` releases its hooks instead of unhooking them through the KHook instance Metamod already freed. The ticket's candidate (`*new Core`) only moved the crash on to `~CCSCustomHudLayout`.
  - Quit after `meta force_unload` now exits 0 in Plugin Mode and in Proxy Mode under Metamod; meta-unload.sh checks it (a hang, 137, stays a note: the fast exit is never armed on that path).
  - Review+fix pass: no real problems; only a merge of spec-d (D25) into the branch was added (fba4fdeb).
  - Correction to the agent comment above: "earlier builds 0" for fatal.sh's ".NET fails to start" quit has no log behind it. hardening.2 (f60e5655) already exits 139 on that path (8b486430 and d8662e64 are `hardening/release-abcde` commits, not spec-d). The cause is a double release from upstream, not a D23 regression: ticket 27 (resolved, in hardening.4).
