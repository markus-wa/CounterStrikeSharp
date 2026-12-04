# 12: Archive test `contract: every committed Slot Binding…` SIGABRTs on a missing JSON key

Spec: `.scratch/hardening-b-boot-verify/spec.md`. The test is 11's `tests/native/contract_archive_test.cpp` (local only, needs the build archive). Found by the spec E 03, 05 and 06 agents.

**Problem:** Run locally with the build archive, the doctest case `contract: every committed Slot Binding verifies …` aborts (SIGABRT) on a missing nlohmann JSON key. It happens on the `hardening/spec-e` base too (88dd5b4f, and on 4f5b6187 after 08), so no spec E ticket caused it; the 03 and 05 agents excluded it from their archive runs. 03's review could not reproduce it in the sniper container with the archive mounted: there it passes on 88dd5b4f, 1aa7aa4f and 5b46df32 (70 Bindings verified on 1.42.0.1, 4 unverified). Likely a host-toolchain or archive-layout artefact of the local host build.

**Blocked by:** None

**Status:** resolved by spec E 06 (passes since PR #61, merged into `hardening/spec-e` as bc5dff03)

**Tier:** later (proposed)

**Size / risk:** S · low. Test-only; CI doesn't run the archive tests.

- [ ] Which key is missing and why only on the host build is recorded in this ticket (not recorded: the abort went away before anyone named the key; it was not host-only, see Comments)
- [x] The case passes on the host build with the archive, or fails with a message naming the missing key instead of aborting (passes in the sniper build since E06)

## Comments

- 2026-12-04 (agent): Checked against spec E 06's ticket (PR #61). E06's first run on its base (`hardening/spec-e` 252f25c7 + E08 4f5b6187) aborted in the sniper build too ("the `contract:` archive test crashes on the base too (nlohmann assert)"), so it was not only a host-build artefact. After E06's review round merged E05 (b8f3b99f), the sniper doctest run passed with the case included ("doctest 261 pass and the `contract:` archive test now passes too"); E06 merged as bc5dff03. The missing key was never named. If it aborts again, reopen with the key.
