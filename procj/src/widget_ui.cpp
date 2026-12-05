#include "widget_ui.hpp"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace {
constexpr float kPi = 3.14159265358979323846f;

// ---------------------------------------------------------------------------
// Geometry is authored in "reference pixels", measured directly from the
// reference screenshot (1200 x 1493 frame, card at 273,418 / 656 x 652).
// Everything is scaled uniformly to the window size at draw time.
// ---------------------------------------------------------------------------
constexpr float CARD_W = 656.0f;
constexpr float CARD_H = 606.0f;
constexpr float CARD_R = 55.0f;
constexpr float WIN_PAD = 18.0f;
constexpr float CANVAS_W = CARD_W + WIN_PAD * 2.0f;
constexpr float CANVAS_H = CARD_H + WIN_PAD * 2.0f;

constexpr float SEAM = 341.0f;        // transition center between light and tinted glass
constexpr float INNER_R = 30.0f;      // inner frosted card corner radius

// Left panel
constexpr float LEFT_X = 49.0f;
constexpr float TITLE_CAP = 78.0f;
constexpr float WEEKDAY_CAP = 114.0f;
constexpr float META1_CAP = 162.0f;
constexpr float META2_CAP = 196.0f;
constexpr float SECTION_CAP = 262.0f;
constexpr float ITEM_TITLE_CAP = 304.0f;
constexpr float ITEM_SUB_CAP = 330.0f;
constexpr float ITEM_PITCH = 66.0f;
constexpr float ITEM_CIRCLE_X = 64.0f;
constexpr float ITEM_CIRCLE_Y = 311.0f;
constexpr float ITEM_CIRCLE_R = 11.0f;
constexpr float ITEM_TEXT_X = 88.0f;
constexpr float META_ICON_X = 52.0f;
constexpr float META_TEXT_X = 87.0f;
constexpr float META_ICON_SIZE = 18.0f;

// macOS window control buttons (top-left of inner card) & settings gear (top-right)
constexpr float TRAFFIC_X0 = 46.0f;
constexpr float TRAFFIC_PITCH = 19.0f;
constexpr float TRAFFIC_Y = 40.0f;
constexpr float TRAFFIC_R = 5.6f;
constexpr float GEAR_X = 304.0f;
constexpr float GEAR_Y = 40.0f;

// Right panel
constexpr float CAL_HEAD_CAP = 49.0f;
constexpr float COL0 = 383.5f;
constexpr float COL_PITCH = 36.8f;
constexpr float DAY_CAP0 = 92.0f;
constexpr float DAY_PITCH = 45.5f;
constexpr float SEL_R = 14.5f;
constexpr float ACCENT_X = 375.0f;
constexpr float ACCENT_CAP = 340.0f;
constexpr float EV_TITLE_X = 407.0f;
constexpr float EV_ICON_X = 369.0f;
constexpr float EV1_TITLE_CAP = 396.0f;
constexpr float EV1_LINE2_CAP = 428.0f;
constexpr float EV1_TIME_CAP = 463.0f;
constexpr float DIVIDER_Y = 490.0f;
constexpr float EV2_DATE_CAP = 516.0f;
constexpr float EV2_TIME_CAP = 552.0f;
constexpr float DIV_X0 = 373.0f;
constexpr float DIV_X1 = 627.0f;

constexpr float SCENE_W = 1200.0f;
constexpr float SCENE_H = 1493.0f;
constexpr float SCENE_CARD_Y = 418.0f;

// Inter: capHeight / em
constexpr float kCapRatio = 0.604f;

struct CalDay {
    int day;
    bool currentMonth;
    int monthOffset; // -1 = prev month, 0 = current, +1 = next month
};

struct CalGrid {
    CalDay cells[6][7];
    int rows = 5;
};

constexpr const char* kMonthAbbr[12] = {
    "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
    "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
};

bool IsLeapYear(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

int DaysInMonth(int y, int m) {
    static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2 && IsLeapYear(y)) return 29;
    return kDays[m - 1];
}

// Returns 0 = Monday .. 6 = Sunday
int WeekdayMonday0(int y, int m, int d) {
    static constexpr int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) y -= 1;
    const int sun0 = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
    return (sun0 + 6) % 7;
}

void StepMonth(int& y, int& m, int delta) {
    m += delta;
    while (m < 1) { m += 12; --y; }
    while (m > 12) { m -= 12; ++y; }
}

CalGrid BuildCalendarGrid(int year, int month) {
    CalGrid grid{};
    const int firstWd = WeekdayMonday0(year, month, 1);
    const int curDays = DaysInMonth(year, month);
    int prevY = year, prevM = month;
    StepMonth(prevY, prevM, -1);
    const int prevDays = DaysInMonth(prevY, prevM);

    const int totalCells = firstWd + curDays;
    grid.rows = (totalCells > 35) ? 6 : 5;

    for (int r = 0; r < grid.rows; ++r) {
        for (int c = 0; c < 7; ++c) {
            const int idx = r * 7 + c;
            if (idx < firstWd) {
                grid.cells[r][c] = {prevDays - (firstWd - 1 - idx), false, -1};
            } else if (idx < firstWd + curDays) {
                grid.cells[r][c] = {idx - firstWd + 1, true, 0};
            } else {
                grid.cells[r][c] = {idx - (firstWd + curDays) + 1, false, 1};
            }
        }
    }
    return grid;
}

const char* kWeekdays[7] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
const char* kCalHeaders[7] = {"M", "T", "W", "T", "F", "S", "S"};

float gFontScale = 1.0f;
float gTextShadow = 0.0f;

inline float CapOffset(ImFont* f, float size) {
    return (f->Ascent - kCapRatio * f->FontSize) * (size / f->FontSize);
}

void TextCap(ImDrawList* dl, ImFont* f, float x, float capY, ImU32 col, const char* s) {
    if (!f) return;
    const float sz = f->FontSize * gFontScale;
    const ImVec2 pos(std::floor(x + 0.5f), std::floor(capY - CapOffset(f, sz) + 0.5f));
    if (gTextShadow > 0.01f) {
        const int a = (col >> IM_COL32_A_SHIFT) & 0xFF;
        const int r = (col >> IM_COL32_R_SHIFT) & 0xFF;
        const int g = (col >> IM_COL32_G_SHIFT) & 0xFF;
        const int b = (col >> IM_COL32_B_SHIFT) & 0xFF;
        const float lum = (0.2126f * r + 0.7152f * g + 0.0722f * b) / 255.0f;
        const float sh = gTextShadow * (a / 255.0f);
        if (lum > 0.50f) {
            const int s1 = std::clamp((int)(128.0f * sh), 0, 255);
            const int s2 = std::clamp((int)(56.0f * sh), 0, 255);
            const int s3 = std::clamp((int)(40.0f * sh), 0, 255);
            dl->AddText(f, sz, ImVec2(pos.x - 0.6f, pos.y + 1.2f), IM_COL32(0, 0, 0, s2), s);
            dl->AddText(f, sz, ImVec2(pos.x + 0.6f, pos.y + 1.2f), IM_COL32(0, 0, 0, s2), s);
            dl->AddText(f, sz, ImVec2(pos.x, pos.y + 1.0f), IM_COL32(0, 0, 0, s1), s);
            dl->AddText(f, sz, ImVec2(pos.x, pos.y + 2.3f), IM_COL32(0, 0, 0, s3), s);
        } else {
            const int s1 = std::clamp((int)(64.0f * sh), 0, 255);
            dl->AddText(f, sz, ImVec2(pos.x, pos.y + 1.0f), IM_COL32(255, 255, 255, s1), s);
        }
    }
    dl->AddText(f, sz, pos, col, s);
}

void TextCapCentered(ImDrawList* dl, ImFont* f, float centerX, float capY, ImU32 col, const char* s) {
    if (!f) return;
    const float sz = f->FontSize * gFontScale;
    const ImVec2 ts = f->CalcTextSizeA(sz, FLT_MAX, 0.0f, s);
    TextCap(dl, f, centerX - ts.x * 0.5f, capY, col, s);
}

ImU32 WithAlpha(ImU32 col, float alpha) {
    const int a = (int)(((col >> IM_COL32_A_SHIFT) & 0xFF) * alpha);
    return (col & ~IM_COL32_A_MASK) | ((ImU32)std::clamp(a, 0, 255) << IM_COL32_A_SHIFT);
}
} // namespace

