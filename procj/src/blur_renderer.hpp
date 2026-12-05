#pragma once

#include "theme_manager.hpp"
#include <cstdint>

class BlurRenderer {
public:
    BlurRenderer() = default;
    ~BlurRenderer();

    bool Init(int width, int height);
    bool LoadBackgroundImage(const char* path);
    bool LoadBackgroundImageW(const wchar_t* path);
    void SetScreenRect(float winX, float winY, float winW, float winH, float screenW, float screenH);
    void SetBackgroundPixelsBGRA(const unsigned char* bgra, int w, int h);
    void ClearCapturedBackground();
    void Resize(int width, int height);
    void RenderBackgroundAndBlur(float timeSeconds, float blurRadius = 2.5f);
    void RenderLiquidGlass(float cardX, float cardY, float cardW, float cardH,
                           float innerX, float innerY, float innerW, float innerH,
                           float outerR, float innerR, float seamX, float pxScale,
                           float mouseX, float mouseY, float hoverStrength, float alpha,
                           const ThemePalette& theme);

    // Returns OpenGL texture IDs castable to ImTextureID
    uintptr_t GetBackgroundTexture() const { return static_cast<uintptr_t>(m_bgTex); }
    uintptr_t GetBlurredTexture() const { return static_cast<uintptr_t>(m_blurTex); }
    // Blur of the already blurred backdrop (second frosted layer)
    uintptr_t GetBlurredTexture2() const { return static_cast<uintptr_t>(m_blur2Tex); }
    uintptr_t GetBlurredTexture3() const { return static_cast<uintptr_t>(m_blur3Tex); }
    uintptr_t GetGlassTexture() const { return static_cast<uintptr_t>(m_glassTex); }

    int GetWidth() const { return m_width; }
    int GetHeight() const { return m_height; }

private:
    void CreateFBOs(int width, int height);
    void DestroyFBOs();
    void KawaseChain(unsigned int srcTex, unsigned int dstFBO, float blurRadius, float finalOffsetScale);
    unsigned int CompileShader(unsigned int type, const char* src);
    unsigned int LinkProgram(const char* vertSrc, const char* fragSrc);

    int m_width = 0;
    int m_height = 0;

    unsigned int m_quadVAO = 0;
    unsigned int m_quadVBO = 0;

    unsigned int m_bgProg = 0;
    unsigned int m_downProg = 0;
    unsigned int m_upProg = 0;
    unsigned int m_glassProg = 0;

    unsigned int m_bgFBO = 0;
    unsigned int m_bgTex = 0;

    static constexpr int MIP_COUNT = 2;
    unsigned int m_mipFBO[MIP_COUNT] = {};
    unsigned int m_mipTex[MIP_COUNT] = {};
    int m_mipW[MIP_COUNT] = {};
    int m_mipH[MIP_COUNT] = {};

    unsigned int m_blurFBO = 0;
    unsigned int m_blurTex = 0;

    unsigned int m_blur2FBO = 0;
    unsigned int m_blur2Tex = 0;
    unsigned int m_blur3FBO = 0;
    unsigned int m_blur3Tex = 0;
    unsigned int m_glassFBO = 0;
    unsigned int m_glassTex = 0;

    unsigned int m_bgImageTex = 0;
    int m_imgW = 1;
    int m_imgH = 1;

    unsigned int m_captureTex = 0;
    int m_capW = 0;
    int m_capH = 0;
    bool m_hasCapture = false;

    float m_winX = 0.0f;
    float m_winY = 0.0f;
    float m_winW = 0.0f;
    float m_winH = 0.0f;
    float m_screenW = 0.0f;
    float m_screenH = 0.0f;
};
