#pragma once

#include <cstdint>
#include <cstddef>

namespace Memory {

    uintptr_t GetModuleBase(const wchar_t* moduleName);
    size_t GetModuleSize(const wchar_t* moduleName);

    uintptr_t FindPattern(uintptr_t start, size_t size, const char* pattern);
    uintptr_t FindPattern(const wchar_t* moduleName, const char* pattern);

    bool Protect(void* address, size_t size, unsigned long newProtect, unsigned long* oldProtect);
    bool WriteBytes(void* address, const void* data, size_t size);
}
