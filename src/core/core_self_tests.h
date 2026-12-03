#pragma once

// Runs the Layout self-tests (core/self_tests.h) on the engine's data, each once per load at the earliest point it can:
// - schema system: in ResolveCoreBindings, before anything reads the schema;
// - ConVarData and KeyValues3: at load, once the verified ICvar exists and before any ConVar or command is registered;
// - entity identity, pawn component and VData: on the first spawned entity that shows each, before plugins see it (not
//   run while cssharp.entity/lifecycle-events is disabled: the core then sees no spawned entity);
// - CGlobalVars: on the first simulating frame after the tick count advanced.
// No entity exists and no frame has run at load, so the last three report late: their Layout Bindings are pending
// until then. On Windows (no fork) none runs: they are reported "not checked on Windows".
//
// Debug switch for live tests of the fail-soft path: CSSHARP_FAIL_SELF_TEST=<Layout Binding key> fails the self-test
// that covers the key after it ran.
// shortcut: an env switch, not config; replace it if self-tests ever need a supported way to be skipped or forced.

#include <functional>
#include <span>
#include <string_view>

#include "core/self_tests.h"

class ICvar;
class CEntityInstance;

namespace counterstrikesharp::bindings {

// Runs check isolated (RunIsolated), applies the debug switch and logs the outcome. Does not touch the report.
SelfTestOutcome RunCoreSelfTest(std::span<const std::string_view> keys, const std::function<SelfTestResult()>& check);

// ConVarData and KeyValues3, on the verified ICvar. Call at load after VerifiedCvar.
void RunBootSelfTests(ICvar* cvar);

// The entity self-tests still pending, on a spawned entity. Call before managed OnEntitySpawned.
void RunEntitySelfTests(CEntityInstance* entity);

// CGlobalVars while pending. Call on every game frame.
void RunFrameSelfTests(bool simulating);

} // namespace counterstrikesharp::bindings
