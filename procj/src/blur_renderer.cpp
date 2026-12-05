#include "blur_renderer.hpp"
#include "texture_loader.hpp"
#include <glad/glad.h>
#include <cstdio>
#include <algorithm>

static const char* kFullscreenVert = R"(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aUV;
out vec2 vUV;
void main() {
    vUV = aUV;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

// Draws the reference photo with a "cover" fit and a light cinematic grade
// so the scene reads the same way as the reference shot.
static const char* kBackgroundFrag = R"(
#version 330 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uImage;
uniform sampler2D uCapture;
uniform vec2 uImageSize;
uniform vec2 uResolution;
uniform vec2 uWinPos;
uniform vec2 uWinSize;
uniform vec2 uScreenSize;
uniform int uUseRawCapture;

void main() {
    vec2 uv;
    vec2 screenUV;
    float sa;
    if (uScreenSize.x > 0.0 && uScreenSize.y > 0.0) {
        vec2 screenPos = uWinPos + vec2(vUV.x, 1.0 - vUV.y) * uWinSize;
        screenUV = screenPos / uScreenSize;
        uv = screenUV;
        sa = uScreenSize.x / max(uScreenSize.y, 1.0);
    } else {
        screenUV = vec2(vUV.x, 1.0 - vUV.y);
        uv = screenUV;
        sa = uResolution.x / max(uResolution.y, 1.0);
    }
    float ia = uImageSize.x / max(uImageSize.y, 1.0);
    if (sa > ia) {
        uv.y = (uv.y - 0.5) * (ia / sa) + 0.5;
    } else {
        uv.x = (uv.x - 0.5) * (sa / ia) + 0.5;
    }
    vec2 tuv = clamp(uv, vec2(0.0), vec2(1.0));
    vec3 col = texture(uImage, tuv).rgb;

    if (uUseRawCapture != 0) {
        vec2 capUV = clamp(screenUV, vec2(0.0), vec2(1.0));
        vec4 cap = texture(uCapture, capUV);
        col = mix(col, cap.rgb, cap.a);
    }

    FragColor = vec4(col, 1.0);
}
)";

// Dual-Kawase Downsample
static const char* kDownsampleFrag = R"(
#version 330 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uTex;
uniform vec2 uTexelSize;
uniform float uOffset;

void main() {
    vec2 halfpixel = uTexelSize * 0.5 * uOffset;
    vec4 sum = texture(uTex, vUV) * 4.0;
    sum += texture(uTex, vUV - halfpixel);
    sum += texture(uTex, vUV + halfpixel);
    sum += texture(uTex, vUV + vec2(halfpixel.x, -halfpixel.y));
    sum += texture(uTex, vUV - vec2(halfpixel.x, -halfpixel.y));
    FragColor = sum / 8.0;
}
)";

// Dual-Kawase Upsample
static const char* kUpsampleFrag = R"(
#version 330 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uTex;
uniform vec2 uTexelSize;
uniform float uOffset;

void main() {
    vec2 halfpixel = uTexelSize * 0.5 * uOffset;
    vec4 sum = texture(uTex, vUV + vec2(-halfpixel.x * 2.0, 0.0));
    sum += texture(uTex, vUV + vec2(-halfpixel.x, halfpixel.y)) * 2.0;
    sum += texture(uTex, vUV + vec2(0.0, halfpixel.y * 2.0));
    sum += texture(uTex, vUV + vec2(halfpixel.x, halfpixel.y)) * 2.0;
    sum += texture(uTex, vUV + vec2(halfpixel.x * 2.0, 0.0));
    sum += texture(uTex, vUV + vec2(halfpixel.x, -halfpixel.y)) * 2.0;
    sum += texture(uTex, vUV + vec2(0.0, -halfpixel.y * 2.0));
    sum += texture(uTex, vUV + vec2(-halfpixel.x, -halfpixel.y)) * 2.0;
    FragColor = sum / 12.0;
}
)";

