#include "ui.h"
#include "app.h"
#include "backdrop.h"
#include "debug.h"
#include "injector.h"

#include "ui/style.h"
#include "imgui.h"
#include "imgui_internal.h"

#include <string>

namespace LoaderUI {

namespace {

    bool g_dragging = false;
    POINT g_grabOffset = { 0, 0 };
    bool g_closeAfterInject = false;
    bool g_autoHidden = false;

    constexpr float kTitleH = 42.0f;
    constexpr float kMarginX = 22.0f;
    constexpr float kRadius = 12.0f;

    void TextLeft(ImDrawList* d, ImFont* font, float size, ImVec2 pos, ImU32 color, const char* text)
    {
        d->AddText(font, size, pos, color, text);
    }

    void TextRight(ImDrawList* d, ImFont* font, float size, float rightX, float y, ImU32 color, const char* text)
    {
        const ImVec2 dim = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
        d->AddText(font, size, ImVec2(rightX - dim.x, y), color, text);
    }

    bool TrafficDot(const char* id, ImVec2 center, ImVec4 color, int glyph, bool groupHovered)
    {
        const float hit = 22.0f;
        ImGui::SetCursorScreenPos(ImVec2(center.x - hit * 0.5f, center.y - hit * 0.5f));
        ImGui::InvisibleButton(id, ImVec2(hit, hit));
        const bool hovered = ImGui::IsItemHovered();
        const bool clicked = ImGui::IsItemClicked();

        ImDrawList* d = ImGui::GetWindowDrawList();
        const float r = 6.0f;

        ImVec4 c = color;
        if (hovered)
        {
            c.x *= 0.92f;
            c.y *= 0.92f;
            c.z *= 0.92f;
        }

        d->AddCircleFilled(center, r, ImGui::GetColorU32(c), 32);
        d->AddCircle(center, r, ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.18f)), 32, 1.0f);

        if (groupHovered)
        {
            const ImU32 glyphColor = ImGui::GetColorU32(ImVec4(0.16f, 0.08f, 0.02f, 0.66f));
            if (glyph == 0)
            {
                const float k = 2.4f;
                d->AddLine(ImVec2(center.x - k, center.y - k), ImVec2(center.x + k, center.y + k), glyphColor, 1.4f);
                d->AddLine(ImVec2(center.x - k, center.y + k), ImVec2(center.x + k, center.y - k), glyphColor, 1.4f);
            }
            else
            {
                d->AddLine(ImVec2(center.x - 2.6f, center.y), ImVec2(center.x + 2.6f, center.y), glyphColor, 1.4f);
            }
        }

