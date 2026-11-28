#include "injector.h"
#include "debug.h"

#include <windows.h>
#include <tlhelp32.h>

#include <mutex>
#include <thread>

namespace Injector {

namespace {

    std::mutex g_mutex;
    State g_state = State::Idle;
    std::string g_status = "Ready to inject";
    std::string g_detail = "CloverPit must be running";
    bool g_busy = false;

    void SetState(State state, const std::string& status, const std::string& detail, bool busy)
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_state = state;
        g_status = status;
        g_detail = detail;
        g_busy = busy;
    }

    const wchar_t* kProcessName = L"CloverPit.exe";
    const wchar_t* kModuleName = L"cloverdih.dll";

    DWORD FindProcess()
    {
        DWORD pid = 0;
        const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return 0;

        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        if (Process32FirstW(snap, &entry))
        {
            do
            {
                if (_wcsicmp(entry.szExeFile, kProcessName) == 0)
                {
                    pid = entry.th32ProcessID;
                    break;
                }
            } while (Process32NextW(snap, &entry));
        }
        CloseHandle(snap);
        return pid;
    }

    bool ModuleLoaded(DWORD pid)
    {
        const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (snap == INVALID_HANDLE_VALUE) return false;

        bool found = false;
        MODULEENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        if (Module32FirstW(snap, &entry))
        {
            do
            {
                if (_wcsicmp(entry.szModule, kModuleName) == 0)
                {
                    found = true;
                    break;
                }
            } while (Module32NextW(snap, &entry));
        }
        CloseHandle(snap);
        return found;
    }

    std::wstring ModulePath()
    {
        wchar_t path[MAX_PATH] = { 0 };
        const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
        std::wstring full(path, length);
        const size_t slash = full.find_last_of(L"\\/");
        if (slash != std::wstring::npos)
        {
            full.resize(slash + 1);
        }
        full += kModuleName;
        return full;
    }

    void Worker()
    {
        SetState(State::Searching, "Looking for CloverPit", "Scanning running processes", true);
        Debug::Line("inject: scanning for CloverPit.exe");

        const DWORD pid = FindProcess();
        if (!pid)
        {
            Debug::Line("inject: CloverPit.exe not running");
            SetState(State::Failed, "Injection failed", "CloverPit.exe is not running", false);
            return;
        }
        Debug::Line("inject: found CloverPit pid %lu", static_cast<unsigned long>(pid));

        if (ModuleLoaded(pid))
        {
            Debug::Line("inject: cloverdih.dll already loaded");
            SetState(State::Injected, "Already injected", "Press INSERT in game to open the menu", false);
            return;
        }

        const std::wstring dllPath = ModulePath();
        if (GetFileAttributesW(dllPath.c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            Debug::Line("inject: cloverdih.dll missing next to loader");
            SetState(State::Failed, "Injection failed", "cloverdih.dll was not found next to the loader", false);
            return;
        }

        {
            char narrow[MAX_PATH] = {};
            WideCharToMultiByte(CP_UTF8, 0, dllPath.c_str(), -1, narrow, sizeof(narrow), nullptr, nullptr);
            Debug::Line("inject: module %s", narrow);
        }

        SetState(State::Injecting, "Injecting module", "Loading cloverdih.dll into the game", true);

        const HANDLE proc = OpenProcess(
            PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
            PROCESS_VM_WRITE | PROCESS_VM_READ,
            FALSE, pid);
        if (!proc)
        {
            Debug::Line("inject: OpenProcess failed (%lu)", static_cast<unsigned long>(GetLastError()));
            SetState(State::Failed, "Injection failed",
                "Cannot open the game process (" + std::to_string(GetLastError()) + ")", false);
            return;
        }

        BOOL wow64 = FALSE;
        if (IsWow64Process(proc, &wow64) && wow64)
        {
            CloseHandle(proc);
            Debug::Line("inject: target is 32-bit");
            SetState(State::Failed, "Injection failed", "The game process is 32-bit", false);
            return;
        }

        const size_t bytes = (dllPath.size() + 1) * sizeof(wchar_t);
        void* remote = VirtualAllocEx(proc, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!remote)
        {
            const DWORD error = GetLastError();
            CloseHandle(proc);
            Debug::Line("inject: VirtualAllocEx failed (%lu)", static_cast<unsigned long>(error));
            SetState(State::Failed, "Injection failed",
                "Cannot allocate memory in the game (" + std::to_string(error) + ")", false);
            return;
        }

        if (!WriteProcessMemory(proc, remote, dllPath.c_str(), bytes, nullptr))
        {
            const DWORD error = GetLastError();
            VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
            CloseHandle(proc);
            Debug::Line("inject: WriteProcessMemory failed (%lu)", static_cast<unsigned long>(error));
            SetState(State::Failed, "Injection failed",
                "Cannot write the module path (" + std::to_string(error) + ")", false);
            return;
        }

        const HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
        const FARPROC loadLibrary = kernel32 ? GetProcAddress(kernel32, "LoadLibraryW") : nullptr;
        if (!loadLibrary)
        {
            VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
            CloseHandle(proc);
            Debug::Line("inject: LoadLibraryW unresolved");
            SetState(State::Failed, "Injection failed", "Cannot resolve LoadLibraryW", false);
            return;
        }

        Debug::Line("inject: starting remote LoadLibraryW");
        const HANDLE thread = CreateRemoteThread(proc, nullptr, 0,
            reinterpret_cast<LPTHREAD_START_ROUTINE>(loadLibrary), remote, 0, nullptr);
        if (!thread)
        {
            const DWORD error = GetLastError();
            VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
            CloseHandle(proc);
            Debug::Line("inject: CreateRemoteThread failed (%lu)", static_cast<unsigned long>(error));
            SetState(State::Failed, "Injection failed",
                "Cannot start the remote thread (" + std::to_string(error) + ")", false);
            return;
        }

        const DWORD waited = WaitForSingleObject(thread, 15000);
        DWORD result = 0;
        if (waited == WAIT_OBJECT_0)
        {
            GetExitCodeThread(thread, &result);
        }

        CloseHandle(thread);
        VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
        CloseHandle(proc);

        if (waited != WAIT_OBJECT_0)
        {
            Debug::Line("inject: remote call timed out");
            SetState(State::Failed, "Injection failed", "The remote call did not finish in time", false);
            return;
        }

        if (result == 0)
        {
            Debug::Line("inject: LoadLibraryW returned null");
            SetState(State::Failed, "Injection failed",
                "The game rejected cloverdih.dll", false);
            return;
        }

        Debug::Line("inject: cloverdih.dll loaded (module 0x%08lX)", static_cast<unsigned long>(result));
        SetState(State::Injected, "Injected",
            "Press INSERT in game to open the menu", false);
    }
}

    void Start()
    {
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            if (g_busy) return;
        }

        std::thread(Worker).detach();
    }

    void Reset()
    {
        SetState(State::Idle, "Ready to inject", "CloverPit must be running", false);
    }

    State GetState()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        return g_state;
    }

    std::string Status()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        return g_status;
    }

    std::string Detail()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        return g_detail;
    }

    bool Busy()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        return g_busy;
    }
}