# 06: Proxy Mode under Metamod (ordering A)

Spec: `.scratch/hardening-d-own-loader/spec.md` (Bootstrap and core split, Proxy, KHook).

**What to build:** With `Game csgo/addons/metamod` above `Game csgo/addons/counterstrikesharp`, Metamod's loader picks the Proxy as its game DLL. The Bootstrap's `Load()` detects the running core through the Proxy's exported symbol (`dlopen` with `RTLD_NOLOAD`) and only hands over `ISmmAPI` and Metamod's all-plugins-loaded. It never loads a second core. `meta unload` of the Bootstrap withdraws the API. A missing or broken Metamod core leaves CounterStrikeSharp running.

**Blocked by:** 05

**Status:** ready-for-agent

**Tier:** 2 add-on · must

**Size / risk:** M · med. Init patch order relative to Metamod's loader thunk is inferred from source and needs live confirmation.

- [ ] Live: Metamod + CS2Fixes + MultiAddonManager + CounterStrikeSharp in Proxy Mode all load; `meta list` shows the Bootstrap
- [ ] `Utilities.MetaFactory("MultiAddonManager003")` returns non-null, already during CounterStrikeSharp plugin load
- [ ] With `metamod.2.cs2.so` removed: server and CounterStrikeSharp run; `MetaFactory` returns null
- [ ] gameinfo with only the Metamod line: Plugin Mode, unchanged behaviour (automatic fallback)
- [ ] `meta unload` of the Bootstrap in Proxy Mode: no crash, `MetaFactory` returns null afterwards

## Comments

- 2026-12-03: From D02 (PR markus-wa/CounterStrikeSharp#43): Metamod's KHook::Shutdown (on Disconnect) with the core's hooks outer silently drops the core's inline hook and the next call through the shared slot SIGSEGVs (30/30 in the spike). Live-check whether anything calls a shared hooked target after Disconnect; if so, this ticket needs a mitigation (KHook never restores vtable slots).
