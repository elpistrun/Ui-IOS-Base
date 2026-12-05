#include "blur_renderer.hpp"
#include "texture_loader.hpp"
#include "widget_ui.hpp"

#include "imgui.h"
#include "imgui_freetype.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <glad/glad.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <windows.h>

#ifdef _MSC_VER
#pragma comment(linker, "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup")
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

static void GlfwErrorCallback(int error, const char* description) {
    std::fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

// Assets live next to the project root; the binary usually sits in build/Release.
static std::string FindAsset(const char* relative) {
    const char* candidates[] = {"", "../", "../../", "../../../"};
    for (const char* prefix : candidates) {
        std::string path = std::string(prefix) + relative;
        std::error_code ec;
        if (fs::exists(path, ec)) return path;
    }
    return {};
}

static ImFont* LoadFont(ImGuiIO& io, const std::string& path, float px) {
    if (path.empty() || px < 4.0f) return nullptr;
    std::error_code ec;
    if (!fs::exists(path, ec)) return nullptr;
    // FreeType is asked for whole pixel sizes: at a fractional size the outlines
    // land between the pixel rows and every glyph comes out slightly soft.
    px = std::floor(px + 0.5f);
    ImFontConfig cfg;
    cfg.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_LightHinting;
    return io.Fonts->AddFontFromFileTTF(path.c_str(), px, &cfg);
}

struct BehindWin {
    HWND hwnd;
    RECT winRect;
    RECT visRect;
};

static bool CaptureMonitorBehind(HWND myHwnd, int mx, int my, int mw, int mh,
                                 std::vector<uint8_t>& outBuf, int& outW, int& outH) {
    if (!myHwnd || mw <= 0 || mh <= 0) return false;
    RECT targetRc{mx, my, mx + mw, my + mh};
    const int capW = std::max(1, mw / 2);
    const int capH = std::max(1, mh / 2);

    using pDwmGetWindowAttribute = HRESULT(WINAPI*)(HWND, DWORD, PVOID, DWORD);
    static pDwmGetWindowAttribute dwmGetAttr = []() -> pDwmGetWindowAttribute {
        if (HMODULE m = LoadLibraryA("dwmapi.dll")) {
            return reinterpret_cast<pDwmGetWindowAttribute>(GetProcAddress(m, "DwmGetWindowAttribute"));
        }
        return nullptr;
    }();

    std::vector<BehindWin> windows;
    for (HWND h = GetWindow(myHwnd, GW_HWNDNEXT); h != nullptr; h = GetWindow(h, GW_HWNDNEXT)) {
        if (!IsWindowVisible(h) || IsIconic(h)) continue;
        const LONG_PTR exStyle = GetWindowLongPtrW(h, GWL_EXSTYLE);
        if (exStyle & WS_EX_TRANSPARENT) continue;
        if (exStyle & WS_EX_LAYERED) {
            BYTE alpha = 255;
            DWORD flags = 0;
            if (GetLayeredWindowAttributes(h, nullptr, &alpha, &flags) && (flags & LWA_ALPHA) && alpha == 0) {
                continue;
            }
        }
        if (dwmGetAttr) {
            DWORD cloaked = 0;
            if (SUCCEEDED(dwmGetAttr(h, 14 /* DWMWA_CLOAKED */, &cloaked, sizeof(cloaked))) && cloaked != 0) {
                continue;
            }
        }
        wchar_t cls[64] = {};
        if (GetClassNameW(h, cls, 64) > 0) {
            if (std::wcscmp(cls, L"Progman") == 0 || std::wcscmp(cls, L"WorkerW") == 0 ||
                std::wcscmp(cls, L"IME") == 0 || std::wcscmp(cls, L"MSCTFIME UI") == 0 ||
                std::wcscmp(cls, L"EdgeUiInputTopWndClass") == 0) {
                continue;
            }
        }

        RECT winRc{};
        if (!GetWindowRect(h, &winRc)) continue;
        RECT visRc = winRc;
        if (dwmGetAttr) {
            RECT ext{};
            if (SUCCEEDED(dwmGetAttr(h, 9 /* DWMWA_EXTENDED_FRAME_BOUNDS */, &ext, sizeof(ext)))) {
                visRc = ext;
            }
        }
        RECT inter{};
        if (!IntersectRect(&inter, &visRc, &targetRc)) continue;
        if (inter.right - inter.left <= 0 || inter.bottom - inter.top <= 0) continue;

        windows.push_back({h, winRc, visRc});

        if (!(exStyle & WS_EX_LAYERED) &&
            visRc.left <= targetRc.left && visRc.top <= targetRc.top &&
            visRc.right >= targetRc.right && visRc.bottom >= targetRc.bottom) {
            break;
        }
    }

    if (windows.empty()) {
        outW = 0;
        outH = 0;
        return false;
    }

    HDC screenDC = GetDC(nullptr);
    HDC outDC = CreateCompatibleDC(screenDC);
    SetStretchBltMode(outDC, COLORONCOLOR);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = capW;
    bmi.bmiHeader.biHeight = -capH; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    uint8_t* outPixels = nullptr;
    HBITMAP outBmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&outPixels), nullptr, 0);
    if (!outBmp || !outPixels) {
        if (outBmp) DeleteObject(outBmp);
        DeleteDC(outDC);
        ReleaseDC(nullptr, screenDC);
        return false;
    }
    std::memset(outPixels, 0, static_cast<size_t>(capW) * capH * 4);
    HGDIOBJ oldOutBmp = SelectObject(outDC, outBmp);

    HDC winDC = CreateCompatibleDC(screenDC);
    HBITMAP scratchBmp = nullptr;
    int scratchW = 0, scratchH = 0;

    for (auto it = windows.rbegin(); it != windows.rend(); ++it) {
        const BehindWin& bw = *it;
        const int rw = bw.winRect.right - bw.winRect.left;
        const int rh = bw.winRect.bottom - bw.winRect.top;
        if (rw <= 0 || rh <= 0) continue;

        if (!scratchBmp || rw > scratchW || rh > scratchH) {
            if (scratchBmp) DeleteObject(scratchBmp);
            scratchW = std::max(scratchW, rw);
            scratchH = std::max(scratchH, rh);
            scratchBmp = CreateCompatibleBitmap(screenDC, scratchW, scratchH);
        }
        HGDIOBJ oldWinBmp = SelectObject(winDC, scratchBmp);
        if (PrintWindow(bw.hwnd, winDC, 2 /* PW_RENDERFULLCONTENT */)) {
            RECT inter{};
            if (IntersectRect(&inter, &bw.visRect, &targetRc)) {
                const int dstX = (inter.left - targetRc.left) / 2;
                const int dstY = (inter.top - targetRc.top) / 2;
                const int dstW = std::max<int>(1, (int)(inter.right - inter.left) / 2);
                const int dstH = std::max<int>(1, (int)(inter.bottom - inter.top) / 2);
                const int srcX = inter.left - bw.winRect.left;
                const int srcY = inter.top - bw.winRect.top;
                const int srcW = inter.right - inter.left;
                const int srcH = inter.bottom - inter.top;
                StretchBlt(outDC, dstX, dstY, dstW, dstH, winDC, srcX, srcY, srcW, srcH, SRCCOPY);
                GdiFlush();
                const int xEnd = std::min(capW, dstX + dstW);
                const int yEnd = std::min(capH, dstY + dstH);
                for (int y = std::max(0, dstY); y < yEnd; ++y) {
                    uint8_t* row = outPixels + static_cast<size_t>(y) * capW * 4;
                    for (int x = std::max(0, dstX); x < xEnd; ++x) {
                        row[x * 4 + 3] = 255;
                    }
                }
            }
        }
        SelectObject(winDC, oldWinBmp);
    }

    if (scratchBmp) DeleteObject(scratchBmp);
    DeleteDC(winDC);
    SelectObject(outDC, oldOutBmp);
    outW = capW;
    outH = capH;
    outBuf.assign(outPixels, outPixels + static_cast<size_t>(capW) * capH * 4);
    DeleteObject(outBmp);
    DeleteDC(outDC);
    ReleaseDC(nullptr, screenDC);
    return true;
}

