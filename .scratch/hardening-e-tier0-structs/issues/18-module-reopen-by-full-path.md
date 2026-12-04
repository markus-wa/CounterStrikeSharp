# 18: Don't crash on a loaded module the core can't reopen by name

Spec: `.scratch/hardening-e-tier0-structs/spec.md`. Found by the D15 spike (local `tmp/d15-report.md`, not kept; runs 2/2b). Base branch: `hardening/spec-e`.

**Problem:** `CModule::CModule(path, dl_phdr_info*)` (`src/core/memory_module.cpp`) reopened every GAMEBIN/ROOTBIN module by its basename (`dlmount(m_pszModule)`). A loaded module without a SONAME (e.g. a leftover `libserver_valve.so` in `csgo/bin`, which the engine tries before `libserver.so` and never unloads) is not found that way: `dlopen` returns NULL and `GetModuleInformation`'s `dlinfo(NULL)` SIGSEGVs during `Core::Start → globals::Initialize → dl_iterate_phdr`. Plugin Mode boot crashes.

**What to build:** Reopen the already-loaded object by the full path `dl_iterate_phdr` gave (`RTLD_NOLOAD`); if the handle is still NULL, log one core warning naming the module and skip it. Check the Windows constructor for the same pattern.

**Blocked by:** None

**Status:** resolved (PR #82, merged into `hardening/spec-e` as ce081266)

**Tier:** found during the work (from D15)

**Size / risk:** S · low. One call changed plus a guard. Needs a live repro, because the crash happens only in a real server process.

- [x] Modules reopened by full path with `RTLD_NOLOAD`; NULL handle → core warning naming the module, module skipped, no crash
- [x] Readers of the module list stay safe (`GetModuleByName` callers already handle a missing module)
- [x] Windows path checked (reads the PEB `DllBase`, never reopens by name: not affected)
- [x] Live repro red on base, green on fix; Plugin Mode smoke passes

## Comments

- 2026-12-04 (agent): Fixed on `spec-e/18-module-null-dlopen`, draft PR #82 into `hardening/spec-e` (merged the base again after #76). Fix: `dlopen(m_pszPath, RTLD_NOW | RTLD_NOLOAD)` instead of `dlmount(basename)`. On NULL: `CSSHARP_CORE_WARN("Skipping module {}: cannot reopen it ({})", path, dlerror())`, then return, so the module stays uninitialized and is dropped from `moduleList`. `GetModuleInformation` has no separate NULL guard: its only caller now never passes NULL. No native doctest: `memory_module.cpp` needs the SDK, khook and the logger, and the native test target links only pure sources. Live repro instead, with D15's `probe.sh` on its scratch server copy: Metamod + CSS + a 3-line SONAME-less `libserver_valve.so` in `csgo/bin/linuxsteamrt64`. Base: exit 139, ld.so records the bare `libserver_valve.so` open from counterstrikesharp.so. Fix: boots, Native Tests loaded, clean quit. Plugin Mode smoke: 280 passed / 0 failed / 4 skipped. Note: with the fix, the leftover module is now scanned (it exports `CreateInterface`), but no core lookup suffix-matches `libserver_valve.so`.
