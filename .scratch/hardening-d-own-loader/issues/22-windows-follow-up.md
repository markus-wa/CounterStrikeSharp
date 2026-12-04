# 22: Windows follow-up (umbrella)

Spec: `.scratch/hardening-d-own-loader/spec.md` (Rollout: Linux first) and `.scratch/hardening-e-tier0-structs/spec.md` (Out of scope: Windows tier0). Decided by Markus 2026-12-04: all Windows work is a later follow-up under this one ticket.

**Problem:** Specs D and E were built and verified live on Linux only. Windows builds in CI (build_windows), but no Windows server has run any of it, and the Windows-specific pieces (Proxy, tier0 delay-load) aren't built.

**What to build:** Bring Windows to Linux parity, in this order:
1. Live verification of Windows Plugin Mode on the spec D/E branches: boots, resolves as today, Plugin Mode smoke passes, no regression from 01 (pristine-copy scanning), 03 (host seam), 04 (Bootstrap/core split), 08/09 (managed host mode, status file), 18 (CanStop), E03–E08 (tier0 shim, own utl types, layouts, self-tests).
2. Subticket D13 Windows Proxy (`server.dll`, kernel32 only).
3. Subticket E10 Windows tier0.dll via delay-load.
4. Windows e2e harness (or a documented manual checklist) so 1–3 can be rerun per release; Windows rows in `release-checklist.md`.

**Blocked by:** a Windows dedicated server to test on (none reachable from the dev laptop today)

**Status:** later (umbrella; subtickets 13 and E10)

**Tier:** 3 dependent add-on · later

**Size / risk:** L–XL · med-high. No Windows binary analysis done yet; needs a live Windows server for every step.

- [ ] Windows Plugin Mode verified live on the spec D/E branches (moved here from 01, 03, 04)
- [ ] D13 Windows Proxy resolved
- [ ] E10 Windows tier0 delay-load resolved
- [ ] Windows rows in the release checklist, with a way to run them
