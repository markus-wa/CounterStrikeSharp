# 10: Windows tier0.dll via delay-load

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Out of Scope). E01 ticket 9. Base branch: `hardening/spec-e` (off `hardening/spec-c`).

**What to build:** The Windows core stops failing `LoadLibrary` when tier0.dll drops an export (Metamod issue alliedmodders/metamod-source#279). v1.0.381 `counterstrikesharp.dll` imports 60 names from tier0.dll, the same families as Linux, 13 MSVC-mangled; they re-mangle on the same `const` and enum changes.

- `/DELAYLOAD:tier0.dll` with `__pfnDliFailureHook2` supplying 03's fallbacks and alternative names, or the same `GetProcAddress` shim as Linux.
- 02's guard on Windows (`dumpbin /imports`).

**Blocked by:** 03 (same table, names and fallbacks)

**Status:** later (subticket of D22, Windows follow-up)

**Tier:** later

**Size / risk:** M · high. Untested: no Windows tier0 snapshots or builds are archived, so the Windows export history and whether Windows breaks coincide with Linux ones are unknown. Needs a live Windows server.

- [ ] Triage: archive Windows tier0.dll per build first (build archiver, M), then decide delay-load vs shim
