# 02: CI link guard for tier0 imports

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Link guard). E01 ticket 1. Base branch: `hardening/spec-c`.

**What to build:** A check that fails the build when the core imports a tier0 symbol that is not in a checked-in shim list, so SDK header code can't add a link dependency unnoticed (that is how `g_bUpdateStringTokenDatabase` arrived in Jul 2026).

- A script lists the unversioned undefined dynamic symbols of `libcounterstrikesharp.so` (`nm -D --undefined-only`), drops those provided by libc, libstdc++, libm, libgcc_s and libdl, and compares the rest with the shim list.
- The list starts with today's imports (65 at spec-c 4b76e779; re-measure at the base) and only ever shrinks: the script also fails, with a hint to delete the line, when a listed symbol is no longer imported.
- An unknown import fails with its name and where it likely came from (the `ld -y` hint from E01).
- Runs in the Linux CI build on PRs into `hardening/**`, and locally with one command.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

**Tier:** 0 standalone · must

**Size / risk:** S · low.

- [ ] The guard passes on the base and fails on a seeded new tier0 call (e.g. one more `V_` function), naming the symbol
- [ ] A listed symbol that is no longer imported fails with "remove it from the list"
- [ ] Runs in the Linux CI build job and locally
- [ ] Windows CI unaffected
