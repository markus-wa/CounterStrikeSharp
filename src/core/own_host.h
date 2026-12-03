#pragma once

#include "core/host.h"

namespace counterstrikesharp {

// The own host (Proxy Mode, Linux): the core's Host when the Proxy loaded it, built from the Proxy's services. Factories
// from the Proxy, console print through tier0's Msg (resolved at runtime), CounterStrikeSharp's own KHook instance
// (core/own_khook.h), Metamod's API only while the Bootstrap has handed it over. Created on the first call and never
// destroyed: the core keeps pointing at its host.
IHost& OwnHost(const ProxyServices& services);

// Undoes what the Proxy's `Game` line does to the engine's search paths, as Metamod does for its own line: the Proxy's
// directory leaves every search path, and the default write path (SourceTV demos, writeid) becomes the first remaining
// GAME path, csgo. Call once in Proxy Mode, before the core starts. Fails soft: one console line either way, and on a
// failure the search paths stay as they are. console.log stays where -condebug opened it, before this (as with Metamod).
void ResetOwnWritePath(const ProxyServices& services);

// The Metamod host whose MetaFactory the own host answers with (ICore::AttachMetamod), or null.
void SetOwnHostMetamod(IHost* metamodHost);

// Drives core's level start/end on the own host from the "game" loop mode, as Metamod's provider does for the Metamod
// host. Call once the core started (it hooks through the core's KHook instance and Slot Bindings) and before the
// server's Init registers the loop mode. Its hooks go with the core's at Stop (HookSet::ClearAll).
void HookOwnLevelEvents(ICore& core);

} // namespace counterstrikesharp
