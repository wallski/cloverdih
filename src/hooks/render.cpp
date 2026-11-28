#include "render.h"
#include "../core/hook.h"
#include "../core/log.h"
#include "input.h"
#include "../ui/blur.h"
#include "../ui/overlay.h"
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include <d3d11.h>
#include <dxgi.h>
#include <atomic>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Hooks {

    using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
    using ResizeBuffersFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);

    static const UINT kTickFallback = WM_APP + 1;
    static UINT TickMessage()
    {
        static const UINT id = RegisterWindowMessageW(L"CloverDih::MainThreadTick");
        return id ? id : kTickFallback;
    }
    static std::atomic<bool> g_tickPosted{false};

    static PresentFn g_originalPresent = nullptr;
    static ResizeBuffersFn g_originalResize = nullptr;

    static IDXGISwapChain* g_dummySwapchain = nullptr;
    static ID3D11Device* g_dummyDevice = nullptr;
    static ID3D11DeviceContext* g_dummyContext = nullptr;

    static WNDPROC g_originalWndProc = nullptr;
    static HWND g_hwnd = nullptr;

    static bool g_installed = false;
    static bool g_overlayReady = false;
    static bool g_resizing = false;
    static ID3D11RenderTargetView* g_backBufferRTV = nullptr;
    static bool g_backBufferFailed = false;

    static LRESULT CALLBACK WndProcDetour(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        if (msg == TickMessage())
        {
            g_tickPosted.store(false);
            Overlay::MainThreadTick();
            return 0;
        }

        if (Overlay::WantsInput())
        {
            if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam))
            {
                return 1;
            }

            switch (msg)
            {
            case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
            case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
            case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK:
            case WM_MOUSEWHEEL: case WM_MOUSEMOVE: case WM_NCMOUSEMOVE:
            case WM_XBUTTONDOWN: case WM_XBUTTONUP:
            case WM_KEYDOWN: case WM_KEYUP: case WM_SYSKEYDOWN: case WM_SYSKEYUP:
            case WM_CHAR: case WM_SYSCHAR: case WM_UNICHAR:
            case WM_INPUT: case WM_INPUT_DEVICE_CHANGE:
                return 1;
            default:
                break;
            }
        }

        return CallWindowProcW(g_originalWndProc, hwnd, msg, wParam, lParam);
    }

    static bool EnsureBackBuffer(IDXGISwapChain* swapChain)
    {
        if (g_backBufferRTV)
        {
            return true;
        }
        if (!g_dummyDevice || !swapChain)
        {
            return false;
        }

        ID3D11Texture2D* backBuffer = nullptr;
        if (FAILED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer))) || !backBuffer)
        {
            if (!g_backBufferFailed)
            {
                g_backBufferFailed = true;
                Log::Error("swapchain backbuffer unavailable");
            }
            return false;
        }

        const HRESULT hr = g_dummyDevice->CreateRenderTargetView(backBuffer, nullptr, &g_backBufferRTV);
        backBuffer->Release();

        if (FAILED(hr) || !g_backBufferRTV)
        {
            Log::Error("backbuffer render target failed (0x%08X)", static_cast<unsigned>(hr));
            return false;
        }

        Log::Info("overlay: backbuffer render target created");
        return true;
    }

    static HRESULT STDMETHODCALLTYPE PresentDetour(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags)
    {
        if (!g_overlayReady)
        {
            if (SUCCEEDED(swapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&g_dummyDevice))))
            {
                g_dummyDevice->GetImmediateContext(&g_dummyContext);

                DXGI_SWAP_CHAIN_DESC desc = {};
                if (SUCCEEDED(swapChain->GetDesc(&desc)))
                {
                    g_hwnd = desc.OutputWindow;
                    Log::Info("swapchain: %ux%u buffers=%u format=%d",
                        desc.BufferDesc.Width, desc.BufferDesc.Height,
                        desc.BufferCount, static_cast<int>(desc.BufferDesc.Format));
                    if (g_hwnd)
                    {
                        g_originalWndProc = reinterpret_cast<WNDPROC>(
                            SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(WndProcDetour)));
                        Log::Info("wndproc hooked (hwnd=0x%p)", reinterpret_cast<void*>(g_hwnd));
                        Log::Info("thread: present=%lu window=%lu",
                            static_cast<unsigned long>(GetCurrentThreadId()),
                            static_cast<unsigned long>(GetWindowThreadProcessId(g_hwnd, nullptr)));
                    }
                }

                if (Overlay::Init(g_hwnd, g_dummyDevice, g_dummyContext))
                {
                    if (!Blur::Initialize(g_dummyDevice))
                    {
                        Log::Error("blur init failed");
                    }
                    g_overlayReady = true;
                }
                else
                {
                    Log::Error("overlay init failed");
                }
            }
        }

        if (g_overlayReady && g_hwnd && !g_tickPosted.exchange(true))
        {
            if (!PostMessageW(g_hwnd, TickMessage(), 0, 0))
            {
                g_tickPosted.store(false);
            }
        }

        if (g_overlayReady && !g_resizing)
        {
            if (Overlay::Visible())
            {
                Blur::Capture(g_dummyDevice, g_dummyContext, swapChain);
            }

            if (EnsureBackBuffer(swapChain))
            {
                g_dummyContext->OMSetRenderTargets(1, &g_backBufferRTV, nullptr);
            }

            Overlay::Render();
        }

        PresentFn present = g_originalPresent;
        HRESULT result = present(swapChain, syncInterval, flags);

        if (Overlay::ConsumeUnloadRequest())
        {
            Overlay::Shutdown();
            g_overlayReady = false;
            Uninstall();
        }

        return result;
    }

    static HRESULT STDMETHODCALLTYPE ResizeBuffersDetour(IDXGISwapChain* swapChain, UINT bufferCount, UINT width,
        UINT height, DXGI_FORMAT format, UINT flags)
    {
        g_resizing = true;

        if (g_overlayReady)
        {
            Overlay::OnResize();
        }

        if (g_backBufferRTV)
        {
            g_backBufferRTV->Release();
            g_backBufferRTV = nullptr;
        }
        g_backBufferFailed = false;

        HRESULT result = g_originalResize(swapChain, bufferCount, width, height, format, flags);
        g_resizing = false;
        return result;
    }

    static bool CreateDummySwapchain()
    {
        DXGI_SWAP_CHAIN_DESC desc = {};
        desc.BufferCount = 1;
        desc.BufferDesc.Width = 2;
        desc.BufferDesc.Height = 2;
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BufferDesc.RefreshRate.Numerator = 60;
        desc.BufferDesc.RefreshRate.Denominator = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.OutputWindow = GetForegroundWindow();
        desc.SampleDesc.Count = 1;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
        D3D_FEATURE_LEVEL obtained = D3D_FEATURE_LEVEL_10_0;

        HRESULT result = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 3,
            D3D11_SDK_VERSION, &desc, &g_dummySwapchain, &g_dummyDevice, &obtained, &g_dummyContext);

        if (FAILED(result))
        {
            result = D3D11CreateDeviceAndSwapChain(
                nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                D3D11_SDK_VERSION, &desc, &g_dummySwapchain, &g_dummyDevice, &obtained, &g_dummyContext);
        }

        if (FAILED(result) || !g_dummySwapchain)
        {
            Log::Error("dummy swapchain creation failed (0x%08X)", static_cast<unsigned>(result));
            return false;
        }

        return true;
    }

    bool Install()
    {
        if (g_installed)
        {
            return true;
        }

        if (!CreateDummySwapchain())
        {
            return false;
        }

        auto** vtable = *reinterpret_cast<void***>(g_dummySwapchain);

        g_originalPresent = reinterpret_cast<PresentFn>(
            Hook::SwapVTableEntry(vtable, 8, reinterpret_cast<void*>(PresentDetour)));
        g_originalResize = reinterpret_cast<ResizeBuffersFn>(
            Hook::SwapVTableEntry(vtable, 13, reinterpret_cast<void*>(ResizeBuffersDetour)));

        if (!g_originalPresent || !g_originalResize)
        {
            Log::Error("dxgi vtable hook failed");
            return false;
        }

        g_installed = true;
        Log::Info("hooks: Present=0x%p ResizeBuffers=0x%p",
            reinterpret_cast<void*>(g_originalPresent),
            reinterpret_cast<void*>(g_originalResize));

        InputBlock::Install();
        return true;
    }

    void Uninstall()
    {
        if (!g_installed)
        {
            return;
        }

        InputBlock::Shutdown();

        if (g_dummySwapchain)
        {
            auto** vtable = *reinterpret_cast<void***>(g_dummySwapchain);
            if (g_originalPresent)
            {
                Hook::SwapVTableEntry(vtable, 8, reinterpret_cast<void*>(g_originalPresent));
            }
            if (g_originalResize)
            {
                Hook::SwapVTableEntry(vtable, 13, reinterpret_cast<void*>(g_originalResize));
            }
        }

        if (g_hwnd && g_originalWndProc)
        {
            SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_originalWndProc));
        }

        Blur::Shutdown();

        if (g_backBufferRTV)
        {
            g_backBufferRTV->Release();
            g_backBufferRTV = nullptr;
        }

        if (g_dummyContext)
        {
            g_dummyContext->Release();
            g_dummyContext = nullptr;
        }
        if (g_dummySwapchain)
        {
            g_dummySwapchain->Release();
            g_dummySwapchain = nullptr;
        }
        if (g_dummyDevice)
        {
            g_dummyDevice->Release();
            g_dummyDevice = nullptr;
        }

        g_installed = false;
    }

    bool Ready()
    {
        return g_overlayReady;
    }
}
