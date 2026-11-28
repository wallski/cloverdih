#include "input.h"
#include "../core/hook.h"
#include "../core/log.h"

#include <atomic>
#include <vector>
#include <cstdio>
#include <cwchar>

namespace InputBlock {

    using RegisterRawInputDevicesFn = BOOL(WINAPI*)(PCRAWINPUTDEVICE, UINT, UINT);
    using GetRegisteredRawInputDevicesFn = UINT(WINAPI*)(PRAWINPUTDEVICE, PUINT, UINT);

    static RegisterRawInputDevicesFn g_registerRaw = nullptr;
    static GetRegisteredRawInputDevicesFn g_getRegistered = nullptr;

    static std::vector<RAWINPUTDEVICE> g_savedDevices;
    static std::vector<RAWINPUTDEVICE> g_removeDevices;
    static std::atomic<bool> g_blocked{ false };
    static bool g_ready = false;
    static bool g_rawBlock = true;

    static bool RawBlockEnabled()
    {
        wchar_t dir[MAX_PATH] = {};
        if (GetTempPathW(MAX_PATH, dir) == 0)
        {
            return true;
        }

        wchar_t path[MAX_PATH] = {};
        swprintf_s(path, L"%scloverdih_norawblock", dir);
        return GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES;
    }

    static BOOL(WINAPI* g_realClipCursor)(const RECT*) = nullptr;
    static BOOL(WINAPI* g_realSetCursorPos)(int, int) = nullptr;
    static BOOL(WINAPI* g_realGetCursorPos)(LPPOINT) = nullptr;

    static RECT g_savedClip = {};
    static bool g_hasSavedClip = false;

    static BOOL WINAPI ClipCursorDetour(const RECT* rect)
    {
        if (g_blocked.load())
        {
            return g_realClipCursor ? g_realClipCursor(nullptr) : TRUE;
        }

        if (rect)
        {
            g_savedClip = *rect;
            g_hasSavedClip = true;
        }
        else
        {
            g_hasSavedClip = false;
        }

        return g_realClipCursor ? g_realClipCursor(rect) : TRUE;
    }

    static BOOL WINAPI SetCursorPosDetour(int x, int y)
    {
        if (g_blocked.load())
        {
            return TRUE;
        }
        return g_realSetCursorPos ? g_realSetCursorPos(x, y) : TRUE;
    }

    static BOOL WINAPI GetCursorPosDetour(LPPOINT point)
    {
        if (g_blocked.load() && g_realClipCursor)
        {
            g_realClipCursor(nullptr);
        }
        return g_realGetCursorPos ? g_realGetCursorPos(point) : FALSE;
    }

    static void Snapshot()
    {
        g_savedDevices.clear();
        g_removeDevices.clear();

        if (!g_getRegistered)
        {
            return;
        }

        RAWINPUTDEVICE buffer[128] = {};
        UINT count = 128;
        const UINT result = g_getRegistered(buffer, &count, sizeof(RAWINPUTDEVICE));
        if (result == 0xFFFFFFFFu)
        {
            Log::Error("input: GetRegisteredRawInputDevices failed (err=%lu)", GetLastError());
            return;
        }

        UINT have = count;
        if (have > 128)
        {
            have = 128;
        }
        if (have == 0 && result != 0 && result <= 128)
        {
            have = result;
        }

        for (UINT i = 0; i < have; ++i)
        {
            const RAWINPUTDEVICE& device = buffer[i];
            const bool isMouse = device.usUsagePage == 0x01 && device.usUsage == 0x02;
            const bool isKeyboard = device.usUsagePage == 0x01 && device.usUsage == 0x06;
            if (!isMouse && !isKeyboard)
            {
                continue;
            }

            bool duplicate = false;
            for (const RAWINPUTDEVICE& existing : g_removeDevices)
            {
                if (existing.usUsagePage == device.usUsagePage && existing.usUsage == device.usUsage)
                {
                    duplicate = true;
                    break;
                }
            }
            if (duplicate)
            {
                continue;
            }

            g_savedDevices.push_back(device);

            RAWINPUTDEVICE removal = {};
            removal.usUsagePage = device.usUsagePage;
            removal.usUsage = device.usUsage;
            removal.dwFlags = RIDEV_REMOVE;
            removal.hwndTarget = nullptr;
            g_removeDevices.push_back(removal);
        }

        Log::Info("input: captured %d raw device class(es)", static_cast<int>(g_savedDevices.size()));
    }

