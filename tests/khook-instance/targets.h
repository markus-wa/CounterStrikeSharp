#pragma once

using TraceFn = void (*)(const char*);

// The hooked class: only its layout and slot signature are shared; the instances live in main.cpp.
struct Target
{
    virtual int Slot(int x) = 0; // vtable slot 0

  protected:
    ~Target() = default;
};
constexpr int kSlotIndex = 0;
