#include "theme_manager.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {
inline float Lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

inline ColorRGB LerpRGB(const ColorRGB& a, const ColorRGB& b, float t) {
    return {Lerp(a.r, b.r, t), Lerp(a.g, b.g, t), Lerp(a.b, b.b, t)};
}

inline ImU32 RgbaU32(float r, float g, float b, float a, float mulAlpha) {
    const int ir = std::clamp((int)std::lround(r * 255.0f), 0, 255);
    const int ig = std::clamp((int)std::lround(g * 255.0f), 0, 255);
    const int ib = std::clamp((int)std::lround(b * 255.0f), 0, 255);
    const int ia = std::clamp((int)std::lround(a * mulAlpha * 255.0f), 0, 255);
    return IM_COL32(ir, ig, ib, ia);
}

inline ImU32 LerpU32(int r0, int g0, int b0, int a0,
                     int r1, int g1, int b1, int a1,
                     float t, float mulAlpha) {
    const float r = Lerp((float)r0, (float)r1, t) / 255.0f;
    const float g = Lerp((float)g0, (float)g1, t) / 255.0f;
    const float b = Lerp((float)b0, (float)b1, t) / 255.0f;
    const float a = Lerp((float)a0, (float)a1, t) / 255.0f;
    return RgbaU32(r, g, b, a, mulAlpha);
}
} // namespace

bool ThemeManager::QueryWindowsLightTheme() {
#ifdef _WIN32
    DWORD val = 0;
    DWORD sz = sizeof(val);
    if (RegGetValueW(HKEY_CURRENT_USER,
                     L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme",
                     RRF_RT_REG_DWORD,
                     nullptr,
                     &val,
                     &sz) == ERROR_SUCCESS) {
        return val != 0;
    }
#endif
    return false;
}

ColorRGB ThemeManager::GetPresetRGB(AccentPreset preset, bool lightTheme) {
    switch (preset) {
    case AccentPreset::Blue:
        return lightTheme ? ColorRGB{0.00f, 0.48f, 1.00f} : ColorRGB{0.04f, 0.52f, 1.00f};
    case AccentPreset::Red:
        return lightTheme ? ColorRGB{1.00f, 0.23f, 0.19f} : ColorRGB{1.00f, 0.27f, 0.23f};
    case AccentPreset::Orange:
        return ColorRGB{0.98f, 0.28f, 0.10f};
    case AccentPreset::Yellow:
        return lightTheme ? ColorRGB{1.00f, 0.80f, 0.00f} : ColorRGB{1.00f, 0.84f, 0.04f};
    case AccentPreset::Green:
        return lightTheme ? ColorRGB{0.20f, 0.78f, 0.35f} : ColorRGB{0.19f, 0.82f, 0.35f};
    case AccentPreset::Cyan:
        return lightTheme ? ColorRGB{0.20f, 0.68f, 0.90f} : ColorRGB{0.39f, 0.82f, 1.00f};
    case AccentPreset::Purple:
        return lightTheme ? ColorRGB{0.69f, 0.32f, 0.87f} : ColorRGB{0.75f, 0.35f, 0.95f};
    case AccentPreset::Pink:
        return lightTheme ? ColorRGB{1.00f, 0.18f, 0.33f} : ColorRGB{1.00f, 0.22f, 0.37f};
    case AccentPreset::Graphite:
        return lightTheme ? ColorRGB{0.48f, 0.48f, 0.52f} : ColorRGB{0.56f, 0.56f, 0.60f};
    case AccentPreset::Custom:
    default:
        return {0.98f, 0.28f, 0.10f};
    }
}

const char* ThemeManager::GetPresetName(AccentPreset preset) {
    switch (preset) {
    case AccentPreset::Blue:     return "Blue";
    case AccentPreset::Red:      return "Red";
    case AccentPreset::Orange:   return "Orange";
    case AccentPreset::Yellow:   return "Yellow";
    case AccentPreset::Green:    return "Green";
    case AccentPreset::Cyan:     return "Cyan";
    case AccentPreset::Purple:   return "Purple";
    case AccentPreset::Pink:     return "Pink";
    case AccentPreset::Graphite: return "Graphite";
    case AccentPreset::Custom:   return "Custom";
    default:                     return "Orange";
    }
}