void WidgetUI::Init(float screenW, float screenH, bool animate) {
    m_animate = animate;

    const float k = screenW / CANVAS_W;
    m_baseK = k;
    const float cardX = WIN_PAD * k;
    const float cardY = WIN_PAD * k;

    m_pos.Configure(0.28f, 0.82f);
    m_pos.Reset(cardX, cardY);

    m_entranceScale.response = 0.56f;
    m_entranceScale.dampingFraction = 0.80f;
    m_entranceScale.Reset(animate ? 0.9f : 1.0f);
    m_entranceScale.target = 1.0f;

    m_entranceAlpha.response = 0.44f;
    m_entranceAlpha.dampingFraction = 0.95f;
    m_entranceAlpha.Reset(animate ? 0.0f : 1.0f);
    m_entranceAlpha.target = 1.0f;

    m_dragScale.response = 0.30f;
    m_dragScale.dampingFraction = 0.78f;
    m_dragScale.Reset(1.0f);

    {
        const std::time_t now = std::time(nullptr);
        if (const std::tm* lt = std::localtime(&now)) {
            m_year = lt->tm_year + 1900;
            m_month = lt->tm_mon + 1;
            const int today = lt->tm_mday;
            const CalGrid grid = BuildCalendarGrid(m_year, m_month);
            for (int r = 0; r < grid.rows; ++r) {
                for (int c = 0; c < 7; ++c) {
                    if (grid.cells[r][c].currentMonth && grid.cells[r][c].day == today) {
                        m_selectedRow = r;
                        m_selectedCol = c;
                        break;
                    }
                }
            }
            m_prevYear = m_year;
            m_prevMonth = m_month;
            m_prevSelectedRow = m_selectedRow;
            m_prevSelectedCol = m_selectedCol;
        }
    }

    m_selCirclePos.Configure(0.36f, 0.82f);
    m_selCirclePos.Reset((float)m_selectedCol, (float)m_selectedRow);

    m_selPulse.response = 0.34f;
    m_selPulse.dampingFraction = 0.72f;
    m_selPulse.Reset(1.0f);

    m_monthAnim.response = 0.42f;
    m_monthAnim.dampingFraction = 0.88f;
    m_monthAnim.Reset(1.0f);

    m_trafficHover.response = 0.24f;
    m_trafficHover.dampingFraction = 0.88f;
    m_trafficHover.Reset(0.0f);
    for (auto& s : m_trafficScale) {
        s.response = 0.22f;
        s.dampingFraction = 0.78f;
        s.Reset(1.0f);
    }

    m_glassMouse.Configure(0.18f, 0.90f);
    m_glassMouse.Reset(screenW * 0.35f, screenW * 0.35f);
    m_glassHover.response = 0.36f;
    m_glassHover.dampingFraction = 0.88f;
    m_glassHover.Reset(0.0f);

    m_theme.Init();
    SyncCustomBuffersFromTheme();

    m_settingsAnim.response = 0.36f;
    m_settingsAnim.dampingFraction = 0.86f;
    m_settingsAnim.Reset(0.0f);

    m_segPillAnim.response = 0.30f;
    m_segPillAnim.dampingFraction = 0.80f;
    m_segPillAnim.Reset((float)(int)m_theme.GetAppearanceMode());

    m_24hAnim.response = 0.28f;
    m_24hAnim.dampingFraction = 0.82f;
    m_24hAnim.Reset(m_theme.GetUse24HourTime() ? 1.0f : 0.0f);

    m_gearHover.response = 0.26f;
    m_gearHover.dampingFraction = 0.85f;
    m_gearHover.Reset(0.0f);

    m_customPickerAnim.response = 0.34f;
    m_customPickerAnim.dampingFraction = 0.86f;
    m_customPickerAnim.Reset(m_theme.GetAccentPreset() == AccentPreset::Custom ? 1.0f : 0.0f);

    for (int i = 0; i < 4; ++i) {
        m_reminders[i].checked = (i == 0);
        m_reminders[i].checkAnim.response = 0.34f;
        m_reminders[i].checkAnim.dampingFraction = 0.72f;
        m_reminders[i].checkAnim.Reset(m_reminders[i].checked ? 1.0f : 0.0f);

        m_reminders[i].pressAnim.response = 0.22f;
        m_reminders[i].pressAnim.dampingFraction = 0.68f;
        m_reminders[i].pressAnim.Reset(1.0f);

        m_reminders[i].hoverAnim.response = 0.28f;
        m_reminders[i].hoverAnim.dampingFraction = 0.88f;
        m_reminders[i].hoverAnim.Reset(0.0f);

        m_inputHover[i].response = 0.26f;
        m_inputHover[i].dampingFraction = 0.86f;
        m_inputHover[i].Reset(0.0f);

        m_inputFocus[i].response = 0.24f;
        m_inputFocus[i].dampingFraction = 0.80f;
        m_inputFocus[i].Reset(0.0f);

        m_inputTypeGlow[i].response = 0.28f;
        m_inputTypeGlow[i].dampingFraction = 0.84f;
        m_inputTypeGlow[i].Reset(0.0f);

        m_inputPadX[i].response = 0.18f;
        m_inputPadX[i].dampingFraction = 0.86f;
        m_inputPadX[i].Reset(-1.0f);

        m_selX0[i].response = 0.15f;
        m_selX0[i].dampingFraction = 0.86f;
        m_selX0[i].Reset(0.0f);

        m_selX1[i].response = 0.15f;
        m_selX1[i].dampingFraction = 0.86f;
        m_selX1[i].Reset(0.0f);

        m_selAlpha[i].response = 0.20f;
        m_selAlpha[i].dampingFraction = 0.88f;
        m_selAlpha[i].Reset(0.0f);
    }
    (void)screenH;
}

void WidgetUI::Update(float dt) {
    m_pos.Update(dt);
    m_entranceScale.Update(dt);
    m_entranceAlpha.Update(dt);
    m_dragScale.Update(dt);
    m_selCirclePos.Update(dt);
    m_selPulse.Update(dt);
    m_monthAnim.Update(dt);
    m_trafficHover.Update(dt);
    m_glassMouse.Update(dt);
    m_glassHover.Update(dt);
    m_theme.Update(dt);
    m_settingsAnim.Update(dt);
    m_segPillAnim.Update(dt);
    m_24hAnim.Update(dt);
    m_gearHover.Update(dt);
    m_customPickerAnim.Update(dt);
    for (auto& s : m_trafficScale) s.Update(dt);
    for (int i = 0; i < 4; ++i) {
        m_inputHover[i].Update(dt);
        m_inputFocus[i].Update(dt);
        m_inputTypeGlow[i].Update(dt);
        m_inputPadX[i].Update(dt);
        m_selX0[i].Update(dt);
        m_selX1[i].Update(dt);
        m_selAlpha[i].Update(dt);
    }
    for (auto& r : m_reminders) {
        r.checkAnim.Update(dt);
        r.pressAnim.Update(dt);
        r.hoverAnim.Update(dt);
    }
    if (m_closing && m_entranceAlpha.value <= 0.03f) {
        m_closing = false;
        m_pendingAction = WindowAction::Close;
    } else if (m_minimizing && m_entranceAlpha.value <= 0.03f) {
        m_minimizing = false;
        m_pendingAction = WindowAction::Minimize;
    }
}

void WidgetUI::OnRestore() {
    m_closing = false;
    m_minimizing = false;
    m_entranceScale.response = 0.42f;
    m_entranceScale.dampingFraction = 0.82f;
    m_entranceScale.Reset(0.88f);
    m_entranceScale.target = 1.0f;

    m_entranceAlpha.response = 0.30f;
    m_entranceAlpha.dampingFraction = 0.92f;
    m_entranceAlpha.Reset(0.0f);
    m_entranceAlpha.target = 1.0f;
}

void WidgetUI::SwitchMonth(int delta, int targetDay) {
    if (delta == 0) return;

    const CalGrid oldGrid = BuildCalendarGrid(m_year, m_month);
    const int oldDay = oldGrid.cells[m_selectedRow][m_selectedCol].day;

    m_prevYear = m_year;
    m_prevMonth = m_month;
    m_prevSelectedRow = m_selectedRow;
    m_prevSelectedCol = m_selectedCol;
    m_slideDir = (delta > 0) ? 1 : -1;

    StepMonth(m_year, m_month, delta);
    const CalGrid newGrid = BuildCalendarGrid(m_year, m_month);
    const int desiredDay = (targetDay > 0) ? targetDay : std::min(oldDay, DaysInMonth(m_year, m_month));

    for (int r = 0; r < newGrid.rows; ++r) {
        for (int c = 0; c < 7; ++c) {
            if (newGrid.cells[r][c].currentMonth && newGrid.cells[r][c].day == desiredDay) {
                m_selectedRow = r;
                m_selectedCol = c;
                break;
            }
        }
    }

    m_selCirclePos.Reset((float)m_selectedCol, (float)m_selectedRow);
    m_selPulse.Reset(1.18f);
    m_selPulse.target = 1.0f;

    m_monthAnim.Reset(0.0f);
    m_monthAnim.target = 1.0f;
}

// ---------------------------------------------------------------------------
// Vector icons (drawn to match the SF Symbols used in the reference)
// ---------------------------------------------------------------------------
void WidgetUI::DrawCalendarIcon(ImDrawList* dl, ImVec2 pos, float size, ImU32 col, float thickness) {
    const float r = size * 0.22f;
    const ImVec2 top(pos.x, pos.y + size * 0.08f);
    const ImVec2 bottom(pos.x + size, pos.y + size);
    dl->AddRect(top, bottom, col, r, 0, thickness);
    dl->AddLine(ImVec2(top.x + size * 0.04f, top.y + (bottom.y - top.y) * 0.3f),
                ImVec2(bottom.x - size * 0.04f, top.y + (bottom.y - top.y) * 0.3f), col, thickness);
    dl->AddLine(ImVec2(top.x + size * 0.28f, pos.y), ImVec2(top.x + size * 0.28f, top.y + size * 0.12f), col, thickness);
    dl->AddLine(ImVec2(top.x + size * 0.72f, pos.y), ImVec2(top.x + size * 0.72f, top.y + size * 0.12f), col, thickness);
}

void WidgetUI::DrawTodoIcon(ImDrawList* dl, ImVec2 pos, float size, ImU32 col, float thickness) {
    const float r = size * 0.22f;
    dl->AddRect(pos, ImVec2(pos.x + size, pos.y + size), col, r, 0, thickness);
    const float lineX0 = pos.x + size * 0.28f;
    const float lineX1 = pos.x + size * 0.72f;
    for (int i = 0; i < 3; ++i) {
        const float y = pos.y + size * (0.34f + 0.19f * i);
        dl->AddLine(ImVec2(lineX0, y), ImVec2(lineX1, y), col, thickness);
    }
}

void WidgetUI::DrawClockIcon(ImDrawList* dl, ImVec2 pos, float size, ImU32 col, float thickness) {
    const ImVec2 c(pos.x + size * 0.5f, pos.y + size * 0.5f);
    const float rad = size * 0.46f;
    dl->AddCircle(c, rad, col, 28, thickness);
    dl->AddLine(c, ImVec2(c.x, c.y - rad * 0.55f), col, thickness);
    dl->AddLine(c, ImVec2(c.x + rad * 0.5f, c.y + rad * 0.2f), col, thickness);
}

void WidgetUI::DrawDashedCircle(ImDrawList* dl, ImVec2 center, float radius, ImU32 col, float thickness) {
    constexpr int kDashes = 12;
    const float step = (2.0f * kPi) / kDashes;
    for (int i = 0; i < kDashes; ++i) {
        const float a0 = i * step - kPi * 0.5f;
        const float a1 = a0 + step * 0.52f;
        dl->PathArcTo(center, radius, a0, a1, 4);
        dl->PathStroke(col, 0, thickness);
    }
}

void WidgetUI::DrawCheckCircle(ImDrawList* dl, ImVec2 center, float radius, ImU32 col, float thickness) {
    dl->AddCircle(center, radius, col, 36, thickness);
    const ImVec2 p1(center.x - radius * 0.42f, center.y + radius * 0.02f);
    const ImVec2 p2(center.x - radius * 0.10f, center.y + radius * 0.34f);
    const ImVec2 p3(center.x + radius * 0.46f, center.y - radius * 0.30f);
    dl->AddLine(p1, p2, col, thickness);
    dl->AddLine(p2, p3, col, thickness);
}

