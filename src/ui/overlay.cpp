#include "overlay.h"
#include "style.h"
#include "menu.h"
#include "../core/log.h"
#include "../game/state.h"
#include "../hooks/input.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include <cmath>
#include <atomic>

namespace Overlay {

    static bool g_initialized = false;
    static std::atomic<bool> g_open{false};
    static float g_alpha = 0.0f;
    static int g_menuKey = VK_INSERT;
    static int g_unloadKey = VK_END;
    static std::atomic<bool> g_unloadRequested{false};
    static bool g_prevKeyDown = false;
    static bool g_prevUnloadDown = false;
    static bool g_firstFrame = false;
    static std::atomic<bool> g_inputBlocked{false};
    static std::atomic<bool> g_unloadReady{false};
    static std::atomic<bool> g_tickWanted{false};
    static bool g_noTargetLogged = false;
    static HWND g_hwnd = nullptr;
    static ID3D11Device* g_device = nullptr;
    static ID3D11DeviceContext* g_context = nullptr;

    bool Init(HWND hwnd, ID3D11Device* device, ID3D11DeviceContext* context)
    {
        if (g_initialized)
        {
            return true;
        }

        g_hwnd = hwnd;
        g_device = device;
        g_context = context;

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

        Style::LoadFonts();
        Style::Apply();

        if (!ImGui_ImplWin32_Init(hwnd))
        {
            Log::Error("overlay: win32 backend failed");
            return false;
        }

        if (!ImGui_ImplDX11_Init(device, context))
        {
            Log::Error("overlay: dx11 backend failed");
            return false;
        }

        g_initialized = true;
        Log::Info("overlay: ready");
        return true;
    }

    void Shutdown()
    {
        if (!g_initialized)
        {
            return;
        }

        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        g_initialized = false;
    }

    void OnResize()
    {
        if (g_initialized)
        {
            ImGui_ImplDX11_InvalidateDeviceObjects();
        }
    }

    void Toggle()
    {
        g_open = !g_open;
        Log::Info("menu: %s", g_open ? "open" : "closed");
    }

    bool IsOpen()
    {
        return g_open;
    }

    bool Visible()
    {
        return g_open || g_alpha > 0.001f;
    }

    bool WantsInput()
    {
        return g_open || g_alpha > 0.01f;
    }

    int MenuKey()
    {
        return g_menuKey;
    }

    void SetMenuKey(int key)
    {
        g_menuKey = key;
    }

    int UnloadKey()
    {
        return g_unloadKey;
    }

    void SetUnloadKey(int key)
    {
        g_unloadKey = key;
    }

    bool ConsumeUnloadRequest()
    {
        if (!g_unloadRequested || !g_unloadReady)
        {
            return false;
        }
        g_unloadRequested = false;
        g_unloadReady = false;
        return true;
    }

    void MainThreadTick()
    {
        static bool g_tickLogged = false;
        if (!g_tickLogged)
        {
            g_tickLogged = true;
            Log::Info("tick: thread=%lu window=%lu",
                static_cast<unsigned long>(GetCurrentThreadId()),
                static_cast<unsigned long>(GetWindowThreadProcessId(g_hwnd, nullptr)));
        }

        const bool open = g_open.load();

        if (open != g_inputBlocked.load())
        {
            g_inputBlocked.store(open);
            InputBlock::SetBlocked(open);
            Log::Info("input: %s", open ? "blocked, cursor freed" : "restored");
        }

        if (Game::Ready() && g_tickWanted.load())
        {
            Game::Tick();
        }

        if (g_unloadRequested)
        {
            if (g_inputBlocked.exchange(false))
            {
                InputBlock::SetBlocked(false);
            }
            g_unloadReady = true;
        }
    }

    static void PollHotkeys()
    {
        const bool menuDown = (GetAsyncKeyState(g_menuKey) & 0x8000) != 0;
        if (menuDown && !g_prevKeyDown)
        {
            Toggle();
        }
        g_prevKeyDown = menuDown;

        const bool unloadDown = (GetAsyncKeyState(g_unloadKey) & 0x8000) != 0;
        if (unloadDown && !g_prevUnloadDown)
        {
            g_unloadRequested = true;
        }
        g_prevUnloadDown = unloadDown;
    }

    void Render()
    {
        if (!g_initialized)
        {
            return;
        }

        if (!g_firstFrame)
        {
            g_firstFrame = true;
            Log::Info("overlay: first frame");
        }

        PollHotkeys();

        const float target = g_open ? 1.0f : 0.0f;
        const float dt = ImGui::GetIO().DeltaTime;
        const float speed = 1.0f / (Style::FadeDuration > 0.0f ? Style::FadeDuration : 0.16f);
        const float step = dt * speed;

        if (g_alpha < target) g_alpha = ImMin(target, g_alpha + step);
        else if (g_alpha > target) g_alpha = ImMax(target, g_alpha - step);

        g_tickWanted.store(g_open || g_alpha > 0.02f);

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ImGuiIO& io = ImGui::GetIO();
        io.MouseDrawCursor = g_open;

        if (g_alpha > 0.001f)
        {
            Menu::Draw(g_alpha);
        }

        ImGui::Render();

        ID3D11RenderTargetView* rtv = nullptr;
        ID3D11DeviceContext* ctx = g_context;
        ctx->OMGetRenderTargets(1, &rtv, nullptr);
        if (rtv)
        {
            ctx->OMSetRenderTargets(1, &rtv, nullptr);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            rtv->Release();
        }
        else if (!g_noTargetLogged)
        {
            g_noTargetLogged = true;
            Log::Error("overlay: no render target bound");
        }
    }
}