// Apple Liquid Glass composite: squircle SDF, edge refraction + chromatic dispersion,
// glass thickness, soft specular sheen, uneven perimeter rim lighting, seamless
// transition to dark tinted glass on the right, and multi-layered soft shadows.
static const char* kGlassFrag = R"(
#version 330 core
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uBgTex;
uniform sampler2D uBlurTex;
uniform sampler2D uBlur3Tex;
uniform vec2 uResolution;
uniform vec4 uCardRect;   // x, y, w, h in top-down pixels
uniform vec4 uInnerRect;  // x, y, w, h in top-down pixels
uniform vec2 uRadii;      // outerR, innerR in pixels
uniform float uSeamX;     // top-down pixel X for smooth left->right glass transition
uniform float uScale;     // pixel scale (k * scale)
uniform vec2 uMouse;      // top-down pixel cursor
uniform float uHover;     // 0..1 smooth hover intensity
uniform float uAlpha;     // 0..1 overall opacity

// Theme-driven Liquid Glass uniforms
uniform vec3 uLeftOuterBase;
uniform vec3 uLeftInnerBase;
uniform vec2 uLeftBlurMix;       // x = outer, y = inner
uniform vec3 uRightBg;
uniform float uThicknessDarken;
uniform vec3 uBevelTint;
uniform vec3 uSheenColor;
uniform float uSheenStrength;
uniform vec3 uRimColor;
uniform vec2 uRimStrength;       // x = outer, y = inner
uniform float uInnerShadowStr;
uniform float uDropShadowScale;
uniform float uLightFactor;

float sdSquircle(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    vec2 qp = max(q, 0.0);
    float corner = pow(pow(qp.x, 4.3) + pow(qp.y, 4.3), 1.0 / 4.3);
    return min(max(q.x, q.y), 0.0) + corner - r;
}

vec2 gradSquircle(vec2 p, vec2 b, float r) {
    const float e = 1.0;
    float dx = sdSquircle(p + vec2(e, 0.0), b, r) - sdSquircle(p - vec2(e, 0.0), b, r);
    float dy = sdSquircle(p + vec2(0.0, e), b, r) - sdSquircle(p - vec2(0.0, e), b, r);
    float len = length(vec2(dx, dy));
    return len > 1e-4 ? vec2(dx, dy) / len : vec2(0.0, -1.0);
}

