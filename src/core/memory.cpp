#include "memory.h"

#include <windows.h>
#include <tlhelp32.h>
#include <cstring>
#include <vector>

namespace Memory {

    uintptr_t GetModuleBase(const wchar_t* moduleName)
    {
        HMODULE module = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, moduleName, &module))
        {
            return reinterpret_cast<uintptr_t>(module);
        }
        return 0;
    }

    size_t GetModuleSize(const wchar_t* moduleName)
    {
        uintptr_t base = GetModuleBase(moduleName);
        if (!base)
        {
            return 0;
        }

        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        {
            return 0;
        }

        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE)
        {
            return 0;
        }

        return nt->OptionalHeader.SizeOfImage;
    }

    static int HexValue(char c)
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    uintptr_t FindPattern(uintptr_t start, size_t size, const char* pattern)
    {
        std::vector<int> bytes;
        const char* cursor = pattern;

        while (*cursor)
        {
            while (*cursor == ' ')
            {
                ++cursor;
            }
            if (!*cursor)
            {
                break;
            }

            if (cursor[0] == '?' && cursor[1] == '?')
            {
                bytes.push_back(-1);
                cursor += 2;
            }
            else
            {
                int high = HexValue(cursor[0]);
                int low = HexValue(cursor[1]);
                if (high < 0 || low < 0)
                {
                    break;
                }
                bytes.push_back((high << 4) | low);
                cursor += 2;
            }
        }

        if (bytes.empty() || size < bytes.size())
        {
            return 0;
        }

        const size_t limit = size - bytes.size();
        for (size_t i = 0; i <= limit; ++i)
        {
            bool matched = true;
            for (size_t j = 0; j < bytes.size(); ++j)
            {
                if (bytes[j] < 0)
                {
                    continue;
                }
                if (*reinterpret_cast<const unsigned char*>(start + i + j) != static_cast<unsigned char>(bytes[j]))
                {
                    matched = false;
                    break;
                }
            }
            if (matched)
            {
                return start + i;
            }
        }

        return 0;
    }

    uintptr_t FindPattern(const wchar_t* moduleName, const char* pattern)
    {
        uintptr_t base = GetModuleBase(moduleName);
        size_t size = GetModuleSize(moduleName);
        if (!base || !size)
        {
            return 0;
        }
        return FindPattern(base, size, pattern);
    }

    bool Protect(void* address, size_t size, unsigned long newProtect, unsigned long* oldProtect)
    {
        DWORD previous = 0;
        if (!VirtualProtect(address, size, newProtect, &previous))
        {
            return false;
        }
        if (oldProtect)
        {
            *oldProtect = previous;
        }
        return true;
    }

    bool WriteBytes(void* address, const void* data, size_t size)
    {
        unsigned long oldProtect = 0;
        if (!Protect(address, size, PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            return false;
        }

        memcpy(address, data, size);

        unsigned long ignored = 0;
        Protect(address, size, oldProtect, &ignored);
        return true;
    }
}