int main(int argc, char** argv) {
    std::string shotPath;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--shot") == 0 && i + 1 < argc) {
            shotPath = argv[++i];
        }
    }
    const bool shotMode = !shotPath.empty();

    glfwSetErrorCallback(GlfwErrorCallback);
    if (!glfwInit()) return 1;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

    float sceneScale = 1.0f;
    int winW = 1200;
    int winH = 1493;

    if (shotMode) {
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        sceneScale = 1.0f;
    } else {
        int workX = 0, workY = 0, workW = 0, workH = 0;
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        if (monitor) glfwGetMonitorWorkarea(monitor, &workX, &workY, &workW, &workH);
        if (workH <= 0) workH = 1080;
        if (workW <= 0) workW = 1920;
        winH = std::min(454, workH - 60);
        winW = (int)(winH * (692.0f / 642.0f));
        if (winW > workW - 40) {
            winW = workW - 40;
            winH = (int)(winW * (642.0f / 692.0f));
        }
        sceneScale = winW / 692.0f;
    }

    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, GLFW_TRUE);
    GLFWwindow* window = glfwCreateWindow(winW, winH, "iOS Calendar & Reminders Widget", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }

    if (!shotMode) {
        int workX = 0, workY = 0, workW = 1920, workH = 1080;
        if (GLFWmonitor* mon = glfwGetPrimaryMonitor()) {
            glfwGetMonitorWorkarea(mon, &workX, &workY, &workW, &workH);
        }
        glfwSetWindowPos(window, workX + (workW - winW) / 2, workY + (workH - winH) / 2);
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(0); // Uncapped swap + high-res 144 FPS pacing below

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to initialize GLAD\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    io.Fonts->FontBuilderIO = ImGuiFreeType::GetBuilderForFreeType();

    // Prefer SF Pro Display / Text if installed on the machine; otherwise fall back to Inter.
    const std::string fontDir = FindAsset("third_party/fonts");
    auto fontFile = [&](const char* sfName, const char* interName) {
        std::error_code ec;
        const char* winFonts = "C:/Windows/Fonts/";
        std::string sysPath = std::string(winFonts) + sfName;
        if (fs::exists(sysPath, ec)) return sysPath;
        if (const char* localApp = std::getenv("LOCALAPPDATA")) {
            std::string userPath = std::string(localApp) + "/Microsoft/Windows/Fonts/" + sfName;
            if (fs::exists(userPath, ec)) return userPath;
        }
        return fontDir.empty() ? std::string() : (fontDir + "/" + interName);
    };

    const float k = sceneScale;
    WidgetFonts fonts;
    fonts.title     = LoadFont(io, fontFile("SF-Pro-Display-Bold.otf",     "Inter-Bold.ttf"),     37.0f * k);
    fonts.weekday   = LoadFont(io, fontFile("SF-Pro-Text-Regular.otf",     "Inter-Regular.ttf"),  26.0f * k);
    fonts.meta      = LoadFont(io, fontFile("SF-Pro-Text-Regular.otf",     "Inter-Regular.ttf"),  20.0f * k);
    fonts.section   = LoadFont(io, fontFile("SF-Pro-Display-Semibold.otf", "Inter-SemiBold.ttf"), 26.0f * k);
    fonts.item      = LoadFont(io, fontFile("SF-Pro-Text-Medium.otf",      "Inter-Medium.ttf"),   21.0f * k);
    fonts.itemSub   = LoadFont(io, fontFile("SF-Pro-Text-Regular.otf",     "Inter-Regular.ttf"),  18.5f * k);
    fonts.calHead   = LoadFont(io, fontFile("SF-Pro-Text-Semibold.otf",    "Inter-SemiBold.ttf"), 19.5f * k);
    fonts.day       = LoadFont(io, fontFile("SF-Pro-Text-Medium.otf",      "Inter-Medium.ttf"),   18.0f * k);
    fonts.accent    = LoadFont(io, fontFile("SF-Pro-Display-Bold.otf",     "Inter-Bold.ttf"),     31.0f * k);
    fonts.event     = LoadFont(io, fontFile("SF-Pro-Text-Medium.otf",      "Inter-Medium.ttf"),   25.0f * k);
    fonts.timeText  = LoadFont(io, fontFile("SF-Pro-Text-Regular.otf",     "Inter-Regular.ttf"),  19.5f * k);
    fonts.dateSmall = LoadFont(io, fontFile("SF-Pro-Text-Medium.otf",      "Inter-Medium.ttf"),   24.0f * k);

    if (!fonts.title) {
        io.Fonts->AddFontDefault();
        ImFont* fallback = io.Fonts->Fonts.back();
        fonts.title = fonts.weekday = fonts.meta = fonts.section = fallback;
        fonts.item = fonts.itemSub = fonts.calHead = fonts.day = fallback;
        fonts.accent = fonts.event = fonts.timeText = fonts.dateSmall = fallback;
    }

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    BlurRenderer blurRenderer;
    blurRenderer.Init(winW, winH);
    bool loadedBg = false;
    if (!shotMode) {
        wchar_t wallpaperPath[MAX_PATH] = {};
        if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, wallpaperPath, 0) && wallpaperPath[0] != L'\0') {
            loadedBg = blurRenderer.LoadBackgroundImageW(wallpaperPath);
        }
    }
    if (!loadedBg) {
        const std::string bgPath = FindAsset("assets/background.jpg");
        if (!bgPath.empty()) {
            if (!blurRenderer.LoadBackgroundImage(bgPath.c_str())) {
                std::fprintf(stderr, "Could not load background image\n");
            }
        } else {
            std::fprintf(stderr, "background.jpg not found\n");
        }
    }

    // Offscreen target for deterministic screenshots (window size is monitor-bound)
    GLuint shotFBO = 0, shotTex = 0;
    const int shotW = 1200, shotH = 1493;
    if (shotMode) {
        glGenFramebuffers(1, &shotFBO);
        glBindFramebuffer(GL_FRAMEBUFFER, shotFBO);
        glGenTextures(1, &shotTex);
        glBindTexture(GL_TEXTURE_2D, shotTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, shotW, shotH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, shotTex, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        blurRenderer.Resize(shotW, shotH);
    }

    WidgetUI widget;
    widget.Init((float)(shotMode ? shotW : winW), (float)(shotMode ? shotH : winH), !shotMode);

    double lastTime = glfwGetTime();
    int frameIndex = 0;

    // Async background monitor capture so window drag & blur run at 144+ FPS with zero CPU stutter
    std::mutex capMutex;
    std::vector<uint8_t> sharedCapBuf;
    int sharedCapW = 0, sharedCapH = 0;
    bool sharedHasWin = false;
    std::atomic<bool> capDirty{false};
    std::atomic<bool> capStop{false};
    HWND mainHwnd = glfwGetWin32Window(window);

    int monX = 0, monY = 0, monW = 1920, monH = 1080;
    if (GLFWmonitor* mon = glfwGetPrimaryMonitor()) {
        glfwGetMonitorPos(mon, &monX, &monY);
        if (const GLFWvidmode* mode = glfwGetVideoMode(mon)) {
            monW = mode->width;
            monH = mode->height;
        }
    }

    if (!shotMode) {
        std::vector<uint8_t> initBuf;
        int iw = 0, ih = 0;
        if (CaptureMonitorBehind(mainHwnd, monX, monY, monW, monH, initBuf, iw, ih)) {
            blurRenderer.SetBackgroundPixelsBGRA(initBuf.data(), iw, ih);
        }
    }

    std::thread capThread;
    if (!shotMode) {
        capThread = std::thread([&]() {
            std::vector<uint8_t> localBuf;
            while (!capStop.load(std::memory_order_relaxed)) {
                int lw = 0, lh = 0;
                const bool has = CaptureMonitorBehind(mainHwnd, monX, monY, monW, monH, localBuf, lw, lh);
                {
                    std::lock_guard<std::mutex> lk(capMutex);
                    sharedHasWin = has;
                    if (has) {
                        sharedCapBuf.swap(localBuf);
                        sharedCapW = lw;
                        sharedCapH = lh;
                    }
                    capDirty.store(true, std::memory_order_release);
                }
                for (int s = 0; s < 15 && !capStop.load(std::memory_order_relaxed); ++s) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
            }
        });
    }

    HANDLE frameTimer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    constexpr double kTargetFrameSec = 1.0 / 144.0;

    while (!glfwWindowShouldClose(window)) {
        const double frameStart = glfwGetTime();
        glfwPollEvents();

        // Update OS window position BEFORE computing blur UV rect so drag & blur have zero frame lag
        static bool wasDragging = false;
        static int dragOffsetX = 0, dragOffsetY = 0;
        if (!shotMode && widget.IsDragging() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            POINT pt{};
            GetCursorPos(&pt);
            if (!wasDragging) {
                int wx = 0, wy = 0;
                glfwGetWindowPos(window, &wx, &wy);
                dragOffsetX = pt.x - wx;
                dragOffsetY = pt.y - wy;
                wasDragging = true;
            } else {
                SetWindowPos(mainHwnd, nullptr, pt.x - dragOffsetX, pt.y - dragOffsetY,
                             0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        } else {
            wasDragging = false;
        }

        double now = glfwGetTime();
        float dt = (float)(now - lastTime);
        lastTime = now;

        int displayW = 0, displayH = 0;
        glfwGetFramebufferSize(window, &displayW, &displayH);
        if (displayW <= 0 || displayH <= 0) continue;
        if (shotMode) {
            displayW = shotW;
            displayH = shotH;
            glBindFramebuffer(GL_FRAMEBUFFER, shotFBO);
        }

        if (!shotMode) {
            if (capDirty.exchange(false, std::memory_order_acquire)) {
                std::lock_guard<std::mutex> lk(capMutex);
                if (sharedHasWin && !sharedCapBuf.empty()) {
                    blurRenderer.SetBackgroundPixelsBGRA(sharedCapBuf.data(), sharedCapW, sharedCapH);
                } else {
                    blurRenderer.ClearCapturedBackground();
                }
            }

            int wx = 0, wy = 0, ww = 0, wh = 0;
            glfwGetWindowPos(window, &wx, &wy);
            glfwGetWindowSize(window, &ww, &wh);
            blurRenderer.SetScreenRect((float)(wx - monX), (float)(wy - monY), (float)ww, (float)wh,
                                       (float)monW, (float)monH);
        }
        blurRenderer.Resize(displayW, displayH);
        blurRenderer.RenderBackgroundAndBlur((float)now, 1.35f);

        widget.Update(dt);

        const WidgetUI::GlassParams gp = widget.GetGlassParams((float)displayW);
        const ThemePalette pal = widget.GetCurrentPalette();
        blurRenderer.RenderLiquidGlass(gp.cardX, gp.cardY, gp.cardW, gp.cardH,
                                       gp.innerX, gp.innerY, gp.innerW, gp.innerH,
                                       gp.outerR, gp.innerR, gp.seamX, gp.pxScale,
                                       gp.mouseX, gp.mouseY, gp.hoverStrength, gp.alpha, pal);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        if (shotMode) {
            // Render the scene in reference-space regardless of the real window size
            io.DisplaySize = ImVec2((float)shotW, (float)shotH);
            io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
            io.MousePos = ImVec2(-10000.0f, -10000.0f);
        }
        ImGui::NewFrame();

        widget.Render(blurRenderer.GetGlassTexture(), (float)displayW, (float)displayH, fonts);

        static bool wasIconified = false;
        const bool nowIconified = !shotMode && (glfwGetWindowAttrib(window, GLFW_ICONIFIED) != 0);
        if (wasIconified && !nowIconified) {
            widget.OnRestore();
        }
        wasIconified = nowIconified;

        static bool resizeAnimInit = false;
        static ios_anim::SpringFloat animWinH;
        static bool isExpanded = false;
        static int compactH = winH;
        if (!resizeAnimInit) {
            animWinH.response = 0.34f;
            animWinH.dampingFraction = 0.86f;
            animWinH.Reset((float)winH);
            resizeAnimInit = true;
        }

        switch (widget.ConsumeWindowAction()) {
        case WidgetUI::WindowAction::Close:
            glfwSetWindowShouldClose(window, GLFW_TRUE);
            break;
        case WidgetUI::WindowAction::Minimize:
            glfwIconifyWindow(window);
            break;
        case WidgetUI::WindowAction::ToggleMaximize: {
            isExpanded = !isExpanded;
            int workX = 0, workY = 0, workW = 1920, workH = 1080;
            if (GLFWmonitor* mon = glfwGetPrimaryMonitor()) {
                glfwGetMonitorWorkarea(mon, &workX, &workY, &workW, &workH);
            }
            const int targetH = isExpanded ? std::min(720, workH - 60) : compactH;
            animWinH.target = (float)targetH;
            break;
        }
        case WidgetUI::WindowAction::None:
            break;
        }

        if (!shotMode && std::abs(animWinH.value - animWinH.target) > 0.4f) {
            animWinH.Update(dt);
            int workX = 0, workY = 0, workW = 1920, workH = 1080;
            if (GLFWmonitor* mon = glfwGetPrimaryMonitor()) {
                glfwGetMonitorWorkarea(mon, &workX, &workY, &workW, &workH);
            }
            const int newH = std::max(200, (int)std::lround(animWinH.value));
            const int newW = (int)std::lround(newH * (692.0f / 642.0f));
            int curX = 0, curY = 0, curW = 0, curH = 0;
            glfwGetWindowPos(window, &curX, &curY);
            glfwGetWindowSize(window, &curW, &curH);
            if (newW != curW || newH != curH) {
                const int newX = std::clamp(curX + (curW - newW) / 2, workX, workX + workW - newW);
                const int newY = std::clamp(curY + (curH - newH) / 2, workY, workY + workH - newH);
                glfwSetWindowSize(window, newW, newH);
                glfwSetWindowPos(window, newX, newY);
            }
        }

        ImGui::Render();
        if (shotMode) glBindFramebuffer(GL_FRAMEBUFFER, shotFBO);
        glViewport(0, 0, displayW, displayH);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (shotMode && ++frameIndex >= 3) {
            glBindFramebuffer(GL_FRAMEBUFFER, shotFBO);
            const bool ok = SaveFramebufferPNG(shotPath.c_str(), shotW, shotH);
            std::fprintf(stdout, "%s: %s (%dx%d)\n", ok ? "saved" : "failed", shotPath.c_str(), shotW, shotH);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glfwSwapBuffers(window);
            break;
        }

        glfwSwapBuffers(window);

        if (!shotMode) {
            const double elapsed = glfwGetTime() - frameStart;
            const double rem = kTargetFrameSec - elapsed;
            if (rem > 0.0012 && frameTimer) {
                LARGE_INTEGER due{};
                due.QuadPart = -static_cast<LONGLONG>((rem - 0.0008) * 10000000.0);
                SetWaitableTimer(frameTimer, &due, 0, nullptr, nullptr, FALSE);
                WaitForSingleObject(frameTimer, 10);
            }
            while ((glfwGetTime() - frameStart) < kTargetFrameSec) {
                YieldProcessor();
            }
        }
    }

    capStop.store(true, std::memory_order_release);
    if (capThread.joinable()) capThread.join();
    if (frameTimer) CloseHandle(frameTimer);

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
