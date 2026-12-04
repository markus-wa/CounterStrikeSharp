# 13: `LOG_CONSOLE` fallback passes an invalid channel to tier0's `LoggingSystem_Log`

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (tier0 shim). Found in 03's review (finding S2, skipped there).

**Problem:** In 03's shim table, the data rows `LOG_CONSOLE` and `LOG_GENERAL` fall back to -1, and `LoggingSystem_Log` / `LoggingSystem_IsChannelEnabled` fall back to stdout, each row on its own. If a game update drops `LOG_CONSOLE` but keeps `LoggingSystem_Log`, the core calls tier0's real `LoggingSystem_Log` with channel -1, an invalid channel. Latent: it happens only on that partial removal, and today every row resolves by its first name.

**Blocked by:** None

**Status:** resolved (PR #76, merged into `hardening/spec-e` as c8a9e802)

**Tier:** found during the work (from 03's review)

**Size / risk:** S · low. The fix couples rows (a channel that fell back forces the logging functions to fall back too), which the table doesn't express today.

- [x] Doctest: with `LOG_CONSOLE` missing and `LoggingSystem_Log` present (fake table), console logging goes to the fallback, never to tier0 with channel -1

## Comments

- 2026-12-04 (agent): Implemented on `spec-e/13-log-channel-fallback` (base `hardening/spec-e` 6fc9cea4), draft PR #76, fix a0e7c642, head 5105680e (merges of `hardening/spec-e` 11543a4e, fdb02aca and 9cf1a6b0, plus a header-comment commit so that tier0_linux.cpp names the logging group). The four logging rows (`LoggingSystem_Log`, `LoggingSystem_IsChannelEnabled`, `LOG_CONSOLE`, `LOG_GENERAL`) now have fallback `LOGGING` instead of `FALLBACK`; the table shape `X(id, fallback, names...)` is unchanged. `Row::group`: when one row of a group falls back, the exported rows of that group take their fallback too (new `Outcome::Grouped`, startup line `tier0 X: exported, but using own fallback because another row of the logging group does`). The coupling is symmetric (a missing `LoggingSystem_Log` also drops the channels to -1, which is harmless). Doctest (real table, fake lookup without `LOG_CONSOLE`) was red on base, green now. Native doctests 267/267 (sniper); `contract: every committed Slot Binding…` (a local archive case) aborts on base too. Plugin Mode e2e smoke: 279/275/0/4 on a0e7c642, 283/279/0/4 on baf0430c and on b2509004, with no tier0 fallback or alternative line, core logging on the console, and a clean quit. After the 9cf1a6b0 merge (#78 review fixes plus the comment), I reran the rebuild and the doctests only (16/16 tier0 shim, 267/267); no smoke, because Markus's D11 run held the lock. CI is green on b2509004 and 5105680e.