std::string ThemeManager::GetSettingsPath() const {
#ifdef _WIN32
    wchar_t appData[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH) > 0) {
        char utf8[MAX_PATH * 3] = {};
        if (WideCharToMultiByte(CP_UTF8, 0, appData, -1, utf8, sizeof(utf8), nullptr, nullptr) > 0) {
            fs::path dir = fs::path(utf8) / "iOSCalendarWidget";
            std::error_code ec;
            fs::create_directories(dir, ec);
            return (dir / "settings.cfg").string();
        }
    }
#endif
    return "settings.cfg";
}

void ThemeManager::Init() {
    m_lightAnim.response = 0.42f;
    m_lightAnim.dampingFraction = 0.88f;

    m_accentR.response = 0.36f;
    m_accentG.response = 0.36f;
    m_accentB.response = 0.36f;
    m_accentR.dampingFraction = 0.86f;
    m_accentG.dampingFraction = 0.86f;
    m_accentB.dampingFraction = 0.86f;

    m_systemLight = QueryWindowsLightTheme();
    Load();
    SyncTargets(true);
}

void ThemeManager::Update(float dt) {
    m_lastSysPoll += dt;
    if (m_appearanceMode == AppearanceMode::System && m_lastSysPoll >= 0.5) {
        m_lastSysPoll = 0.0;
        const bool sys = QueryWindowsLightTheme();
        if (sys != m_systemLight) {
            m_systemLight = sys;
            SyncTargets(false);
        }
    }

    m_lightAnim.Update(dt);
    m_accentR.Update(dt);
    m_accentG.Update(dt);
    m_accentB.Update(dt);
}

void ThemeManager::SyncTargets(bool snap) {
    if (m_appearanceMode == AppearanceMode::Light) m_effectiveLight = true;
    else if (m_appearanceMode == AppearanceMode::Dark) m_effectiveLight = false;
    else m_effectiveLight = m_systemLight;

    const float targetL = m_effectiveLight ? 1.0f : 0.0f;
    const ColorRGB ac = (m_accentPreset == AccentPreset::Custom)
        ? m_customRGB
        : GetPresetRGB(m_accentPreset, m_effectiveLight);

    if (snap) {
        m_lightAnim.Reset(targetL);
        m_accentR.Reset(ac.r);
        m_accentG.Reset(ac.g);
        m_accentB.Reset(ac.b);
    } else {
        m_lightAnim.target = targetL;
        m_accentR.target = ac.r;
        m_accentG.target = ac.g;
        m_accentB.target = ac.b;
    }
}

void ThemeManager::SetAppearanceMode(AppearanceMode mode) {
    if (m_appearanceMode == mode) return;
    m_appearanceMode = mode;
    if (mode == AppearanceMode::System) {
        m_systemLight = QueryWindowsLightTheme();
    }
    SyncTargets(false);
    Save();
}

void ThemeManager::SetAccentPreset(AccentPreset preset) {
    if (m_accentPreset == preset) return;
    m_accentPreset = preset;
    SyncTargets(false);
    Save();
}

void ThemeManager::SetCustomColor(float r, float g, float b) {
    m_customRGB.r = std::clamp(r, 0.0f, 1.0f);
    m_customRGB.g = std::clamp(g, 0.0f, 1.0f);
    m_customRGB.b = std::clamp(b, 0.0f, 1.0f);
    m_accentPreset = AccentPreset::Custom;
    SyncTargets(false);
    Save();
}

void ThemeManager::SetUse24HourTime(bool enabled) {
    if (m_use24HourTime == enabled) return;
    m_use24HourTime = enabled;
    Save();
}

void ThemeManager::Save() const {
    const std::string path = GetSettingsPath();
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) return;
    std::fprintf(f, "appearance=%d\n", (int)m_appearanceMode);
    std::fprintf(f, "accent=%d\n", (int)m_accentPreset);
    std::fprintf(f, "custom_r=%.4f\n", m_customRGB.r);
    std::fprintf(f, "custom_g=%.4f\n", m_customRGB.g);
    std::fprintf(f, "custom_b=%.4f\n", m_customRGB.b);
    std::fprintf(f, "use_24h=%d\n", m_use24HourTime ? 1 : 0);
    std::fclose(f);
}