void main() {
    vec2 px = vec2(vUV.x * uResolution.x, (1.0 - vUV.y) * uResolution.y);
    float s = max(uScale, 0.25);

    vec2 cardCenter = uCardRect.xy + uCardRect.zw * 0.5;
    vec2 cardHalf = uCardRect.zw * 0.5;
    vec2 pCard = px - cardCenter;
    float dOuter = sdSquircle(pCard, cardHalf, uRadii.x);

    // Multi-layered soft drop shadows outside the outer squircle (fade cleanly to 0 before window edges)
    if (dOuter > 0.0) {
        float dDrop1 = sdSquircle(pCard - vec2(0.0, 2.0 * s), cardHalf, uRadii.x);
        float dDrop2 = sdSquircle(pCard - vec2(0.0, 4.5 * s), cardHalf, uRadii.x);
        float shContact = exp(-max(dOuter, 0.0) / (2.2 * s)) * 0.24 * uDropShadowScale;
        float shMid     = exp(-max(dDrop1, 0.0) / (5.5 * s)) * 0.20 * uDropShadowScale;
        float shAmbient = exp(-max(dDrop2, 0.0) / (10.0 * s)) * 0.14 * uDropShadowScale;
        float edgeDist = min(min(px.x, uResolution.x - px.x), min(px.y, uResolution.y - px.y));
        float windowFade = smoothstep(0.0, 9.0 * s, edgeDist) * (1.0 - smoothstep(4.0 * s, 16.0 * s, dOuter));
        float shA = clamp((shContact + shMid + shAmbient) * windowFade * uAlpha, 0.0, 0.55);
        float outerEdge = smoothstep(0.0, 1.2, dOuter);
        FragColor = vec4(0.0, 0.0, 0.0, shA * outerEdge);
        return;
    }

    float cardMask = smoothstep(0.9, -0.9, dOuter);
    vec2 nOuter = gradSquircle(pCard, cardHalf, uRadii.x);

    vec2 innerCenter = uInnerRect.xy + uInnerRect.zw * 0.5;
    vec2 innerHalf = uInnerRect.zw * 0.5;
    vec2 pInner = px - innerCenter;
    float dInner = sdSquircle(pInner, innerHalf, uRadii.y);
    float innerMask = smoothstep(0.9, -0.9, dInner);
    vec2 nInner = gradSquircle(pInner, innerHalf, uRadii.y);

    // Delicate optical refraction at outer contour only (no refraction on inner Reminders panel)
    float outerBevel = smoothstep(-16.0 * s, 0.0, dOuter);

    vec2 refractPx = -nOuter * (outerBevel * outerBevel * 9.0 * s);
    vec2 sampleUV = clamp(vUV + vec2(refractPx.x / uResolution.x, -refractPx.y / uResolution.y),
                          vec2(0.002), vec2(0.998));
    vec2 dispUV = (nOuter * (outerBevel * outerBevel * 1.35 * s)) / uResolution;
    dispUV.y = -dispUV.y;

    vec3 blurMed = vec3(
        texture(uBlurTex, clamp(sampleUV + dispUV, 0.002, 0.998)).r,
        texture(uBlurTex, sampleUV).g,
        texture(uBlurTex, clamp(sampleUV - dispUV, 0.002, 0.998)).b
    );
    vec3 blurDeep = vec3(
        texture(uBlur3Tex, clamp(sampleUV + dispUV * 0.5, 0.002, 0.998)).r,
        texture(uBlur3Tex, sampleUV).g,
        texture(uBlur3Tex, clamp(sampleUV - dispUV * 0.5, 0.002, 0.998)).b
    );

    // Left glass material (bright frosted liquid glass + inner deeper glass sheet)
    vec3 leftOuterGlass = mix(blurMed, blurDeep, 0.55) * uLeftBlurMix.x + uLeftOuterBase;
    vec3 leftInnerGlass = blurDeep * uLeftBlurMix.y + uLeftInnerBase;
    vec3 leftCol = mix(leftOuterGlass, leftInnerGlass, innerMask * 0.85);

    // Subtle glass thickness darkening + localized bevel sheen (avoid flat horizontal edge bands)
    vec2 localUV = (px - uCardRect.xy) / max(uCardRect.zw, vec2(1.0));
    float cornerFocusTL = exp(-length(localUV - vec2(0.06, 0.06)) * 2.4);
    float cornerFocusBR = exp(-length(localUV - vec2(0.94, 0.94)) * 2.6);
    float localFocus = clamp(0.28 + 0.72 * (cornerFocusTL + cornerFocusBR * 0.65), 0.0, 1.0);

    float thickness = outerBevel * 0.12;
    leftCol *= (1.0 - thickness * uThicknessDarken);
    leftCol += uBevelTint * (outerBevel * outerBevel * 0.28 * localFocus);

    // Right panel: clean solid theme panel (zero blur/bleed-through behind calendar numbers)
    float rightMix = smoothstep(uSeamX - 36.0 * s, uSeamX + 8.0 * s, px.x);
    vec3 rightTintedGlass = uRightBg;
    float glassAlpha = 1.0;
    vec3 glassCol = mix(leftCol, rightTintedGlass, rightMix);

    // Local soft specular sheen + interactive cursor hover bloom on glass
    float sheen = exp(-dot(localUV - vec2(0.14, 0.12), localUV - vec2(0.14, 0.12)) * 9.5);
    glassCol += uSheenColor * (sheen * uSheenStrength * (1.0 - 0.65 * rightMix));

    float distMouse = length(px - uMouse);
    float hoverGlow = exp(-distMouse / (135.0 * s)) * 0.09 * uHover * (1.0 - 0.45 * rightMix);
    glassCol += uSheenColor * hoverGlow;

    // Localized directional perimeter rim lighting (concentrated near corners, no harsh horizontal stripes)
    vec2 lightDir = normalize(vec2(-0.62, -0.78));
    float outerRimBand = smoothstep(1.35 * s, 0.0, abs(dOuter + 0.70 * s));
    float outerLight = 0.04 + 0.28 * pow(max(dot(nOuter, lightDir), 0.0), 3.0) * (0.45 + 0.55 * cornerFocusTL)
                            + 0.12 * pow(max(dot(nOuter, -lightDir), 0.0), 3.2) * (0.45 + 0.55 * cornerFocusBR);
    glassCol += uRimColor * (outerRimBand * outerLight * uRimStrength.x * (1.0 - 0.35 * rightMix));

    // In light mode, add a delicate subtle dark edge contour on the right panel so light card separates cleanly
    float lightOutline = outerRimBand * uLightFactor * rightMix * 0.12;
    glassCol = mix(glassCol, vec3(0.0), lightOutline);

    float innerRimBand = smoothstep(1.15 * s, 0.0, abs(dInner + 0.60 * s)) * (1.0 - rightMix * 0.75);
    float innerLight = 0.03 + 0.15 * pow(max(dot(nInner, lightDir), 0.0), 2.8) * (0.50 + 0.50 * cornerFocusTL)
                            + 0.06 * pow(max(dot(nInner, -lightDir), 0.0), 3.0) * (0.50 + 0.50 * cornerFocusBR);
    glassCol += uRimColor * (innerRimBand * innerLight * uRimStrength.y);

    // Subtle inner contact shadow just outside inner sheet
    float innerShadow = exp(-max(dInner, 0.0) / (5.5 * s)) * step(0.0, dInner) * (1.0 - rightMix) * uInnerShadowStr;
    glassCol *= (1.0 - innerShadow);

    FragColor = vec4(glassCol, glassAlpha * cardMask * uAlpha);
}
)";

