#pragma once

#include "imgui.h"

namespace Style {

    extern ImVec4 Bg;
    extern ImVec4 WindowTint;
    extern ImVec4 SidebarTint;
    extern ImVec4 Panel;
    extern ImVec4 PanelHover;
    extern ImVec4 CardBg;
    extern ImVec4 CardBorder;
    extern ImVec4 ControlBg;
    extern ImVec4 ControlHover;
    extern ImVec4 Border;
    extern ImVec4 Separator;
    extern ImVec4 Text;
    extern ImVec4 TextMuted;
    extern ImVec4 TextDim;
    extern ImVec4 SwitchOff;
    extern ImVec4 Accent;
    extern ImVec4 AccentDim;

    inline constexpr float WindowWidth = 1120.0f;
    inline constexpr float WindowHeight = 730.0f;
    inline constexpr float SidebarWidth = 226.0f;
    inline constexpr float Padding = 16.0f;
    inline constexpr float RowInnerPad = 10.0f;
    inline constexpr float Rounding = 14.0f;
    inline constexpr float RoundingSm = 10.0f;
    inline constexpr float RoundingControl = 7.0f;
    inline constexpr float RowHeight = 34.0f;
    inline constexpr float HeaderHeight = 46.0f;
    inline constexpr float FadeDuration = 0.16f;

    void Apply();
    void LoadFonts();
    void SetAccent(float r, float g, float b);
    ImFont* Regular();
    ImFont* Medium();
    ImFont* Title();
}
