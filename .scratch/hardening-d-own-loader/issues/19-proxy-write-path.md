# 19: Proxy Mode resets the engine's default write path like Metamod

Spec: `.scratch/hardening-d-own-loader/spec.md` (Proxy (Linux first): the `Game csgo/addons/counterstrikesharp/proxy` line; Level lifecycle in Proxy Mode: parity with Metamod's provider).

**Problem:** The engine's default write path is the first `Game` line of gameinfo.gi. Metamod resets it after it loads (`libraries/metamod-source/core/provider/source2/provider_source2.cpp`, `Notify_DLLInit_Pre`): it removes every search path containing "metamod" from 13 path IDs, then re-adds the first GAME path as `DEFAULT_WRITE_PATH`. The Proxy is libc/libdl-only and did no such reset. So in Proxy Mode, with or without Metamod, SourceTV demos (`tv_record`) landed in `csgo/addons/counterstrikesharp/proxy/`, and `writeid` failed with `Couldn't open cfg/banned_user.cfg`. Found in D12's review.

**What to build:** In Proxy Mode the core does Metamod's reset for the Proxy's search paths at start, before plugins load. Under Metamod it runs after Metamod's own reset. It removes the Proxy's paths from Metamod's path IDs and makes the first remaining GAME path (`csgo/`) the default write path. It fails soft with one console line. Plugin Mode is unchanged. `console.log` from `-condebug` stays where the engine opened it, as with Metamod. Install docs: the "Known issue" note goes.

**Blocked by:** 05, 06, 12

**Status:** resolved (PR #73, merged into `hardening/spec-d` as 333b7da3)

**Tier:** 2 add-on · must

**Size / risk:** S · med (IFileSystem at compiled vtable slots; needed live validation in 3 modes)

- [x] Proxy Mode without Metamod and under Metamod: `tv_record` demo in `csgo/`, `writeid` writes `csgo/cfg/banned_user.cfg`
- [x] No search path of the Proxy is left after start; map change and quit still work (engine reaches `CNetworkSystem::Shutdown()`)
- [x] Plugin Mode unchanged; `console.log` location unchanged in all modes
- [x] Fails soft (one console line, search paths unchanged) when IFileSystem, the Proxy's paths or a GAME path are missing
- [x] Install docs' Known issue note replaced

## Comments

- 2026-12-04 (agent): First implementation, b0ba8e60 (`ResetOwnWritePath` in `src/core/own_host.cpp`, called from `Core::StartOnOwnHost` before `Start`; e2e `eng/e2e/cases/write-path.sh`; docs). The session ended before push.
- 2026-12-04 (agent, resume): Reviewed b0ba8e60, fixed it, and opened draft PR markus-wa/CounterStrikeSharp#73 (commits 19b16734 + merges of `hardening/spec-d` 5c555072 and fe747fee, merge commits, no conflicts).
  - Bug in b0ba8e60: it matched search paths by `std::filesystem::equivalent` to the Proxy's directory. A live `path` listing showed the Proxy's GAMEBIN (`proxy/bin/linuxsteamrt64/`, `proxy/bin/`) and its content and shader counterparts (`content/csgo/addons/counterstrikesharp/proxy/`, `src/shaders/...`) still there; Metamod removes all of its own. Fix: a path belongs to the Proxy when it contains `/addons/<name>/proxy/`, from the core library's path (`ProxySearchPathMarker`), as Metamod's contain "metamod". Now 6 paths are removed without Metamod and 5 under it.
  - Second bug: when no GAME path was left, b0ba8e60 had already removed the Proxy's paths and left the write path on the Proxy's directory. The reset is now planned as data first (`PlanWritePathReset` in `own_host.h`, doctest), so it changes everything or nothing.
  - Engine Feature: none. Engine Features gate Bindings, and these calls are compiled IFileSystem slots used the same way as Metamod's. That matches the precedent of LevelEvents' ILoopMode slots. A `shortcut:` comment says to add Slot Bindings if a CS2 update moves the slots without bumping `VFileSystem017`. Gating on an Engine Feature would also push the reset after binding resolution in `Start`.
  - ABI: IHost/ICore unchanged (stays 4). The Proxy directory comes from the core library's own path via `dladdr`, so ProxyServices didn't change.
  - Order: the reset runs before `Start`'s already-running/stopped guards (D18). It's idempotent: a second call finds no Proxy path and logs that.
  - Write paths after the fix (e2e + `-condebug` probe):

    | Mode | `-condebug` console.log | `tv_record` demo | `writeid` |
    |---|---|---|---|
    | Plugin (Metamod) | `addons/metamod/` | `csgo/` | `csgo/cfg/banned_user.cfg` |
    | Proxy, no Metamod | `addons/counterstrikesharp/proxy/` | `csgo/` | `csgo/cfg/banned_user.cfg` |
    | Proxy under Metamod | `addons/metamod/` | `csgo/` | `csgo/cfg/banned_user.cfg` |

  - e2e `write-path.sh`, in all 3 modes: `tv_record`, `changelevel` (ends the demo), `writeid`, `path`, quit. It asserts the demo is in `csgo/` and `banned_user.cfg` is in `csgo/cfg/`, neither under `addons/`. No search path listed after the core started may belong to the Proxy (the engine lists them once at boot too, before the reset). Proxy modes also check the reset line and that the core stopped. Quit is judged by `^CNetworkSystem::Shutdown()$`, not the exit code (exits were 137, the known quit flake).
  - Verified on 98de54c8 (after merging fe747fee): sniper build, doctest 222/0 (32 skipped), khook-instance 3/3 + 3/3, write-path.sh 3/3, coexistence.sh 4/4. On 19b16734 (5c555072 base): proxy-mode.sh 11/11 (2 are the expected fail-closed exit-1 boots), level-lifecycle.sh 3/3, meta-unload.sh 4/4, Plugin Mode smoke 257/0/4.
  - Limits: when the Proxy fails open (core missing or wrong ABI), the server runs vanilla and its write path stays in the Proxy's directory, because the reset lives in the core. Files written there before the fix stay put.
- 2026-12-04 (agent, review): One review+fix round on PR #73; final head 7e625231 (base `hardening/spec-d` fe747fee, unchanged); CI green. Full review: `tmp/d19-review.md`.
  - Spec checks pass. It matches Metamod's `Notify_DLLInit_Pre` (same 13 IDs, calls and path type 0), and it's stricter where it deviates: all-or-nothing plus one log line. The `/addons/<name>/proxy/` marker has no false matches (other `proxy` dirs, `+css_basepath`), and its misses fail soft. `ifilesystem.h` is identical in the submodule and in the e2e s2sdk, and all 5 slots are proven live. Under Metamod it removes the Proxy's 5 paths after Metamod's reset. Plugin Mode is untouched.
  - Fixed 7e625231: with the Metamod core missing (spec row 4) or the Proxy's line above Metamod's, Metamod's reset never runs, so the write path became `csgo/addons/metamod/`. Seen live in proxy-mode.sh. The plan now skips Metamod's directory; new doctest; proxy-mode.sh asserts `csgo/` in both cases.
  - Fixed 57b7ec26: write-path.sh's search-path check passed vacuously with no `path` listing. It now requires the listing, `DEFAULT_WRITE_PATH …/csgo/`, and a Proxy path in the boot listing exactly in Proxy Mode. Replayed on 3 good and 5 mutated logs. The docs now cover the fail-open write path.
  - Open questions: (a) out of scope plus a docs note; a Proxy-side fix needs SDK layouts and breaks libc/libdl-only. (b) No release note: Proxy Mode has never shipped (not in v1.0.381-hardening.1). Release checklist draft: added step 3c `write-path.sh`.
  - Remaining limit: under Metamod, a Metamod plugin that writes through the default write path in its Load still writes into `proxy/` (Metamod plugins load before the core starts).
  - Verified on 7e625231: sniper build, doctest 223/0 (32 skipped), khook 3/3 x2, write-path.sh 3/3, proxy-mode.sh 11/11, level-lifecycle.sh 3/3. Quit judged by `^CNetworkSystem::Shutdown()$` (137 = D20).
