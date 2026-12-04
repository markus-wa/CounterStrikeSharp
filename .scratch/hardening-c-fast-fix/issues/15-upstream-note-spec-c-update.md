# 15: Upstream note: spec C section update

Spec: `.scratch/hardening-c-fast-fix/spec.md`. ADR-0001, ADR-0006.

**What to build:** Bring the upstream note's C section in line with the spec:

- signed feed over plain HTTP, and why: the upstream history and ADR-0006's reasoning, in neutral form
- the Kill Switch
- CI per build with Markus named as owner (laptop as stopgap)
- the feed proposed as opt-in for its first upstream release
- open questions for the maintainer: the Linux updater, who holds the signing key, and hosting

The draft and the streamlined page follow `handoff-upstream-edition.md`. Posting stays a human step.

**Blocked by:** 03

**Status:** resolved

**Tier:** 4 · later

- [x] The C section matches the spec's decisions and makes no claims beyond them
- [x] Open maintainer questions listed
- [x] The live report artifact is updated

## Comments

- 2026-12-03: Resolved. Live upstream note "CS2 Update Breakage Summary" (https://claude.ai/artifact/Qxuvi34wC7XmBoQcGp1YAA) updated, version 1796292445-87b1. C section: signed feed over plain HTTP with the upstream history (roflmuffin/CounterStrikeSharp#925 HTTPS, roflmuffin/CounterStrikeSharp#929/roflmuffin/CounterStrikeSharp#930 dropped for libssl.so.1.1, roflmuffin/CounterStrikeSharp#931) and ADR-0006's reasoning in neutral form; Kill Switch item; C3 owner Markus Walther, laptop as stopgap; feed proposed opt-in for its first upstream release on both OSes. Open maintainer questions under Backwards compatibility: Linux feed default (and Windows losing its default-on updater for that release), who holds the signing keys, hosting and data repo (CS2-Gamedata?). C1–C5 numbering kept; "CI ownership" became "Permanent CI host". No code branch; nothing posted. Local copy research/report-upstream-v2.html not synced (it predated C1–C5 already).
