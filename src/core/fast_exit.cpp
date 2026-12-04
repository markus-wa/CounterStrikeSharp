#include "core/fast_exit.h"

#include <atomic>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

namespace counterstrikesharp {

namespace {
std::atomic<bool> installed, armed;

void FastExit(int status, void*)
{
    if (!armed) return;
    // shortcut: fflush(nullptr) locks every stream, so a thread blocked in a stdio read at exit (holding its stream's lock)
    // blocks it. exit() locks them too on glibc 2.44, not on 2.31 (Steam Runtime sniper); flush without the locks if a
    // server ever hangs here.
    fflush(nullptr);
    _exit(status);
}
} // namespace

bool InstallFastExit()
{
    if (installed) return true;
    Dl_info self{};
    if (!dladdr(reinterpret_cast<void*>(&FastExit), &self) || !self.dli_fname ||
        !dlopen(self.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE) || on_exit(&FastExit, nullptr) != 0)
        return false;
    installed = true;
    return true;
}

void ArmFastExit() { armed = true; }

} // namespace counterstrikesharp
