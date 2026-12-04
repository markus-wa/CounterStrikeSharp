#include <doctest.h>

#include <string>
#include <vector>

#include "proxy/slot_patch.h"

using counterstrikesharp::SlotPatch;

// Two hookers stacked on one vtable slot, as the Proxy and Metamod's loader are on ISource2Server::Init: the Proxy
// patches first (inner), the other hooker on top of it (outer). Each thunk records itself and calls its original.
namespace {
std::vector<std::string> calls;
SlotPatch inner, outer;

void Original(void*) { calls.emplace_back("original"); }
void InnerThunk(void* self)
{
    calls.emplace_back("inner");
    reinterpret_cast<void (*)(void*)>(inner.original)(self);
}
void OuterThunk(void* self)
{
    calls.emplace_back("outer");
    reinterpret_cast<void (*)(void*)>(outer.original)(self);
}

constexpr int kSlot = 3;

std::vector<std::string> Call(void** vtable)
{
    calls.clear();
    reinterpret_cast<void (*)(void*)>(vtable[kSlot])(nullptr);
    return calls;
}

using Calls = std::vector<std::string>;

struct Stacked
{
    void* vtable[6] = {};
    Stacked()
    {
        vtable[kSlot] = reinterpret_cast<void*>(&Original);
        inner = {};
        outer = {};
        REQUIRE(inner.Install(vtable, kSlot, reinterpret_cast<void*>(&InnerThunk)));
        REQUIRE(outer.Install(vtable, kSlot, reinterpret_cast<void*>(&OuterThunk)));
        REQUIRE(Call(vtable) == Calls{ "outer", "inner", "original" });
    }
};
} // namespace

TEST_CASE("Slot restore: inner restored first leaves the outer hooker in place")
{
    Stacked s;
    CHECK_FALSE(inner.Restore());
    CHECK(Call(s.vtable) == Calls{ "outer", "inner", "original" });

    CHECK(outer.Restore());
    CHECK(s.vtable[kSlot] == reinterpret_cast<void*>(&InnerThunk));
    CHECK(Call(s.vtable) == Calls{ "inner", "original" });
}

TEST_CASE("Slot restore: outer restored first, then inner puts the original back")
{
    Stacked s;
    CHECK(outer.Restore());
    CHECK(Call(s.vtable) == Calls{ "inner", "original" });

    CHECK(inner.Restore());
    CHECK(s.vtable[kSlot] == reinterpret_cast<void*>(&Original));
    CHECK(Call(s.vtable) == Calls{ "original" });
}

TEST_CASE("Slot restore: an outer hooker that restores unconditionally (Metamod's loader) gets the inner thunk back")
{
    Stacked s;
    CHECK_FALSE(inner.Restore());
    s.vtable[kSlot] = outer.original; // Metamod writes back what it saved: the Proxy's thunk
    CHECK(Call(s.vtable) == Calls{ "inner", "original" });
}

TEST_CASE("Slot patch installs once and restores once")
{
    void* vtable[6] = {};
    vtable[kSlot] = reinterpret_cast<void*>(&Original);
    SlotPatch patch;
    CHECK_FALSE(patch.Restore());
    CHECK(patch.Install(vtable, kSlot, reinterpret_cast<void*>(&InnerThunk)));
    CHECK_FALSE(patch.Install(vtable, kSlot, reinterpret_cast<void*>(&OuterThunk)));
    CHECK(vtable[kSlot] == reinterpret_cast<void*>(&InnerThunk));
    CHECK(patch.Restore());
    CHECK_FALSE(patch.Restore());
    CHECK(vtable[kSlot] == reinterpret_cast<void*>(&Original));
}
