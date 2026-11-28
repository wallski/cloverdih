#include "hook.h"
#include "memory.h"

#include <windows.h>
#include <cstring>

namespace Hook {

    void* SwapVTableEntry(void** vtable, int index, void* replacement)
    {
        if (!vtable)
        {
            return nullptr;
        }

        unsigned long oldProtect = 0;
        if (!Memory::Protect(&vtable[index], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            return nullptr;
        }

        void* original = vtable[index];
        vtable[index] = replacement;

        unsigned long ignored = 0;
        Memory::Protect(&vtable[index], sizeof(void*), oldProtect, &ignored);
        return original;
    }

    void* HookVirtual(void* instance, int index, void* replacement)
    {
        if (!instance)
        {
            return nullptr;
        }

        auto** vtable = *reinterpret_cast<void***>(instance);
        return SwapVTableEntry(vtable, index, replacement);
    }

    bool SwapVirtual(void* instance, int index, void* replacement, void** original)
    {
        void* previous = HookVirtual(instance, index, replacement);
        if (!previous)
        {
            return false;
        }
        if (original)
        {
            *original = previous;
        }
        return true;
    }

    void* HookIat(HMODULE module, const char* functionName, void* replacement)
    {
        if (!module || !functionName || !replacement)
        {
            return nullptr;
        }

        auto* base = reinterpret_cast<unsigned char*>(module);
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        {
            return nullptr;
        }

        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE)
        {
            return nullptr;
        }

        const IMAGE_DATA_DIRECTORY& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (directory.VirtualAddress == 0 || directory.Size == 0)
        {
            return nullptr;
        }

        auto* descriptor = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress);
        for (; descriptor->Name != 0; ++descriptor)
        {
            const DWORD nameRva = descriptor->OriginalFirstThunk != 0 ? descriptor->OriginalFirstThunk : descriptor->FirstThunk;
            auto* thunk = reinterpret_cast<IMAGE_THUNK_DATA*>(base + nameRva);
            auto* iat = reinterpret_cast<IMAGE_THUNK_DATA*>(base + descriptor->FirstThunk);
            if (!thunk || !iat)
            {
                continue;
            }

            for (; thunk->u1.AddressOfData != 0; ++thunk, ++iat)
            {
                if (IMAGE_SNAP_BY_ORDINAL(thunk->u1.Ordinal))
                {
                    continue;
                }

                auto* imported = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + thunk->u1.AddressOfData);
                if (!imported->Name || strcmp(imported->Name, functionName) != 0)
                {
                    continue;
                }

                void* original = reinterpret_cast<void*>(iat->u1.Function);
                unsigned long oldProtect = 0;
                if (!Memory::Protect(&iat->u1.Function, sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect))
                {
                    return nullptr;
                }

                iat->u1.Function = reinterpret_cast<ULONG_PTR>(replacement);

                unsigned long ignored = 0;
                Memory::Protect(&iat->u1.Function, sizeof(void*), oldProtect, &ignored);
                return original;
            }
        }

        return nullptr;
    }
}