    static void ApplyRemoval(bool logResult)
    {
        if (!g_registerRaw || g_removeDevices.empty())
        {
            return;
        }

        const BOOL ok = g_registerRaw(g_removeDevices.data(),
            static_cast<UINT>(g_removeDevices.size()), sizeof(RAWINPUTDEVICE));

        if (logResult)
        {
            Log::Info("input: raw input %s (%d class(es))",
                ok ? "removed" : "remove rejected",
                static_cast<int>(g_removeDevices.size()));
        }
    }

    static void RestoreRegistrations()
    {
        if (g_registerRaw && !g_savedDevices.empty())
        {
            const BOOL ok = g_registerRaw(g_savedDevices.data(),
                static_cast<UINT>(g_savedDevices.size()), sizeof(RAWINPUTDEVICE));
            Log::Info("input: raw input %s (%d class(es))",
                ok ? "restored" : "restore failed",
                static_cast<int>(g_savedDevices.size()));
        }

        g_savedDevices.clear();
        g_removeDevices.clear();
    }

    bool Install()
    {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (user32)
        {
            g_registerRaw = reinterpret_cast<RegisterRawInputDevicesFn>(
                GetProcAddress(user32, "RegisterRawInputDevices"));
            g_getRegistered = reinterpret_cast<GetRegisteredRawInputDevicesFn>(
                GetProcAddress(user32, "GetRegisteredRawInputDevices"));
        }

        HMODULE unity = GetModuleHandleW(L"UnityPlayer.dll");
        if (!unity)
        {
            Log::Error("input: UnityPlayer.dll not found for cursor hooks");
        }
        else
        {
            g_realClipCursor = reinterpret_cast<decltype(g_realClipCursor)>(
                Hook::HookIat(unity, "ClipCursor", reinterpret_cast<void*>(&ClipCursorDetour)));
            g_realSetCursorPos = reinterpret_cast<decltype(g_realSetCursorPos)>(
                Hook::HookIat(unity, "SetCursorPos", reinterpret_cast<void*>(&SetCursorPosDetour)));
            g_realGetCursorPos = reinterpret_cast<decltype(g_realGetCursorPos)>(
                Hook::HookIat(unity, "GetCursorPos", reinterpret_cast<void*>(&GetCursorPosDetour)));
        }

        g_ready = g_registerRaw != nullptr;
        g_rawBlock = RawBlockEnabled();
        Log::Info("input: ready=%d rawblock=%d clip=%p setpos=%p getpos=%p lookup=%p",
            g_ready ? 1 : 0,
            g_rawBlock ? 1 : 0,
            reinterpret_cast<void*>(g_realClipCursor),
            reinterpret_cast<void*>(g_realSetCursorPos),
            reinterpret_cast<void*>(g_realGetCursorPos),
            reinterpret_cast<void*>(g_getRegistered));
        return true;
    }

    void SetBlocked(bool blocked)
    {
        const bool was = g_blocked.exchange(blocked);

        if (blocked)
        {
            if (!was && g_rawBlock)
            {
                Snapshot();
            }

            if (g_realClipCursor)
            {
                g_realClipCursor(nullptr);
            }

            if (g_rawBlock)
            {
                ApplyRemoval(!was);
            }
        }
        else if (was)
        {
            if (g_rawBlock)
            {
                RestoreRegistrations();
            }

            if (g_hasSavedClip && g_realClipCursor)
            {
                g_realClipCursor(&g_savedClip);
            }
        }
    }

    void Shutdown()
    {
        SetBlocked(false);
    }
}
