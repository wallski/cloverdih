#include "widgets.h"
#include "style.h"
#include "imgui_internal.h"

#include <windows.h>
#include <cmath>
#include <cfloat>
#include <cstring>
#include <cstdio>
#include <unordered_map>
#include <vector>

namespace Widgets {

    static std::unordered_map<ImGuiID, float> g_toggleAnim;
    static std::unordered_map<ImGuiID, float> g_hoverAnim;

    struct CardFrame {
        ImGuiID id;
        ImVec2 start;
        float width;
    };
    static std::vector<CardFrame> s_cardStack;
    static std::unordered_map<ImGuiID, float> s_cardHeight;

    static void DrawRowHover(ImVec2 pos, float width, float height, float hoverAnim) {
        if (hoverAnim < 0.005f) return;
        ImVec4 h = Style::ControlHover;
        ImGui::GetWindowDrawList()->AddRectFilled(
            ImVec2(pos.x, pos.y),
            ImVec2(pos.x + width, pos.y + height),
            ImGui::GetColorU32(ImVec4(h.x, h.y, h.z, h.w * hoverAnim)),
            Style::RoundingControl);
    }

    static void DrawRowLabel(ImVec2 pos, float rowH, const char* label, float maxRight = 0.0f) {
        ImVec2 textSize = ImGui::CalcTextSize(label);
        ImVec2 textPos(pos.x + Style::RowInnerPad, pos.y + rowH * 0.5f - textSize.y * 0.5f);
        ImDrawList* d = ImGui::GetWindowDrawList();
        if (maxRight > 0.0f && textPos.x + textSize.x > maxRight) {
            ImVec2 clipMin(-FLT_MAX, -FLT_MAX);
            ImVec2 clipMax(ImMax(maxRight, textPos.x + 4.0f), FLT_MAX);
            ImGui::PushClipRect(clipMin, clipMax, true);
            d->AddText(textPos, ImGui::GetColorU32(Style::Text), label);
            ImGui::PopClipRect();
        }
        else {
            d->AddText(textPos, ImGui::GetColorU32(Style::Text), label);
        }
    }

    static void TickHover(ImGuiID id, bool hovered) {
        float& a = g_hoverAnim[id];
        float target = hovered ? 1.0f : 0.0f;
        float dt = ImGui::GetIO().DeltaTime;
        a += (target - a) * ImMin(1.0f, dt * 16.0f);
    }

    bool Toggle(const char* label, bool* v) {
        ImGui::PushID(label);
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float avail = ImGui::GetContentRegionAvail().x;
        float rowH = Style::RowHeight;

        ImGui::InvisibleButton("##row", ImVec2(avail, rowH));
        bool clicked = ImGui::IsItemClicked();
        bool hovered = ImGui::IsItemHovered();

        if (clicked) *v = !*v;

        ImGuiID hid = ImGui::GetID("##h");
        TickHover(hid, hovered);
        DrawRowHover(pos, avail, rowH, g_hoverAnim[hid]);

        const float trackW = 40.0f;
        const float trackH = 22.0f;
        ImVec2 trackPos(pos.x + avail - trackW - Style::RowInnerPad,
            pos.y + rowH * 0.5f - trackH * 0.5f);

        DrawRowLabel(pos, rowH, label, trackPos.x - 8.0f);
        ImGuiID id = ImGui::GetID("##a");
        float& anim = g_toggleAnim[id];
        float target = *v ? 1.0f : 0.0f;
        float dt = ImGui::GetIO().DeltaTime;
        anim += (target - anim) * ImMin(1.0f, dt * 22.0f);
        if (fabsf(anim - target) < 0.002f) anim = target;

        ImVec4 offCol = Style::SwitchOff;
        ImVec4 onCol = Style::Accent;
        ImVec4 trackCol(
            offCol.x + (onCol.x - offCol.x) * anim,
            offCol.y + (onCol.y - offCol.y) * anim,
            offCol.z + (onCol.z - offCol.z) * anim,
            offCol.w + (onCol.w - offCol.w) * anim);

        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(trackPos,
            ImVec2(trackPos.x + trackW, trackPos.y + trackH),
            ImGui::GetColorU32(trackCol), trackH * 0.5f);

        float knobR = 8.5f;
        float knobPad = 2.5f;
        float knobX = trackPos.x + knobR + knobPad
            + (trackW - (knobR + knobPad) * 2.0f) * anim;
        float knobY = trackPos.y + trackH * 0.5f;
        d->AddCircleFilled(ImVec2(knobX, knobY), knobR, IM_COL32(255, 255, 255, 255));
        d->AddCircle(ImVec2(knobX, knobY), knobR, ImGui::GetColorU32(ImVec4(0, 0, 0, 0.10f)), 0, 1.0f);

        ImGui::PopID();
        return clicked;
    }

