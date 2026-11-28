#pragma once

#include <windows.h>
#include <d3d11.h>

namespace Overlay {

    bool Init(HWND hwnd, ID3D11Device* device, ID3D11DeviceContext* context);
    void Shutdown();
    void Render();
    void MainThreadTick();
    void OnResize();

    void Toggle();
    bool IsOpen();
    bool Visible();
    bool WantsInput();

    int MenuKey();
    void SetMenuKey(int key);
    int UnloadKey();
    void SetUnloadKey(int key);

    bool ConsumeUnloadRequest();
}
