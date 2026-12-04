# 17: Promote Proxy Mode to the recommended install

Spec: `.scratch/hardening-d-own-loader/spec.md` (Rollout).

**What to build:** Once the Proxy has gone through 3 game updates on an OS without needing a fix, switch the docs' *recommended* install to Proxy Mode for that OS. Count each OS separately. Update the panel guidance too. Code defaults and `gameinfo.gi` handling don't change.

**Blocked by:** 11, 12 (and 3 game updates in the field per OS)

**Status:** later (waits for 3 CS2 builds per OS passed by the Proxy without a fix; none logged yet, then ready-for-human)

**Tier:** 3 dependent add-on · later

**Size / risk:** S · low. Needs field evidence and a human call.

- [ ] Update log: build ids passed per OS with no Proxy fix
- [ ] Docs flipped for each OS that reached 3

## Comments

- 2026-12-04 (audit): Status ready-for-human → later. The gate (3 CS2 builds per OS without a Proxy fix) is not met: the per-build Proxy Mode job (ticket 14) has not run on a real new build yet, and the spec lists 17 under Later.
