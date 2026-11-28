#include "crash.h"

#include <windows.h>
#include <dbghelp.h>
#include <cstdarg>
#include <cstdio>

#pragma comment(lib, "dbghelp.lib")

namespace Crash {

    static PVOID g_handler = nullptr;
    static volatile LONG g_inHandler = 0;
    static volatile LONG g_reported = 0;
    static char g_path[MAX_PATH] = {};

    static void ResolveAddress(const void* address, char* module, size_t moduleSize, unsigned long long& offset)
    {
        offset = 0;
        if (moduleSize > 0)
        {
            module[0] = '\0';
        }

        MEMORY_BASIC_INFORMATION info = {};
        if (VirtualQuery(address, &info, sizeof(info)) == 0 || !info.AllocationBase)
        {
            return;
        }

        offset = reinterpret_cast<unsigned long long>(address) -
            reinterpret_cast<unsigned long long>(info.AllocationBase);

        wchar_t wide[MAX_PATH] = {};
        if (GetModuleFileNameW(static_cast<HMODULE>(info.AllocationBase), wide, MAX_PATH) == 0)
        {
            return;
        }

        const wchar_t* name = wcsrchr(wide, L'\\');
        name = name ? name + 1 : wide;
        WideCharToMultiByte(CP_UTF8, 0, name, -1, module, static_cast<int>(moduleSize), nullptr, nullptr);
    }

    static void Append(char* buffer, size_t size, size_t& used, const char* fmt, ...)
    {
        if (used + 1 >= size)
        {
            return;
        }

        va_list args;
        va_start(args, fmt);
        const int written = vsnprintf_s(buffer + used, size - used, _TRUNCATE, fmt, args);
        va_end(args);

        if (written > 0)
        {
            used += static_cast<size_t>(written);
        }
    }

    static void AppendThreadStart(char* buffer, size_t size, size_t& used)
    {
        HANDLE process = GetCurrentProcess();
        HANDLE thread = nullptr;
        if (!DuplicateHandle(process, GetCurrentThread(), process, &thread,
            THREAD_QUERY_INFORMATION, FALSE, 0))
        {
            return;
        }

        using NtQueryInformationThreadFn = LONG(NTAPI*)(HANDLE, int, void*, unsigned long, unsigned long*);
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        auto query = ntdll
            ? reinterpret_cast<NtQueryInformationThreadFn>(GetProcAddress(ntdll, "NtQueryInformationThread"))
            : nullptr;

        if (query)
        {
            void* start = nullptr;
            unsigned long returned = 0;
            if (query(thread, 9, &start, sizeof(start), &returned) >= 0 && start)
            {
                char module[128] = {};
                unsigned long long offset = 0;
                ResolveAddress(start, module, sizeof(module), offset);
                Append(buffer, size, used, "[cloverdih]   thread-start %p (%s+0x%llX)\n",
                    start, module, offset);
            }
        }

        CloseHandle(thread);
    }

    static void WalkStack(EXCEPTION_POINTERS* info, char* buffer, size_t size, size_t& used)
    {
        HANDLE process = GetCurrentProcess();
        HANDLE thread = nullptr;
        if (!DuplicateHandle(process, GetCurrentThread(), process, &thread, 0, FALSE, DUPLICATE_SAME_ACCESS))
        {
            thread = GetCurrentThread();
        }

        CONTEXT* context = info->ContextRecord;
        STACKFRAME64 frame = {};
        frame.AddrPC.Offset = context->Rip;
        frame.AddrPC.Mode = AddrModeFlat;
        frame.AddrStack.Offset = context->Rsp;
        frame.AddrStack.Mode = AddrModeFlat;
        frame.AddrFrame.Offset = context->Rbp;
        frame.AddrFrame.Mode = AddrModeFlat;

        for (int i = 0; i < 32; ++i)
        {
            if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &frame, context, nullptr,
                SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
            {
                break;
            }

            if (frame.AddrPC.Offset == 0)
            {
                break;
            }

            char module[128] = {};
            unsigned long long offset = 0;
            ResolveAddress(reinterpret_cast<const void*>(frame.AddrPC.Offset), module, sizeof(module), offset);
            Append(buffer, size, used, "[cloverdih]   #%02d %p (%s+0x%llX)\n",
                i, reinterpret_cast<const void*>(frame.AddrPC.Offset), module, offset);
        }

        if (thread != GetCurrentThread())
        {
            CloseHandle(thread);
        }
    }

