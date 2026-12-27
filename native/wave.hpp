#pragma once
#include "demo.hpp"
#include <cmath>
#include <ft2build.h>
#include FT_FREETYPE_H

// A tiny ASCII texture atlas allows the entire field to be submitted in one batch.
class WaveField {
    SDL_Texture *atlas{};
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    static constexpr char symbols[] = ".:-=+*0123456789#%@";
    static constexpr int count = sizeof(symbols) - 1;
    void prepare(SDL_Renderer *r, FT_Face face) {
        const int width = count * 18;
        std::vector<Uint32> pixels(width * 24, 0x00ffffff);
        FT_Set_Pixel_Sizes(face, 0, 19);
        for (int i = 0; i < count; i++) {
            FT_Load_Char(face, symbols[i], FT_LOAD_RENDER);
            auto glyph = face->glyph;
            auto &bitmap = glyph->bitmap;
            for (unsigned y = 0; y < bitmap.rows; y++)
                for (unsigned x = 0; x < bitmap.width; x++) {
                    int dx = i * 18 + (18 - int(bitmap.width)) / 2 + x, dy = 18 - glyph->bitmap_top + y;
                    if (dx >= 0 && dx < width && dy >= 0 && dy < 24)
                        pixels[dy * width + dx] |= Uint32(bitmap.buffer[y * bitmap.pitch + x]) << 24;
                }
        }
        atlas = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, width, 24);
        if (!atlas || !SDL_UpdateTexture(atlas, nullptr, pixels.data(), width * 4))
            throw std::runtime_error(SDL_GetError());
        SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_ADD);
    }

  public:
    ~WaveField() { SDL_DestroyTexture(atlas); }
    void draw(SDL_Renderer *r, FT_Face f, int x, int y, int width, double time) {
        if (!atlas)
            prepare(r, f);
        vertices.clear();
        indices.clear();
        float t = float(std::fmod(time, 40.0) * .31415926536);
        for (int col = 0; col * 7 + 10 < width; col++) {
            float k = col * 7.f / width;
            float u = k * 12.56637f;
            // Pull the surface into the bright disk without covering the shadow.
            float inflow = std::clamp((k - .44f) / .56f, 0.f, 1.f);
            inflow = inflow * inflow * (3.f - 2.f * inflow);
            float fade = std::min({1.f, 7 * k, 10 * (1 - k)});
            for (int row = 0; row < 13; row++) {
                float v = row / 12.f;
                float height = 90 + 39 * v + 29 * std::sin(u - 2 * t + 3.8f * v) +
                               13.63f * std::cos(.5f * u + 3 * t - 4 * v);
                float light = .5f + .5f * std::sin(u + 3.8f * v - 2 * t + 1.2f);
                float glow = (.38f + .56f * light + .19f * std::cos(v * 12.f)) * fade;
                int a = (col * 31 + row * 13 + int(time * 3 + col * .17f)) % 10;
                int symbol = glow < .19f ? 0 : glow < .36f ? 1 + a % 4 : glow < .84f ? 6 + a : 16 + a % 3;
                float l = float(symbol) / count, h = float(symbol + 1) / count;
                float left = x + col * 7.f;
                float orbit = 129.f + (.11f * (1 - k) * width);
                float top = y + height + (orbit - height) * inflow * .91f;
                SDL_FColor c{.18f + .55f * light, .66f + .31f * light, 1.f, std::min(.81f, glow * .78f)};
                c.r += (1.f - c.r) * inflow;
                c.g += (.76f - c.g) * inflow;
                c.b -= .56f * inflow;
                c.a *= 1.f - .39f * inflow;
                int n = vertices.size();
                vertices.insert(vertices.end(), {{{left, top}, c, {l, 0}},
                                                 {{left + 9, top}, c, {h, 0}},
                                                 {{left + 9, top + 12}, c, {h, 1}},
                                                 {{left, top + 12}, c, {l, 1}}});
                for (int j : {0, 1, 2, 0, 2, 3})
                    indices.push_back(n + j);
            }
        }
        SDL_RenderGeometry(r, atlas, vertices.data(), vertices.size(), indices.data(), indices.size());
    }
};
