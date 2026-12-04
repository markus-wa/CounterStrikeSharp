# 01: Pristine-copy signature scanning

Spec: `.scratch/hardening-d-own-loader/spec.md` (Pristine-copy signature scanning). Shared with spec A's resolver.

**What to build:** Signature scanning, for both core Gamedata and plugin-supplied signatures, reads a read-only mapping of the module file on disk instead of live memory, and translates matches back to live addresses through the section layout. Signatures then keep matching when a Metamod plugin, another KHook instance or anything else has inline-detoured the target. It works in both modes and is a prerequisite for Proxy Mode next to Metamod plugins.

**Blocked by:** None (can start immediately)

**Status:** resolved (PR #44, supersedes #41, merged into `hardening/spec-d` as 876d0f9f; spec PR #52 spec-d→spec-c, still open. Linux verified live; Windows builds in CI, live Windows verification moved to 22)

**Tier:** 0 standalone · must

**Size / risk:** S–M · low-med. The address translation must be right on ELF and PE; the PE file layout differs from the mapped layout.

- [x] A signature on bytes that are detoured in memory but pristine on disk resolves, to the live address
- [x] Address translation is unit-tested on synthetic ELF and PE layouts
- [x] Every core Gamedata signature resolves on the current build to the same address as before
- [x] Plugin-supplied signatures (managed `FindSignature` path) use the same scanner
- [ ] Windows builds and resolves as today (builds in CI, not run live) → moved to 22

## Comments

- 2026-12-03 (agent): Implemented on `hardening/d01-pristine-copy-scanning` (base `hardening/spec-c`, spec names none), draft PR markus-wa/CounterStrikeSharp#41.
  - What changed:
    - `FileOffsetOf` / `PristineCopyOf` (core/signature) translate through the file's own ELF program headers or PE section headers.
    - `CModule` maps every module file read-only on first scan and scans its copy; it falls back to loaded bytes only on a mismatch.
    - `CModule::FindSignature` (plugin path) uses the same segments. The KHook live scan and the whole-image live scan are removed.
  - Evidence:
    - Native tests 218 pass, including synthetic ELF/PE translation and a signature detoured in memory resolving to the live address.
    - Archive test: all 28 Gamedata signatures on 1.42.0.1 have the same address on the file copy as on the loaded image.
    - Live e2e: 257/0/4, 114/114 Bindings resolved. New live test: FindSignature finds PostThink while it is detoured.
  - Open:
    - Windows build not compiled locally (no MSVC; CI Windows job runs only on PRs to main).
    - "Resolution took" rose about 730 to 1341 ms (the mapping moved into the timed window; machine load 28). Re-measure on a quiet machine.
- 2026-12-03 (agent, review round): PR markus-wa/CounterStrikeSharp#44 (branch `spec-d/01-pristine-copy-signature-scanning`, base `hardening/spec-d`, supersedes #41), fixes 787be5e2 and d2f5cd5c. Merged into `hardening/spec-d`.
  - Fixed:
    - Windows plugin `FindSignature` falls back to the whole loaded image again, as before (signatures outside executable sections).
    - Deleted the now-unused `CGameConfig::HexToByte`. memory_module's Linux headers moved out of the namespace; they had compiled only through `gameconfig.h`.
  - Evidence:
    - CI green incl. build_windows. Native tests pass in the sniper container. Managed 335 pass. Live e2e 257/0/4, 114/114 Bindings.
    - Boot A/B on a loaded machine (3 boots each): "Resolution took" base 240–278 ms vs branch 266–471 ms. Whole native boot base 365–409 ms vs branch 286–506 ms: the file read moved from the module constructor into the timed window. Eager mapping would only move the number, so it was not done.
  - Skipped, with reasons in the review: PE base relocations in the copy (ASLR already forces wildcards), in-place file rewrite (breaks the loader's mapping too).
  - Open: "[ ] Windows builds and resolves as today": builds in CI, not run live.
- 2026-12-03 (agent, review round): To decide before spec A reuses the scanner (Simplicity finding 10, advisory, skipped here): the hand-written ELF/PE header parser (`FileOffsetOf` plus its synthetic tests, ~190 lines) could instead use the file offsets the loader already provides (`dlpi_phdr[i].p_offset` on Linux, `PointerToRawData` on Windows). Kept for now because this ticket asks for translation through the file's own layout, unit-tested on synthetic ELF/PE.
- 2026-12-04 (main): The quiet-machine boot-time re-measure is in progress (agent waiting for a quiet window, together with PGL's `pgl_tac_freeze_edge` reruns; `.scratch/incremental-hardening/issues/02-fork-releases.md`). Results follow.
- 2026-12-04 (main): Still waiting for a quiet machine for the boot-time re-measure (D01 boot; together with the `pgl_tac_freeze_edge` reruns, F02). hardening.2's e2e ran at load about 13, so it does not count as a quiet run. The result comes in a later batch.