void WidgetUI::DrawGearIcon(ImDrawList* dl, ImVec2 center, float radius, ImU32 col,
                            ImU32 bgCol, float animT, float thickness) {
    // Crisp continuous SF Symbols "gearshape" outline with smooth spring rotation
    (void)bgCol;
    constexpr int kTeeth = 8;
    const float rOut = radius * 0.98f;
    const float rIn = radius * 0.69f;
    const float rHole = radius * 0.33f;
    const float baseAngle = animT * (kPi * 0.42f);
    const float sector = (2.0f * kPi) / kTeeth;

    dl->PathClear();
    for (int i = 0; i < kTeeth; ++i) {
        const float aMid = baseAngle + sector * i;
        const float a0 = aMid - sector * 0.32f;
        const float a1 = aMid - sector * 0.16f;
        const float a2 = aMid + sector * 0.16f;
        const float a3 = aMid + sector * 0.32f;
        dl->PathLineTo(ImVec2(center.x + std::cos(a0) * rIn,  center.y + std::sin(a0) * rIn));
        dl->PathLineTo(ImVec2(center.x + std::cos(a1) * rOut, center.y + std::sin(a1) * rOut));
        dl->PathLineTo(ImVec2(center.x + std::cos(a2) * rOut, center.y + std::sin(a2) * rOut));
        dl->PathLineTo(ImVec2(center.x + std::cos(a3) * rIn,  center.y + std::sin(a3) * rIn));
    }
    dl->PathStroke(col, ImDrawFlags_Closed, thickness);
    dl->AddCircle(center, rHole, col, 24, thickness);
}

void WidgetUI::SyncCustomBuffersFromTheme() {
    const ColorRGB rgb = m_theme.GetCustomColor();
    ImGui::ColorConvertRGBtoHSV(rgb.r, rgb.g, rgb.b, m_customH, m_customS, m_customV);
    m_rgbInput[0] = std::clamp((int)std::lround(rgb.r * 255.0f), 0, 255);
    m_rgbInput[1] = std::clamp((int)std::lround(rgb.g * 255.0f), 0, 255);
    m_rgbInput[2] = std::clamp((int)std::lround(rgb.b * 255.0f), 0, 255);
    for (int c = 0; c < 3; ++c) {
        std::snprintf(m_rgbStr[c], sizeof(m_rgbStr[c]), "%d", m_rgbInput[c]);
    }
    std::snprintf(m_hexInput, sizeof(m_hexInput), "#%02X%02X%02X", m_rgbInput[0], m_rgbInput[1], m_rgbInput[2]);
}

struct InputSelState {
    int selStart = 0;
    int selEnd = 0;
    int cursorPos = 0;
    bool valid = false;
};

static int InputSelCallback(ImGuiInputTextCallbackData* data) {
    if (auto* st = static_cast<InputSelState*>(data->UserData)) {
        st->selStart = data->SelectionStart;
        st->selEnd = data->SelectionEnd;
        st->cursorPos = data->CursorPos;
        st->valid = true;
    }
    return 0;
}

void WidgetUI::DrawReminderCheckbox(ImDrawList* dl, ImVec2 center, float radius, float checkT,
                                    float hoverT, float pressScale, const ThemePalette& pal,
                                    float alpha, float thickness) {
    const float t = std::clamp(checkT, 0.0f, 1.0f);
    const float h = std::clamp(hoverT, 0.0f, 1.0f);
    const float popScale = pressScale * (1.0f + 0.08f * std::sin(t * kPi));
    const float r = radius * popScale;

    // Soft hover halo behind the circular checkbox
    if (h > 0.005f) {
        dl->AddCircleFilled(center, r * (1.38f + 0.06f * h), WithAlpha(pal.hoverCircle, h), 48);
    }

    // Soft shadow behind checkbox so ring and fill read cleanly over bright glass
    dl->AddCircle(ImVec2(center.x, center.y + 1.6f), r, WithAlpha(IM_COL32(0, 0, 0, 42), alpha * (1.0f - t * 0.4f)), 48, thickness * 1.4f);
    dl->AddCircle(ImVec2(center.x, center.y + 1.0f), r, WithAlpha(IM_COL32(0, 0, 0, 90), alpha * (1.0f - t * 0.4f)), 48, thickness);
    if (t > 0.01f) {
        dl->AddCircleFilled(ImVec2(center.x, center.y + 1.6f), r * 1.06f, WithAlpha(IM_COL32(0, 0, 0, 38), alpha * t), 48);
        dl->AddCircleFilled(ImVec2(center.x, center.y + 1.0f), r * 1.01f, WithAlpha(IM_COL32(0, 0, 0, 68), alpha * t), 48);
    }

    // Unchecked state: transparent interior + thin gray outline (brightens gently on hover)
    if (t < 0.995f) {
        const ImU32 ringCol = (h > 0.5f) ? pal.checkboxRingHover : pal.checkboxRing;
        dl->AddCircle(center, r, WithAlpha(ringCol, 1.0f - t), 48, thickness);
    }

    // Active state: smooth colored fill expanding from center + subtle outer accent ring + specular rim
    if (t > 0.005f) {
        const float easeFill = 1.0f - (1.0f - t) * (1.0f - t);
        const float outerR = r * (1.0f + 0.06f * std::sin(t * kPi));
        dl->AddCircle(center, outerR, WithAlpha(pal.accent, t * 0.85f), 48, thickness * 0.9f);
        dl->AddCircleFilled(center, std::max(0.5f, r * easeFill), WithAlpha(pal.accent, t), 48);

        if (t > 0.2f) {
            const float rimA = std::clamp((t - 0.2f) / 0.8f, 0.0f, 1.0f);
            dl->AddCircle(center, r * easeFill, WithAlpha(pal.checkboxRim, rimA),
                          48, std::max(0.75f, thickness * 0.65f));
        }

        // SF Symbols style rounded-cap checkmark drawing smoothly across 2 segments
        if (t > 0.20f) {
            const float ct = std::clamp((t - 0.20f) / 0.78f, 0.0f, 1.0f);
            const float cScale = 0.76f + 0.24f * ct;
            const ImVec2 p1(center.x - r * 0.38f * cScale, center.y + r * 0.02f * cScale);
            const ImVec2 p2(center.x - r * 0.10f * cScale, center.y + r * 0.30f * cScale);
            const ImVec2 p3(center.x + r * 0.42f * cScale, center.y - r * 0.27f * cScale);

            const float seg1 = std::clamp(ct / 0.42f, 0.0f, 1.0f);
            const float seg2 = std::clamp((ct - 0.42f) / 0.58f, 0.0f, 1.0f);
            const float checkTh = std::max(1.2f, thickness * 1.15f);
            const float capR = checkTh * 0.5f;
            const ImU32 checkCol = WithAlpha(pal.textOnAccent, std::min(1.0f, ct * 1.3f));

            if (seg1 > 0.0f) {
                const ImVec2 q1(p1.x + (p2.x - p1.x) * seg1, p1.y + (p2.y - p1.y) * seg1);
                dl->AddLine(p1, q1, checkCol, checkTh);
                dl->AddCircleFilled(p1, capR, checkCol, 12);
                dl->AddCircleFilled(q1, capR, checkCol, 12);
            }
            if (seg2 > 0.0f) {
                const ImVec2 q2(p2.x + (p3.x - p2.x) * seg2, p2.y + (p3.y - p2.y) * seg2);
                dl->AddLine(p2, q2, checkCol, checkTh);
                dl->AddCircleFilled(q2, capR, checkCol, 12);
            }
        }
    }
    (void)alpha;
}

