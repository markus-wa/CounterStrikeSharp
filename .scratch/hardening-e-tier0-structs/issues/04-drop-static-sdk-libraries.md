# 04: Drop interfaces.a and mathlib.a

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Static libraries and own types). E01 ticket 3. Base branch: `hardening/spec-c`.

**What to build:** The core no longer links the static SDK libraries, so their tier0 imports go with them.

- `interfaces.a` is pulled in only by `InterfaceReg` in `mm_plugin.cpp` (and brings `Plat_ExitProcess`): replace it with own `InterfaceReg`/`CreateInterface`.
- `mathlib.a` is pulled in only by `AngleVectors` in `natives_raytrace` (and brings `GetCPUInformation`): replace it with an own `AngleVectors`.
- Remove both from `makefiles/linux.base.cmake`; on Windows remove `mathlib.lib` too if nothing else needs it. `tier0.lib` stays (10).
- Shrink 02's list by any symbol no longer imported.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

**Tier:** 0 standalone · must

**Size / risk:** S · low.

- [ ] The link line has neither library; the build passes on Linux and Windows
- [ ] Doctest: own `AngleVectors` matches reference vectors
- [ ] Live: Metamod loads the plugin (`CreateInterface` works), and raytrace natives return the same results as on the base