BlurRenderer::~BlurRenderer() {
    DestroyFBOs();
    if (m_quadVAO) glDeleteVertexArrays(1, &m_quadVAO);
    if (m_quadVBO) glDeleteBuffers(1, &m_quadVBO);
    if (m_bgProg) glDeleteProgram(m_bgProg);
    if (m_downProg) glDeleteProgram(m_downProg);
    if (m_upProg) glDeleteProgram(m_upProg);
    if (m_glassProg) glDeleteProgram(m_glassProg);
    if (m_bgImageTex) glDeleteTextures(1, &m_bgImageTex);
    if (m_captureTex) glDeleteTextures(1, &m_captureTex);
}

unsigned int BlurRenderer::CompileShader(unsigned int type, const char* src) {
    unsigned int shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    int ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader compile error: %s\n", log);
    }
    return shader;
}

unsigned int BlurRenderer::LinkProgram(const char* vertSrc, const char* fragSrc) {
    unsigned int vs = CompileShader(GL_VERTEX_SHADER, vertSrc);
    unsigned int fs = CompileShader(GL_FRAGMENT_SHADER, fragSrc);
    unsigned int prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

bool BlurRenderer::LoadBackgroundImage(const char* path) {
    int w = 0, h = 0;
    uintptr_t tex = LoadTextureFromFile(path, &w, &h);
    if (!tex) return false;
    if (m_bgImageTex) glDeleteTextures(1, &m_bgImageTex);
    m_bgImageTex = static_cast<unsigned int>(tex);
    m_imgW = w;
    m_imgH = h;
    return true;
}

bool BlurRenderer::LoadBackgroundImageW(const wchar_t* path) {
    int w = 0, h = 0;
    uintptr_t tex = LoadTextureFromFileW(path, &w, &h);
    if (!tex) return false;
    if (m_bgImageTex) glDeleteTextures(1, &m_bgImageTex);
    m_bgImageTex = static_cast<unsigned int>(tex);
    m_imgW = w;
    m_imgH = h;
    return true;
}

void BlurRenderer::SetScreenRect(float winX, float winY, float winW, float winH, float screenW, float screenH) {
    m_winX = winX;
    m_winY = winY;
    m_winW = winW;
    m_winH = winH;
    m_screenW = screenW;
    m_screenH = screenH;
}

void BlurRenderer::SetBackgroundPixelsBGRA(const unsigned char* bgra, int w, int h) {
    if (!bgra || w <= 0 || h <= 0) return;
    if (!m_captureTex) {
        glGenTextures(1, &m_captureTex);
        glBindTexture(GL_TEXTURE_2D, m_captureTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
        glBindTexture(GL_TEXTURE_2D, m_captureTex);
    }
    if (w != m_capW || h != m_capH) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, bgra);
        m_capW = w;
        m_capH = h;
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, bgra);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    m_hasCapture = true;
}