void ThemeManager::Load() {
    const std::string path = GetSettingsPath();
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return;
    char line[128];
    while (std::fgets(line, sizeof(line), f)) {
        int iv = 0;
        float fv = 0.0f;
        if (std::sscanf(line, "appearance=%d", &iv) == 1) {
            if (iv >= 0 && iv <= 2) m_appearanceMode = static_cast<AppearanceMode>(iv);
        } else if (std::sscanf(line, "accent=%d", &iv) == 1) {
            if (iv >= 0 && iv < (int)AccentPreset::Count) m_accentPreset = static_cast<AccentPreset>(iv);
        } else if (std::sscanf(line, "custom_r=%f", &fv) == 1) {
            m_customRGB.r = std::clamp(fv, 0.0f, 1.0f);
        } else if (std::sscanf(line, "custom_g=%f", &fv) == 1) {
            m_customRGB.g = std::clamp(fv, 0.0f, 1.0f);
        } else if (std::sscanf(line, "custom_b=%f", &fv) == 1) {
            m_customRGB.b = std::clamp(fv, 0.0f, 1.0f);
        } else if (std::sscanf(line, "use_24h=%d", &iv) == 1) {
            m_use24HourTime = (iv != 0);
        }
    }
    std::fclose(f);
}

ThemePalette ThemeManager::GetPalette(float alpha) const {
    const float t = std::clamp(m_lightAnim.value, 0.0f, 1.0f);
    ThemePalette p{};
    p.lightFactor = t;

    const float ar = std::clamp(m_accentR.value, 0.0f, 1.0f);
    const float ag = std::clamp(m_accentG.value, 0.0f, 1.0f);
    const float ab = std::clamp(m_accentB.value, 0.0f, 1.0f);
    p.accentRGB = {ar, ag, ab};
    p.accent = RgbaU32(ar, ag, ab, 1.0f, alpha);
    p.accentHalo = RgbaU32(ar, ag, ab, Lerp(0.18f, 0.22f, t), alpha);

    // Relative luminance of accent color
    const float lum = 0.2126f * ar + 0.7152f * ag + 0.0722f * ab;
    p.textOnAccent = (lum > 0.68f)
        ? RgbaU32(0.10f, 0.10f, 0.12f, 1.0f, alpha)
        : RgbaU32(1.0f, 1.0f, 1.0f, 1.0f, alpha);

    // Ensure accentText (Back, Gear, active tab text, accent date, active rings) is always legible
    // even if the user picks pure black in Dark mode or pure white in Light mode.
    float tr = ar, tg = ag, tb = ab;
    constexpr float kDarkThresh = 80.0f / 255.0f;
    if (t < 0.5f && ar <= kDarkThresh && ag <= kDarkThresh && ab <= kDarkThresh) {
        const float w = 1.0f - t * 2.0f;
        tr = Lerp(tr, 0.92f, w);
        tg = Lerp(tg, 0.92f, w);
        tb = Lerp(tb, 0.94f, w);
    } else if (t >= 0.5f && lum > 0.70f) {
        const float dim = std::clamp((lum - 0.70f) / 0.30f, 0.0f, 1.0f) * ((t - 0.5f) * 2.0f) * 0.78f;
        tr = Lerp(tr, 0.12f, dim);
        tg = Lerp(tg, 0.12f, dim);
        tb = Lerp(tb, 0.16f, dim);
    }
    p.accentText = RgbaU32(tr, tg, tb, 1.0f, alpha);

    // Ensure filled black/white accent circles keep a subtle visible edge against matching theme bg
    p.accentRim = (t < 0.5f && lum < 0.12f)
        ? RgbaU32(1.0f, 1.0f, 1.0f, 0.34f, alpha)
        : ((t >= 0.5f && lum > 0.85f)
            ? RgbaU32(0.0f, 0.0f, 0.0f, 0.24f, alpha)
            : RgbaU32(1.0f, 1.0f, 1.0f, Lerp(0.20f, 0.35f, t), alpha));

    // Text & icons (Dark -> Light)
    p.textPrimary   = LerpU32(255, 255, 255, 255,   24,  24,  28, 255, t, alpha);
    p.textSecondary = LerpU32(255, 255, 255, 218,   60,  60,  67, 224, t, alpha);
    p.textTertiary  = LerpU32(255, 255, 255, 148,   98,  98, 108, 196, t, alpha);
    p.textDay       = LerpU32(232, 232, 236, 255,   28,  28,  32, 255, t, alpha);
    p.textMutedDay  = LerpU32(114, 114, 122, 255,  152, 152, 162, 255, t, alpha);
    p.iconPrimary   = LerpU32(255, 255, 255, 205,   44,  44,  50, 220, t, alpha);
    p.iconMuted     = LerpU32(138, 138, 146, 255,  122, 122, 132, 255, t, alpha);

    // Controls & borders
    p.divider              = LerpU32(255, 255, 255,  24,    0,   0,   0,  22, t, alpha);
    p.surfaceControl       = LerpU32(255, 255, 255,  16,    0,   0,   0,  14, t, alpha);
    p.surfaceControlBorder = LerpU32(255, 255, 255,  28,    0,   0,   0,  24, t, alpha);
    p.segmentedPill        = LerpU32(255, 255, 255,  38,  255, 255, 255, 235, t, alpha);
    p.hoverRow             = LerpU32(255, 255, 255,  18,    0,   0,   0,  12, t, alpha);
    p.hoverCircle          = LerpU32(255, 255, 255,  24,    0,   0,   0,  18, t, alpha);
    p.checkboxRing         = LerpU32(158, 158, 166, 175,  140, 140, 150, 190, t, alpha);
    p.checkboxRingHover    = LerpU32(210, 210, 220, 220,   88,  88,  96, 230, t, alpha);
    p.checkboxRim          = (t < 0.5f && lum < 0.12f)
        ? RgbaU32(1.0f, 1.0f, 1.0f, 0.34f, alpha)
        : ((t >= 0.5f && lum > 0.85f)
            ? RgbaU32(0.0f, 0.0f, 0.0f, 0.22f, alpha)
            : LerpU32(255, 255, 255,  42,  255, 255, 255,  90, t, alpha));
    p.switchOffTrack       = LerpU32(120, 120, 128,  92,  120, 120, 128,  52, t, alpha);
    p.switchKnob           = RgbaU32(1.0f, 1.0f, 1.0f, 1.0f, alpha);

    // Liquid Glass uniforms (Dark -> Light)
    p.glassLeftOuterBase    = LerpRGB({0.055f, 0.060f, 0.072f}, {0.72f, 0.75f, 0.80f}, t);
    p.glassLeftInnerBase    = LerpRGB({0.075f, 0.080f, 0.095f}, {0.80f, 0.83f, 0.88f}, t);
    p.glassLeftOuterBlurMix = Lerp(0.88f, 0.44f, t);
    p.glassLeftInnerBlurMix = Lerp(0.94f, 0.50f, t);
    p.glassRightBg          = LerpRGB({0.052f, 0.054f, 0.062f}, {0.945f, 0.950f, 0.965f}, t);
    p.glassThicknessDarken  = Lerp(0.30f, 0.14f, t);
    p.glassBevelTint        = LerpRGB({0.10f, 0.11f, 0.13f}, {0.22f, 0.24f, 0.28f}, t);
    p.glassSheenColor       = LerpRGB({0.88f, 0.92f, 1.00f}, {1.00f, 1.00f, 1.00f}, t);
    p.glassSheenStrength    = Lerp(0.065f, 0.110f, t);
    p.glassRimColor         = LerpRGB({0.96f, 0.98f, 1.00f}, {1.00f, 1.00f, 1.00f}, t);
    p.glassRimOuterStrength = Lerp(1.00f, 1.35f, t);
    p.glassRimInnerStrength = Lerp(1.00f, 1.25f, t);
    p.glassInnerShadowStrength = Lerp(0.22f, 0.08f, t);
    p.glassDropShadowScale  = Lerp(1.00f, 0.65f, t);

    return p;
}
