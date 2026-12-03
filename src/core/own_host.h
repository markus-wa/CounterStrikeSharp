#pragma once

#include "core/host.h"

namespace counterstrikesharp {

// The own host (Proxy Mode, Linux): the core's Host when the Proxy loaded it, built from the Proxy's services. Factories
// from the Proxy, console print through tier0's Msg (resolved at runtime), CounterStrikeSharp's own KHook instance
// (core/own_khook.h), no Metamod API. Created on the first call and never destroyed: the core keeps pointing at its host.
IHost& OwnHost(const ProxyServices& services);

} // namespace counterstrikesharp