void BlurRenderer::ClearCapturedBackground() {
    m_hasCapture = false;
}

bool BlurRenderer::Init(int width, int height) {
    float quadVertices[] = {
        // pos        // uv
        -1.0f,  1.0f, 0.0f, 1.0f,
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
        -1.0f,  1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f
    };

    glGenVertexArrays(1, &m_quadVAO);
    glGenBuffers(1, &m_quadVBO);
    glBindVertexArray(m_quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glBindVertexArray(0);

    m_bgProg = LinkProgram(kFullscreenVert, kBackgroundFrag);
    m_downProg = LinkProgram(kFullscreenVert, kDownsampleFrag);
    m_upProg = LinkProgram(kFullscreenVert, kUpsampleFrag);
    m_glassProg = LinkProgram(kFullscreenVert, kGlassFrag);

    CreateFBOs(width, height);
    return true;
}

static void CreateColorFBO(unsigned int& fbo, unsigned int& tex, int w, int h) {
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void BlurRenderer::CreateFBOs(int width, int height) {
    m_width = std::max(width, 1);
    m_height = std::max(height, 1);

    CreateColorFBO(m_bgFBO, m_bgTex, m_width, m_height);
    CreateColorFBO(m_blurFBO, m_blurTex, m_width, m_height);
    CreateColorFBO(m_blur2FBO, m_blur2Tex, m_width, m_height);
    CreateColorFBO(m_blur3FBO, m_blur3Tex, m_width, m_height);
    CreateColorFBO(m_glassFBO, m_glassTex, m_width, m_height);

    int w = m_width;
    int h = m_height;
    for (int i = 0; i < MIP_COUNT; ++i) {
        w = std::max(w / 2, 1);
        h = std::max(h / 2, 1);
        m_mipW[i] = w;
        m_mipH[i] = h;
        CreateColorFBO(m_mipFBO[i], m_mipTex[i], w, h);
    }
}

void BlurRenderer::DestroyFBOs() {
    if (m_bgFBO) { glDeleteFramebuffers(1, &m_bgFBO); m_bgFBO = 0; }
    if (m_bgTex) { glDeleteTextures(1, &m_bgTex); m_bgTex = 0; }
    if (m_blurFBO) { glDeleteFramebuffers(1, &m_blurFBO); m_blurFBO = 0; }
    if (m_blurTex) { glDeleteTextures(1, &m_blurTex); m_blurTex = 0; }
    if (m_blur2FBO) { glDeleteFramebuffers(1, &m_blur2FBO); m_blur2FBO = 0; }
    if (m_blur2Tex) { glDeleteTextures(1, &m_blur2Tex); m_blur2Tex = 0; }
    if (m_blur3FBO) { glDeleteFramebuffers(1, &m_blur3FBO); m_blur3FBO = 0; }
    if (m_blur3Tex) { glDeleteTextures(1, &m_blur3Tex); m_blur3Tex = 0; }
    if (m_glassFBO) { glDeleteFramebuffers(1, &m_glassFBO); m_glassFBO = 0; }
    if (m_glassTex) { glDeleteTextures(1, &m_glassTex); m_glassTex = 0; }
    for (int i = 0; i < MIP_COUNT; ++i) {
        if (m_mipFBO[i]) { glDeleteFramebuffers(1, &m_mipFBO[i]); m_mipFBO[i] = 0; }
        if (m_mipTex[i]) { glDeleteTextures(1, &m_mipTex[i]); m_mipTex[i] = 0; }
    }
}

void BlurRenderer::Resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == m_width && height == m_height) return;
    DestroyFBOs();
    CreateFBOs(width, height);
}