void WidgetUI::DrawSettingsPanel(ImDrawList* dl, float screenW, const WidgetFonts& fonts,
                                 const ThemePalette& pal, float sAlpha, float slideX,
                                 float k, float scale, float cardX, float cardY,
                                 float localX, float localY, bool insideCard) {
    (void)screenW;
    auto P = [&](float cx, float cy) {
        return ImVec2(cardX + (cx + slideX) * k * scale, cardY + cy * k * scale);
    };
    const float sc = k * scale;
    const float lx = localX - slideX;
    const float ly = localY;
    const bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && insideCard;

    // Header: < Back + Appearance (vertically centered at y = 40)
    const bool hoverBack = insideCard && lx >= 362.0f && lx <= 438.0f && ly >= 24.0f && ly <= 56.0f;
    {
        const ImU32 backCol = WithAlpha(pal.accentText, sAlpha * (hoverBack ? 0.78f : 1.0f));
        const ImVec2 chevC = P(372.0f, 40.0f);
        const float cs = 4.6f * sc;
        const float cth = std::max(1.2f, 1.75f * sc);
        dl->AddLine(ImVec2(chevC.x + cs * 0.45f, chevC.y - cs), ImVec2(chevC.x - cs * 0.55f, chevC.y), backCol, cth);
        dl->AddLine(ImVec2(chevC.x - cs * 0.55f, chevC.y), ImVec2(chevC.x + cs * 0.45f, chevC.y + cs), backCol, cth);
        TextCap(dl, fonts.item, P(383.0f, 0.0f).x, P(0.0f, 33.5f).y, backCol, "Back");
        if (clicked && hoverBack) {
            m_settingsOpen = false;
            m_settingsAnim.target = 0.0f;
        }
    }
    TextCapCentered(dl, fonts.section, P(524.0f, 0.0f).x, P(0.0f, 32.0f).y, WithAlpha(pal.textPrimary, sAlpha), "Appearance");

    // Section 1: APPEARANCE (Light / Dark / System segmented control)
    TextCap(dl, fonts.itemSub, P(370.0f, 0.0f).x, P(0.0f, 76.0f).y, WithAlpha(pal.textTertiary, sAlpha), "APPEARANCE");
    {
        constexpr float sx0 = 368.0f, sx1 = 630.0f, sy0 = 96.0f, sy1 = 132.0f;
        const float segW = (sx1 - sx0) / 3.0f;
        dl->AddRectFilled(P(sx0, sy0), P(sx1, sy1), WithAlpha(pal.surfaceControl, sAlpha), 10.0f * sc);
        dl->AddRect(P(sx0, sy0), P(sx1, sy1), WithAlpha(pal.surfaceControlBorder, sAlpha), 10.0f * sc, 0, std::max(0.8f, sc));

        const float pillIdx = std::clamp(m_segPillAnim.value, 0.0f, 2.0f);
        const float px0 = sx0 + 3.0f + pillIdx * segW;
        const float px1 = px0 + segW - 6.0f;
        dl->AddRectFilled(P(px0, sy0 + 3.0f), P(px1, sy1 - 3.0f), WithAlpha(pal.segmentedPill, sAlpha), 8.0f * sc);

        constexpr const char* kModes[3] = {"Light", "Dark", "System"};
        const int activeMode = (int)m_theme.GetAppearanceMode();
        for (int i = 0; i < 3; ++i) {
            const float mx0 = sx0 + segW * i;
            const float mx1 = mx0 + segW;
            const bool isSel = (activeMode == i);
            const ImU32 txtCol = isSel ? WithAlpha(pal.accentText, sAlpha) : WithAlpha(pal.textSecondary, sAlpha);
            TextCapCentered(dl, fonts.itemSub, P((mx0 + mx1) * 0.5f, 0.0f).x, P(0.0f, 108.4f).y, txtCol, kModes[i]);
            if (clicked && lx >= mx0 && lx <= mx1 && ly >= sy0 && ly <= sy1) {
                m_theme.SetAppearanceMode(static_cast<AppearanceMode>(i));
                m_segPillAnim.target = (float)i;
            }
        }
    }

    // Section 2: ACCENT COLOR (2x5 Apple swatch grid)
    TextCap(dl, fonts.itemSub, P(370.0f, 0.0f).x, P(0.0f, 150.0f).y, WithAlpha(pal.textTertiary, sAlpha), "ACCENT COLOR");
    {
        constexpr float cx0 = 368.0f, cx1 = 630.0f, cy0 = 170.0f, cy1 = 250.0f;
        dl->AddRectFilled(P(cx0, cy0), P(cx1, cy1), WithAlpha(pal.surfaceControl, sAlpha), 14.0f * sc);
        dl->AddRect(P(cx0, cy0), P(cx1, cy1), WithAlpha(pal.surfaceControlBorder, sAlpha), 14.0f * sc, 0, std::max(0.8f, sc));

        const AccentPreset activePreset = m_theme.GetAccentPreset();
        const bool effLight = m_theme.IsEffectiveLight();

        for (int i = 0; i < (int)AccentPreset::Count; ++i) {
            const int row = i / 5;
            const int col = i % 5;
            const float swX = 399.0f + col * 50.0f;
            const float swY = 193.0f + row * 34.0f;
            const ImVec2 center = P(swX, swY);
            const float r = 10.5f * sc;
            const AccentPreset preset = static_cast<AccentPreset>(i);
            const bool isSel = (activePreset == preset);

            if (preset == AccentPreset::Custom) {
                // Multi-segment rainbow wheel + custom center dot
                constexpr ImU32 kWheel[6] = {
                    IM_COL32(255, 59, 48, 255), IM_COL32(255, 204, 0, 255), IM_COL32(52, 199, 89, 255),
                    IM_COL32(50, 173, 230, 255), IM_COL32(88, 86, 214, 255), IM_COL32(255, 45, 85, 255)
                };
                for (int seg = 0; seg < 6; ++seg) {
                    const float a0 = (2.0f * kPi * seg) / 6.0f;
                    const float a1 = (2.0f * kPi * (seg + 1)) / 6.0f;
                    dl->PathArcTo(center, r * 0.86f, a0, a1, 6);
                    dl->PathStroke(WithAlpha(kWheel[seg], sAlpha), 0, std::max(2.0f, 3.2f * sc));
                }
                const ColorRGB crgb = m_theme.GetCustomColor();
                const ImU32 cFill = IM_COL32((int)(crgb.r * 255), (int)(crgb.g * 255), (int)(crgb.b * 255), (int)(sAlpha * 255));
                dl->AddCircleFilled(center, r * 0.56f, cFill, 24);
            } else {
                const ColorRGB pr = ThemeManager::GetPresetRGB(preset, effLight);
                const ImU32 sCol = IM_COL32((int)(pr.r * 255), (int)(pr.g * 255), (int)(pr.b * 255), (int)(sAlpha * 255));
                dl->AddCircleFilled(center, r, sCol, 28);
            }

            if (isSel) {
                dl->AddCircle(center, r + 3.2f * sc, WithAlpha(pal.accentText, sAlpha), 32, std::max(1.4f, 1.8f * sc));
            }

            if (clicked && std::hypot(lx - swX, ly - swY) <= 16.0f) {
                m_theme.SetAccentPreset(preset);
                m_customPickerAnim.target = (preset == AccentPreset::Custom) ? 1.0f : 0.0f;
                if (preset == AccentPreset::Custom) {
                    SyncCustomBuffersFromTheme();
                }
            }
        }
    }

    // Section 3: Custom Color Picker (expands smoothly when Custom is active)
    const float cpT = std::clamp(m_customPickerAnim.value, 0.0f, 1.0f);
    if (cpT > 0.02f) {
        const ImVec2 cpClipMin = P(358.0f, 254.0f);
        const ImVec2 cpClipMax = P(640.0f, 254.0f + 174.0f * cpT);
        dl->PushClipRect(cpClipMin, cpClipMax, true);

        constexpr float svX0 = 368.0f, svX1 = 594.0f, svY0 = 264.0f, svY1 = 368.0f;
        constexpr float huX0 = 604.0f, huX1 = 630.0f;
        const float cpAlpha = sAlpha * cpT;
        const int aByte = std::clamp((int)(cpAlpha * 255.0f), 0, 255);
        const ImU32 bgMaskCol = IM_COL32((int)(pal.glassRightBg.r * 255),
                                         (int)(pal.glassRightBg.g * 255),
                                         (int)(pal.glassRightBg.b * 255), aByte);

        float hr = 1.0f, hg = 0.0f, hb = 0.0f;
        ImGui::ColorConvertHSVtoRGB(m_customH, 1.0f, 1.0f, hr, hg, hb);
        const ImU32 hueCol = IM_COL32((int)(hr * 255), (int)(hg * 255), (int)(hb * 255), aByte);
        const ImU32 whiteA = IM_COL32(255, 255, 255, aByte);
        const ImU32 black0 = IM_COL32(0, 0, 0, 0);
        const ImU32 blackA = IM_COL32(0, 0, 0, aByte);

        dl->AddRectFilledMultiColor(P(svX0, svY0), P(svX1, svY1), whiteA, hueCol, hueCol, whiteA);
        dl->AddRectFilledMultiColor(P(svX0, svY0), P(svX1, svY1), black0, black0, blackA, blackA);
        dl->AddRect(P(svX0 - 1.5f, svY0 - 1.5f), P(svX1 + 1.5f, svY1 + 1.5f), bgMaskCol, 8.0f * sc, 0, 3.2f * sc);
        dl->AddRect(P(svX0, svY0), P(svX1, svY1), WithAlpha(pal.surfaceControlBorder, cpAlpha), 7.0f * sc, 0, std::max(0.9f, sc));

        // Hue vertical spectrum (6 bands)
        constexpr ImU32 kHueCols[7] = {
            IM_COL32(255, 0, 0, 255), IM_COL32(255, 255, 0, 255), IM_COL32(0, 255, 0, 255),
            IM_COL32(0, 255, 255, 255), IM_COL32(0, 0, 255, 255), IM_COL32(255, 0, 255, 255),
            IM_COL32(255, 0, 0, 255)
        };
        const float bandH = (svY1 - svY0) / 6.0f;
        for (int b = 0; b < 6; ++b) {
            const ImU32 cTop = WithAlpha(kHueCols[b], cpAlpha);
            const ImU32 cBot = WithAlpha(kHueCols[b + 1], cpAlpha);
            dl->AddRectFilledMultiColor(P(huX0, svY0 + bandH * b), P(huX1, svY0 + bandH * (b + 1)), cTop, cTop, cBot, cBot);
        }
        dl->AddRect(P(huX0 - 1.5f, svY0 - 1.5f), P(huX1 + 1.5f, svY1 + 1.5f), bgMaskCol, 8.0f * sc, 0, 3.2f * sc);
        dl->AddRect(P(huX0, svY0), P(huX1, svY1), WithAlpha(pal.surfaceControlBorder, cpAlpha), 7.0f * sc, 0, std::max(0.9f, sc));

        // Handle SV & Hue dragging
        if (clicked) {
            if (lx >= svX0 && lx <= svX1 && ly >= svY0 && ly <= svY1) m_draggingSV = true;
            else if (lx >= huX0 && lx <= huX1 && ly >= svY0 && ly <= svY1) m_draggingHue = true;
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            m_draggingSV = false;
            m_draggingHue = false;
        }
        if (m_draggingSV || m_draggingHue) {
            if (m_draggingSV) {
                m_customS = std::clamp((lx - svX0) / (svX1 - svX0), 0.0f, 1.0f);
                m_customV = std::clamp(1.0f - (ly - svY0) / (svY1 - svY0), 0.0f, 1.0f);
            }
            if (m_draggingHue) {
                m_customH = std::clamp((ly - svY0) / (svY1 - svY0), 0.0f, 0.999f);
            }
            float rr = 0.0f, gg = 0.0f, bb = 0.0f;
            ImGui::ColorConvertHSVtoRGB(m_customH, m_customS, m_customV, rr, gg, bb);
            m_theme.SetCustomColor(rr, gg, bb);
            SyncCustomBuffersFromTheme();
        }

        // Picker cursors
        const ImVec2 svPos = P(svX0 + m_customS * (svX1 - svX0), svY0 + (1.0f - m_customV) * (svY1 - svY0));
        dl->AddCircle(svPos, 6.0f * sc, IM_COL32(255, 255, 255, aByte), 24, std::max(1.5f, 1.8f * sc));
        dl->AddCircle(svPos, 7.2f * sc, IM_COL32(0, 0, 0, (int)(130 * cpAlpha)), 24, std::max(1.0f, sc));

        const float huY = svY0 + m_customH * (svY1 - svY0);
        dl->AddRect(P(huX0 - 1.5f, huY - 3.0f), P(huX1 + 1.5f, huY + 3.0f),
                    IM_COL32(255, 255, 255, aByte), 3.0f * sc, 0, std::max(1.4f, 1.6f * sc));

        // HEX + RGB input fields: smooth animated centering, hover, rounded selection pill, and typing pulse
        if (m_settingsOpen && cpT > 0.85f) {
            const float boxH = 30.0f * sc;
            ImGui::SetNextWindowPos(P(368.0f, 380.0f));
            ImGui::SetNextWindowSize(ImVec2(264.0f * sc, 34.0f * sc));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 9.0f * sc);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_Text, pal.textPrimary);
            ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, ImVec4(0, 0, 0, 0)); // Drawn smoothly below
            if (fonts.itemSub) ImGui::PushFont(fonts.itemSub);

            static InputSelState s_selStates[4];

            if (ImGui::Begin("##custom_color_inputs", nullptr,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                               ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                               ImGuiWindowFlags_NoBackground)) {
                const float textH = ImGui::GetFontSize();
                const float padY = std::max(2.0f * sc, (boxH - textH) * 0.5f);

                auto drawAnimatedBox = [&](int idx, float boxW, const char* txt) {
                    const ImVec2 pos = ImGui::GetCursorScreenPos();
                    const ImVec2 rMin = pos;
                    const ImVec2 rMax(pos.x + boxW, pos.y + boxH);
                    const float hT = std::clamp(m_inputHover[idx].value, 0.0f, 1.0f);
                    const float fT = std::clamp(m_inputFocus[idx].value, 0.0f, 1.0f);
                    const float gT = std::clamp(m_inputTypeGlow[idx].value, 0.0f, 1.0f);

                    const float tw = ImGui::CalcTextSize(txt).x;
                    const float targetPadX = std::max(4.0f * sc, (boxW - tw) * 0.5f);
                    if (m_inputPadX[idx].value < 0.0f) {
                        m_inputPadX[idx].Reset(targetPadX);
                    } else {
                        m_inputPadX[idx].target = targetPadX;
                    }

                    // Background + smooth selection pill strictly BEHIND the text
                    ImDrawList* wdl = ImGui::GetWindowDrawList();
                    wdl->AddRectFilled(rMin, rMax, WithAlpha(pal.surfaceControl, cpAlpha), 9.0f * sc);
                    if (hT > 0.01f || fT > 0.01f) {
                        wdl->AddRectFilled(rMin, rMax, WithAlpha(pal.hoverRow, cpAlpha * std::max(hT * 0.8f, fT)), 9.0f * sc);
                    }

                    const float selA = std::clamp(m_selAlpha[idx].value, 0.0f, 1.0f);
                    if (selA > 0.005f) {
                        const float x0 = std::clamp(m_selX0[idx].value, rMin.x + 3.0f * sc, rMax.x - 3.0f * sc);
                        const float x1 = std::clamp(m_selX1[idx].value, rMin.x + 3.0f * sc, rMax.x - 3.0f * sc);
                        if (x1 > x0 + 1.0f) {
                            wdl->AddRectFilled(ImVec2(x0 - 1.5f * sc, rMin.y + 4.5f * sc),
                                               ImVec2(x1 + 1.5f * sc, rMax.y - 4.5f * sc),
                                               WithAlpha(pal.accent, cpAlpha * 0.36f * selA), 5.0f * sc);
                        }
                    }

                    // Crisp outer focus/typing halo & border ON TOP of box edges
                    ImDrawList* fg = ImGui::GetForegroundDrawList();
                    const float haloStr = std::max(fT * 0.75f, gT);
                    if (haloStr > 0.01f) {
                        const float expand = (1.5f + 1.5f * gT) * sc;
                        fg->AddRect(ImVec2(rMin.x - expand, rMin.y - expand),
                                    ImVec2(rMax.x + expand, rMax.y + expand),
                                    WithAlpha(pal.accentHalo, cpAlpha * haloStr), 10.5f * sc, 0,
                                    std::max(1.8f, (2.2f + 1.0f * gT) * sc));
                    }
                    fg->AddRect(rMin, rMax, WithAlpha(pal.surfaceControlBorder, cpAlpha * (1.0f - fT * 0.6f)),
                                9.0f * sc, 0, std::max(0.8f, sc));
                    if (fT > 0.01f || gT > 0.01f) {
                        fg->AddRect(rMin, rMax, WithAlpha(pal.accentText, cpAlpha * std::max(fT * 0.95f, gT)),
                                    9.0f * sc, 0, std::max(1.1f, (1.35f + 0.4f * gT) * sc));
                    }
                    return rMin.x + std::max(2.0f, m_inputPadX[idx].value);
                };

                auto updateInputState = [&](int idx, bool edited, float textOriginX, const char* txt) {
                    const bool active = ImGui::IsItemActive();
                    m_inputHover[idx].target = ImGui::IsItemHovered() ? 1.0f : 0.0f;
                    m_inputFocus[idx].target = active ? 1.0f : 0.0f;
                    if (edited) {
                        m_inputTypeGlow[idx].Reset(1.0f);
                        m_inputTypeGlow[idx].target = 0.0f;
                    }
                    const InputSelState& st = s_selStates[idx];
                    const int len = (int)std::strlen(txt);
                    if (active && st.valid && st.selStart != st.selEnd) {
                        const int sA = std::clamp(std::min(st.selStart, st.selEnd), 0, len);
                        const int sB = std::clamp(std::max(st.selStart, st.selEnd), 0, len);
                        const float px0 = textOriginX + ImGui::CalcTextSize(txt, txt + sA).x;
                        const float px1 = textOriginX + ImGui::CalcTextSize(txt, txt + sB).x;
                        if (m_selAlpha[idx].value < 0.05f) {
                            m_selX0[idx].Reset(px0);
                            m_selX1[idx].Reset(px1);
                        } else {
                            m_selX0[idx].target = px0;
                            m_selX1[idx].target = px1;
                        }
                        m_selAlpha[idx].target = 1.0f;
                    } else {
                        m_selAlpha[idx].target = 0.0f;
                    }
                };

                // HEX field (index 0)
                const float hexBoxW = 94.0f * sc;
                const float hexTextX = drawAnimatedBox(0, hexBoxW, m_hexInput);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(std::max(2.0f, m_inputPadX[0].value), padY));
                ImGui::SetNextItemWidth(hexBoxW);
                const bool hexEdited = ImGui::InputText("##hex", m_hexInput, sizeof(m_hexInput),
                                                        ImGuiInputTextFlags_CharsUppercase |
                                                        ImGuiInputTextFlags_AutoSelectAll |
                                                        ImGuiInputTextFlags_CallbackAlways,
                                                        InputSelCallback, &s_selStates[0]);
                ImGui::PopStyleVar();
                updateInputState(0, hexEdited, hexTextX, m_hexInput);

                if (hexEdited) {
                    const char* p = (m_hexInput[0] == '#') ? (m_hexInput + 1) : m_hexInput;
                    unsigned int hexVal = 0;
                    if (std::strlen(p) == 6 && std::sscanf(p, "%x", &hexVal) == 1) {
                        const float r = ((hexVal >> 16) & 0xFF) / 255.0f;
                        const float g = ((hexVal >> 8) & 0xFF) / 255.0f;
                        const float b = (hexVal & 0xFF) / 255.0f;
                        m_theme.SetCustomColor(r, g, b);
                        ImGui::ColorConvertRGBtoHSV(r, g, b, m_customH, m_customS, m_customV);
                        m_rgbInput[0] = (hexVal >> 16) & 0xFF;
                        m_rgbInput[1] = (hexVal >> 8) & 0xFF;
                        m_rgbInput[2] = hexVal & 0xFF;
                        for (int c = 0; c < 3; ++c) {
                            std::snprintf(m_rgbStr[c], sizeof(m_rgbStr[c]), "%d", m_rgbInput[c]);
                        }
                    }
                }

                // R, G, B fields (indices 1, 2, 3)
                bool rgbChanged = false;
                const char* rgbIds[3] = {"##r", "##g", "##b"};
                const float rgbBoxW = 50.0f * sc;
                for (int c = 0; c < 3; ++c) {
                    const int idx = c + 1;
                    ImGui::SameLine(0.0f, 6.0f * sc);
                    const float rgbTextX = drawAnimatedBox(idx, rgbBoxW, m_rgbStr[c]);
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(std::max(2.0f, m_inputPadX[idx].value), padY));
                    ImGui::SetNextItemWidth(rgbBoxW);
                    const bool edited = ImGui::InputText(rgbIds[c], m_rgbStr[c], sizeof(m_rgbStr[c]),
                                                         ImGuiInputTextFlags_CharsDecimal |
                                                         ImGuiInputTextFlags_AutoSelectAll |
                                                         ImGuiInputTextFlags_CallbackAlways,
                                                         InputSelCallback, &s_selStates[idx]);
                    ImGui::PopStyleVar();
                    updateInputState(idx, edited, rgbTextX, m_rgbStr[c]);
                    if (edited) {
                        m_rgbInput[c] = std::clamp(std::atoi(m_rgbStr[c]), 0, 255);
                        rgbChanged = true;
                    }
                }

                if (rgbChanged) {
                    for (int c = 0; c < 3; ++c) m_rgbInput[c] = std::clamp(m_rgbInput[c], 0, 255);
                    const float r = m_rgbInput[0] / 255.0f;
                    const float g = m_rgbInput[1] / 255.0f;
                    const float b = m_rgbInput[2] / 255.0f;
                    m_theme.SetCustomColor(r, g, b);
                    ImGui::ColorConvertRGBtoHSV(r, g, b, m_customH, m_customS, m_customV);
                    std::snprintf(m_hexInput, sizeof(m_hexInput), "#%02X%02X%02X",
                                  m_rgbInput[0], m_rgbInput[1], m_rgbInput[2]);
                }
            }
            ImGui::End();
            if (fonts.itemSub) ImGui::PopFont();
            ImGui::PopStyleColor(6);
            ImGui::PopStyleVar(3);
        }

        dl->PopClipRect();
    }

    // Section 4: 24-Hour Time iOS Toggle Switch
    {
        const float rowY0 = 266.0f + 166.0f * cpT;
        const float rowY1 = rowY0 + 44.0f;
        dl->AddRectFilled(P(368.0f, rowY0), P(630.0f, rowY1), WithAlpha(pal.surfaceControl, sAlpha), 14.0f * sc);
        dl->AddRect(P(368.0f, rowY0), P(630.0f, rowY1), WithAlpha(pal.surfaceControlBorder, sAlpha), 14.0f * sc, 0, std::max(0.8f, sc));
        TextCap(dl, fonts.item, P(382.0f, 0.0f).x, P(0.0f, rowY0 + 15.5f).y, WithAlpha(pal.textPrimary, sAlpha), "24-Hour Time");

        // iOS Pill Switch
        constexpr float swW = 44.0f, swH = 26.0f;
        const float swX0 = 630.0f - 12.0f - swW;
        const float swY0 = (rowY0 + rowY1 - swH) * 0.5f;
        const float swT = std::clamp(m_24hAnim.value, 0.0f, 1.0f);

        // Interpolate track color between off-track and accent
        const ImU32 offCol = pal.switchOffTrack;
        const ImU32 onCol = pal.accent;
        auto mixU32 = [&](ImU32 a, ImU32 b, float t) {
            const int ar = (a >> IM_COL32_R_SHIFT) & 0xFF, ag = (a >> IM_COL32_G_SHIFT) & 0xFF,
                      ab = (a >> IM_COL32_B_SHIFT) & 0xFF, aa = (a >> IM_COL32_A_SHIFT) & 0xFF;
            const int br = (b >> IM_COL32_R_SHIFT) & 0xFF, bg = (b >> IM_COL32_G_SHIFT) & 0xFF,
                      bb = (b >> IM_COL32_B_SHIFT) & 0xFF, ba = (b >> IM_COL32_A_SHIFT) & 0xFF;
            return IM_COL32((int)(ar + (br - ar) * t), (int)(ag + (bg - ag) * t),
                            (int)(ab + (bb - ab) * t), (int)((aa + (ba - aa) * t) * sAlpha));
        };
        dl->AddRectFilled(P(swX0, swY0), P(swX0 + swW, swY0 + swH), mixU32(offCol, onCol, swT), (swH * 0.5f) * sc);
        if (swT > 0.05f) {
            dl->AddRect(P(swX0, swY0), P(swX0 + swW, swY0 + swH), WithAlpha(pal.accentRim, sAlpha * swT),
                        (swH * 0.5f) * sc, 0, std::max(0.8f, sc));
        }

        const float knobR = (swH * 0.5f - 2.5f) * sc;
        const float knobX = swX0 + swH * 0.5f + swT * (swW - swH);
        const ImVec2 knobC = P(knobX, (swY0 + swY0 + swH) * 0.5f);
        const ImU32 knobCol = mixU32(pal.switchKnob, pal.textOnAccent, swT);
        dl->AddCircleFilled(ImVec2(knobC.x, knobC.y + 1.0f * sc), knobR, WithAlpha(IM_COL32(0, 0, 0, 50), sAlpha), 24);
        dl->AddCircleFilled(knobC, knobR, knobCol, 24);
        dl->AddCircle(knobC, knobR, WithAlpha(IM_COL32(0, 0, 0, 32), sAlpha), 24, std::max(0.75f, 0.85f * sc));

        if (clicked && lx >= 368.0f && lx <= 630.0f && ly >= rowY0 && ly <= rowY1) {
            const bool next = !m_theme.GetUse24HourTime();
            m_theme.SetUse24HourTime(next);
            m_24hAnim.target = next ? 1.0f : 0.0f;
        }
    }
}

