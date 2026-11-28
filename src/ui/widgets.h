#pragma once

#include "imgui.h"

namespace Widgets {
    bool Toggle(const char* label, bool* v);
    bool Keybind(const char* label, int* key);
    void KeyName(int vk, char* out, size_t outSize);
    bool Combo(const char* label, int* current, const char* const* items, int count);
    bool ColorPicker(const char* label, float col[4]);
    bool SliderFloat(const char* label, float* v, float min, float max, const char* fmt = "%.2f");
    bool SliderInt(const char* label, int* v, int min, int max);
    bool InputIntRow(const char* label, int* v, int min, int max);
    bool InputLongRow(const char* label, long long* v, long long min, long long max);
    bool InputDoubleRow(const char* label, double* v, double min, double max, const char* fmt = "%.0f");
    bool SidebarItem(const char* title, const char* subtitle, int* current, int index, float anim = 1.0f);
    bool SidebarMain(const char* label, bool active, bool hasChildren, float openAnim);
    bool SidebarTab(const char* label, int* current, int index);
    bool TopTab(const char* label, int* current, int index);
    void SectionHeader(const char* text);
    void TextMuted(const char* text);
    void StatRow(const char* label, const char* value, bool accent = false);

    void BeginCard(const char* title, int rows);
    void EndCard();

    void SmoothScroll();
}
