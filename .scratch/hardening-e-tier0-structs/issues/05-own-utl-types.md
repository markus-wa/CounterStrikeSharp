# 05: Own CUtlString, CBufferString, CUtlBuffer and CSplitString members

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Static libraries and own types). E01 ticket 4. Base branch: `hardening/spec-e` (off `hardening/spec-c`).

**What to build:** Own minimal definitions of the mangled members the core uses, so these 15 symbols no longer come from tier0 and lose their "refuse to start" row in 03's table.

- `CUtlString` (6 members), `CBufferString` (4), `CUtlBuffer` (4) and `CSplitString::Split`, defined in-tree with hidden visibility, implementing only what our callers (and the compiled `convar.cpp`/`keyvalues3.cpp`, `CCommand::Tokenize`) use.
- `CBufferString` crosses the engine boundary in ConVar callbacks: layout and allocator (`g_pMemAlloc`) must match the engine's, so a buffer the engine allocated can be read and freed by us and the other way round.

**Blocked by:** 03

**Status:** resolved (PR #62, merged into `hardening/spec-e` as 78790310)

**Tier:** 2 add-on · must

**Size / risk:** M · med. `CBufferString` crosses the engine boundary in ConVar callbacks.

- [x] 03's table has no tier0 row for these 15 symbols
- [x] Doctest: own members behave as the callers expect (formatting, growth, tokenizing, KV3 array split)
- [x] Live: a ConVar change callback with a string value, `FakeConVar` string set and get, a command with quoted arguments, and `DispatchSpawn` with a KV3 array behave as on the base
- [x] Windows builds and behaves as today (CI build_windows; Windows keeps tier0.lib, not run on a Windows server)

## Comments

- 2026-12-03 (agent): Implemented on `spec-e/05-own-utl-types` (base `hardening/spec-e`), draft PR markus-wa/CounterStrikeSharp#62, commit 28c6598d; merged `hardening/spec-e` 4f5b6187 (E08) as 8527f570, no conflicts.

  | Check | Result |
  |---|---|
  | Doctest (CI way) | 235/235; new `tier0_utl_test.cpp` |
  | Archive tests vs real 1.42.0.1 libtier0 (local) | own == real for CBufferString, ParseToken, Split and CUtlString; 258 pass, excluding the pre-existing `contract: every committed Slot Binding…` SIGABRT (hardening-b ticket 12) |
  | Link guard | no NEEDED libtier0.so, no tier0 imports |
  | Live smoke, base vs branch | 270/0/4 on both; 5 new or targeted cases pass on both |
  | Live `layouts.sh` after the E08 merge | all cases pass; ConVarData and KeyValues3 self-tests pass with own CUtlString |
  | CI PR #62 | all green first try |

  - Deviations (none observable by the engine or plugins):
    - tier0's quirk is not copied: on its direct path an empty `Format` result leaves length at cap-1; ours leaves it at 0 (only own-created strings).
    - Capacity comes from the requested size, not `GetSize(ptr)` (safe both ways).
    - `bIgnoreAlignment` is ignored and `CUtlBuffer::ParseToken` treats every buffer as text (`shortcut:`; every caller passes false / a text buffer).
  - For E06: clang-format realigned the backslashes of the whole shim macro, so E06 gets a textual conflict in `tier0_shim.h`. Resolve it by keeping both row removals and re-running clang-format.
- 2026-12-03 (agent, review round): PR markus-wa/CounterStrikeSharp#62, fixes 4519d5bd and f1918572. Merged into `hardening/spec-e` (merge 78790310); spec PR #53 spec-e→spec-c.
  - Fixed: own `CUtlBuffer(growSize, 0, flags)` allocated eagerly (KV3 `m_BinaryData`, filled by the engine); now unallocated as in tier0 (disassembly). `initSize > 0` marked `shortcut:` (no caller passes one).
  - Added: an archive test where real tier0 and own code grow and free each other's CBufferString and CUtlString heap through the real `g_pMemAlloc`. Disassembly: tier0 uses unaligned Alloc/Realloc/Free + GetSize, as ours does.
  - Checked OK: layout and flag bits (static_asserts on size + 3 offsets), non-owned heaps copied on growth and never freed, `PurgeN` keeps inline capacity, hidden visibility (0 Utl* dynamic exports), all 15 members referenced, Windows unchanged.
  - Skipped (advisory): `BufferStringInsert` doesn't guard against text aliasing the string's own heap (tier0 does); no caller passes it.
  - Verified at f1918572: sniper build + ctest, link guard, doctest/archive 237 pass (pre-existing contract SIGABRT excluded), API.Tests 346/346, live smoke 270/0/4 with the 4 new cases passing, `layouts.sh` all 6 cases ok. CI all green.
