#include "../core/log.h"
#include "../core/crash.h"
#include "../mono/api.h"
#include "../mono/wrappers.h"
#include "../hooks/render.h"
#include "../ui/overlay.h"
#include "../game/state.h"

#include <windows.h>

static HMODULE g_module = nullptr;

static DWORD WINAPI Worker(LPVOID)
{
    Log::Init();
    Crash::Install();
    Log::Info("dll: injected into pid %lu", static_cast<unsigned long>(GetCurrentProcessId()));

    if (!Mono::Initialize())
    {
        Log::Error("dll: mono runtime unavailable");
    }
    else
    {
        Log::Info("dll: mono ready");
    }

    if (!Hooks::Install())
    {
        Log::Error("dll: render hooks failed");
    }

    if (Mono::Ready())
    {
        Mono::LogAssemblies();

        int attempts = 0;
        while (!Game::Init())
        {
            Sleep(250);
            if (++attempts == 1)
            {
                Log::Info("dll: waiting for game classes");
            }
            if (attempts > 240)
            {
                Log::Error("dll: game classes not resolved after 60s");
                break;
            }
        }
    }

    if (Game::Ready())
    {
        Log::Info("dll: ready");
    }

    return 0;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(instance);
        g_module = instance;

        HANDLE thread = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
        if (thread)
        {
            CloseHandle(thread);
        }
    }

    return TRUE;
}