    static void GetKeyName(int vk, char* out, size_t outSize) {
        out[0] = '\0';

        switch (vk) {
        case 0:           strcpy_s(out, outSize, "None");    break;
        case VK_LBUTTON:  strcpy_s(out, outSize, "Mouse1");  break;
        case VK_RBUTTON:  strcpy_s(out, outSize, "Mouse2");  break;
        case VK_MBUTTON:  strcpy_s(out, outSize, "Mouse3");  break;
        case VK_XBUTTON1: strcpy_s(out, outSize, "Mouse4");  break;
        case VK_XBUTTON2: strcpy_s(out, outSize, "Mouse5");  break;
        case VK_INSERT:   strcpy_s(out, outSize, "Insert");  break;
        case VK_DELETE:   strcpy_s(out, outSize, "Delete");  break;
        case VK_HOME:     strcpy_s(out, outSize, "Home");    break;
        case VK_END:      strcpy_s(out, outSize, "End");     break;
        case VK_PRIOR:    strcpy_s(out, outSize, "PageUp");  break;
        case VK_NEXT:     strcpy_s(out, outSize, "PageDn");  break;
        case VK_SHIFT:    strcpy_s(out, outSize, "Shift");   break;
        case VK_LSHIFT:   strcpy_s(out, outSize, "LShift");  break;
        case VK_RSHIFT:   strcpy_s(out, outSize, "RShift");  break;
        case VK_MENU:     strcpy_s(out, outSize, "Alt");     break;
        case VK_LMENU:    strcpy_s(out, outSize, "LAlt");    break;
        case VK_RMENU:    strcpy_s(out, outSize, "RAlt");    break;
        case VK_CONTROL:  strcpy_s(out, outSize, "Ctrl");    break;
        case VK_LCONTROL: strcpy_s(out, outSize, "LCtrl");   break;
        case VK_RCONTROL: strcpy_s(out, outSize, "RCtrl");   break;
        case VK_SPACE:    strcpy_s(out, outSize, "Space");   break;
        case VK_TAB:      strcpy_s(out, outSize, "Tab");     break;
        case VK_CAPITAL:  strcpy_s(out, outSize, "Caps");    break;
        default: {
            UINT sc = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
            if (sc && GetKeyNameTextA(sc << 16, out, (int)outSize)) break;
            sprintf_s(out, outSize, "VK 0x%X", vk);
            break;
        }
        }
    }

    void KeyName(int vk, char* out, size_t outSize) {
        GetKeyName(vk, out, outSize);
    }

    static bool AnyKeyHeld() {
        for (int vk = 1; vk < 256; vk++) {
            if (vk == VK_ESCAPE) continue;
            if (GetAsyncKeyState(vk) & 0x8000) return true;
        }
        return false;
    }

    bool Keybind(const char* label, int* key) {
        ImGui::PushID(label);
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float avail = ImGui::GetContentRegionAvail().x;
        float rowH = Style::RowHeight;

        static ImGuiID s_capturing = 0;
        static bool s_waitingRelease = false;

        ImGuiID myId = ImGui::GetID("##kb");

        ImGui::InvisibleButton("##row", ImVec2(avail, rowH));
        bool clicked = ImGui::IsItemClicked();
        bool hovered = ImGui::IsItemHovered();

        if (clicked) {
            s_capturing = myId;
            s_waitingRelease = true;
        }

        bool changed = false;

        if (s_capturing == myId) {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                s_capturing = 0;
                s_waitingRelease = false;
            }
            else if (s_waitingRelease) {
                if (!AnyKeyHeld()) {
                    s_waitingRelease = false;
                }
            }
            else {
                for (int vk = 1; vk < 256; vk++) {
                    if (vk == VK_ESCAPE) continue;
                    if ((GetAsyncKeyState(vk) & 0x8000) == 0) continue;

                    *key = vk;
                    changed = true;
                    s_capturing = 0;
                    break;
                }
            }
        }

        char keyName[32];
        if (s_capturing == myId && s_waitingRelease) strcpy_s(keyName, "release...");
        else if (s_capturing == myId) strcpy_s(keyName, "...");
        else GetKeyName(*key, keyName, sizeof(keyName));

