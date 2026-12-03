# 18: `meta unload` freezes the server console (pre-existing)

Spec: `.scratch/hardening-d-own-loader/spec.md` (Bootstrap and core split: Bootstrap unload). Found in ticket 04 and its review.

**Problem:** After `meta unload` of CounterStrikeSharp in Plugin Mode, the server keeps ticking but prints nothing more to the console. `quit` then needs SIGKILL (exit 137). It reproduces on the base before 04 (`0cfe4f40`), so the split didn't cause it. 04 pins the Bootstrap, so unload doesn't crash: both libraries stay mapped. Because of the frozen console, a re-`meta load` can't be observed in either build.

**Blocked by:** None

**Status:** needs-triage

- [ ] Root cause found and recorded in this ticket
- [ ] After `meta unload`, the console keeps printing and `quit` exits cleanly, and a re-`meta load` can be observed; or the limitation is documented
