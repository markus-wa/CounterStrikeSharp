# 12: Packaging and install docs

Spec: `.scratch/hardening-d-own-loader/spec.md` (Packaging and install, Rollout).

**What to build:** The release package ships the Bootstrap and `.vdf` (same locations), the core, the Proxy and the managed runtime. Extracting it over an existing install changes nothing about how the server loads. Install layout A (decided by Markus 2026-12-03, implemented in 06): the Proxy ships at `csgo/addons/counterstrikesharp/proxy/bin/linuxsteamrt64/libserver.so` (Windows later `…/proxy/bin/win64/server.dll`), and the opt-in line is `Game csgo/addons/counterstrikesharp/proxy`. The install docs gain a Proxy Mode section:
- where to put the line: above `Game csgo`, and below Metamod's line when Metamod is installed
- rollback
- what happens after a game update overwrites `gameinfo.gi` (automatic fallback)
- `-css_fail_closed`
- guidance for hosting panels
- a short "which mode am I in" pointer to the boot checker

**Blocked by:** 05

**Status:** resolved (PR #64, merged into `hardening/spec-d` as 2aa9b2f1; delivers D10's install-docs box)

**Tier:** 2 add-on · must

**Size / risk:** S · low

- [x] Release artifact contains all four parts for Linux; the Windows artifact is unchanged apart from the Bootstrap/core split
- [x] Upgrade in place on a Plugin Mode server: identical boot
- [x] INSTALL.md / docfx Proxy Mode section reviewed against a fresh install by following it literally

## Comments

- 2026-12-03 (agent): Draft PR markus-wa/CounterStrikeSharp#64 (base `hardening/spec-d`).
  - Packaging: no change needed; CMake already lays out everything under `build/addons`, which CI ships. Replaying the publish job's packaging on this PR's CI artifacts against the v1.0.381-hardening.1 zips: Linux adds `bin/linuxsteamrt64/counterstrikesharp_core.so` and `proxy/bin/linuxsteamrt64/libserver.so`, Windows adds `bin/win64/counterstrikesharp_core.dll`; nothing is removed.
  - Upgrade in place: new e2e option `run.sh --upgrade-from DIR`. The release zip with this package extracted over it boots in Plugin Mode with CSS boot lines identical to a fresh install; smoke 257/0/4, same skips as the old release.
  - Docs: a Proxy Mode section in docfx Getting Started plus a pointer in INSTALL.md, followed literally in 9 live scenarios (line with and without Metamod, panel snippet, rollback, game update, wrong order); each behaved as documented.
  - To reconcile in the review, against what merged:
    - D08: the docs link `../features/plugin-mode-and-proxy-mode.md`; that is the page D08 merged.
    - D09: "Which mode am I in?" named a log block; D09 merged one `Loader status:` line and `<root>/status/loader.json` (`csgo` + `+css_basepath` when set), contract in ticket 09.
    - D10: `-css_fail_closed` is a bare switch, exit code 1; it is never read once a game update drops the gameinfo line (vanilla or Plugin Mode then).
    - D10's open item: with the Proxy line above `Game csgo`, the engine's default write path moves to `csgo/addons/counterstrikesharp/proxy/` (`console.log` with `-condebug`); being investigated in this review.
  - ADR-0005's slot fix (3/5 → 3/4) was not made here (ADR-0005 is not on `hardening/spec-d`); done on `hardening/plan` in 85a314a0.
- 2026-12-04 (agent + review agent): Review + fix round on #64, head 9497650e (docs commit + merge 6616f7cc of `hardening/spec-d` 0ce11249, clean). Merged into `hardening/spec-d` as 2aa9b2f1.
  - Fixed (D09): "Which mode am I in" names the one `CSSharp: Loader status:` line (real example, ABI 3) and `<root>/status/loader.json` (`csgo/addons/counterstrikesharp` or under `+css_basepath`) with a field table; a missing or stale `time` means nothing reported this boot; status is not "started" (`API Loaded Successfully.`).
  - Fixed (D08): the link to `../features/plugin-mode-and-proxy-mode.md` resolves (page and features toc on spec-d); added a `Server.HostMode` pointer.
  - Fixed (D10): `-css_fail_closed` is a bare switch (`-css_fail_closed 0` is still on, the `+` form is not the flag), read only by the Proxy, so a game update that drops the line drops the protection (vanilla or Plugin Mode).
  - Fixed (standards): the fail-open text no longer says "logs one line" (the Proxy also logs `Loader status: mode=none`); the above-Metamod text names the boot checker warning (`gameinfo=above_metamod`) instead of "silently".
  - Write path (D10's open item): Proxy-only, documented as a Known issue under Enabling Proxy Mode (stay in Plugin Mode if you rely on demos or `writeid`). The engine's DEFAULT_WRITE_PATH/GAME is the first `Game` line; Metamod fixes it after load (`provider_source2.cpp:90-135`), the Proxy does not, and under Metamod, Metamod's fix-up then picks the Proxy dir as first GAME path. Fixed by ticket 19 (PR #73, 333b7da3): in Proxy Mode the core resets the write path like Metamod.

    | Mode | `-condebug` console.log | `tv_record` demo | `writeid` |
    |---|---|---|---|
    | Plugin (Metamod) | `csgo/addons/metamod/` | `csgo/` | `csgo/cfg/banned_user.cfg` |
    | Proxy, no Metamod | `csgo/addons/counterstrikesharp/proxy/` | `.../proxy/` | `Couldn't open cfg/banned_user.cfg` |
    | Proxy under Metamod | `csgo/addons/metamod/` | `.../proxy/` | `Couldn't open cfg/banned_user.cfg` |

  - Skipped (advisory): the panel snippet is a silent no-op when Metamod's line is commented, quoted or has a trailing comment (the server stays in Plugin Mode, safe; the docs tell operators to check the mode). docfx not built locally (not installed); relative links and anchors checked by hand.
  - Verified: snippet offline (no Metamod, Metamod with tab and spaces, run twice: idempotent, CRLF kept); live docs re-followed with this branch's build: no Metamod (`mode=proxy metamod=no gameinfo=no_metamod_line`), Metamod (`below_metamod`, `meta list` shows CSS), line above Metamod's (WARN, Metamod not loaded), core missing (fail open, `mode=none`), `-css_fail_closed` and `-css_fail_closed 0` (exit 1 before map load), `+css_fail_closed 1` (fails open), game update with nothing restored (vanilla, stale `time`); CI green on 9497650e.
