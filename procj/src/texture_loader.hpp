#pragma once

#include <cstdint>

// Loads an image file (jpg/png) into a GL texture. Returns 0 on failure.
uintptr_t LoadTextureFromFile(const char* path, int* outW, int* outH);
uintptr_t LoadTextureFromFileW(const wchar_t* path, int* outW, int* outH);

// Saves the current GL back buffer (bottom-up) as a PNG.
bool SaveFramebufferPNG(const char* path, int width, int height);
