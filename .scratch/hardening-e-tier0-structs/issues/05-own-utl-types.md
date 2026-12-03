# 05: Own CUtlString, CBufferString, CUtlBuffer and CSplitString members

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Static libraries and own types). E01 ticket 4. Base branch: `hardening/spec-c`.

**What to build:** Own minimal definitions of the mangled members the core uses, so these 15 symbols no longer come from tier0 and lose their "refuse to start" row in 03's table.

- `CUtlString` (6 members), `CBufferString` (4), `CUtlBuffer` (4) and `CSplitString::Split`, defined in-tree with hidden visibility, implementing only what our callers (and the compiled `convar.cpp`/`keyvalues3.cpp`, `CCommand::Tokenize`) use.
- `CBufferString` crosses the engine boundary in ConVar callbacks: layout and allocator (`g_pMemAlloc`) must match the engine's, so a buffer the engine allocated can be read and freed by us and the other way round.

**Blocked by:** 03

**Status:** ready-for-agent

**Tier:** 2 add-on · must

**Size / risk:** M · med. `CBufferString` crosses the engine boundary in ConVar callbacks.

- [ ] 03's table has no tier0 row for these 15 symbols
- [ ] Doctest: own members behave as the callers expect (formatting, growth, tokenizing, KV3 array split)
- [ ] Live: a ConVar change callback with a string value, `FakeConVar` string set and get, a command with quoted arguments, and `DispatchSpawn` with a KV3 array behave as on the base
- [ ] Windows builds and behaves as today
