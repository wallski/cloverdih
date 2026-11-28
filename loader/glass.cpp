#include "glass.h"

namespace Glass {

    void ApplyShape(HWND hwnd, int radius)
    {
        if (!hwnd) return;

        RECT rect{};
        if (!GetWindowRect(hwnd, &rect)) return;

        const int w = rect.right - rect.left;
        const int h = rect.bottom - rect.top;
        if (w <= 0 || h <= 0) return;

        HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, radius * 2, radius * 2);
        if (!rgn) return;

        SetWindowRgn(hwnd, rgn, TRUE);
    }
}