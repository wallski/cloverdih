#include "style.h"
#include "resource.h"

#include <windows.h>
#include <vector>

namespace Style {

    ImVec4 Bg = ImVec4(0.110f, 0.110f, 0.118f, 0.72f);
    ImVec4 WindowTint = ImVec4(0.110f, 0.110f, 0.118f, 0.72f);
    ImVec4 SidebarTint = ImVec4(0.118f, 0.118f, 0.125f, 0.55f);
    ImVec4 Panel = ImVec4(0.110f, 0.110f, 0.118f, 0.62f);
    ImVec4 PanelHover = ImVec4(0.180f, 0.180f, 0.190f, 0.85f);
    ImVec4 CardBg = ImVec4(0.173f, 0.173f, 0.180f, 0.70f);
    ImVec4 CardBorder = ImVec4(1.0f, 1.0f, 1.0f, 0.08f);
    ImVec4 ControlBg = ImVec4(1.0f, 1.0f, 1.0f, 0.06f);
    ImVec4 ControlHover = ImVec4(1.0f, 1.0f, 1.0f, 0.11f);
    ImVec4 Border = ImVec4(1.0f, 1.0f, 1.0f, 0.10f);
    ImVec4 Separator = ImVec4(1.0f, 1.0f, 1.0f, 0.08f);
    ImVec4 Text = ImVec4(0.961f, 0.961f, 0.969f, 1.0f);
    ImVec4 TextMuted = ImVec4(0.596f, 0.596f, 0.616f, 1.0f);
    ImVec4 TextDim = ImVec4(0.388f, 0.388f, 0.400f, 1.0f);
    ImVec4 SwitchOff = ImVec4(1.0f, 1.0f, 1.0f, 0.18f);
#ifdef CLOVERDIH_LOADER
    ImVec4 Accent = ImVec4(0.039f, 0.518f, 1.0f, 1.0f);
    ImVec4 AccentDim = ImVec4(0.030f, 0.404f, 0.780f, 1.0f);
#else
    ImVec4 Accent = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    ImVec4 AccentDim = ImVec4(0.78f, 0.78f, 0.78f, 1.0f);
#endif

    static ImFont* g_fontRegular = nullptr;
    static ImFont* g_fontMedium = nullptr;
    static ImFont* g_fontTitle = nullptr;

    static std::vector<unsigned char> g_regularData;
    static std::vector<unsigned char> g_mediumData;

    ImFont* Regular() { return g_fontRegular; }
    ImFont* Medium() { return g_fontMedium; }
    ImFont* Title() { return g_fontTitle; }

    void SetAccent(float r, float g, float b) {
        Accent = ImVec4(r, g, b, 1.0f);
        AccentDim = ImVec4(r * 0.78f, g * 0.78f, b * 0.78f, 1.0f);
    }

