#pragma once

#include <cstdint>
#include <windows.h>

namespace Hook {

    void* SwapVTableEntry(void** vtable, int index, void* replacement);
    void* HookVirtual(void* instance, int index, void* replacement);
    bool SwapVirtual(void* instance, int index, void* replacement, void** original);
    void* HookIat(HMODULE module, const char* functionName, void* replacement);
}
