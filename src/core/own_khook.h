#pragma once

namespace counterstrikesharp {

// CounterStrikeSharp's own KHook instance (makefiles/own_khook.cmake): what the own Host sets
// KHook::__exported__khook to, as Metamod's ISmmAPI::GetDetourInterface does for the Metamod host. Returned as void*
// like GetDetourInterface, because the instance is built in a TU whose KHook namespace is renamed (see own_khook.cpp);
// the caller casts it to KHook::IKHook*. Never shut down: Metamod's KHook may chain through its detours.
void* OwnKHookInstance();

} // namespace counterstrikesharp
