#include "app.h"
#include "backdrop.h"
#include "debug.h"
#include "glass.h"
#include "ui.h"

#include "ui/style.h"

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include <d3d11.h>
#include <dxgi.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

static ID3D11Device* g_device = nullptr;
static ID3D11DeviceContext* g_context = nullptr;
static IDXGISwapChain* g_swapChain = nullptr;
static ID3D11RenderTargetView* g_renderTarget = nullptr;
static HWND g_hwnd = nullptr;
static bool g_minimized = false;

static constexpr int kWindowWidth = 460;
static constexpr int kWindowHeight = 372;
static constexpr int kWindowRadius = 12;

namespace App {

    HWND Window() { return g_hwnd; }

    void RequestClose()
    {
        if (g_hwnd) PostMessageA(g_hwnd, WM_CLOSE, 0, 0);
    }

    void RequestMinimize()
    {
        if (g_hwnd) ShowWindow(g_hwnd, SW_MINIMIZE);
    }
}

static void CreateRenderTarget()
{
    ID3D11Texture2D* backBuffer = nullptr;
    if (SUCCEEDED(g_swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backBuffer)) && backBuffer)
    {
        g_device->CreateRenderTargetView(backBuffer, nullptr, &g_renderTarget);
        backBuffer->Release();
    }
}

static void CleanupRenderTarget()
{
    if (g_renderTarget) { g_renderTarget->Release(); g_renderTarget = nullptr; }
}

static bool CreateDeviceD3D(HWND hwnd, UINT width, UINT height)
{
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = width;
    sd.BufferDesc.Height = height;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    D3D_FEATURE_LEVEL obtained{};

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, 2, D3D11_SDK_VERSION, &sd,
        &g_swapChain, &g_device, &obtained, &g_context);

    if (hr == E_INVALIDARG)
    {
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            &levels[1], 1, D3D11_SDK_VERSION, &sd,
            &g_swapChain, &g_device, &obtained, &g_context);
    }

    if (FAILED(hr) || !g_device || !g_context || !g_swapChain) return false;

    CreateRenderTarget();
    return g_renderTarget != nullptr;
}

static void CleanupDeviceD3D()
{
    CleanupRenderTarget();
    if (g_swapChain) { g_swapChain->Release(); g_swapChain = nullptr; }
    if (g_context) { g_context->Release(); g_context = nullptr; }
    if (g_device) { g_device->Release(); g_device = nullptr; }
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static LRESULT WINAPI LoaderWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return TRUE;

    switch (msg)
    {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
        {
            g_minimized = true;
            return 0;
        }
        g_minimized = false;
        if (g_device && g_swapChain)
        {
            CleanupRenderTarget();
            g_swapChain->ResizeBuffers(0, LOWORD(lParam), HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
            CreateRenderTarget();
            Glass::ApplyShape(hWnd, kWindowRadius);
        }
        return 0;

    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU)
            return 0;
        break;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcA(hWnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int)
{
    ImGui_ImplWin32_EnableDpiAwareness();

    const HANDLE instanceMutex = CreateMutexW(nullptr, FALSE, L"Local\\CloverPitLoaderInstance");
    if (instanceMutex && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        HWND existing = FindWindowA("CloverPitLoaderWnd", "CloverPit");
        if (existing)
        {
            ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        CloseHandle(instanceMutex);
        return 0;
    }

    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = LoaderWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = "CloverPitLoaderWnd";
    UnregisterClassA(wc.lpszClassName, hInstance);
    RegisterClassExA(&wc);

    const int posX = (GetSystemMetrics(SM_CXSCREEN) - kWindowWidth) / 2;
    const int posY = (GetSystemMetrics(SM_CYSCREEN) - kWindowHeight) / 2;

    g_hwnd = CreateWindowExA(
        WS_EX_APPWINDOW, wc.lpszClassName, "CloverPit",
        WS_POPUP, posX, posY, kWindowWidth, kWindowHeight,
        nullptr, nullptr, hInstance, nullptr);

    if (!g_hwnd)
    {
        UnregisterClassA(wc.lpszClassName, hInstance);
        return 1;
    }

    Glass::ApplyShape(g_hwnd, kWindowRadius);

    if (!CreateDeviceD3D(g_hwnd, (UINT)kWindowWidth, (UINT)kWindowHeight))
    {
        CleanupDeviceD3D();
        DestroyWindow(g_hwnd);
        UnregisterClassA(wc.lpszClassName, hInstance);
        return 1;
    }

    Backdrop::Initialize(g_device, g_hwnd);

    ShowWindow(g_hwnd, SW_SHOWDEFAULT);
    UpdateWindow(g_hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;

    Style::LoadFonts();
    Style::Apply();

    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_device, g_context);

    LoaderUI::Initialize();
    Debug::Initialize();

    bool running = true;
    while (running)
    {
        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
            if (msg.message == WM_QUIT) running = false;
        }
        if (!running) break;

        if (g_minimized || !g_device || !g_context || !g_swapChain)
        {
            Sleep(10);
            continue;
        }

        Backdrop::Capture(g_hwnd, g_device, g_context);

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        LoaderUI::Draw();

        ImGui::Render();

        const float clear[4] = { 0.06f, 0.06f, 0.08f, 1.0f };
        g_context->OMSetRenderTargets(1, &g_renderTarget, nullptr);
        g_context->ClearRenderTargetView(g_renderTarget, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        const HRESULT present = g_swapChain->Present(1, 0);
        if (present == DXGI_ERROR_DEVICE_REMOVED || present == DXGI_ERROR_DEVICE_RESET)
            running = false;
    }

    LoaderUI::Shutdown();
    Debug::Shutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    Backdrop::Shutdown();
    CleanupDeviceD3D();
    if (g_hwnd) { DestroyWindow(g_hwnd); g_hwnd = nullptr; }
    UnregisterClassA(wc.lpszClassName, hInstance);
    return 0;
}