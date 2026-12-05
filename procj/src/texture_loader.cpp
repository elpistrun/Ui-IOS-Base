#include "texture_loader.hpp"

#include <glad/glad.h>
#include "stb_image.h"
#include "stb_image_write.h"

#include <cstdio>
#include <cstring>
#include <vector>

static uintptr_t UploadRgbaTexture(unsigned char* data, int w, int h, int* outW, int* outH) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    stbi_image_free(data);
    if (outW) *outW = w;
    if (outH) *outH = h;
    return static_cast<uintptr_t>(tex);
}

uintptr_t LoadTextureFromFile(const char* path, int* outW, int* outH) {
    int w = 0, h = 0, comp = 0;
    stbi_set_flip_vertically_on_load(0);
    unsigned char* data = stbi_load(path, &w, &h, &comp, 4);
    if (!data) {
        std::fprintf(stderr, "Failed to load image: %s\n", path);
        return 0;
    }
    return UploadRgbaTexture(data, w, h, outW, outH);
}

uintptr_t LoadTextureFromFileW(const wchar_t* path, int* outW, int* outH) {
    if (!path || !*path) return 0;
    FILE* f = _wfopen(path, L"rb");
    if (!f) return 0;
    int w = 0, h = 0, comp = 0;
    stbi_set_flip_vertically_on_load(0);
    unsigned char* data = stbi_load_from_file(f, &w, &h, &comp, 4);
    std::fclose(f);
    if (!data) return 0;
    return UploadRgbaTexture(data, w, h, outW, outH);
}

bool SaveFramebufferPNG(const char* path, int width, int height) {
    if (width <= 0 || height <= 0) return false;
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    // GL reads bottom-up; flip rows for PNG.
    std::vector<unsigned char> flipped(pixels.size());
    const size_t rowBytes = static_cast<size_t>(width) * 4;
    for (int y = 0; y < height; ++y) {
        std::memcpy(flipped.data() + static_cast<size_t>(y) * rowBytes,
                    pixels.data() + static_cast<size_t>(height - 1 - y) * rowBytes,
                    rowBytes);
    }
    return stbi_write_png(path, width, height, 4, flipped.data(), static_cast<int>(rowBytes)) != 0;
}
