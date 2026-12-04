# 12: Archive test `contract: every committed Slot Binding…` SIGABRTs on a missing JSON key

Spec: `.scratch/hardening-b-boot-verify/spec.md`. The test is 11's `tests/native/contract_archive_test.cpp` (local only, needs the build archive). Found by the spec E 03, 05 and 06 agents.

**Problem:** Run locally with the build archive, the doctest case `contract: every committed Slot Binding verifies …` aborts (SIGABRT) on a missing nlohmann JSON key. It happens on the `hardening/spec-e` base too (88dd5b4f, and on 4f5b6187 after 08), so no spec E ticket caused it; the 03 and 05 agents excluded it from their archive runs. 03's review could not reproduce it in the sniper container with the archive mounted: there it passes on 88dd5b4f, 1aa7aa4f and 5b46df32 (70 Bindings verified on 1.42.0.1, 4 unverified). Likely a host-toolchain or archive-layout artefact of the local host build.

**Blocked by:** None

**Status:** ready-for-agent (not fixed: the case only passes in Release builds; see the audit comment)

**Tier:** later (proposed)

**Size / risk:** S · low. Test-only; CI doesn't run the archive tests.

- [x] Which key is missing and why only on the host build is recorded in this ticket (`vtable.linux` of the 4 windowless entries; builds without `NDEBUG`, see the audit comment)
- [ ] The case passes on the host build with the archive, or fails with a message naming the missing key instead of aborting (still aborts in a build without `NDEBUG`; Release builds pass by undefined behaviour)

## Comments

- 2026-12-04 (agent): Checked against spec E 06's ticket (PR #61). E06's first run on its base (`hardening/spec-e` 252f25c7 + E08 4f5b6187) aborted in the sniper build too ("the `contract:` archive test crashes on the base too (nlohmann assert)"), so it was not only a host-build artefact. After E06's review round merged E05 (b8f3b99f), the sniper doctest run passed with the case included ("doctest 261 pass and the `contract:` archive test now passes too"); E06 merged as bc5dff03. The missing key was never named. If it aborts again, reopen with the key.
- 2026-12-04 (audit): Status was "resolved by spec E 06"; that is wrong, so the ticket is open again. Reproduced on the `release-ab` worktree's host build (2112f355, `CMAKE_BUILD_TYPE` empty, so asserts on): nlohmann `operator[] const` asserts `it != m_value.object->end()`. The missing key is `linux`: `tests/native/contract_archive_test.cpp:157` reads `entry["vtable"]["linux"]` on a const json, and the 4 windowless entries (`INetworkMessages::{FindNetworkMessagePartial, FindNetworkMessageById}`, `CSchemaSystem::{GlobalTypeScope, FindTypeScopeForModule}`) have a `vtable` without `linux`. Line 81 of the same file guards this; line 157 does not. The line is unchanged on `hardening/spec-b`, `hardening/spec-e` and `hardening/release-abcde`. The `release-abcde` sniper build (`CMAKE_BUILD_TYPE=Release`, `NDEBUG`) passes the case ("70 Slot Bindings verified on 1.42.0.1, 4 unverified") only because the assert is compiled out. E06 did not touch this line. Its pass most likely came from a Release build and its earlier abort from one with asserts on (build types of those runs not checked). Fix: guard line 157 like line 81 (e.g. `!entry["vtable"].contains("linux") || ...`).
