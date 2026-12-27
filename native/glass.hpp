#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>

struct Box {
    int x, y, w, h;
    bool has(int u, int v) const { return u >= x && u < x + w && v >= y && v < y + h; }
};

// Geometry is rendered through the SDL Vulkan backend. Each concentric band
// bends the backdrop UV a little more as it approaches the polished rim.
class Glass {
    static constexpr int curve = 13, edge = 12, count = 4 * (curve + edge);
    struct Sample {
        float u, v, nx, ny;
    };
    std::array<Sample, count> outline{};
    std::array<SDL_Vertex, 1 + count * 7> vertices{};
    std::array<int, 3 * count + 6 * count * 6> indices{};
    static float unit(float x) { return std::clamp(x, 0.f, 1.f); }
    static float square(float x) { return x * x; }

  public:
    bool deco = true;
    Glass() {
        int pos = 0;
        for (int q = 0; q < 4; q++) {
            float u = q < 2, v = q == 1 || q == 2;
            for (int i = 0; i < curve; i++) {
                float angle = (q - 1 + i / float(curve - 1)) * 1.57079633f;
                outline[pos++] = {u, v, std::cos(angle), std::sin(angle)};
            }
            for (int i = 1; i <= edge; i++) {
                float f = i / float(edge + 1);
                auto next = outline[pos - 1];
                if (q % 2)
                    next.u = q == 1 ? 1 - f : f;
                else
                    next.v = q == 0 ? f : 1 - f;
                outline[pos++] = next;
            }
        }
        pos = 0;
        for (int k = 0; k < 7; k++)
            for (int i = 0; i < count; i++) {
                int a = 1 + k * count + i, b = 1 + k * count + (i + 1) % count;
                if (!k) {
                    for (int ix : {0, a, b})
                        indices[pos++] = ix;
                } else
                    for (int ix : {a - count, a, b, b, b - count, a - count})
                        indices[pos++] = ix;
            }
    }
    enum Kind { Smoke, Hero, Clear, Selected, Ice, Modal, Well }; // Well: a field to type in
    void draw(SDL_Renderer *r, Box b, float radius, Kind kind, SDL_Texture *map, int width, int height,
              float mx, float my, float presence, float hover = 0, bool pressed = false, float opacity = 1) {
        bool hero = kind == Hero, back = kind == Smoke || kind == Modal;
        if (deco) radius = back || hero ? 13.f : 7.f;
        float depth = std::min(11.f, radius * .83f);
        auto point = [&](float x, float y, float nx, float ny, float inset, int band) {
            float u = (x - b.x) / b.w, v = (y - b.y) / b.h;
            float bend = square(unit(1.f - inset / depth));
            float proximity = 0;
            if (presence > 0)
                proximity = presence / (1.f + square((x - mx) / 89.f) + square((y - my) / 89.f));
            float tx = u, ty = v;
            if (back) {
                tx = (x - nx * bend * 16 + (u - .5f) * -5.f) / width;
                ty = (y - ny * bend * 16 + (v - .5f) * -5.f) / height;
            } else if (hero) {
                // Keep the poster focal point fixed on the right across window sizes.
                tx = 1 - ((1 - u) * b.w + nx * bend * 3.f) / 2048.f;
                ty -= ny * bend * 3.f / b.h;
            }
            float diagonal = (u * .7f + v * .3f);
            float spec = square(std::max(0.f, -.6f * nx - .8f * ny)) * (1 - .79f * u) +
                         .6f * square(std::max(0.f, .79f * nx + .61f * ny)) * u;
            float shine = .018f + .045f * (1 - v) + proximity * .045f + spec * bend * .17f;
            SDL_FColor col{1, 1, 1, 1};
            if (map) {
                float brightness =
                    hero ? 1.f : ((kind == Modal ? .68f : .52f) + .34f * bend + .12f * (1 - v));
                col = {brightness, brightness, brightness, hero ? 1.f : .93f};
            } else if (deco) {
                // Planar facets and silver-lavender rims instead of a rounded lens.
                float light = .045f * (1 - v) + .038f * proximity + .035f * spec;
                if (kind == Ice) {
                    float l = .93f - .18f * diagonal + .08f * hover - .18f * pressed;
                    col = {l, l + .01f, 1, 1};
                } else if (kind == Selected) {
                    col = {.26f + light, .25f + light, .51f + light, .94f - .27f * u + .12f * hover};
                } else if (back) {
                    col = {.074f + light, .073f + light, .17f + 1.3f * light, kind == Modal ? .52f : .77f};
                } else if (hero) {
                    col = {.72f, .73f, 1, .07f * spec * bend};
                } else {
                    col = {.58f, .58f, .89f, (pressed ? .33f : .11f + .12f * hover) + light};
                }
                if (band >= 5)
                    col = {.80f, .81f, 1, unit(.28f + .38f * spec + proximity * .42f + .25f * (kind == Ice))};
            } else {
                if (kind == Ice) {
                    col = {.43f + .21f * diagonal + .15f * spec * bend, .93f - .15f * u + .08f * bend,
                           .86f + .13f * u, .98f};
                    // Brighter when hovered, deeper when pressed, always solid.
                    const float lift = pressed ? -.13f : .07f * hover;
                    col.r = unit(col.r + lift);
                    col.g = unit(col.g + lift);
                    col.b = unit(col.b + lift);
                } else if (kind == Selected) {
                    col = {.20f + .24f * u, .81f - .25f * u, .79f + .17f * u,
                           .31f + .14f * (1 - u) + .19f * bend + proximity * .13f};
                } else if (back) {
                    col = {.105f + shine + .068f * (1 - u), .044f + shine + .079f * u,
                           .164f + shine * 1.2f, (kind == Modal ? .50f : .63f) - .32f * bend};
                } else if (hero) {
                    col = {.72f, .88f, 1, .002f + spec * bend * .15f};
                } else {
                    col = {.63f + .17f * spec, .81f, .96f, (pressed ? .26f : .075f + .115f * hover) + shine};
                }
                if (band >= 5) {
                    float a = (back || hero ? .17f : .11f) + .53f * spec + .44f * proximity +
                              .085f * std::cos(9 * u + 5 * v);
                    col = {1 - .42f * u, .61f + .36f * u, .90f, kind == Ice ? .88f : unit(a)};
                }
            }
            col.a *= opacity;
            if (band == 6)
                col.a = 0;
            return SDL_Vertex{{x, y}, col, {unit(tx), unit(ty)}};
        };
        vertices[0] = point(b.x + b.w * .5f, b.y + b.h * .5f, 0, 0, depth, 0);
        float stops[] = {depth, depth * .62f, depth * .36f, depth * .18f, 1.26f, .48f, -.55f};
        for (int k = 0; k < 7; k++) {
            float offset = stops[k];
            int i = 0;
            for (auto p : outline) {
                if (deco) {
                    float d = std::abs(p.nx) + std::abs(p.ny);
                    p.nx /= d;
                    p.ny /= d;
                }
                float x = b.x + radius + (b.w - 2 * radius) * p.u + (radius - offset) * p.nx;
                float y = b.y + radius + (b.h - 2 * radius) * p.v + (radius - offset) * p.ny;
                vertices[1 + k * count + i++] = point(x, y, p.nx, p.ny, offset, k);
            }
        }
        if (!SDL_RenderGeometry(r, map, vertices.data(), vertices.size(), indices.data(), indices.size()))
            SDL_Log("Glass surface: %s", SDL_GetError());
    }
};