WidgetUI::GlassParams WidgetUI::GetGlassParams(float screenW) const {
    const float k = screenW / CANVAS_W;
    const float alpha = std::clamp(m_entranceAlpha.value, 0.0f, 1.0f);
    const float scale = m_entranceScale.value * m_dragScale.value;
    const float pxScale = k * scale;

    GlassParams gp;
    gp.cardW = CARD_W * pxScale;
    gp.cardH = CARD_H * pxScale;
    gp.cardX = WIN_PAD * k + (CARD_W * k - gp.cardW) * 0.5f;
    gp.cardY = WIN_PAD * k + (CARD_H * k - gp.cardH) * 0.5f;
    gp.innerX = gp.cardX + 17.0f * pxScale;
    gp.innerY = gp.cardY + 22.0f * pxScale;
    gp.innerW = (SEAM - 19.0f) * pxScale;
    gp.innerH = (CARD_H - 38.0f) * pxScale;
    gp.outerR = CARD_R * pxScale;
    gp.innerR = INNER_R * pxScale;
    gp.seamX = gp.cardX + SEAM * pxScale;
    gp.pxScale = pxScale;
    gp.mouseX = m_glassMouse.x.value;
    gp.mouseY = m_glassMouse.y.value;
    gp.hoverStrength = std::clamp(m_glassHover.value, 0.0f, 1.0f);
    gp.alpha = alpha;
    return gp;
}

