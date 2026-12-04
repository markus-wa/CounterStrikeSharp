# 27: After .NET fails to start, quit crashes in ConCommandManager's static teardown

Spec: `.scratch/hardening-d-own-loader/spec.md`. Found by ticket 26 (report `tmp/d26-report.md`): fatal.sh's ".NET fails to start" case quits with 139 in Plugin Mode; fatal.sh never checked the exit code.

**What to build:** When .NET fails to start, Start calls `OnShutdown` on every manager and returns false. The core stays loaded (the Bootstrap is pinned and never closes the core), so the core's static destructors run in `exit()` at the later quit. `ConCommandManager::OnShutdown` releases `m_global_cmd`'s two ScriptCallbacks but keeps the pointers. `~ConCommandInfo` then releases them a second time and segfaults on the freed callback's string. The fix: null the pointers after the release, and make fatal.sh require exit code 0 at quit.

**Blocked by:** None

**Status:** resolved (PR #97, merged into `hardening/spec-d` as 6b83bd13, forwarded to `hardening/release-abcde` 8984c427; in `v1.0.381-hardening.4`)

**Tier:** later (found during the work)

**Size / risk:** S · low. One line on the shutdown path. Not caused by D23: the parent of the D23 merge already quits with 139. The fast exit is never armed after a failed start, so it doesn't hide the crash there.

- [x] Repro on base: .NET case 139 on fd3cf100 (pre-D23) ×2, ada2cf3a (D23 merge) ×3, 0f21d3aa (spec-d tip) ×3; gdb: `~ConCommandManager` → `CallbackManager::ReleaseCallback` → SIGSEGV in `std::string::_Rep::_M_dispose`
- [x] .NET fails to start, then quit: exit 0 (gdb: no SIGSEGV; fatal.sh ×3)
- [x] fatal.sh checks the exit code at quit for both cases
- [x] meta-unload, fail-mode and coexistence unchanged (normal quit still goes through the fast exit)
- [x] CI green (91d82512: build_linux, build_windows, build_managed, gamedata, clang-format)

## Comments

- 2026-12-04 (agent): Diagnosed and fixed, draft PR #97 (`spec-d/27-quit-after-failed-dotnet-start`). The hypothesis that D23's RTLD_NODELETE pin moved the core's destructors to exit is refuted: the Bootstrap's pin (D04) already kept the core loaded, and the pre-D23 build crashes the same way. The crash is a double release that came from upstream: `OnShutdown` and `~ConCommandInfo` both release `m_global_cmd`'s callbacks. It shows only when the static destructors run after `OnShutdown`: after a failed start, and on any exit without the fast exit after Stop (Windows, or Linux before D23). On a plain quit the two releases come moments apart, so the freed block is likely still intact: a silent double free, which matches D20's 0 of about 600 plain-quit 139s. After a failed start the server keeps running and allocating, so the block gets reused and the second release reads garbage. Gamedata-failure starts never reach `OnAllInitialized` and already exit 0. The fast exit stays unarmed after a failed start; that exit runs in full and could still hang in tier0's heap teardown (the known limit in fast_exit.h).
- 2026-12-04 (main): Resolved, in hardening.4. #97 merged into `hardening/spec-d` as 6b83bd13, forwarded to `hardening/release-abcde` 8984c427 (the hardening.4 tag).
  - Cause: a double release that came from upstream. `ConCommandManager::OnShutdown` releases `m_global_cmd.callback_pre/post`, and `~ConCommandInfo` releases them again in static teardown. Fix: null both pointers after releasing them. fatal.sh now requires exit 0 at quit, with a separate `--out` per case.
  - Not a D23 regression: hardening.2 (f60e5655) already exits 139 on that path, and the D04 Bootstrap's RTLD_NODELETE pin already kept the core loaded. Ticket 26's "exited 0 before 16:50" had no log behind it.
  - Review+fix pass: no real problems; only a merge of spec-d (D26) into the branch was added (46e47a34).
  - Advisory, not ticketed: `ConCommandInfo(bool)` leaves its callbacks uninitialized and relies on static zero-init.
  - The hardening.3 release notes were edited after publish to list this crash as a known limit (also in hardening.2).