        ImVec2 txtSize = ImGui::CalcTextSize(keyName);
        float boxW = txtSize.x + 20;
        float boxH = 20.0f;
        ImVec2 boxPos(pos.x + avail - boxW - Style::RowInnerPad,
            pos.y + rowH * 0.5f - boxH * 0.5f);
        ImVec2 boxEnd(boxPos.x + boxW, boxPos.y + boxH);

        ImGuiID hid = ImGui::GetID("##h");
        TickHover(hid, hovered || s_capturing == myId);
        DrawRowHover(pos, avail, rowH, g_hoverAnim[hid]);
        DrawRowLabel(pos, rowH, label, boxPos.x - 8.0f);

        ImDrawList* d = ImGui::GetWindowDrawList();
        bool active = (s_capturing == myId);
        ImU32 bg = active ? ImGui::GetColorU32(Style::Accent)
            : ImGui::GetColorU32(Style::ControlBg);
        ImVec4 textCol = active ? ImVec4(1, 1, 1, 1) : Style::Text;
        d->AddRectFilled(boxPos, boxEnd, bg, Style::RoundingControl);
        d->AddText(ImVec2(boxPos.x + (boxW - txtSize.x) * 0.5f,
            boxPos.y + (boxH - txtSize.y) * 0.5f),
            ImGui::GetColorU32(textCol), keyName);

