#pragma once

#include "ios_animations.hpp"
#include "imgui.h"
#include <array>
#include <string>

enum class AppearanceMode {
    Light = 0,
    Dark = 1,
    System = 2
};

enum class AccentPreset {
    Blue = 0,
    Red,
    Orange,
    Yellow,
    Green,
    Cyan,
    Purple,
    Pink,
    Graphite,
    Custom,
    Count
};

struct ColorRGB {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
};

struct ThemePalette {
    float lightFactor = 0.0f; // 0 = Dark, 1 = Light

    // Text & icons
    ImU32 textPrimary = 0;
    ImU32 textSecondary = 0;
    ImU32 textTertiary = 0;
    ImU32 textDay = 0;
    ImU32 textMutedDay = 0;
    ImU32 textOnAccent = 0;
    ImU32 iconPrimary = 0;
    ImU32 iconMuted = 0;

    // Surface & UI elements
    ImU32 divider = 0;
    ImU32 surfaceControl = 0;
    ImU32 surfaceControlBorder = 0;
    ImU32 segmentedPill = 0;
    ImU32 hoverRow = 0;
    ImU32 hoverCircle = 0;
    ImU32 checkboxRing = 0;
    ImU32 checkboxRingHover = 0;
    ImU32 checkboxRim = 0;
    ImU32 switchOffTrack = 0;
    ImU32 switchKnob = 0;

    // Accent
    ImU32 accent = 0;
    ImU32 accentText = 0; // contrast-safe accent for text/icons/rings against panel bg
    ImU32 accentHalo = 0;
    ImU32 accentRim = 0;
    ColorRGB accentRGB{};

    // Liquid Glass shader uniforms
    ColorRGB glassLeftOuterBase{};
    ColorRGB glassLeftInnerBase{};
    float glassLeftOuterBlurMix = 0.88f;
    float glassLeftInnerBlurMix = 0.94f;
    ColorRGB glassRightBg{};
    float glassThicknessDarken = 0.30f;
    ColorRGB glassBevelTint{};
    ColorRGB glassSheenColor{};
    float glassSheenStrength = 0.065f;
    ColorRGB glassRimColor{};
    float glassRimOuterStrength = 1.0f;
    float glassRimInnerStrength = 1.0f;
    float glassInnerShadowStrength = 0.22f;
    float glassDropShadowScale = 1.0f;
};

class ThemeManager {
public:
    void Init();
    void Update(float dt);

    void SetAppearanceMode(AppearanceMode mode);
    AppearanceMode GetAppearanceMode() const { return m_appearanceMode; }
    bool IsEffectiveLight() const { return m_effectiveLight; }

    void SetAccentPreset(AccentPreset preset);
    AccentPreset GetAccentPreset() const { return m_accentPreset; }

    void SetCustomColor(float r, float g, float b);
    ColorRGB GetCustomColor() const { return m_customRGB; }

    void SetUse24HourTime(bool enabled);
    bool GetUse24HourTime() const { return m_use24HourTime; }

    static ColorRGB GetPresetRGB(AccentPreset preset, bool lightTheme);
    static const char* GetPresetName(AccentPreset preset);

    ThemePalette GetPalette(float alpha = 1.0f) const;

    void Save() const;
    void Load();

    static bool QueryWindowsLightTheme();

private:
    std::string GetSettingsPath() const;
    void SyncTargets(bool snap);

    AppearanceMode m_appearanceMode = AppearanceMode::Dark;
    AccentPreset m_accentPreset = AccentPreset::Orange;
    ColorRGB m_customRGB = {0.98f, 0.28f, 0.10f};
    bool m_use24HourTime = false;

    bool m_systemLight = false;
    bool m_effectiveLight = false;
    double m_lastSysPoll = -10.0;

    ios_anim::SpringFloat m_lightAnim;
    ios_anim::SpringFloat m_accentR;
    ios_anim::SpringFloat m_accentG;
    ios_anim::SpringFloat m_accentB;
};