// ---------------------------------------------------------------------------
// Render
// ---------------------------------------------------------------------------
void WidgetUI::Render(uintptr_t glassTex, float screenW, float screenH, const WidgetFonts& fonts) {
    ImDrawList* bgDL = ImGui::GetBackgroundDrawList();

    const float k = screenW / CANVAS_W;
    const float alpha = std::clamp(m_entranceAlpha.value, 0.0f, 1.0f);
    const float scale = m_entranceScale.value * m_dragScale.value;
    gFontScale = (m_baseK > 0.0f) ? ((k * scale) / m_baseK) : 1.0f;

    const float cardW = CARD_W * k * scale;
    const float cardH = CARD_H * k * scale;
    const float cardX = WIN_PAD * k + (CARD_W * k - cardW) * 0.5f;
    const float cardY = WIN_PAD * k + (CARD_H * k - cardH) * 0.5f;

    // card-local -> screen
    auto P = [&](float cx, float cy) {
        return ImVec2(cardX + cx * k * scale, cardY + cy * k * scale);
    };

    const ImVec2 pMin = P(0.0f, 0.0f);
    const ImVec2 pMax = P(CARD_W, CARD_H);

    // -----------------------------------------------------------------------
    // Input (drag / calendar days / reminders / glass hover)
    // -----------------------------------------------------------------------
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 mouse = io.MousePos;
    const float localX = (mouse.x - cardX) / (k * scale);
    const float localY = (mouse.y - cardY) / (k * scale);
    const bool insideCard = localX >= 0.0f && localX <= CARD_W && localY >= 0.0f && localY <= CARD_H;

    if (insideCard) {
        m_glassMouse.SetTarget(mouse.x, mouse.y);
    }
    m_glassHover.target = insideCard ? 1.0f : 0.0f;

    int hoveredTraffic = -1;
    if (insideCard) {
        for (int i = 0; i < 3; ++i) {
            const float bx = TRAFFIC_X0 + TRAFFIC_PITCH * i;
            if (std::hypot(localX - bx, localY - TRAFFIC_Y) <= 8.5f) {
                hoveredTraffic = i;
            }
        }
    }
    m_trafficHover.target = 0.0f;
    for (int i = 0; i < 3; ++i) {
        m_trafficScale[i].target = 1.0f;
    }

    const bool hoverGear = insideCard && std::hypot(localX - GEAR_X, localY - GEAR_Y) <= 13.0f;
    m_gearHover.target = hoverGear ? 1.0f : 0.0f;

    int hoveredReminder = -1;
    if (insideCard) {
        for (int i = 0; i < 4; ++i) {
            const float top = ITEM_TITLE_CAP + ITEM_PITCH * i - 12.0f;
            if (localX >= 34.0f && localX <= SEAM - 12.0f && localY >= top && localY <= top + 56.0f) {
                hoveredReminder = i;
            }
        }
    }

    const CalGrid curGrid = BuildCalendarGrid(m_year, m_month);
    const float rowPitch = (curGrid.rows == 6) ? (DAY_PITCH * 0.82f) : DAY_PITCH;

    constexpr float PREV_BTN_X = 356.0f;
    constexpr float NEXT_BTN_X = 631.0f;
    constexpr float NAV_BTN_Y = CAL_HEAD_CAP + 4.0f;
    constexpr float NAV_BTN_R = 11.0f;

    const bool calInteractive = !m_settingsOpen && !io.WantTextInput;
    const bool hoverPrevBtn = calInteractive && insideCard && std::hypot(localX - PREV_BTN_X, localY - NAV_BTN_Y) <= NAV_BTN_R;
    const bool hoverNextBtn = calInteractive && insideCard && std::hypot(localX - NEXT_BTN_X, localY - NAV_BTN_Y) <= NAV_BTN_R;

    int hitRow = -1, hitCol = -1;
    if (calInteractive && insideCard && hoveredReminder < 0 && !hoverPrevBtn && !hoverNextBtn && localX > SEAM) {
        const int c = (int)std::floor((localX - (COL0 - COL_PITCH * 0.5f)) / COL_PITCH);
        const int r = (int)std::floor((localY - (DAY_CAP0 - 14.0f)) / rowPitch);
        if (c >= 0 && c < 7 && r >= 0 && r < curGrid.rows) {
            hitRow = r;
            hitCol = c;
        }
    }

    if (calInteractive && insideCard && localX > SEAM && localY < 325.0f && io.MouseWheel != 0.0f) {
        SwitchMonth(io.MouseWheel > 0.0f ? -1 : 1);
    }
    if (calInteractive && ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
        SwitchMonth(-1);
    } else if (calInteractive && ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
        SwitchMonth(1);
    }

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && insideCard && !io.WantTextInput) {
        if (hoveredTraffic >= 0 && !m_closing && !m_minimizing) {
            if (hoveredTraffic == 0) {
                m_closing = true;
                m_entranceScale.response = 0.24f;
                m_entranceScale.dampingFraction = 0.90f;
                m_entranceScale.target = 0.86f;
                m_entranceAlpha.response = 0.20f;
                m_entranceAlpha.dampingFraction = 0.95f;
                m_entranceAlpha.target = 0.0f;
            } else if (hoveredTraffic == 1) {
                m_minimizing = true;
                m_entranceScale.response = 0.24f;
                m_entranceScale.dampingFraction = 0.90f;
                m_entranceScale.target = 0.84f;
                m_entranceAlpha.response = 0.20f;
                m_entranceAlpha.dampingFraction = 0.95f;
                m_entranceAlpha.target = 0.0f;
            } else {
                m_pendingAction = WindowAction::ToggleMaximize;
            }
        } else if (hoverGear) {
            m_settingsOpen = !m_settingsOpen;
            m_settingsAnim.target = m_settingsOpen ? 1.0f : 0.0f;
        } else if (hoverPrevBtn) {
            SwitchMonth(-1);
        } else if (hoverNextBtn) {
            SwitchMonth(1);
        } else if (hoveredReminder >= 0) {
            m_pressedReminder = hoveredReminder;
        } else if (hitRow >= 0) {
            const CalDay& hitCell = curGrid.cells[hitRow][hitCol];
            if (!hitCell.currentMonth) {
                SwitchMonth(hitCell.monthOffset, hitCell.day);
            } else {
                if (hitRow != m_selectedRow || hitCol != m_selectedCol) {
                    m_selPulse.Reset(1.25f);
                    m_selPulse.target = 1.0f;
                }
                m_selectedRow = hitRow;
                m_selectedCol = hitCol;
                m_selCirclePos.SetTarget((float)hitCol, (float)hitRow);
            }
        } else if (!(m_settingsOpen && localX > SEAM)) {
            m_isDragging = true;
            m_dragOffset = ImVec2(mouse.x - m_pos.x.value, mouse.y - m_pos.y.value);
            m_dragScale.target = 0.985f;
        }
    }
    if (m_pressedReminder >= 0) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            m_reminders[m_pressedReminder].pressAnim.target = (hoveredReminder == m_pressedReminder) ? 0.85f : 1.0f;
        } else {
            if (hoveredReminder == m_pressedReminder) {
                auto& item = m_reminders[m_pressedReminder];
                item.checked = !item.checked;
                item.checkAnim.target = item.checked ? 1.0f : 0.0f;
                item.pressAnim.Reset(0.86f);
            }
            m_reminders[m_pressedReminder].pressAnim.target = 1.0f;
            m_pressedReminder = -1;
        }
    }
    if (m_isDragging) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            m_isDragging = false;
            m_dragScale.target = 1.0f;
        }
    }

    // -----------------------------------------------------------------------
    // Liquid Glass backdrop (squircle SDF + refraction + rim light + shadows)
    // -----------------------------------------------------------------------
    (void)pMin;
    (void)pMax;
    if (glassTex) {
        bgDL->AddImage((ImTextureID)glassTex, ImVec2(0, 0), ImVec2(screenW, screenH), ImVec2(0, 1), ImVec2(1, 0));
    }

    // -----------------------------------------------------------------------
    // Content
    // -----------------------------------------------------------------------
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ThemePalette pal = m_theme.GetPalette(alpha);

    // ----- macOS traffic-light window controls + Settings gear -------------
    {
        constexpr ImU32 kTrafficColors[3] = {
            IM_COL32(255, 95, 87, 255),   // Close (Red)
            IM_COL32(254, 188, 46, 255),  // Minimize (Yellow)
            IM_COL32(40, 200, 64, 255)    // Maximize (Green)
        };
        constexpr ImU32 kTrafficBorders[3] = {
            IM_COL32(224, 68, 62, 255),
            IM_COL32(222, 159, 34, 255),
            IM_COL32(26, 171, 41, 255)
        };
        const float borderTh = std::max(0.75f, 0.85f * k * scale);

        for (int i = 0; i < 3; ++i) {
            const ImVec2 c = P(TRAFFIC_X0 + TRAFFIC_PITCH * i, TRAFFIC_Y);
            const float r = TRAFFIC_R * k * scale * m_trafficScale[i].value;
            dl->AddCircleFilled(ImVec2(c.x, c.y + 1.4f * k * scale), r * 1.18f,
                                WithAlpha(IM_COL32(0, 0, 0, 26), alpha), 24);
            dl->AddCircleFilled(ImVec2(c.x, c.y + 0.8f * k * scale), r * 1.04f,
                                WithAlpha(IM_COL32(0, 0, 0, 52), alpha), 24);
            dl->AddCircleFilled(c, r, WithAlpha(kTrafficColors[i], alpha), 24);
            dl->AddCircle(c, r, WithAlpha(kTrafficBorders[i], alpha * 0.85f), 24, borderTh);
        }

        const float gh = std::clamp(m_gearHover.value, 0.0f, 1.0f);
        const float sGear = std::clamp(m_settingsAnim.value, 0.0f, 1.0f);
        const ImVec2 gearC = P(GEAR_X, GEAR_Y);
        if (gh > 0.01f || sGear > 0.01f) {
            dl->AddCircleFilled(gearC, 12.5f * k * scale,
                                WithAlpha(pal.hoverCircle, std::max(gh * 0.85f, sGear * 0.65f)), 28);
        }
        const ImU32 gearCol = (sGear > 0.5f) ? pal.accentText : pal.iconPrimary;
        const ImU32 knobBg = IM_COL32((int)(pal.glassLeftInnerBase.r * 255),
                                      (int)(pal.glassLeftInnerBase.g * 255),
                                      (int)(pal.glassLeftInnerBase.b * 255), (int)(alpha * 255));
        const float sliderAnim = std::clamp(sGear * 0.82f + gh * 0.28f, 0.0f, 1.0f);
        const float gearTh = std::max(1.05f, 1.30f * k * scale);
        DrawGearIcon(dl, ImVec2(gearC.x, gearC.y + 1.6f), 7.6f * k * scale,
                     WithAlpha(IM_COL32(0, 0, 0, 46), alpha), knobBg, sliderAnim, gearTh * 1.4f);
        DrawGearIcon(dl, ImVec2(gearC.x, gearC.y + 1.0f), 7.6f * k * scale,
                     WithAlpha(IM_COL32(0, 0, 0, 105), alpha), knobBg, sliderAnim, gearTh);
        DrawGearIcon(dl, gearC, 7.6f * k * scale, gearCol, knobBg, sliderAnim, gearTh);
    }

    // ----- Left panel -------------------------------------------------------
    gTextShadow = 1.0f;
    const CalDay& selDay = curGrid.cells[m_selectedRow][m_selectedCol];
    int selY = m_year, selM = m_month;
    StepMonth(selY, selM, selDay.monthOffset);
    const char* month = kMonthAbbr[selM - 1];

    char dateBuf[32];
    std::snprintf(dateBuf, sizeof(dateBuf), "%s %d", month, selDay.day);
    TextCap(dl, fonts.title, P(LEFT_X, 0).x, P(0, TITLE_CAP).y, pal.textPrimary, dateBuf);

    char weekBuf[48];
    std::snprintf(weekBuf, sizeof(weekBuf), "%s  %d", kWeekdays[m_selectedCol], selY);
    TextCap(dl, fonts.weekday, P(LEFT_X, 0).x, P(0, WEEKDAY_CAP).y, pal.textSecondary, weekBuf);

    const float sfThick = std::max(1.1f, 1.40f * k * scale);
    const ImU32 iconShadowSoft = WithAlpha(IM_COL32(0, 0, 0, 46), alpha);
    const ImU32 iconShadowCore = WithAlpha(IM_COL32(0, 0, 0, 105), alpha);
    {
        const ImVec2 iconPos = P(META_ICON_X, META1_CAP - 3.0f);
        DrawCalendarIcon(dl, ImVec2(iconPos.x, iconPos.y + 1.7f), META_ICON_SIZE * k * scale, iconShadowSoft, sfThick * 1.4f);
        DrawCalendarIcon(dl, ImVec2(iconPos.x, iconPos.y + 1.0f), META_ICON_SIZE * k * scale, iconShadowCore, sfThick);
        DrawCalendarIcon(dl, iconPos, META_ICON_SIZE * k * scale, pal.iconPrimary, sfThick);
        TextCap(dl, fonts.meta, P(META_TEXT_X, 0).x, P(0, META1_CAP).y, pal.textSecondary, "Label 1");
    }
    {
        const ImVec2 iconPos = P(META_ICON_X, META2_CAP - 3.0f);
        DrawTodoIcon(dl, ImVec2(iconPos.x, iconPos.y + 1.7f), META_ICON_SIZE * k * scale, iconShadowSoft, sfThick * 1.4f);
        DrawTodoIcon(dl, ImVec2(iconPos.x, iconPos.y + 1.0f), META_ICON_SIZE * k * scale, iconShadowCore, sfThick);
        DrawTodoIcon(dl, iconPos, META_ICON_SIZE * k * scale, pal.iconPrimary, sfThick);
        TextCap(dl, fonts.meta, P(META_TEXT_X, 0).x, P(0, META2_CAP).y, pal.textSecondary, "Label 2");
    }

    TextCap(dl, fonts.section, P(LEFT_X, 0).x, P(0, SECTION_CAP).y, pal.textPrimary, "Reminders");

    static constexpr const char* kRemTitles[4] = {
        "Test 1", "Test 2", "Test 3", "Test 4"
    };
    static constexpr const char* kRemSubs[4] = {
        "Reminder 1", "Reminder 2", "Reminder 3", "Reminder 4"
    };
    for (int i = 0; i < 4; ++i) {
        m_reminders[i].hoverAnim.target = (hoveredReminder == i) ? 1.0f : 0.0f;
        if (m_pressedReminder != i) {
            m_reminders[i].pressAnim.target = 1.0f;
        }
        const auto& item = m_reminders[i];
        const float t = std::clamp(item.checkAnim.value, 0.0f, 1.0f);
        const float h = std::clamp(item.hoverAnim.value, 0.0f, 1.0f);
        const float capY = ITEM_TITLE_CAP + ITEM_PITCH * i;
        const float subY = ITEM_SUB_CAP + ITEM_PITCH * i;
        const ImVec2 center = P(ITEM_CIRCLE_X, ITEM_CIRCLE_Y + ITEM_PITCH * i);
        const float r = ITEM_CIRCLE_R * k * scale;

        if (h > 0.005f) {
            const float top = ITEM_TITLE_CAP + ITEM_PITCH * i - 12.0f;
            dl->AddRectFilled(P(36.0f, top), P(SEAM - 14.0f, top + 56.0f),
                              WithAlpha(pal.hoverRow, h), 14.0f * k * scale);
        }

        DrawReminderCheckbox(dl, center, r, t, h, item.pressAnim.value, pal, alpha, sfThick);

        const float textAlpha = (1.0f - 0.36f * t) * (0.94f + 0.06f * h);
        TextCap(dl, fonts.item, P(ITEM_TEXT_X, 0).x, P(0, capY).y, WithAlpha(pal.textPrimary, textAlpha), kRemTitles[i]);
        TextCap(dl, fonts.itemSub, P(ITEM_TEXT_X, 0).x, P(0, subY).y, WithAlpha(pal.textTertiary, textAlpha), kRemSubs[i]);
    }

    // ----- Right panel: Calendar / Apple Settings transition ---------------
    gTextShadow = 0.0f;
    const float sAnim = std::clamp(m_settingsAnim.value, 0.0f, 1.0f);
    const float calVis = 1.0f - sAnim;
    const float calSlideX = -22.0f * sAnim;

    if (calVis > 0.01f) {
        const ImVec2 rClipMin = P(SEAM + 2.0f, 16.0f);
        const ImVec2 rClipMax = P(CARD_W - 6.0f, CARD_H - 12.0f);
        bgDL->PushClipRect(rClipMin, rClipMax, true);
        dl->PushClipRect(rClipMin, rClipMax, true);

        const float headCapY = P(0, CAL_HEAD_CAP).y;
        for (int c = 0; c < 7; ++c) {
            TextCapCentered(dl, fonts.calHead, P(COL0 + COL_PITCH * c + calSlideX, 0).x, headCapY,
                            WithAlpha(pal.textPrimary, calVis), kCalHeaders[c]);
        }

        auto drawChevron = [&](float cx, float cy, float dir, bool hovered) {
            const ImVec2 center = P(cx + calSlideX, cy);
            const float s = 4.2f * k * scale;
            const float th = std::max(1.1f, 1.5f * k * scale);
            const ImU32 col = hovered ? WithAlpha(pal.accentText, calVis) : WithAlpha(pal.iconMuted, calVis);
            if (hovered) {
                dl->AddCircleFilled(center, 8.5f * k * scale, WithAlpha(pal.hoverCircle, calVis), 24);
            }
            dl->AddLine(ImVec2(center.x - dir * s * 0.45f, center.y - s),
                        ImVec2(center.x + dir * s * 0.55f, center.y), col, th);
            dl->AddLine(ImVec2(center.x + dir * s * 0.55f, center.y),
                        ImVec2(center.x - dir * s * 0.45f, center.y + s), col, th);
        };
        drawChevron(PREV_BTN_X, NAV_BTN_Y, -1.0f, hoverPrevBtn);
        drawChevron(NEXT_BTN_X, NAV_BTN_Y, 1.0f, hoverNextBtn);

        const ImVec2 clipMin = P(SEAM + 4.0f, DAY_CAP0 - 24.0f);
        const ImVec2 clipMax = P(CARD_W - 8.0f, ACCENT_CAP - 14.0f);
        bgDL->PushClipRect(clipMin, clipMax, true);
        dl->PushClipRect(clipMin, clipMax, true);

        const float tMonth = std::clamp(m_monthAnim.value, 0.0f, 1.0f);
        const bool animatingMonth = (m_slideDir != 0 && m_monthAnim.value < 0.999f);
        const float slideDist = 260.0f;

        auto drawGrid = [&](const CalGrid& grid, float offsetX, float gridAlpha, int selR, int selC, bool useSpringSel) {
            const float effA = gridAlpha * calVis;
            const float pitch = (grid.rows == 6) ? (DAY_PITCH * 0.82f) : DAY_PITCH;
            const float sx = P(COL0 + COL_PITCH * (useSpringSel ? m_selCirclePos.x.value : (float)selC) + offsetX + calSlideX, 0).x;
            const float sy = P(0, (DAY_CAP0 + 5.5f) + pitch * (useSpringSel ? m_selCirclePos.y.value : (float)selR)).y;
            const float pulse = useSpringSel ? m_selPulse.value : 1.0f;
            const float selRad = SEL_R * k * scale * pulse;

            if (useSpringSel && hitRow >= 0 && (hitRow != selR || hitCol != selC)) {
                const float hx = P(COL0 + COL_PITCH * hitCol + offsetX + calSlideX, 0).x;
                const float hy = P(0, (DAY_CAP0 + 5.5f) + pitch * hitRow).y;
                bgDL->AddCircleFilled(ImVec2(hx, hy), selRad * 0.96f, WithAlpha(pal.hoverCircle, effA), 36);
            }

            bgDL->AddCircleFilled(ImVec2(sx, sy), selRad * 1.18f, WithAlpha(pal.accentHalo, effA), 40);
            bgDL->AddCircleFilled(ImVec2(sx, sy), selRad, WithAlpha(pal.accent, effA), 40);
            bgDL->AddCircle(ImVec2(sx, sy), selRad, WithAlpha(pal.accentRim, effA), 40,
                            std::max(0.8f, 0.9f * k * scale));

            const ImU32 gSelText = WithAlpha(pal.textOnAccent, effA);
            const ImU32 gDay = WithAlpha(pal.textDay, effA);
            const ImU32 gMuted = WithAlpha(pal.textMutedDay, effA);

            for (int r = 0; r < grid.rows; ++r) {
                for (int c = 0; c < 7; ++c) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "%d", grid.cells[r][c].day);
                    const bool isSel = (r == selR && c == selC);
                    const ImU32 col = isSel ? gSelText : (grid.cells[r][c].currentMonth ? gDay : gMuted);
                    TextCapCentered(dl, fonts.day, P(COL0 + COL_PITCH * c + offsetX + calSlideX, 0).x,
                                    P(0, DAY_CAP0 + pitch * r).y, col, buf);
                }
            }
        };

        if (animatingMonth) {
            const CalGrid prevGrid = BuildCalendarGrid(m_prevYear, m_prevMonth);
            drawGrid(prevGrid, -m_slideDir * tMonth * slideDist, 1.0f - tMonth, m_prevSelectedRow, m_prevSelectedCol, false);
            drawGrid(curGrid, m_slideDir * (1.0f - tMonth) * slideDist, tMonth, m_selectedRow, m_selectedCol, true);
        } else {
            drawGrid(curGrid, 0.0f, 1.0f, m_selectedRow, m_selectedCol, true);
        }

        dl->PopClipRect();
        bgDL->PopClipRect();

        // ----- Right panel: upcoming events ------------------------------------
        char accentBuf[16];
        std::snprintf(accentBuf, sizeof(accentBuf), "%d/%d", selM, selDay.day);
        TextCap(dl, fonts.accent, P(ACCENT_X + calSlideX, 0).x, P(0, ACCENT_CAP).y, WithAlpha(pal.accentText, calVis), accentBuf);

        const std::time_t nowSec = std::time(nullptr);
        std::tm nowTm{};
        if (const std::tm* lt = std::localtime(&nowSec)) {
            nowTm = *lt;
        }
        const bool use24h = m_theme.GetUse24HourTime();
        auto formatTime = [use24h](int hour24, int min, char* out, size_t cap) {
            if (use24h) {
                std::snprintf(out, cap, "%02d:%02d", hour24, min);
            } else {
                const bool pm = hour24 >= 12;
                int h12 = hour24 % 12;
                if (h12 == 0) h12 = 12;
                std::snprintf(out, cap, "%d:%02d %s", h12, min, pm ? "PM" : "AM");
            }
        };

        char nowTimeStr[16];
        formatTime(nowTm.tm_hour, nowTm.tm_min, nowTimeStr, sizeof(nowTimeStr));

        {
            const ImVec2 iconPos = P(EV_ICON_X + calSlideX, EV1_TITLE_CAP - 2.0f);
            DrawCalendarIcon(dl, iconPos, 19.0f * k * scale, WithAlpha(pal.iconPrimary, calVis), sfThick);
        }
        TextCap(dl, fonts.event, P(EV_TITLE_X + calSlideX, 0).x, P(0, EV1_TITLE_CAP).y, WithAlpha(pal.textPrimary, calVis), "The 1 day");
        TextCap(dl, fonts.event, P(EV_TITLE_X + calSlideX, 0).x, P(0, EV1_LINE2_CAP).y, WithAlpha(pal.textPrimary, calVis), "in hours");

        {
            const ImVec2 iconPos = P(EV_ICON_X + 1.0f + calSlideX, EV1_TIME_CAP - 1.0f);
            DrawClockIcon(dl, iconPos, 17.0f * k * scale, WithAlpha(pal.iconMuted, calVis), sfThick * 0.92f);
        }
        TextCap(dl, fonts.timeText, P(EV_TITLE_X + calSlideX, 0).x, P(0, EV1_TIME_CAP).y,
                WithAlpha(pal.textTertiary, calVis), use24h ? "00:00 - 24:00" : "12:00 AM - 12:00 AM");

        dl->AddLine(P(DIV_X0 + calSlideX, DIVIDER_Y), P(DIV_X1 + calSlideX, DIVIDER_Y),
                    WithAlpha(pal.divider, calVis), std::max(0.8f, k * scale));

        char ev2DateBuf[16];
        std::snprintf(ev2DateBuf, sizeof(ev2DateBuf), "%d/%d", selM, selDay.day);

        {
            const ImVec2 iconPos = P(EV_ICON_X + calSlideX, EV2_DATE_CAP - 1.0f);
            DrawCalendarIcon(dl, iconPos, 19.0f * k * scale, WithAlpha(pal.iconPrimary, calVis), sfThick);
        }
        TextCap(dl, fonts.dateSmall, P(EV_TITLE_X + calSlideX, 0).x, P(0, EV2_DATE_CAP).y,
                WithAlpha(pal.textPrimary, calVis * 0.92f), ev2DateBuf);

        char ev2TimeBuf[48];
        std::snprintf(ev2TimeBuf, sizeof(ev2TimeBuf), "time on. - %s", nowTimeStr);

        {
            const ImVec2 iconPos = P(EV_ICON_X + 1.0f + calSlideX, EV2_TIME_CAP - 1.0f);
            DrawClockIcon(dl, iconPos, 17.0f * k * scale, WithAlpha(pal.iconMuted, calVis), sfThick * 0.92f);
        }
        TextCap(dl, fonts.timeText, P(EV_TITLE_X + calSlideX, 0).x, P(0, EV2_TIME_CAP).y,
                WithAlpha(pal.textTertiary, calVis), ev2TimeBuf);

        dl->PopClipRect();
        bgDL->PopClipRect();
    }

    if (sAnim > 0.01f) {
        const ImVec2 sClipMin = P(SEAM + 2.0f, 16.0f);
        const ImVec2 sClipMax = P(CARD_W - 6.0f, CARD_H - 12.0f);
        dl->PushClipRect(sClipMin, sClipMax, true);
        DrawSettingsPanel(dl, screenW, fonts, pal, sAnim, 28.0f * (1.0f - sAnim),
                          k, scale, cardX, cardY, localX, localY, insideCard);
        dl->PopClipRect();
    }
}
