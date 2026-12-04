#include "core/host.h"

#include <cctype>
#include <cstdio>
#include <string>

namespace counterstrikesharp {

void* FindInterface(CreateInterfaceFn factory, const char* name, bool anyVersion)
{
    int returnCode = 0;
    const std::string full(name);
    const size_t n = full.size();
    const auto digit = [&](size_t i) {
        return std::isdigit(static_cast<unsigned char>(full[i])) != 0;
    };
    if (n < 4 || digit(n - 4) || !digit(n - 3) || !digit(n - 2) || !digit(n - 1)) return factory(name, &returnCode);

    std::string candidate = full;
    for (int version = anyVersion ? 1 : std::stoi(full.substr(n - 3)); version <= 999; version++)
    {
        std::snprintf(&candidate[n - 3], 4, "%03d", version);
        if (void* found = factory(candidate.c_str(), &returnCode)) return found;
    }
    return nullptr;
}

} // namespace counterstrikesharp
