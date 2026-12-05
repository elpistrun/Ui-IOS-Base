#pragma once

#include "ios_animations.hpp"
#include "theme_manager.hpp"
#include "imgui.h"
#include <algorithm>
#include <array>
#include <cstdint>

struct WidgetFonts {
    ImFont* title = nullptr;     // "OCT 29"
    ImFont* weekday = nullptr;   // "Thursday"
    ImFont* meta = nullptr;      // "0 Events", "5 To-dos"
    ImFont* section = nullptr;   // "Reminders"
    ImFont* item = nullptr;      // "No Reminder" (title)
    ImFont* itemSub = nullptr;   // "No Reminder" (subtitle)
    ImFont* calHead = nullptr;   // "M T W T F S S"
    ImFont* day = nullptr;       // calendar numbers
    ImFont* accent = nullptr;    // "11/25"
    ImFont* event = nullptr;     // event title
    ImFont* timeText = nullptr;  // "4:00 PM - 5:00 PM"
    ImFont* dateSmall = nullptr; // "12/25"
};

class WidgetUI {
public:
    enum class WindowAction { None, Close, Minimize, ToggleMaximize };

    struct GlassParams {
        float cardX = 0.0f;
        float cardY = 0.0f;
        float cardW = 0.0f;
        float cardH = 0.0f;
        float innerX = 0.0f;
        float innerY = 0.0f;
        float innerW = 0.0f;
        float innerH = 0.0f;
        float outerR = 0.0f;
        float innerR = 0.0f;
        float seamX = 0.0f;
        float pxScale = 1.0f;
        float mouseX = 0.0f;
        float mouseY = 0.0f;
        float hoverStrength = 0.0f;
        float alpha = 1.0f;
    };

    void Init(float screenW, float screenH, bool animate);
    void Update(float dt);
    GlassParams GetGlassParams(float screenW) const;
    ThemePalette GetCurrentPalette() const { return m_theme.GetPalette(std::clamp(m_entranceAlpha.value, 0.0f, 1.0f)); }
    void Render(uintptr_t glassTex, float screenW, float screenH, const WidgetFonts& fonts);
    bool IsDragging() const { return m_isDragging; }
    void OnRestore();
    WindowAction ConsumeWindowAction() {
        WindowAction a = m_pendingAction;
        m_pendingAction = WindowAction::None;
        return a;
    }

private:
    struct ReminderItem {
        bool checked = false;
        ios_anim::SpringFloat checkAnim;
        ios_anim::SpringFloat pressAnim;
        ios_anim::SpringFloat hoverAnim;
    };

    ios_anim::SpringVec2 m_pos;
    ios_anim::SpringFloat m_entranceScale;
    ios_anim::SpringFloat m_entranceAlpha;
    ios_anim::SpringFloat m_dragScale;
    bool m_isDragging = false;
    ImVec2 m_dragOffset = {0.0f, 0.0f};

    int m_year = 2020;
    int m_month = 10; // 1..12
    int m_prevYear = 2020;
    int m_prevMonth = 10;
    int m_prevSelectedRow = 4;
    int m_prevSelectedCol = 3;
    int m_slideDir = 0; // -1 = prev, +1 = next
    ios_anim::SpringFloat m_monthAnim;

    int m_selectedRow = 4;
    int m_selectedCol = 3;
    ios_anim::SpringVec2 m_selCirclePos;
    ios_anim::SpringFloat m_selPulse;
    bool m_animate = true;
    bool m_closing = false;
    bool m_minimizing = false;
    float m_baseK = 1.0f;
    WindowAction m_pendingAction = WindowAction::None;
    ios_anim::SpringFloat m_trafficHover;
    std::array<ios_anim::SpringFloat, 3> m_trafficScale;

    ios_anim::SpringVec2 m_glassMouse;
    ios_anim::SpringFloat m_glassHover;
    int m_pressedReminder = -1;

    ThemeManager m_theme;
    bool m_settingsOpen = false;
    ios_anim::SpringFloat m_settingsAnim;
    ios_anim::SpringFloat m_segPillAnim;
    ios_anim::SpringFloat m_24hAnim;
    ios_anim::SpringFloat m_gearHover;
    ios_anim::SpringFloat m_customPickerAnim;
    float m_customH = 0.033f;
    float m_customS = 0.90f;
    float m_customV = 0.98f;
    bool m_draggingSV = false;
    bool m_draggingHue = false;
    char m_hexInput[16] = "#FA481A";
    int m_rgbInput[3] = {250, 72, 26};
    char m_rgbStr[3][8] = {"250", "72", "26"};
    std::array<ios_anim::SpringFloat, 4> m_inputHover;
    std::array<ios_anim::SpringFloat, 4> m_inputFocus;
    std::array<ios_anim::SpringFloat, 4> m_inputTypeGlow;
    std::array<ios_anim::SpringFloat, 4> m_inputPadX;
    std::array<ios_anim::SpringFloat, 4> m_selX0;
    std::array<ios_anim::SpringFloat, 4> m_selX1;
    std::array<ios_anim::SpringFloat, 4> m_selAlpha;

    std::array<ReminderItem, 4> m_reminders;

    void SyncCustomBuffersFromTheme();
    void DrawSettingsPanel(ImDrawList* dl, float screenW, const WidgetFonts& fonts,
                           const ThemePalette& pal, float sAlpha, float slideX,
                           float k, float scale, float cardX, float cardY,
                           float localX, float localY, bool insideCard);

    static void DrawGearIcon(ImDrawList* dl, ImVec2 center, float radius, ImU32 col,
                             ImU32 bgCol, float animT, float thickness);

    void SwitchMonth(int delta, int targetDay = -1);

    static void DrawCalendarIcon(ImDrawList* dl, ImVec2 pos, float size, ImU32 col, float thickness);
    static void DrawTodoIcon(ImDrawList* dl, ImVec2 pos, float size, ImU32 col, float thickness);
    static void DrawClockIcon(ImDrawList* dl, ImVec2 pos, float size, ImU32 col, float thickness);
    static void DrawDashedCircle(ImDrawList* dl, ImVec2 center, float radius, ImU32 col, float thickness);
    static void DrawCheckCircle(ImDrawList* dl, ImVec2 center, float radius, ImU32 col, float thickness);
    static void DrawReminderCheckbox(ImDrawList* dl, ImVec2 center, float radius, float checkT,
                                     float hoverT, float pressScale, const ThemePalette& pal,
                                     float alpha, float thickness);
};
