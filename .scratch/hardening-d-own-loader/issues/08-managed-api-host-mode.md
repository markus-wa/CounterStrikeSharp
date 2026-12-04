# 08: Managed API for Host mode and Metamod reachability

Spec: `.scratch/hardening-d-own-loader/spec.md` (Managed API).

**What to build:** Additive managed API:
- `Server.HostMode` (`Plugin`/`Proxy`) and `Server.IsMetamodLoaded`. Proposed names; final names are set in this ticket.
- `Utilities.MetaFactory` returns `IntPtr.Zero` when the Host has no Metamod API.
- `OnMetamodAllPluginsLoaded` fires once in every mode with 07's timing, and a new `OnAllPluginsLoaded` alias fires at the same moment. The old name is not obsoleted.

**Blocked by:** 05

**Status:** resolved (PR #65, merged into `hardening/spec-d` as 72ba15b5; Markus's final confirmation of the public names is still open; spec PR #52 is not merged)

**Tier:** 2 add-on · must

**Size / risk:** S · low

- [x] API.Tests through a fake Host: `MetaFactory` null without a Metamod API; both all-plugins-loaded listeners fire exactly once; `HostMode`/`IsMetamodLoaded` mirror the Host (`HostModeTests` fakes the Host through the managed seams; "exactly once" is proven by the native `AllPluginsLoadedGate` doctests and live in all modes, since managed can't see firing)
- [x] Existing plugins using `OnMetamodAllPluginsLoaded` and `MetaFactory` compile and run unchanged in Plugin Mode (signatures unchanged, ApiCompat-additive against v202; Plugin Mode e2e case passes)
- [x] Docfx: "Plugin Mode and Proxy Mode" page covering detection, `MetaFactory` null, hook order next to Metamod plugins, and no unload in Proxy Mode (`docfx/docs/features/plugin-mode-and-proxy-mode.md`)

## Comments

- 2026-12-03 (agent): Implemented on `spec-d/08-managed-api-host-mode`, draft PR markus-wa/CounterStrikeSharp#65.
  - Names (permanent public API, additive), kept as the spec has them: `Server.HostMode` (enum `CounterStrikeSharp.API.HostMode { Plugin = 0, Proxy = 1 }`), `Server.IsMetamodLoaded`, `Listeners.OnAllPluginsLoaded`. `OnMetamodAllPluginsLoaded` is not obsoleted. `Utilities.MetaFactory` keeps its `IntPtr?` signature (native `IntPtr.Zero`, managed `null`).
  - Native: `IHost::Mode()` and `IHost::IsMetamodLoaded()` (Metamod host `Plugin`/`true`; own host `Proxy`/`g_metamodHost != nullptr`). `kCoreAbiVersion` 2 → 3. New natives `GET_HOST_MODE`, `IS_METAMOD_LOADED`. The core fires `OnAllPluginsLoaded` together with `OnMetamodAllPluginsLoaded`, behind the existing gate.
  - Managed seams follow the repo pattern (`Server.QueryHostMode`, `Server.QueryMetamodLoaded`, `Utilities.FindMetaInterface`).
  - e2e: the MetaFactory probe logs HostMode/IsMetamodLoaded and both listeners; `proxy-mode.sh` gains a Plugin Mode case.
  - Naming caveats, documented in the XML docs and the docfx page: `Listeners.OnAllPluginsLoaded` shares its name with `BasePlugin.OnAllPluginsLoaded(bool)`, which fires at another moment (all CSS plugins loaded). `IsMetamodLoaded` means "Metamod's API is reachable": in Proxy Mode it is false after `meta unload` of the Bootstrap although Metamod still runs.
  - Verified: API.Tests 343/343, doctest 207/207 (sniper), `proxy-mode.sh` 7/7 cases (40 checks), smoke 257/0/4.
- 2026-12-03 (review agent): Review + fix round on #65, head a1c0cdfc (docs fix f3da90a1 + merge of `hardening/spec-d` 8c673d6e, D10; only conflict `proxy-mode.sh`, both sides' cases kept). Merged into `hardening/spec-d` as 72ba15b5.
  - Checked, no change: the ABI bump is needed (IHost's vtable grows; `GetCore` enforces it for every host, covered by host_test and the e2e ABI-999 case; no out-of-tree IHost implementers). `IsMetamodLoaded` reads `g_metamodHost` unsynchronised, like `MetaFactory`; it's written and read on the main thread only. The alias is a new callback name with no prior users.
  - Fixed, docs only: `HostMode` reports the mode that took effect (Proxy fallback → `Plugin`); `IsMetamodLoaded` says "API reachable, not Metamod runs" up front; `IPlugin.OnAllPluginsLoaded(bool)` cross-references the listener.
  - Skipped (advisory): `MetaFactoryIsNullWithoutMetamodsApi` mostly tests the fake (the real null is covered by e2e only).
  - Verified at a1c0cdfc: API.Tests 343/343, doctest 212/212 (sniper), `proxy-mode.sh` 10/10 cases (42 checks, incl. D10's fail-closed), smoke 257/0/4, CI green.
  - Decided by the lead: the names stay as the spec has them; final confirmation as permanent public API at the spec-level review.