    static HMODULE OwnModule() {
        static HMODULE module = nullptr;
        if (!module) {
            GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&OwnModule), &module);
        }
        return module;
    }

    static bool LoadResourceBytes(int id, std::vector<unsigned char>& out) {
        if (!out.empty()) return true;

        const HMODULE module = OwnModule();
        const HRSRC res = FindResourceA(module, MAKEINTRESOURCEA(id), (LPCSTR)RT_RCDATA);
        if (!res) return false;

        const DWORD size = SizeofResource(module, res);
        const HGLOBAL loaded = LoadResource(module, res);
        const void* data = loaded ? LockResource(loaded) : nullptr;
        if (!data || size == 0) return false;

        out.assign((const unsigned char*)data, (const unsigned char*)data + size);
        return !out.empty();
    }

    void LoadFonts() {
        ImGuiIO& io = ImGui::GetIO();
        io.Fonts->Clear();

        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 2;
        cfg.PixelSnapH = true;
        cfg.FontDataOwnedByAtlas = false;

        const bool haveRegular = LoadResourceBytes(IDR_FONT_INTER_REGULAR, g_regularData);
        const bool haveMedium = LoadResourceBytes(IDR_FONT_INTER_MEDIUM, g_mediumData);

        if (haveRegular) {
            g_fontRegular = io.Fonts->AddFontFromMemoryTTF(
                g_regularData.data(), (int)g_regularData.size(), 15.0f, &cfg);
        }
        if (haveMedium) {
            g_fontMedium = io.Fonts->AddFontFromMemoryTTF(
                g_mediumData.data(), (int)g_mediumData.size(), 15.0f, &cfg);
            g_fontTitle = io.Fonts->AddFontFromMemoryTTF(
                g_mediumData.data(), (int)g_mediumData.size(), 19.0f, &cfg);
        }

        if (!g_fontRegular) {
            g_fontRegular = io.Fonts->AddFontDefault();
        }
        if (!g_fontMedium) g_fontMedium = g_fontRegular;
        if (!g_fontTitle) g_fontTitle = g_fontMedium;
    }

    void Apply() {
        ImGuiStyle& s = ImGui::GetStyle();

        s.WindowPadding = ImVec2(Padding, Padding);
        s.FramePadding = ImVec2(10, 6);
        s.ItemSpacing = ImVec2(8, 4);
        s.ItemInnerSpacing = ImVec2(6, 5);
        s.ScrollbarSize = 7.0f;
        s.GrabMinSize = 8.0f;

        s.WindowBorderSize = 0.0f;
        s.ChildBorderSize = 0.0f;
        s.PopupBorderSize = 1.0f;
        s.FrameBorderSize = 0.0f;

        s.WindowRounding = Rounding;
        s.ChildRounding = RoundingSm;
        s.FrameRounding = RoundingControl;
        s.PopupRounding = RoundingSm;
        s.ScrollbarRounding = RoundingSm;
        s.GrabRounding = RoundingControl;
        s.TabRounding = RoundingControl;

        ImVec4* c = s.Colors;
        c[ImGuiCol_Text] = Text;
        c[ImGuiCol_TextDisabled] = TextDim;
        c[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_PopupBg] = ImVec4(CardBg.x, CardBg.y, CardBg.z, 0.98f);
        c[ImGuiCol_Border] = Border;
        c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_FrameBg] = ControlBg;
        c[ImGuiCol_FrameBgHovered] = ControlHover;
        c[ImGuiCol_FrameBgActive] = ControlHover;
        c[ImGuiCol_TitleBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_TitleBgActive] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_MenuBarBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab] = Border;
        c[ImGuiCol_ScrollbarGrabHovered] = ControlHover;
        c[ImGuiCol_ScrollbarGrabActive] = Accent;
        c[ImGuiCol_CheckMark] = Accent;
        c[ImGuiCol_SliderGrab] = Accent;
        c[ImGuiCol_SliderGrabActive] = AccentDim;
        c[ImGuiCol_Button] = ControlBg;
        c[ImGuiCol_ButtonHovered] = ControlHover;
        c[ImGuiCol_ButtonActive] = Accent;
        c[ImGuiCol_Header] = ControlBg;
        c[ImGuiCol_HeaderHovered] = ControlHover;
        c[ImGuiCol_HeaderActive] = Accent;
        c[ImGuiCol_Separator] = Separator;
        c[ImGuiCol_ResizeGrip] = ImVec4(1.0f, 1.0f, 1.0f, 0.10f);
        c[ImGuiCol_ResizeGripHovered] = ImVec4(1.0f, 1.0f, 1.0f, 0.22f);
        c[ImGuiCol_ResizeGripActive] = Accent;
        c[ImGuiCol_PlotLines] = Accent;
        c[ImGuiCol_PlotHistogram] = Accent;
        c[ImGuiCol_TextSelectedBg] = ImVec4(Accent.x, Accent.y, Accent.z, 0.35f);
        c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.4f);
    }
}
