#pragma once

namespace counterstrikesharp {

// One vtable slot the Proxy redirects to its thunk. The thunk calls original; restoring puts original back only while
// the slot still holds the thunk: a hooker that patched the slot after the Proxy (Metamod's loader does) saved the thunk
// as its original, so overwriting its pointer would drop it. It puts the thunk back when it leaves, and the thunk keeps
// forwarding to original. Plain memory: the caller makes the slot writable.
struct SlotPatch
{
    void** slot = nullptr;
    void* original = nullptr;
    void* thunk = nullptr;

    // False when already installed (an interface the engine asks for twice is patched once).
    bool Install(void** vtable, int index, void* replacement)
    {
        if (slot) return false;
        slot = &vtable[index];
        original = *slot;
        thunk = replacement;
        *slot = thunk;
        return true;
    }

    // Whether original is back in the slot.
    bool Restore()
    {
        if (!slot || *slot != thunk) return false;
        *slot = original;
        return true;
    }
};

} // namespace counterstrikesharp
