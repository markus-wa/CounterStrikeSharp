# 01: Pristine-copy signature scanning

Spec: `.scratch/hardening-d-own-loader/spec.md` (Pristine-copy signature scanning). Shared with spec A's resolver.

**What to build:** Signature scanning, for both core Gamedata and plugin-supplied signatures, reads a read-only mapping of the module file on disk instead of live memory, and translates matches back to live addresses through the section layout. Signatures then keep matching when a Metamod plugin, another KHook instance or anything else has inline-detoured the target. It works in both modes and is a prerequisite for Proxy Mode next to Metamod plugins.

**Blocked by:** None (can start immediately)

**Status:** ready-for-human (Windows build of PR #41 unverified; re-measure boot timing on a quiet machine)

**Tier:** 0 standalone · must

**Size / risk:** S–M · low-med. The address translation must be right on ELF and PE; the PE file layout differs from the mapped layout.

- [x] A signature on bytes that are detoured in memory but pristine on disk resolves, to the live address
- [x] Address translation is unit-tested on synthetic ELF and PE layouts
- [x] Every core Gamedata signature resolves on the current build to the same address as before
- [x] Plugin-supplied signatures (managed `FindSignature` path) use the same scanner
- [ ] Windows builds and resolves as today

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
