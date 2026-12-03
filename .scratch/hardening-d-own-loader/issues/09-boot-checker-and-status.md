# 09: Boot checker and loader status

Spec: `.scratch/hardening-d-own-loader/spec.md` (Boot checker and status).

**What to build:** A read-only checker that logs one block at core start (and from the Proxy on failure) and writes a status file. The block contains:
- the active mode and whether Metamod is loaded
- the position of the CounterStrikeSharp line in `gameinfo.gi` relative to Metamod's
- the reason this mode was chosen
- the Proxy and core ABI versions

It warns loudly when the CounterStrikeSharp line sits above Metamod's while Metamod is installed, because that silently disables all Metamod plugins. It never writes `gameinfo.gi`.

**Blocked by:** 05

**Status:** resolved (PR #66, merged into `hardening/spec-d` as 0ce11249)

**Tier:** 2 add-on · must

**Size / risk:** S · low

- [x] Unit tests on gameinfo fixtures: line present, absent, above Metamod, below Metamod, Metamod absent
- [x] Live: each of those five setups logs the expected mode and reason; the status file matches
- [x] Plugin Mode servers without the line get one informational line, no warning

## Comments

- 2026-12-03 (agent): Implemented on `spec-d/09-boot-checker-and-status`, draft PR markus-wa/CounterStrikeSharp#66.
  - Deviation (accepted by the lead): one log line per boot, not a multi-line block, so the default install gets exactly one informational line and it greps easily: `Loader status: mode=<plugin|proxy|none> metamod=<yes|no|unknown> gameinfo=<absent|no_metamod_line|above_metamod|below_metamod|unknown> proxy_abi=N core_abi=N: <reason>`. A CSS line above Metamod's adds a WARN: "…so Metamod and ALL its plugins do not load: move `Game csgo/addons/counterstrikesharp/proxy` below `Game csgo/addons/metamod`".
  - Code: `src/core/loader_status.h` (header only, libc only): `ParseGameinfo`, `LoaderReason`, `LoaderWarning`, `FormatLoaderStatus`, `WriteLoaderStatus`. The core reports at start, right after the root directory is known. The Proxy's failure path logs the line and writes the file with `mode=none`, Metamod and gameinfo unknown (it parses no files). `GetCore` gains an optional out param for the core's ABI version. The Proxy still imports only libc and libdl.
  - Parsing: the first `Game` key whose path ends in `counterstrikesharp/proxy` vs one ending in `addons/metamod`; case-insensitive, quoted or bare, `//` comments and trailing slashes handled. `shortcut:` any `Game` key counts, inside SearchPaths or not.
  - Accepted limits: a Plugin Mode core that fails after its report leaves `mode=plugin`; a Bootstrap load failure writes nothing (stale `time` tells); Proxy Mode "Metamod not loaded" also covers "Metamod loaded but the Bootstrap is not".
  - Verified: doctest 213/213 (sniper); `proxy-mode.sh` 8/8 (new cases: wrong order via `run.sh --gameinfo proxy-above-metamod`, Plugin Mode without the line), each asserting the line, the JSON and the warning or its absence; smoke 257/0/4 in the Proxy, under-Metamod and fallback runs.
- 2026-12-04 (agent): Reconciled with D10 + D08 (merged `hardening/spec-d` 72ba15b5). The core uses D08's `IHost::Mode()`/`IsMetamodLoaded()`; `kCoreAbiVersion` stays 3. The Proxy's report runs at the top of D10's `Fail()`, so fail-open and `-css_fail_closed` both log the line and write `mode: none` before continuing or `_exit(1)`. Doctest 218/218; `proxy-mode.sh` 11/11 incl. the fail-closed cases.
- 2026-12-04 (review agent): Review + fix round on #66, head feef3b4c (fixes 7d3a0648 + merge of `hardening/spec-d` 8e7e8b10, D07, clean). Merged into `hardening/spec-d` as 0ce11249.
  - Fixed: the Proxy wrote `status/loader.json` into its own install's addon dir and the core into its root, so with `+css_basepath` (several servers on one install) or an install not named `counterstrikesharp` there were two contradicting files. The Proxy now reads `+css_basepath` from `/proc/self/cmdline` (`ArgumentMatcher` keeps an argument's value) and writes the core's file.
  - Fixed: atomic write (`loader.json.tmp` + `rename`), so a panel polling during boot never reads a truncated file. `shortcut:` Windows removes before rename.
  - Status file contract (documented at `WriteLoaderStatus`, for D12's docs): `<root>/status/loader.json`, `<root>` = `csgo/addons/counterstrikesharp` or `csgo` + `+css_basepath`; one file per server, `status/` created if missing, replaced each boot. Fields: `mode` (`plugin`/`proxy`/`none`), `metamod_loaded` (bool or null), `gameinfo_line` (`absent`/`no_metamod_line`/`above_metamod`/`below_metamod` or null), `reason`, `proxy_abi_version` (int or null), `core_abi_version` (int or null), `time` (Unix seconds; older than the server start means this boot reported nothing).
  - Tests: ArgumentMatcher value cases; a gameinfo fixture with CS2's `game` keys outside SearchPaths (ParseGameinfo is correct on the real 14201 gameinfo.gi); no `.tmp` left behind. e2e: every case checks there is exactly one `status/loader.json`; the wrong-ABI case runs with `+css_basepath addons/counterstrikesharp/instance2` and the file lands there.
  - Verified: sniper build, doctest 219/219, Proxy NEEDED libc + libdl only, `proxy-mode.sh` 11/11, Plugin Mode smoke 257/0/4, CI green.
  - Accepted (lead): on a Proxy failure gameinfo and Metamod stay unknown (the Proxy doesn't parse gameinfo.gi), so a wrong line order plus a core failure gives no order warning; the core failure is the actionable fact.
