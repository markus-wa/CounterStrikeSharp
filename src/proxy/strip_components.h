#pragma once

#include <string.h>

namespace counterstrikesharp {

// Cuts the last `count` path components off path, in place. False when it has fewer. Repeated slashes are one separator:
// Metamod's loader names its game DLL `<Game path>/bin/linuxsteamrt64//libserver.so`.
inline bool StripComponents(char* path, int count)
{
    for (int i = 0; i < count; i++)
    {
        char* slash = strrchr(path, '/');
        while (slash && slash > path && slash[-1] == '/')
            slash--;
        if (!slash || slash == path) return false;
        *slash = '\0';
    }
    return true;
}

} // namespace counterstrikesharp
