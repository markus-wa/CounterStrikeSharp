#pragma once

namespace counterstrikesharp {

// Fast exit at quit (Linux): once armed, exit() ends the process right after the exit handlers registered after
// InstallFastExit (the .NET runtime's, so its ProcessExit and the managed log flush still run), with stdio flushed and the
// exit status kept, skipping every handler registered before and _dl_fini's library destructors. Those include tier0's
// teardown of the engine's mimalloc heap, which the .NET runtime allocates on from its threads still alive at exit, and
// which sometimes spins forever on a cyclic thread-free list (a server hanging at quit until it is killed, ticket 20).

// Registers the exit handler once and pins the library it is in (RTLD_NODELETE), so the handler outlives any dlclose of
// it. Call before the .NET runtime starts. False when it could not: exit() then runs as without it.
bool InstallFastExit();

// From now on exit() takes the fast way. Only once the core stopped with the server: an exit() before (an error path) runs
// every handler and destructor as without it.
void ArmFastExit();

} // namespace counterstrikesharp
