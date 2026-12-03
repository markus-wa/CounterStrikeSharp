# 12: Archive test `contract: every committed Slot Binding…` SIGABRTs on a missing JSON key

Spec: `.scratch/hardening-b-boot-verify/spec.md`. The test is 11's `tests/native/contract_archive_test.cpp` (local only, needs the build archive). Found by the spec E 03, 05 and 06 agents.

**Problem:** Run locally with the build archive, the doctest case `contract: every committed Slot Binding verifies …` aborts (SIGABRT) on a missing nlohmann JSON key. It happens on the `hardening/spec-e` base too (88dd5b4f, and on 4f5b6187 after 08), so no spec E ticket caused it; the 03 and 05 agents excluded it from their archive runs. 03's review could not reproduce it in the sniper container with the archive mounted: there it passes on 88dd5b4f, 1aa7aa4f and 5b46df32 (70 Bindings verified on 1.42.0.1, 4 unverified). Likely a host-toolchain or archive-layout artefact of the local host build.

**Blocked by:** None

**Status:** needs-triage

**Tier:** later (proposed)

**Size / risk:** S · low. Test-only; CI doesn't run the archive tests.

- [ ] Which key is missing and why only on the host build is recorded in this ticket
- [ ] The case passes on the host build with the archive, or fails with a message naming the missing key instead of aborting