        return clicked;
    }

    void DrawTitleBar(const ImVec2& winPos, const ImVec2& winSize)
    {
        ImDrawList* d = ImGui::GetWindowDrawList();

        const float cy = winPos.y + kTitleH * 0.5f;
        const float r = 6.0f;
        const float spacing = 20.0f;
        const float firstX = winPos.x + kMarginX + r;

        const ImVec2 dot0(firstX, cy);
        const ImVec2 dot1(firstX + spacing, cy);

        const bool groupHovered = ImGui::IsMouseHoveringRect(
            ImVec2(dot0.x - r, cy - r), ImVec2(dot1.x + r, cy + r));

        const float dragStartX = dot1.x + r + 14.0f;
        ImGui::SetCursorScreenPos(ImVec2(dragStartX, winPos.y));
        ImGui::InvisibleButton("##titlebar",
            ImVec2(ImMax(winSize.x - (dragStartX - winPos.x), 24.0f), kTitleH));

        if (ImGui::IsItemActive())
        {
            HWND hwnd = App::Window();
            if (hwnd)
            {
                if (!g_dragging)
                {
                    POINT cursor{};
                    RECT rect{};
                    GetCursorPos(&cursor);
                    GetWindowRect(hwnd, &rect);
                    g_grabOffset.x = cursor.x - rect.left;
                    g_grabOffset.y = cursor.y - rect.top;
                    g_dragging = true;
                }

                POINT cursor{};
                GetCursorPos(&cursor);
                SetWindowPos(hwnd, nullptr,
                    cursor.x - g_grabOffset.x, cursor.y - g_grabOffset.y,
                    0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
        else
        {
            g_dragging = false;
        }

        ImFont* titleFont = Style::Medium();
        const float titleSize = 13.5f;
        const ImVec2 titleDim = titleFont->CalcTextSizeA(titleSize, FLT_MAX, 0.0f, "CloverPit");
        d->AddText(titleFont, titleSize,
            ImVec2(winPos.x + winSize.x * 0.5f - titleDim.x * 0.5f, cy - titleDim.y * 0.5f),
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.82f)), "CloverPit");

        TextRight(d, Style::Regular(), 11.0f, winPos.x + winSize.x - kMarginX, cy - 7.0f,
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.30f)), "INTERNAL");

        if (TrafficDot("##close", dot0, ImVec4(1.00f, 0.37f, 0.34f, 1.0f), 0, groupHovered))
            App::RequestClose();
        if (TrafficDot("##min", dot1, ImVec4(0.99f, 0.74f, 0.18f, 1.0f), 1, groupHovered))
            App::RequestMinimize();
    }

    void Hairline(float x0, float x1, float y)
    {
        ImGui::GetWindowDrawList()->AddLine(ImVec2(x0, y), ImVec2(x1, y),
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.09f)), 1.0f);
    }

    void ValueRow(float x, float y, float w, const char* label, const char* value)
    {
        const float rowH = 30.0f;
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::Dummy(ImVec2(w, rowH));

        ImDrawList* d = ImGui::GetWindowDrawList();
        ImFont* f = Style::Regular();
        const float ty = y + rowH * 0.5f - 8.0f;

        TextLeft(d, f, 13.0f, ImVec2(x, ty),
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.90f)), label);
        TextRight(d, f, 13.0f, x + w, ty,
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.48f)), value);
    }

    bool ToggleRow(const char* id, float x, float y, float w, const char* label, bool* value)
    {
        const float rowH = 34.0f;
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::InvisibleButton(id, ImVec2(w, rowH));
        const bool hovered = ImGui::IsItemHovered();
        const bool clicked = ImGui::IsItemClicked();
        if (clicked) *value = !*value;

        ImDrawList* d = ImGui::GetWindowDrawList();
        ImFont* f = Style::Regular();

        const float trackW = 36.0f;
        const float trackH = 20.0f;
        const float tx = x + w - trackW;
        const float ty = y + rowH * 0.5f - trackH * 0.5f;

        const ImGuiID animId = ImGui::GetItemID();
        float* animPtr = ImGui::GetStateStorage()->GetFloatRef(animId, *value ? 1.0f : 0.0f);
        float anim = *animPtr;
        anim += ((*value ? 1.0f : 0.0f) - anim) * ImMin(1.0f, ImGui::GetIO().DeltaTime * 18.0f);
        *animPtr = anim;

        const ImVec4 onColor = Style::Accent;
        const ImVec4 offColor = ImVec4(1.0f, 1.0f, 1.0f, 0.16f);
        const ImVec4 track(
            offColor.x + (onColor.x - offColor.x) * anim,
            offColor.y + (onColor.y - offColor.y) * anim,
            offColor.z + (onColor.z - offColor.z) * anim,
            offColor.w + (onColor.w - offColor.w) * anim);

        d->AddRectFilled(ImVec2(tx, ty), ImVec2(tx + trackW, ty + trackH),
            ImGui::GetColorU32(track), trackH * 0.5f);

        const float knobR = 8.0f;
        const float knobX = tx + knobR + 2.0f + (trackW - (knobR + 2.0f) * 2.0f) * anim;
        d->AddCircleFilled(ImVec2(knobX, ty + trackH * 0.5f), knobR,
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f)), 24);

        const ImU32 labelColor = ImGui::GetColorU32(
            hovered ? ImVec4(1.0f, 1.0f, 1.0f, 0.98f) : ImVec4(1.0f, 1.0f, 1.0f, 0.88f));
        TextLeft(d, f, 13.0f, ImVec2(x, y + rowH * 0.5f - 8.0f), labelColor, label);

        return clicked;
    }

    bool AccentButton(const char* label, float x, float y, float w, float h, bool enabled)
    {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::InvisibleButton(label, ImVec2(w, h));
        const bool hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        const bool clicked = ImGui::IsItemClicked() && enabled;

        ImVec4 color = Style::Accent;
        if (!enabled) color = ImVec4(color.x * 0.55f, color.y * 0.55f, color.z * 0.55f, 0.75f);
        else if (active) color = Style::AccentDim;
        else if (hovered)
            color = ImVec4(ImMin(1.0f, color.x + 0.08f), ImMin(1.0f, color.y + 0.08f),
                ImMin(1.0f, color.z + 0.04f), 1.0f);

        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), ImGui::GetColorU32(color), 10.0f);
        d->AddRect(ImVec2(x, y), ImVec2(x + w, y + h),
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.14f)), 10.0f, 0, 1.0f);

        ImFont* font = Style::Medium();
        const float size = 14.5f;
        const ImVec2 textSize = font->CalcTextSizeA(size, FLT_MAX, 0.0f, label);
        d->AddText(font, size,
            ImVec2(x + w * 0.5f - textSize.x * 0.5f, y + h * 0.5f - textSize.y * 0.5f),
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, enabled ? 1.0f : 0.65f)), label);

        return clicked;
    }
}

    void Initialize()
    {
        g_dragging = false;
    }

    void Shutdown()
    {
    }

    void Draw()
    {
        ImGuiIO& io = ImGui::GetIO();

        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(io.DisplaySize);

        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoScrollWithMouse |
            ImGuiWindowFlags_NoBringToFrontOnFocus |
            ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoBackground;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("##loader_root", nullptr, flags);

        const ImVec2 winPos = ImGui::GetWindowPos();
        const ImVec2 winSize = ImGui::GetWindowSize();
        const ImVec2 winEnd(winPos.x + winSize.x, winPos.y + winSize.y);
        ImDrawList* d = ImGui::GetWindowDrawList();

        ID3D11ShaderResourceView* srv = Backdrop::SRV();
        if (Backdrop::Ready() && srv)
        {
            d->AddImage(reinterpret_cast<ImTextureID>(srv), winPos, winEnd);
        }
        else
        {
            d->AddRectFilledMultiColor(winPos, winEnd,
                ImGui::GetColorU32(ImVec4(0.115f, 0.115f, 0.128f, 1.0f)),
                ImGui::GetColorU32(ImVec4(0.098f, 0.098f, 0.110f, 1.0f)),
                ImGui::GetColorU32(ImVec4(0.062f, 0.062f, 0.072f, 1.0f)),
                ImGui::GetColorU32(ImVec4(0.078f, 0.078f, 0.090f, 1.0f)));
        }

        d->AddRectFilled(winPos, winEnd, ImGui::GetColorU32(ImVec4(0.05f, 0.05f, 0.07f, 0.24f)));
        d->AddRectFilledMultiColor(winPos, winEnd,
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.09f)),
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.09f)),
            ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.10f)),
            ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.10f)));
        d->AddRect(
            ImVec2(winPos.x + 0.5f, winPos.y + 0.5f),
            ImVec2(winEnd.x - 0.5f, winEnd.y - 0.5f),
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.11f)), kRadius - 2.0f, 0, 1.0f);

        DrawTitleBar(winPos, winSize);

        ImFont* regular = Style::Regular();
        ImFont* title = Style::Title();

        const float left = winPos.x + kMarginX;
        const float right = winEnd.x - kMarginX;
        const float rowW = right - left;

        const Injector::State state = Injector::GetState();
        const bool busy = Injector::Busy();
        const std::string status = Injector::Status();
        const std::string detail = Injector::Detail();

        float y = winPos.y + kTitleH + 20.0f;

        TextLeft(d, regular, 11.0f, ImVec2(left, y),
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.42f)), "STATUS");
        y += 16.0f;

        ImVec4 dotColor = ImVec4(1.0f, 1.0f, 1.0f, 0.30f);
        if (state == Injector::State::Injected) dotColor = Style::Accent;
        else if (state == Injector::State::Failed) dotColor = ImVec4(1.0f, 0.42f, 0.38f, 1.0f);
        else if (busy) dotColor = Style::Accent;

        d->AddCircleFilled(ImVec2(left + 4.0f, y + 11.0f), 4.0f, ImGui::GetColorU32(dotColor), 24);
        TextLeft(d, title, 20.0f, ImVec2(left + 16.0f, y),
            ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.96f)), status.c_str());
        y += 30.0f;

        d->AddText(regular, 12.5f, ImVec2(left, y),
            ImGui::GetColorU32(state == Injector::State::Failed
                ? ImVec4(1.0f, 0.55f, 0.52f, 1.0f)
                : ImVec4(1.0f, 1.0f, 1.0f, 0.50f)),
            detail.c_str(), nullptr, rowW);
        y += 34.0f;

        Hairline(left, right, y);
        y += 10.0f;

        ValueRow(left, y, rowW, "Target", "CloverPit.exe");
        y += 30.0f;

        ValueRow(left, y, rowW, "Module", "cloverdih.dll");
        y += 30.0f;

        bool debugConsole = Debug::Enabled();
        if (ToggleRow("##debugcmd", left, y, rowW, "Debug cmd", &debugConsole))
            Debug::SetEnabled(debugConsole);
        y += 34.0f;

        bool closeAfter = g_closeAfterInject;
        if (ToggleRow("##closeafter", left, y, rowW, "Close after inject", &closeAfter))
            g_closeAfterInject = closeAfter;

        if (state == Injector::State::Injected && g_closeAfterInject && !g_autoHidden)
        {
            g_autoHidden = true;
            App::RequestMinimize();
        }
        if (state != Injector::State::Injected)
        {
            g_autoHidden = false;
        }

        const float buttonH = 42.0f;
        const bool enabled = !busy && state != Injector::State::Injected;

        const char* buttonLabel = "Inject";
        if (state == Injector::State::Searching) buttonLabel = "Searching...";
        else if (state == Injector::State::Injecting) buttonLabel = "Injecting...";
        else if (state == Injector::State::Injected) buttonLabel = "Injected";
        else if (state == Injector::State::Failed) buttonLabel = "Retry";

        if (AccentButton(buttonLabel, left, winEnd.y - kMarginX - buttonH, rowW, buttonH, enabled))
        {
            if (state == Injector::State::Failed) Injector::Reset();
            Injector::Start();
        }

        ImGui::End();
        ImGui::PopStyleVar();
    }
}