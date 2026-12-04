# 15: Spike: loading through `libserver_valve`

Spec: `.scratch/hardening-d-own-loader/spec.md` (Out of Scope → spike). Type: research.

**What to build:** Find out whether a Proxy named `libserver_valve.so` (and `server_valve.dll`) loads ahead of Metamod and without any gameinfo edit on a stock dedicated server:
- decode libengine2's gate flags for the `server_valve` probe
- test it live
- describe what it would mean for ordering under Metamod (CounterStrikeSharp would be outer, Metamod loaded as its game DLL?)

Answer only; nothing ships.

**Blocked by:** 05

**Status:** resolved

**Tier:** 2 add-on · later

**Size / risk:** S · med. Undocumented Valve behaviour that may disappear.

- [x] Gate conditions documented with disasm refs (Linux; Windows if available). Linux done; Windows not checked (no engine2.dll available)
- [x] Live result: loads or doesn't, with and without Metamod
- [x] Recommendation appended under ## Answer

## Answer

Full report: `tmp/d15-report.md`; probes in `tmp/d15/` (`probe.sh`, `runs/`, `proxy-spike.patch`).

**Gate (Linux libengine2, `LoadAppSystems` 0x370ac0):** on a dedicated server (`[r12+0xfc]`) the engine tries
`server_valve` before `server` unless an unidentified parameter (token 0x0aa882a6) is set. The parameters are
CUtlStringTokens checked via ICommandLine slot 18; `-insecure` is not required for the server side. Search: GAMEBIN in
gameinfo order, then `game/bin/linuxsteamrt64`, then a bare `dlopen` (LD_LIBRARY_PATH). A candidate counts once
`CreateInterface("Source2ServerConfig001")` is non-null. Otherwise the engine silently falls back to `server`, but the
candidate stays mapped. The client side needs `-valveclient` and `-insecure`.

**Live (stock gameinfo, scratch copy of the harness server):**

| Setup | Result |
|---|---|
| no Metamod, spike Proxy (realpath + SONAME) symlinked as `csgo/bin/.../libserver_valve.so` | Proxy Mode, no gameinfo edit, plugins load, clean quit |
| no Metamod, today's Proxy unchanged in `addons/.../valve/bin/...` + LD_LIBRARY_PATH | Works, nothing in Valve's folders |
| today's Proxy unchanged in `csgo/bin` or `game/bin` | Loaded first, path math wrong, silent fallback to `server` |
| Metamod line + working `libserver_valve.so` | CSS loads; **Metamod never loads** (server_valve replaces `server`) |
| Metamod + Proxy chain-loading Metamod's libserver.so | Stack overflow unless the core gets the real server's factory; with that: works (CSS outer, Metamod inner) |
| Metamod + leftover today's Proxy in `csgo/bin` | **SIGSEGV** in the core's module scan (`memory_module.cpp` dlopen-by-basename → `dlinfo(NULL)`) |

**Ordering under Metamod:** not "ahead of", but "instead of". Keeping Metamod plugins means ADR-0005's option B:
CSS outer, Metamod as the Proxy's game DLL. That needs gameinfo parsing in the Proxy, the real-factory hand-off and
an Init order flip. Metamod's own walk only takes `libserver.so`, so there is no re-entry.

**Recommendation:** no change to spec D's must set; keep the gameinfo line. `server_valve` could become a later opt-in
for servers without Metamod (S, med: undocumented, can vanish silently). Option B under Metamod would need its own
ticket and ADR (M, high). Separately, fix the core null-dlopen crash in `CModule::CModule` (S, low): any stray `.so`
under `csgo/bin`/`game/bin` that doesn't resolve by basename crashes Plugin Mode today.

## Comments

- 2026-12-04 (agent): Spike done. Static gate decoded (Linux only, Windows not available). 11 live boots under the
  e2e lock on a reflink scratch install; the shared install was untouched. No PR. Open: the name of parameter
  0x0aa882a6, and Windows. Follow-up candidates: core null-dlopen fix (S, low); server_valve opt-in without Metamod (S, med).
- 2026-12-04 (agent, main session): Resolved, no PR. Follow-ups: the core null-dlopen crash is spec E ticket 18 (resolved, PR #82, merged into `hardening/spec-e` as ce081266). `server_valve` opt-in for servers without Metamod (S, med) and option B under Metamod (new ADR; M, high) are on the spec's Later list, not ticketed.
