# 06: Proxy Mode under Metamod (ordering A)

Spec: `.scratch/hardening-d-own-loader/spec.md` (Bootstrap and core split, Proxy, KHook).

**What to build:** With `Game csgo/addons/metamod` above `Game csgo/addons/counterstrikesharp/proxy` (install layout A), Metamod's loader picks the Proxy as its game DLL. The Bootstrap's `Load()` detects the Proxy through its exported symbol `CounterStrikeSharpProxyCore` (`dlopen` with `RTLD_NOLOAD`; it tests that the export exists, not its value, which is still null while Metamod loads plugins) and only hands over `ISmmAPI` and Metamod's all-plugins-loaded. It never loads a second core. `meta unload` of the Bootstrap withdraws the API. A missing or broken Metamod core leaves CounterStrikeSharp running.

**Blocked by:** 05

**Status:** ready-for-human (PR #59, merged into `hardening/spec-d`; spec PR #52 spec-d→spec-c. ACs 1–2 partly met: the CS2Fixes + MultiAddonManager run moved to 11)

**Tier:** 2 add-on · must

**Size / risk:** M · med. Init patch order relative to Metamod's loader thunk is inferred from source and needs live confirmation.

- [ ] Live: Metamod + CS2Fixes + MultiAddonManager + CounterStrikeSharp in Proxy Mode all load; `meta list` shows the Bootstrap (partly: Metamod + CounterStrikeSharp in Proxy Mode load and `meta list` shows `[01] CounterStrikeSharp`; CS2Fixes/MultiAddonManager not run, moved to 11)
- [ ] `Utilities.MetaFactory("MultiAddonManager003")` returns non-null, already during CounterStrikeSharp plugin load (partly: proven with Metamod's own `IPluginManager` during plugin load; MultiAddonManager not run, moved to 11)
- [x] With `metamod.2.cs2.so` removed: server and CounterStrikeSharp run; `MetaFactory` returns null
- [x] gameinfo with only the Metamod line: Plugin Mode, unchanged behaviour (automatic fallback)
- [x] `meta unload` of the Bootstrap in Proxy Mode: no crash, `MetaFactory` returns null afterwards

## Comments

- 2026-12-03: From D02 (PR markus-wa/CounterStrikeSharp#43): Metamod's KHook::Shutdown (on Disconnect) with the core's hooks outer silently drops the core's inline hook and the next call through the shared slot SIGSEGVs (30/30 in the spike). Live-check whether anything calls a shared hooked target after Disconnect; if so, this ticket needs a mitigation (KHook never restores vtable slots).
- 2026-12-03 (agent): Implemented on `spec-d/06-proxy-mode-under-metamod`, draft PR markus-wa/CounterStrikeSharp#59.
  - **Bootstrap:** `ProxyLoaded()` = `dlopen(<proxy path>, RTLD_NOLOAD)` + the `CounterStrikeSharpProxyCore` export exists (its value isn't read). If so: `LoadCore` (same library, one instance) → `ICore::AttachMetamod(this)`, no Start, no Metamod listener. `Unload` → `AttachMetamod(nullptr)`. All-plugins-loaded is forwarded in both modes. Windows: always Plugin Mode (`shortcut:` until 13).
  - **Contract:** `ICore::AttachMetamod(IHost*)`, `kCoreAbiVersion` = 2. The own host's `MetaFactory` forwards to the attached Metamod host.
  - **All-plugins-loaded:** `AllPluginsLoadedGate` (host.h) fires once per start, at the later of the host's call and the Bootstrap's call while attached. Overlaps 07, which should reuse the gate.
  - **Init order confirmed live:** Metamod's Init thunk is outer. The Bootstrap's `Load` runs before the Proxy starts the core, and Metamod's DLLInit_Post comes after the Proxy's all-plugins-loaded call.
  - **Live bug in the D05 Proxy, fixed:** Metamod's loader names the game DLL `…/linuxsteamrt64//libserver.so`; the path stripping counted the empty component, so the Proxy failed to load the server, and having pinned itself already, sent the Bootstrap into handover with no core running. Now repeated slashes count as one separator (doctest), and the Proxy pins itself only once it serves the real server, so a failing Proxy is unloaded by Metamod's loader and CSS falls back to Plugin Mode.
  - **D02's `KHook::Shutdown` concern:** not reachable at quit. The Proxy's Shutdown thunk (IS2S slot 4) stops the core and removes its hooks before Metamod's Disconnect thunk runs `KHook::Shutdown`. Quit exits 0 in every Metamod run. Still unverified with CS2Fixes' hooks (11).
  - **e2e:** `run.sh --gameinfo proxy-metamod`, `--addons DIR`, `--remove-addon PATH`. `proxy-mode.sh` gains "boot under Metamod" and "Metamod core missing". New fixture `managed/CounterStrikeSharp.Tests.MetaFactory`.
- 2026-12-03 (agent, review round): PR markus-wa/CounterStrikeSharp#59, fixes 9b81700d and 3b6145fe. Merged into `hardening/spec-d` (merge c147af7f); spec PR #52 spec-d→spec-c.
  - Fixed:
    - The Proxy links with `-Bsymbolic`. Its `&CreateInterface` self-check went through the GOT and could bind to libtier0's `CreateInterface`, so the guard could miss and the Proxy would serve itself recursively (a regression from D05, which compared handles).
    - New e2e `--gameinfo proxy-unreachable` plus a case: a Proxy that can't load the real server is unloaded by Metamod's loader, which falls back to `Game csgo`, and the Bootstrap runs Plugin Mode (smoke 257/0/4).
    - The under-Metamod case also runs `meta load` after `meta unload`: MetaFactory works again, all-plugins-loaded still fired once.
  - Scope addition, install layout A (decided by Markus 2026-12-03): the Proxy lives at `csgo/addons/counterstrikesharp/proxy/bin/linuxsteamrt64/libserver.so` (Windows later `…/proxy/bin/win64/server.dll`), line `Game csgo/addons/counterstrikesharp/proxy`, below Metamod's line when Metamod is installed. Changed: build output and CI import check, Proxy path parsing (game dir 6 up; core in `addons/counterstrikesharp/bin/linuxsteamrt64`), the Bootstrap's lookup (`../../proxy/bin/linuxsteamrt64/libserver.so`), e2e staging and gameinfo lines, GLOSSARY. Spec D updated in `hardening/plan`.
  - Checked OK: the ABI handshake in each mixed combination (every mismatch fails clearly, none crashes); `meta unload`/`meta load` (Bootstrap pinned, `g_metamodHost` cleared on unload, nothing dangles); ordering (DLLInit_Post only after the real Init returned OK); Windows (always Plugin Mode).
  - Skipped (nits): `AllPluginsLoadedGate` lives in host.h although core-internal (07 reuses it from there); a gate pending at detach never fires (not reachable); the Bootstrap's "the Proxy runs the core" line also appears when the Proxy later fails open.
  - Verified at 3b6145fe: doctest 207/207 (sniper), managed 335/335, Proxy NEEDED libc+libdl only and FLAGS SYMBOLIC, exports `CreateInterface` + `CounterStrikeSharpProxyCore` only. `proxy-mode.sh` 6/6 ok (no Metamod 257/0/4; core missing; ABI 999; under Metamod incl. unload/reload 257/0/4; Metamod core missing; proxy-unreachable → Plugin Mode 257/0/4; all exit 0). Plugin Mode smoke 257/0/4. CI all green.
  - Open, moved to 11: the CS2Fixes + MultiAddonManager coexistence run (ACs 1–2) and the D02 `KHook::Shutdown` concern with third-party hooks.