        ImGui::PopID();
        return changed;
    }

    bool Combo(const char* label, int* current, const char* const* items, int count) {
        ImGui::PushID(label);
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float avail = ImGui::GetContentRegionAvail().x;
        float rowH = Style::RowHeight;

        ImGui::InvisibleButton("##row", ImVec2(avail, rowH));
        bool clicked = ImGui::IsItemClicked();
        bool hovered = ImGui::IsItemHovered();

        ImGuiID hid = ImGui::GetID("##h");
        TickHover(hid, hovered);
        DrawRowHover(pos, avail, rowH, g_hoverAnim[hid]);
        if (*current < 0) *current = 0;
        if (*current >= count) *current = (count > 0) ? count - 1 : 0;

        const char* value = (count > 0) ? items[*current] : "";
        ImVec2 ts = ImGui::CalcTextSize(value);
        float boxW = ts.x + 36.0f;
        if (boxW < 92.0f) boxW = 92.0f;
        float boxH = 22.0f;
        ImVec2 boxPos(pos.x + avail - boxW - Style::RowInnerPad,
            pos.y + rowH * 0.5f - boxH * 0.5f);
        ImVec2 boxEnd(boxPos.x + boxW, boxPos.y + boxH);

        DrawRowLabel(pos, rowH, label, boxPos.x - 8.0f);

        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(boxPos, boxEnd,
            ImGui::GetColorU32(Style::ControlBg), Style::RoundingControl);
        d->AddText(ImVec2(boxPos.x + 10.0f, boxPos.y + (boxH - ts.y) * 0.5f),
            ImGui::GetColorU32(Style::Text), value);

        const float cx = boxEnd.x - 12.0f;
        const float cy = boxPos.y + boxH * 0.5f;
        d->AddTriangleFilled(
            ImVec2(cx - 3.0f, cy - 1.5f),
            ImVec2(cx + 3.0f, cy - 1.5f),
            ImVec2(cx, cy + 2.5f),
            ImGui::GetColorU32(Style::TextMuted));

        bool changed = false;
        if (clicked) ImGui::OpenPopup("##combo_popup");
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(5.0f, 5.0f));
        if (ImGui::BeginPopup("##combo_popup")) {
            for (int i = 0; i < count; i++) {
                const bool selected = (i == *current);
                if (selected) ImGui::PushStyleColor(ImGuiCol_Text, Style::Accent);
                if (ImGui::Selectable(items[i], selected)) {
                    *current = i;
                    changed = true;
                }
                if (selected) ImGui::PopStyleColor();
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar();

        ImGui::PopID();
        return changed;
    }

    bool ColorPicker(const char* label, float col[4]) {
        ImGui::PushID(label);
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float avail = ImGui::GetContentRegionAvail().x;
        float rowH = Style::RowHeight;

        ImGui::InvisibleButton("##row", ImVec2(avail, rowH));
        bool clicked = ImGui::IsItemClicked();
        bool hovered = ImGui::IsItemHovered();

        ImGuiID hid = ImGui::GetID("##h");
        TickHover(hid, hovered);
        DrawRowHover(pos, avail, rowH, g_hoverAnim[hid]);

        float swW = 38.0f;
        float swH = 18.0f;
        ImVec2 swPos(pos.x + avail - swW - Style::RowInnerPad,
            pos.y + rowH * 0.5f - swH * 0.5f);
        ImVec2 swEnd(swPos.x + swW, swPos.y + swH);

        DrawRowLabel(pos, rowH, label, swPos.x - 8.0f);

        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(swPos, swEnd, ImGui::GetColorU32(ImVec4(col[0], col[1], col[2], col[3])), Style::RoundingControl);
        d->AddRect(swPos, swEnd, ImGui::GetColorU32(Style::Border), Style::RoundingControl);

        bool changed = false;
        if (clicked) ImGui::OpenPopup("##pick");
        if (ImGui::BeginPopup("##pick")) {
            changed = ImGui::ColorPicker4("##cp", col,
                ImGuiColorEditFlags_NoInputs |
                ImGuiColorEditFlags_NoSidePreview |
                ImGuiColorEditFlags_NoSmallPreview |
                ImGuiColorEditFlags_AlphaBar);
            ImGui::EndPopup();
        }

        ImGui::PopID();
        return changed;
    }

    bool SliderFloat(const char* label, float* v, float min, float max, const char* fmt) {
        ImGui::PushID(label);
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float avail = ImGui::GetContentRegionAvail().x;
        float rowH = Style::RowHeight;

        const float boxW = 56.0f;
        const float boxH = 20.0f;
        ImVec2 boxPos(pos.x + avail - boxW - Style::RowInnerPad,
            pos.y + rowH * 0.5f - boxH * 0.5f);
        ImVec2 boxEnd(boxPos.x + boxW, boxPos.y + boxH);

        float rowW = boxPos.x - pos.x;
        if (rowW < 1.0f) rowW = 1.0f;

        ImGui::InvisibleButton("##row", ImVec2(rowW, rowH));
        bool hovered = ImGui::IsItemHovered();
        bool active = ImGui::IsItemActive();
        const ImVec2 afterRow = ImGui::GetCursorScreenPos();

        ImGuiID hid = ImGui::GetID("##h");
        TickHover(hid, hovered);
        DrawRowHover(pos, avail, rowH, g_hoverAnim[hid]);
        DrawRowLabel(pos, rowH, label, boxPos.x - 8.0f);

        const float labelW = ImGui::CalcTextSize(label).x;
        const float trackStart = pos.x + Style::RowInnerPad + labelW + 14.0f;
        const float trackEnd = boxPos.x - 12.0f;
        float trackW = trackEnd - trackStart;
        if (trackW < 36.0f) trackW = 0.0f;
        const float trackH = 4.0f;
        ImVec2 trackPos(trackStart, pos.y + rowH * 0.5f - trackH * 0.5f);

        float t = (*v - min) / (max - min);
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        float fillW = trackW * t;

        ImDrawList* d = ImGui::GetWindowDrawList();
        if (trackW > 0.0f) {
            d->AddRectFilled(trackPos, ImVec2(trackPos.x + trackW, trackPos.y + trackH),
                ImGui::GetColorU32(Style::SwitchOff), trackH * 0.5f);
            d->AddRectFilled(trackPos, ImVec2(trackPos.x + fillW, trackPos.y + trackH),
                ImGui::GetColorU32(Style::Accent), trackH * 0.5f);

            float knobR = 6.0f;
            d->AddCircleFilled(ImVec2(trackPos.x + fillW, trackPos.y + trackH * 0.5f),
                knobR, IM_COL32(255, 255, 255, 255));
        }

        d->AddRectFilled(boxPos, boxEnd,
            ImGui::GetColorU32(Style::ControlBg), Style::RoundingControl);

        bool changed = false;
        const bool overBox = ImGui::IsMouseHoveringRect(boxPos, boxEnd);

        if (active && !overBox && trackW > 0.0f && ImGui::GetIO().MouseDown[0]) {
            float mx = ImGui::GetIO().MousePos.x;
            float newT = (mx - trackPos.x) / trackW;
            if (newT < 0.0f) newT = 0.0f;
            if (newT > 1.0f) newT = 1.0f;
            float newV = min + (max - min) * newT;
            if (newV != *v) { *v = newV; changed = true; }
        }

        ImGui::SetCursorScreenPos(ImVec2(boxPos.x + 2.0f, boxPos.y + 2.0f));
        ImGui::SetNextItemWidth(boxW - 4.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, Style::ControlHover);
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, Style::ControlHover);

        float typed = *v;
        ImGui::InputFloat("##val", &typed, 0.0f, 0.0f, fmt, ImGuiInputTextFlags_CharsDecimal);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            if (typed < min) typed = min;
            if (typed > max) typed = max;
            if (typed != *v) { *v = typed; changed = true; }
        }

        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(2);

        ImGuiWindow* window = ImGui::GetCurrentWindow();
        window->DC.CursorPos = afterRow;
        if (afterRow.x > window->DC.CursorMaxPos.x) window->DC.CursorMaxPos.x = afterRow.x;
        if (afterRow.y > window->DC.CursorMaxPos.y) window->DC.CursorMaxPos.y = afterRow.y;
        window->DC.IsSetPos = false;

        ImGui::PopID();
        return changed;
    }

    bool SliderInt(const char* label, int* v, int min, int max) {
        float fv = (float)*v;
        bool changed = SliderFloat(label, &fv, (float)min, (float)max, "%.0f");
        if (changed) *v = (int)(fv + 0.5f);
        return changed;
    }

    bool InputIntRow(const char* label, int* v, int min, int max) {
        ImGui::PushID(label);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float avail = ImGui::GetContentRegionAvail().x;
        const float rowH = Style::RowHeight;
        const float boxW = 84.0f;
        const float boxH = ImGui::GetFrameHeight();

        const ImVec2 boxPos(pos.x + avail - boxW - Style::RowInnerPad,
            pos.y + rowH * 0.5f - boxH * 0.5f);
        const ImVec2 boxEnd(boxPos.x + boxW, boxPos.y + boxH);
        const ImVec2 afterRow(pos.x, pos.y + rowH + ImGui::GetStyle().ItemSpacing.y);

        DrawRowLabel(pos, rowH, label, boxPos.x - 8.0f);
        ImGui::GetWindowDrawList()->AddRectFilled(boxPos, boxEnd,
            ImGui::GetColorU32(Style::ControlBg), Style::RoundingControl);

        if (*v < min) *v = min;
        if (*v > max) *v = max;

        int typed = *v;

        ImGui::SetCursorScreenPos(boxPos);
        ImGui::SetNextItemWidth(boxW);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, Style::ControlHover);
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, Style::ControlHover);

        ImGui::InputScalar("##val", ImGuiDataType_S32, &typed, nullptr, nullptr, "%d",
            ImGuiInputTextFlags_CharsDecimal);

        bool changed = false;
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            if (typed < min) typed = min;
            if (typed > max) typed = max;
            if (typed != *v) { *v = typed; changed = true; }
        }

        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();

        ImGuiWindow* window = ImGui::GetCurrentWindow();
        window->DC.CursorPos = afterRow;
        if (afterRow.x > window->DC.CursorMaxPos.x) window->DC.CursorMaxPos.x = afterRow.x;
        if (afterRow.y > window->DC.CursorMaxPos.y) window->DC.CursorMaxPos.y = afterRow.y;
        window->DC.IsSetPos = false;

        ImGui::PopID();
        return changed;
    }

    bool InputLongRow(const char* label, long long* v, long long min, long long max) {
        ImGui::PushID(label);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float avail = ImGui::GetContentRegionAvail().x;
        const float rowH = Style::RowHeight;
        const float boxW = 96.0f;
        const float boxH = ImGui::GetFrameHeight();

        const ImVec2 boxPos(pos.x + avail - boxW - Style::RowInnerPad,
            pos.y + rowH * 0.5f - boxH * 0.5f);
        const ImVec2 boxEnd(boxPos.x + boxW, boxPos.y + boxH);
        const ImVec2 afterRow(pos.x, pos.y + rowH + ImGui::GetStyle().ItemSpacing.y);

        DrawRowLabel(pos, rowH, label, boxPos.x - 8.0f);
        ImGui::GetWindowDrawList()->AddRectFilled(boxPos, boxEnd,
            ImGui::GetColorU32(Style::ControlBg), Style::RoundingControl);

        if (*v < min) *v = min;
        if (*v > max) *v = max;

        long long typed = *v;

        ImGui::SetCursorScreenPos(boxPos);
        ImGui::SetNextItemWidth(boxW);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, Style::ControlHover);
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, Style::ControlHover);

        ImGui::InputScalar("##val", ImGuiDataType_S64, &typed, nullptr, nullptr, "%lld",
            ImGuiInputTextFlags_CharsDecimal);

        bool changed = false;
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            if (typed < min) typed = min;
            if (typed > max) typed = max;
            if (typed != *v) { *v = typed; changed = true; }
        }

        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();

        ImGuiWindow* window = ImGui::GetCurrentWindow();
        window->DC.CursorPos = afterRow;
        if (afterRow.x > window->DC.CursorMaxPos.x) window->DC.CursorMaxPos.x = afterRow.x;
        if (afterRow.y > window->DC.CursorMaxPos.y) window->DC.CursorMaxPos.y = afterRow.y;
        window->DC.IsSetPos = false;

        ImGui::PopID();
        return changed;
    }

    bool InputDoubleRow(const char* label, double* v, double min, double max, const char* fmt) {
        ImGui::PushID(label);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float avail = ImGui::GetContentRegionAvail().x;
        const float rowH = Style::RowHeight;
        const float boxW = 132.0f;
        const float boxH = ImGui::GetFrameHeight();

        const ImVec2 boxPos(pos.x + avail - boxW - Style::RowInnerPad,
            pos.y + rowH * 0.5f - boxH * 0.5f);
        const ImVec2 boxEnd(boxPos.x + boxW, boxPos.y + boxH);
        const ImVec2 afterRow(pos.x, pos.y + rowH + ImGui::GetStyle().ItemSpacing.y);

        DrawRowLabel(pos, rowH, label, boxPos.x - 8.0f);
        ImGui::GetWindowDrawList()->AddRectFilled(boxPos, boxEnd,
            ImGui::GetColorU32(Style::ControlBg), Style::RoundingControl);

        if (*v < min) *v = min;
        if (*v > max) *v = max;

        double typed = *v;

        ImGui::SetCursorScreenPos(boxPos);
        ImGui::SetNextItemWidth(boxW);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, Style::ControlHover);
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, Style::ControlHover);

        ImGui::InputScalar("##val", ImGuiDataType_Double, &typed, nullptr, nullptr, fmt,
            ImGuiInputTextFlags_CharsDecimal);

        bool changed = false;
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            if (typed < min) typed = min;
            if (typed > max) typed = max;
            if (typed != *v) { *v = typed; changed = true; }
        }

        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();

        ImGuiWindow* window = ImGui::GetCurrentWindow();
        window->DC.CursorPos = afterRow;
        if (afterRow.x > window->DC.CursorMaxPos.x) window->DC.CursorMaxPos.x = afterRow.x;
        if (afterRow.y > window->DC.CursorMaxPos.y) window->DC.CursorMaxPos.y = afterRow.y;
        window->DC.IsSetPos = false;

        ImGui::PopID();
        return changed;
    }

    bool SidebarItem(const char* title, const char* subtitle, int* current, int index, float anim) {
        (void)subtitle;
        if (anim < 0.01f) return false;

        ImGui::PushID(index);
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float avail = ImGui::GetContentRegionAvail().x;
        float rowH = 30.0f * anim;
        float alpha = ImClamp(anim, 0.0f, 1.0f);

        ImGui::InvisibleButton("##item", ImVec2(avail, rowH));
        bool clicked = ImGui::IsItemClicked();
        bool hovered = ImGui::IsItemHovered();
        bool active = (*current == index);

        if (clicked) *current = index;

        ImDrawList* d = ImGui::GetWindowDrawList();

        if (active) {
            d->AddRectFilled(
                ImVec2(pos.x, pos.y + 1),
                ImVec2(pos.x + avail, pos.y + rowH - 1),
                ImGui::GetColorU32(Style::ControlHover), Style::RoundingControl);
        }
        else if (hovered && alpha > 0.9f) {
            d->AddRectFilled(
                ImVec2(pos.x, pos.y + 1),
                ImVec2(pos.x + avail, pos.y + rowH - 1),
                ImGui::GetColorU32(Style::ControlBg), Style::RoundingControl);
        }

        ImVec4 titleCol = active ? Style::Text : Style::TextMuted;
        titleCol.w *= alpha;

        ImVec2 ts = ImGui::CalcTextSize(title);
        d->AddText(ImVec2(pos.x + 30.0f, pos.y + rowH * 0.5f - ts.y * 0.5f),
            ImGui::GetColorU32(titleCol), title);

        ImGui::PopID();
        return clicked;
    }

    bool SidebarMain(const char* label, bool active, bool hasChildren, float openAnim) {
        ImGui::PushID(label);
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float avail = ImGui::GetContentRegionAvail().x;
        float rowH = 32.0f;

        ImGui::InvisibleButton("##main", ImVec2(avail, rowH));
        bool clicked = ImGui::IsItemClicked();
        bool hovered = ImGui::IsItemHovered();

        ImDrawList* d = ImGui::GetWindowDrawList();
        if (hovered) {
            d->AddRectFilled(pos, ImVec2(pos.x + avail, pos.y + rowH),
                ImGui::GetColorU32(Style::ControlBg), Style::RoundingControl);
        }

        ImVec4 col = active ? Style::Text : Style::TextMuted;
        ImVec2 ts = ImGui::CalcTextSize(label);
        d->AddText(ImVec2(pos.x + 12.0f, pos.y + rowH * 0.5f - ts.y * 0.5f),
            ImGui::GetColorU32(col), label);

        if (hasChildren) {
            const float cx = pos.x + avail - 15.0f;
            const float cy = pos.y + rowH * 0.5f;
            const float ang = openAnim * 1.5707963f;
            const float ca = cosf(ang), sa = sinf(ang);
            ImVec2 pts[3];
            const float rx[3] = { -4.0f, 0.5f, -4.0f };
            const float ry[3] = { -4.0f, 0.0f, 4.0f };
            for (int i = 0; i < 3; ++i) {
                pts[i] = ImVec2(cx + rx[i] * ca - ry[i] * sa,
                                cy + rx[i] * sa + ry[i] * ca);
            }
            d->AddPolyline(pts, 3, ImGui::GetColorU32(active ? Style::Text : Style::TextDim), 0, 1.6f);
        }

        ImGui::PopID();
        return clicked;
    }

    bool SidebarTab(const char* label, int* current, int index) {
        return SidebarItem(label, "", current, index);
    }

    bool TopTab(const char* label, int* current, int index) {
        ImGui::PushID(index);
        ImVec2 pos = ImGui::GetCursorScreenPos();
        ImVec2 textSize = ImGui::CalcTextSize(label);

        float padX = 14.0f;
        float btnW = textSize.x + padX * 2.0f;
        float btnH = 28.0f;

        ImGui::InvisibleButton("##tab", ImVec2(btnW, btnH));
        bool clicked = ImGui::IsItemClicked();
        bool hovered = ImGui::IsItemHovered();
        bool active = (*current == index);

        if (clicked) *current = index;

        ImDrawList* d = ImGui::GetWindowDrawList();
        if (active) {
            d->AddRectFilled(pos, ImVec2(pos.x + btnW, pos.y + btnH),
                ImGui::GetColorU32(Style::ControlHover), Style::RoundingControl);
        }
        else if (hovered) {
            d->AddRectFilled(pos, ImVec2(pos.x + btnW, pos.y + btnH),
                ImGui::GetColorU32(Style::ControlBg), Style::RoundingControl);
        }

        ImVec4 col = active ? Style::Text : (hovered ? Style::Text : Style::TextMuted);
        d->AddText(ImVec2(pos.x + padX, pos.y + btnH * 0.5f - textSize.y * 0.5f),
            ImGui::GetColorU32(col), label);

        ImGui::PopID();
        ImGui::SameLine(0, 4.0f);
        return clicked;
    }

    void SectionHeader(const char* text) {
        ImGui::Dummy(ImVec2(0, 4));

        ImGui::PushFont(Style::Medium());
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + Style::RowInnerPad);
        ImGui::PushStyleColor(ImGuiCol_Text, Style::Text);
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
        ImGui::PopFont();

        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        ImGui::GetWindowDrawList()->AddLine(
            ImVec2(p.x + Style::RowInnerPad, p.y + 2),
            ImVec2(p.x + w - Style::RowInnerPad, p.y + 2),
            ImGui::GetColorU32(Style::Border), 1.0f);

        ImGui::Dummy(ImVec2(0, 10));
    }

    void TextMuted(const char* text) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + Style::RowInnerPad);
        ImGui::PushStyleColor(ImGuiCol_Text, Style::TextDim);
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
    }

    void StatRow(const char* label, const char* value, bool accent) {
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float avail = ImGui::GetContentRegionAvail().x;
        const float rowH = Style::RowHeight;

        ImGui::Dummy(ImVec2(avail, rowH));

        ImVec2 ts = ImGui::CalcTextSize(value);
        const float valueX = pos.x + avail - ts.x - Style::RowInnerPad;
        DrawRowLabel(pos, rowH, label, valueX - 8.0f);

        ImDrawList* d = ImGui::GetWindowDrawList();
        ImGui::PushClipRect(
            ImVec2(pos.x + Style::RowInnerPad, -FLT_MAX),
            ImVec2(pos.x + avail - Style::RowInnerPad, FLT_MAX), true);
        d->AddText(
            ImVec2(valueX, pos.y + rowH * 0.5f - ts.y * 0.5f),
            ImGui::GetColorU32(accent ? Style::Accent : Style::TextMuted), value);
        ImGui::PopClipRect();
    }

    void BeginCard(const char* title, int rows) {
        ImGui::PushID(title);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
            ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.0f));

        ImDrawList* d = ImGui::GetWindowDrawList();
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float avail = ImGui::GetContentRegionAvail().x;
        ImGuiID id = ImGui::GetID("##card_h");

        const float headerH = 30.0f;
        const float padY = 6.0f;
        const float estimate = headerH + padY * 2.0f + rows * Style::RowHeight;
        auto cached = s_cardHeight.find(id);
        float cardH = (cached != s_cardHeight.end()) ? cached->second : estimate;
        ImVec2 cardEnd(pos.x + avail, pos.y + cardH);

        d->AddRectFilled(pos, cardEnd, ImGui::GetColorU32(Style::CardBg), Style::RoundingSm);
        d->AddRect(pos, cardEnd, ImGui::GetColorU32(Style::CardBorder), Style::RoundingSm);

        ImGui::PushFont(Style::Medium());
        ImVec2 ts = ImGui::CalcTextSize(title);
        ImVec2 titlePos(pos.x + Style::RowInnerPad, pos.y + headerH * 0.5f - ts.y * 0.5f);
        d->AddText(titlePos, ImGui::GetColorU32(Style::TextMuted), title);
        ImGui::PopFont();

        d->AddLine(
            ImVec2(pos.x + Style::RowInnerPad, pos.y + headerH),
            ImVec2(cardEnd.x - Style::RowInnerPad, pos.y + headerH),
            ImGui::GetColorU32(Style::Separator),
            1.0f);

        s_cardStack.push_back({ id, pos, avail });

        ImGui::Dummy(ImVec2(0, headerH + padY));
    }

    void EndCard() {
        if (s_cardStack.empty()) return;
        CardFrame frame = s_cardStack.back();
        s_cardStack.pop_back();

        const float padY = 6.0f;
        const float contentBottom = ImGui::GetCursorScreenPos().y;
        float measured = contentBottom - frame.start.y + padY;
        if (measured < 10.0f) measured = 10.0f;
        s_cardHeight[frame.id] = measured;

        ImGui::PopStyleVar();
        ImGui::PopID();

        ImGui::Dummy(ImVec2(0, 12.0f));
    }

    struct SmoothScrollState {
        float anim = 0.0f;
        float target = 0.0f;
        float lastSet = 0.0f;
        bool  init = false;
    };

    static std::unordered_map<ImGuiID, SmoothScrollState> g_smoothScroll;

    void SmoothScroll() {
        ImGuiContext* ctx = ImGui::GetCurrentContext();
        if (!ctx) return;

        ImGuiWindow* window = ctx->CurrentWindow;
        if (!window) return;

        ImGuiIO& io = ctx->IO;
        const float dt = ImClamp(io.DeltaTime, 1.0f / 240.0f, 0.1f);
        const float maxY = window->ScrollMax.y;

        SmoothScrollState& state = g_smoothScroll[window->ID];
        if (!state.init) {
            state.anim = state.target = state.lastSet = window->Scroll.y;
            state.init = true;
        }

        if (ImAbs(window->Scroll.y - state.lastSet) > 1.5f) {
            state.anim = state.target = window->Scroll.y;
            state.lastSet = window->Scroll.y;
        }

        bool consumed = false;
        if (ctx->HoveredWindow == window && io.MouseWheel != 0.0f && maxY > 0.5f) {
            const float maxStep = window->InnerRect.GetHeight() * 0.67f;
            const float step = ImMin(5.0f * window->FontRefSize, maxStep);
            state.target = ImClamp(state.target - io.MouseWheel * step, 0.0f, maxY);
            io.MouseWheel = 0.0f;
            consumed = true;
        }

        state.target = ImClamp(state.target, 0.0f, maxY);

        const bool animating = ImAbs(state.anim - state.target) > 0.25f;
        if (animating) {
            state.anim = ImLerp(state.anim, state.target, 1.0f - expf(-20.0f * dt));
            if (ImAbs(state.anim - state.target) <= 0.25f) state.anim = state.target;
        } else {
            state.anim = state.target;
        }

        if (consumed || animating) {
            ImGui::SetScrollY(window, state.anim);
            state.lastSet = state.anim;
        }
    }
}