// Runs one Dual-Kawase down/up chain: srcTex -> dstFBO through the shared mip chain.
void BlurRenderer::KawaseChain(unsigned int srcTex, unsigned int dstFBO, float blurRadius, float finalOffsetScale) {
    glUseProgram(m_downProg);
    glUniform1f(glGetUniformLocation(m_downProg, "uOffset"), blurRadius);
    unsigned int tex = srcTex;
    int w = m_width, h = m_height;

    for (int i = 0; i < MIP_COUNT; ++i) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_mipFBO[i]);
        glViewport(0, 0, m_mipW[i], m_mipH[i]);
        glBindTexture(GL_TEXTURE_2D, tex);
        glUniform2f(glGetUniformLocation(m_downProg, "uTexelSize"), 1.0f / w, 1.0f / h);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        tex = m_mipTex[i];
        w = m_mipW[i];
        h = m_mipH[i];
    }

    glUseProgram(m_upProg);
    glUniform1f(glGetUniformLocation(m_upProg, "uOffset"), blurRadius);
    for (int i = MIP_COUNT - 2; i >= 0; --i) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_mipFBO[i]);
        glViewport(0, 0, m_mipW[i], m_mipH[i]);
        glBindTexture(GL_TEXTURE_2D, tex);
        glUniform2f(glGetUniformLocation(m_upProg, "uTexelSize"), 1.0f / w, 1.0f / h);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        tex = m_mipTex[i];
        w = m_mipW[i];
        h = m_mipH[i];
    }

    glUniform1f(glGetUniformLocation(m_upProg, "uOffset"), blurRadius * finalOffsetScale);
    glBindFramebuffer(GL_FRAMEBUFFER, dstFBO);
    glViewport(0, 0, m_width, m_height);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform2f(glGetUniformLocation(m_upProg, "uTexelSize"), 1.0f / w, 1.0f / h);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void BlurRenderer::RenderBackgroundAndBlur(float timeSeconds, float blurRadius) {
    (void)timeSeconds;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glBindVertexArray(m_quadVAO);

    // 1. Draw the photo background into the background FBO
    glBindFramebuffer(GL_FRAMEBUFFER, m_bgFBO);
    glViewport(0, 0, m_width, m_height);
    glUseProgram(m_bgProg);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_bgImageTex);
    glUniform1i(glGetUniformLocation(m_bgProg, "uImage"), 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_hasCapture ? m_captureTex : m_bgImageTex);
    glUniform1i(glGetUniformLocation(m_bgProg, "uCapture"), 1);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(m_bgProg, "uUseRawCapture"), m_hasCapture ? 1 : 0);
    glUniform2f(glGetUniformLocation(m_bgProg, "uImageSize"), (float)m_imgW, (float)m_imgH);
    glUniform2f(glGetUniformLocation(m_bgProg, "uResolution"), (float)m_width, (float)m_height);
    glUniform2f(glGetUniformLocation(m_bgProg, "uWinPos"), m_winX, m_winY);
    glUniform2f(glGetUniformLocation(m_bgProg, "uWinSize"), m_winW, m_winH);
    glUniform2f(glGetUniformLocation(m_bgProg, "uScreenSize"), m_screenW, m_screenH);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // 2 + 3. First Dual-Kawase chain: backdrop -> blurred backdrop
    KawaseChain(m_bgTex, m_blurFBO, blurRadius, 1.0f);

    // 4. Second chain on top of the blurred backdrop: stacked frosted material
    KawaseChain(m_blurTex, m_blur2FBO, blurRadius * 1.45f, 1.0f);

    // 5. Third chain: the innermost sheet of glass is the softest one (blur on blur on blur)
    KawaseChain(m_blur2Tex, m_blur3FBO, blurRadius * 0.85f, 1.0f);

    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void BlurRenderer::RenderLiquidGlass(float cardX, float cardY, float cardW, float cardH,
                                     float innerX, float innerY, float innerW, float innerH,
                                     float outerR, float innerR, float seamX, float pxScale,
                                     float mouseX, float mouseY, float hoverStrength, float alpha,
                                     const ThemePalette& theme) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glBindVertexArray(m_quadVAO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_glassFBO);
    glViewport(0, 0, m_width, m_height);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(m_glassProg);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_bgTex);
    glUniform1i(glGetUniformLocation(m_glassProg, "uBgTex"), 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_blurTex);
    glUniform1i(glGetUniformLocation(m_glassProg, "uBlurTex"), 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_blur3Tex);
    glUniform1i(glGetUniformLocation(m_glassProg, "uBlur3Tex"), 2);

    glActiveTexture(GL_TEXTURE0);

    glUniform2f(glGetUniformLocation(m_glassProg, "uResolution"), (float)m_width, (float)m_height);
    glUniform4f(glGetUniformLocation(m_glassProg, "uCardRect"), cardX, cardY, cardW, cardH);
    glUniform4f(glGetUniformLocation(m_glassProg, "uInnerRect"), innerX, innerY, innerW, innerH);
    glUniform2f(glGetUniformLocation(m_glassProg, "uRadii"), outerR, innerR);
    glUniform1f(glGetUniformLocation(m_glassProg, "uSeamX"), seamX);
    glUniform1f(glGetUniformLocation(m_glassProg, "uScale"), pxScale);
    glUniform2f(glGetUniformLocation(m_glassProg, "uMouse"), mouseX, mouseY);
    glUniform1f(glGetUniformLocation(m_glassProg, "uHover"), hoverStrength);
    glUniform1f(glGetUniformLocation(m_glassProg, "uAlpha"), alpha);

    glUniform3f(glGetUniformLocation(m_glassProg, "uLeftOuterBase"),
                theme.glassLeftOuterBase.r, theme.glassLeftOuterBase.g, theme.glassLeftOuterBase.b);
    glUniform3f(glGetUniformLocation(m_glassProg, "uLeftInnerBase"),
                theme.glassLeftInnerBase.r, theme.glassLeftInnerBase.g, theme.glassLeftInnerBase.b);
    glUniform2f(glGetUniformLocation(m_glassProg, "uLeftBlurMix"),
                theme.glassLeftOuterBlurMix, theme.glassLeftInnerBlurMix);
    glUniform3f(glGetUniformLocation(m_glassProg, "uRightBg"),
                theme.glassRightBg.r, theme.glassRightBg.g, theme.glassRightBg.b);
    glUniform1f(glGetUniformLocation(m_glassProg, "uThicknessDarken"), theme.glassThicknessDarken);
    glUniform3f(glGetUniformLocation(m_glassProg, "uBevelTint"),
                theme.glassBevelTint.r, theme.glassBevelTint.g, theme.glassBevelTint.b);
    glUniform3f(glGetUniformLocation(m_glassProg, "uSheenColor"),
                theme.glassSheenColor.r, theme.glassSheenColor.g, theme.glassSheenColor.b);
    glUniform1f(glGetUniformLocation(m_glassProg, "uSheenStrength"), theme.glassSheenStrength);
    glUniform3f(glGetUniformLocation(m_glassProg, "uRimColor"),
                theme.glassRimColor.r, theme.glassRimColor.g, theme.glassRimColor.b);
    glUniform2f(glGetUniformLocation(m_glassProg, "uRimStrength"),
                theme.glassRimOuterStrength, theme.glassRimInnerStrength);
    glUniform1f(glGetUniformLocation(m_glassProg, "uInnerShadowStr"), theme.glassInnerShadowStrength);
    glUniform1f(glGetUniformLocation(m_glassProg, "uDropShadowScale"), theme.glassDropShadowScale);
    glUniform1f(glGetUniformLocation(m_glassProg, "uLightFactor"), theme.lightFactor);

    glDrawArrays(GL_TRIANGLES, 0, 6);

    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