    static LONG CALLBACK Handler(EXCEPTION_POINTERS* info)
    {
        if (!info || !info->ExceptionRecord)
        {
            return EXCEPTION_CONTINUE_SEARCH;
        }

        const DWORD code = info->ExceptionRecord->ExceptionCode;
        const void* address = info->ExceptionRecord->ExceptionAddress;

        if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION &&
            code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_IN_PAGE_ERROR)
        {
            return EXCEPTION_CONTINUE_SEARCH;
        }

        if (reinterpret_cast<unsigned long long>(address) < 0x10000)
        {
            return EXCEPTION_CONTINUE_SEARCH;
        }

        if (InterlockedIncrement(&g_inHandler) != 1)
        {
            InterlockedDecrement(&g_inHandler);
            return EXCEPTION_CONTINUE_SEARCH;
        }

        if (InterlockedIncrement(&g_reported) > 16)
        {
            InterlockedDecrement(&g_inHandler);
            return EXCEPTION_CONTINUE_SEARCH;
        }

        char buffer[16384] = {};
        size_t used = 0;

        char module[128] = {};
        unsigned long long offset = 0;
        ResolveAddress(address, module, sizeof(module), offset);
        Append(buffer, sizeof(buffer), used,
            "[cloverdih] crash: code=0x%08X addr=%p (%s+0x%llX) tid=%lu\n",
            static_cast<unsigned>(code), address, module, offset,
            static_cast<unsigned long>(GetCurrentThreadId()));

        if (code == EXCEPTION_ACCESS_VIOLATION && info->ExceptionRecord->NumberParameters >= 2)
        {
            const ULONG_PTR kind = info->ExceptionRecord->ExceptionInformation[0];
            const ULONG_PTR fault = info->ExceptionRecord->ExceptionInformation[1];
            const char* what = kind == 0 ? "read" : (kind == 1 ? "write" : (kind == 8 ? "execute" : "other"));
            Append(buffer, sizeof(buffer), used, "[cloverdih]   fault: %s at %p\n",
                what, reinterpret_cast<const void*>(fault));
        }

        AppendThreadStart(buffer, sizeof(buffer), used);

        WalkStack(info, buffer, sizeof(buffer), used);

        if (g_path[0] != '\0')
        {
            HANDLE file = CreateFileA(g_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file != INVALID_HANDLE_VALUE)
            {
                DWORD written = 0;
                WriteFile(file, buffer, static_cast<DWORD>(used), &written, nullptr);
                CloseHandle(file);
            }
        }

        OutputDebugStringA(buffer);

        InterlockedDecrement(&g_inHandler);
        return EXCEPTION_CONTINUE_SEARCH;
    }

    void Install()
    {
        if (g_handler)
        {
            return;
        }

        char tempPath[MAX_PATH] = {};
        if (GetTempPathA(MAX_PATH, tempPath) != 0)
        {
            _snprintf_s(g_path, sizeof(g_path), _TRUNCATE, "%scloverdih_crash.log", tempPath);
        }

        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
        SymInitialize(GetCurrentProcess(), nullptr, TRUE);

        g_handler = AddVectoredExceptionHandler(1, Handler);
    }

    void Uninstall()
    {
        if (g_handler)
        {
            RemoveVectoredExceptionHandler(g_handler);
            g_handler = nullptr;
        }
    }
}