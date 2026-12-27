#include "demo.hpp"
#include "conversations.hpp"
#include <ctime>
#include <cctype>
#include <cstring>
#include <functional>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <cmath>
#include <map>
using Color = unsigned;
constexpr Color fg = 0xf6f5ff;
#include "glass.hpp"
struct Glyph {
    SDL_Texture *t;
    int x, y, w, h, advance;
};
class Native : public UI {
    FT_Library ft{};
    FT_Face face[4]{}; // Regular, bold, display, mono
    Color dim{}, ice{}, accent{};
    string art;
    void setStyle() {
        glass.deco = !s.jupiter;
        art = s.jupiter ? "visions/jupiter/" : "visions/pso/";
        dim = s.jupiter ? 0xd0c4db : 0xb3b9ce;
        ice = s.jupiter ? 0x88e7e0 : 0xc5c8ff;
        accent = s.jupiter ? 0xffb6d7 : 0xe2e2fc;
    }
    std::map<long, Glyph> glyphs;
    std::map<string, SDL_Texture *> images;
    std::vector<std::pair<Box, int>> hits;
    int mx = -1, my = -1, pressed = 0;
    int hitModal = 0;
    bool hand = false, drawingBackdrop = false;
    SDL_Cursor *pointer = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
    void color(Color c, int a = 255) { SDL_SetRenderDrawColor(r, c >> 16, c >> 8, c, a); }
    void rect(Box b, Color c, int radius = 0, int alpha = 255) {
        if (radius < 1) {
            color(c, alpha);
            SDL_FRect f{float(b.x), float(b.y), float(b.w), float(b.h)};
            SDL_RenderFillRect(r, &f);
            return;
        }
        // Use a one-pixel alpha ramp to smooth the edges.
        SDL_FColor col{(c >> 16) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, alpha / 255.f};
        SDL_Vertex vs[81]{};
        int ix[360];
        int n = 0;
        vs[0] = {{b.x + b.w * .5f, b.y + b.h * .5f}, col, {}};
        for (int i = 0; i < 40; i++) {
            int q = i / 10;
            float theta = (q - 1 + i % 10 / 9.f) * 1.57079633f;
            float x = b.x + (q == 0 || q == 1 ? b.w - radius : radius),
                  y = b.y + (q == 1 || q == 2 ? b.h - radius : radius);
            int u = 1 + 2 * i, v = 1 + 2 * ((i + 1) % 40);
            for (int k = 0; k < 2; k++) {
                float rr = radius - .5f + k;
                vs[u + k] = {{x + rr * std::cos(theta), y + rr * std::sin(theta)}, col, {}};
                if (k)
                    vs[u + k].color.a = 0;
            }
            for (int a : {0, u, v, u, v, v + 1, u, v + 1, u + 1})
                ix[n++] = a;
        }
        SDL_RenderGeometry(r, nullptr, vs, 81, ix, n);
    }
    SDL_Texture *texture(const string &name) {
        auto &t = images[name];
        if (!t) {
            auto png = SDL_LoadPNG(("assets/" + name + ".png").c_str());
            if (!png)
                throw std::runtime_error(name);
            t = SDL_CreateTextureFromSurface(r, png);
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
            SDL_DestroySurface(png);
        }
        return t;
    }
    void image(const string &name, int x, int y, int w = 19, int h = 19) {
        auto t = texture(name);
        SDL_FRect d{float(x), float(y), float(w), float(h)};
        SDL_RenderTexture(r, t, nullptr, &d);
    }
    Glyph &glyph(Uint32 ch, int size, int font) {
        long key = ch + ((long)(4 * size + font) << 22);
        if (glyphs.contains(key))
            return glyphs.at(key);
        auto f = face[font];
        FT_Set_Pixel_Sizes(f, 0, size);
        FT_Load_Char(f, ch, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT);
        auto g = f->glyph;
        auto b = g->bitmap;
        SDL_Texture *t = nullptr;
        if (b.width && b.rows) {
            std::vector<Uint32> data(b.width * b.rows);
            for (unsigned y = 0; y < b.rows; y++)
                for (unsigned x = 0; x < b.width; x++)
                    data[y * b.width + x] = 0xffffffu | (Uint32(b.buffer[y * b.pitch + x]) << 24);
            t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, b.width, b.rows);
            SDL_UpdateTexture(t, nullptr, data.data(), b.width * 4);
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        }
        return glyphs[key] = {t,           g->bitmap_left,        g->bitmap_top, int(b.width),
                              int(b.rows), int(g->advance.x >> 6)};
    }
    void text(string str, int x, int cy, int sz = 14, Color c = fg, int font = 0, int align = 0) {
        auto ptr = str.c_str();
        if (align) {
            int width = 0;
            while (*ptr)
                width += glyph(SDL_StepUTF8(&ptr, nullptr), sz, font).advance;
            x -= width / align;
            ptr = str.c_str();
        }
        while (*ptr) {
            auto &g = glyph(SDL_StepUTF8(&ptr, nullptr), sz, font);
            if (g.t) {
                SDL_SetTextureColorMod(g.t, c >> 16, c >> 8, c);
                SDL_FRect d{float(x + g.x), float(cy + std::round(sz * .36) - g.y), float(g.w), float(g.h)};
                SDL_RenderTexture(r, g.t, nullptr, &d);
            }
            x += g.advance;
        }
    }
    void heading(string label, int x, int y, int size) {
        // Keep body copy at full width; only display type is tracked and condensed.
        const bool deco = !s.jupiter;
        const int px = deco ? size + 2 : size;
        const float scale = deco ? .76f : 1.f;
        if (deco)
            for (auto &c : label) c = std::toupper((unsigned char)c);
        float left = x;
        auto ptr = label.c_str();
        while (*ptr) {
            auto &g = glyph(SDL_StepUTF8(&ptr, nullptr), px, deco ? 0 : 2);
            if (g.t) {
                Color c = deco ? fg : 0xffdeed;
                SDL_SetTextureColorMod(g.t, c >> 16, c >> 8, c);
                SDL_FRect dst{left + g.x * scale, float(y + std::round(px * .35) - g.y), g.w * scale, float(g.h)};
                SDL_RenderTexture(r, g.t, nullptr, &dst);
            }
            left += g.advance * scale + (deco ? 1.45f : 0.f);
        }
    }
    void switchButton(Box b) {
        bool hot = hit(b, SwitchTheme);
        surface(b, 20, Glass::Clear, hot, pressed == SwitchTheme);
        int cx = b.x + 24, cy = b.y + 20;
        for (int sign : {-1, 1}) {
            rect({cx - 8, cy + sign * 4, 17, 2}, ice);
            for (int i = 0; i < 5; i++)
                rect({cx - sign * (8 - i), cy + sign * (4 + i), 2, 2}, ice);
        }
        text(s.jupiter ? "Switch to PSO" : "Switch to Jupiter", b.x + 42, cy, 13, hot ? fg : ice, true);
    }
    bool hit(Box b, int action) {
        if (drawingBackdrop) return false;
        hits.push_back({b, action});
        bool inside = b.has(mx, my);
        hand |= inside;
        return inside;
    }
    int actionAt(int x, int y) {
        // Events can change the active dialog before the next frame rebuilds hits.
        if (hitModal != s.modal || hitPage != s.page) return 0;
        for (auto it = hits.rbegin(); it != hits.rend(); it++)
            if (it->first.has(x, y))
                return it->second;
        return 0;
    }
    Glass glass;
    // Only dialogs need a live backdrop. Downsample on the GPU so underlying
    // text becomes diffuse, without reading any pixels back to the CPU.
    std::array<SDL_Texture *, 4> layers{};
    void releaseBackdrop() {
        for (auto &layer : layers) {
            if (layer) SDL_DestroyTexture(layer);
            layer = nullptr;
        }
    }
    bool prepareBackdrop() {
        if (!layers[0] || layers[0]->w != s.w || layers[0]->h != s.h) {
            releaseBackdrop();
            int w = s.w, h = s.h;
            for (auto &layer : layers) {
                layer = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, w, h);
                if (!layer) {
                    releaseBackdrop();
                    return false;
                }
                SDL_SetTextureScaleMode(layer, SDL_SCALEMODE_LINEAR);
                SDL_SetTextureBlendMode(layer, SDL_BLENDMODE_NONE);
                w /= 2;
                h /= 2;
            }
            SDL_SetTextureBlendMode(layers.back(), SDL_BLENDMODE_BLEND);
        }
        if (!SDL_SetRenderTarget(r, layers.front())) return false;
        SDL_SetRenderScale(r, 1, 1);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        return true;
    }
    void surface(Box b, int k, Glass::Kind kind, bool hot = false, bool down = false) {
        // Glass also reacts to pointer proximity outside the control's bounds.
        const int x = drawingBackdrop ? -1 : mx, y = drawingBackdrop ? -1 : my;
        bool hero = kind == Glass::Hero, backed = hero || kind == Glass::Smoke || kind == Glass::Modal;
        if (backed) {
            for (int i = 1; i <= 5; i++)
                rect({b.x - i, b.y + i, b.w + 2 * i, b.h + i}, 0x00020b, k + i, 14);
            auto *map = kind == Glass::Modal ? layers.back() : texture(art + (hero ? "hero" : "frost"));
            if (map) glass.draw(r, b, k, kind, map, s.w, s.h, x, y);
        }
        glass.draw(r, b, k, kind, nullptr, s.w, s.h, x, y, hot && !drawingBackdrop, down && !drawingBackdrop);
    }
    void icon(string key, int x, int y, int size = 18, Color tint = fg) {
        auto t = texture(key);
        SDL_SetTextureColorModFloat(t, ((tint >> 16) & 255) / 160.f, ((tint >> 8) & 255) / 171.f,
                                    (tint & 255) / 188.f);
        image(key, x, y, size, size);
    }
    void divider(int x, int y, int w) { rect({x, y, w, 1}, ice, 0, 33); }
    void roundButton(Box b, int act, string name) {
        bool over = hit(b, act);
        surface(b, b.h / 2, Glass::Clear, over, pressed == act);
        icon(name, b.x + b.w / 2 - 9, b.y + b.h / 2 - 9, 18, over ? 0xffffff : 0xdce6f9);
    }
    void primary(int x, int y, string str, int action, int width) {
        Box b{x, y, width, 40};
        bool over = hit(b, action);
        bool down = over && pressed == action;
        if (down) {
            b.y++;
            y++;
        }
        if (s.jupiter)
            for (int k = 1; k < 6; k++)
                rect({x - k, y - k + 2, width + 2 * k, 40 + k * 2}, ice, 20 + k, 8);
        surface(b, 20, Glass::Ice, over, down);
        text(str, x + 19, y + 20, 14, 0x0f2443, true);
        icon("arrow", x + width - 35, y + 11, 18, 0x102849);
    }
    void sidebar() {
        image(art + "sky", 0, 0, s.w, s.h);
        int w = s.side(), left = s.compact ? 10 : 17, mid = s.compact ? 44 : 119;
        surface({left, 17, w - 8, s.h - 34}, 30, Glass::Smoke);
        if (s.compact)
            image("eclipse/clanker-38", 25, 33, 38, 38);
        else {
            image("eclipse/clanker-41", 31, 32, 41, 41);
            text("Clanker", 77, 52, 18, fg, true);
            text("Center", 152, 52, 18, accent);
            text("WORKSPACE", 39, 92, 10, ice, true);
            text("CREATE", 39, 304, 10, ice, true);
        }
        for (int i = 0; i < 7; i++) {
            int y = 105 + i * 42 + (i >= 4 ? 44 : 0);
            bool sel = i == s.page;
            Box b{s.compact ? 22 : 28, y, s.compact ? 44 : w - 30, 40};
            bool over = hit(b, Page + i);
            if (over || sel)
                surface(b, 20, sel ? Glass::Selected : Glass::Clear, over, pressed == Page + i);
            icon(icons[i], s.compact ? 34 : 41, y + 10, 20, sel ? fg : dim);
            if (!s.compact) {
                text(nav[i], 72, y + 20, 14, sel ? 0xffffff : 0xe2e0f2, sel);
                if (i == 2 || i == 3) {
                    rect({w - 40, y + 9, 24, 22}, ice, 11, 36);
                    text(i == 2 ? "4" : to_string(s.todo()), w - 28, y + 20, 12, ice, true, 2);
                }
            }
        }
        if (!s.compact) {
            int y = s.h - 253;
            for (int side : {-1, 1}) {
                rect({mid + (side < 0 ? -79 : 14), y + 15, 65, 1}, accent, 0, 94);
                if (!s.jupiter) rect({mid + (side < 0 ? -63 : 19), y + 18, 44, 1}, ice, 0, 88);
            }
            icon("spark", mid - 8, y + 8, 16, accent);
            image(art + "badge", mid - 80, y + 37, 160, 35);
            text("Daily progress", 39, y + 105, 13, fg, true);
            text(to_string(3 - s.todo()) + " / 3", w - 16, y + 105, 13, ice, true, 1);
            int span = w - 55;
            rect({39, y + 126, span, 6}, ice, 3, 47);
            if (s.todo() < 3)
                rect({39, y + 126, span * (3 - s.todo()) / 3, 6}, ice, 3);
            divider(37, s.h - 93, w - 50);
        }
        int avatarX = s.compact ? mid - 20 : 35;
        surface({avatarX, s.h - 76, 40, 40}, 20, Glass::Selected);
        text("M", avatarX + 20, s.h - 56, 16, fg, true, 2);
        if (!s.compact) {
            text("You", 87, s.h - 66, 14, fg, true);
            text("Personal workspace", 87, s.h - 46, 12, dim);
        }
        roundButton({w + 16, 22, 40, 40}, Collapse, "panel");
        heading(nav[s.page], w + 72, 42, 23);
        switchButton({s.w - 441, 22, 168, 40});
        Box search{s.w - 260, 22, 232, 40};
        surface(search, 20, Glass::Clear, hit(search, Search), pressed == Search);
        icon("search", search.x + 16, 33, 18, ice);
        text("Search workspace", search.x + 43, 42, 13, dim);
        rect({s.w - 88, 31, 48, 22}, ice, 9, 34);
        text("Ctrl K", s.w - 64, 42, 11, fg, false, 2);
    }
    void row(int p, int i, Box b, bool full) {
        const auto &e = items[p][i];
        int x = b.x + 12, y = b.y + b.h / 2, right = b.x + b.w - 12;
        int action = s.rowAction(p, i);
        bool over = hit(b, action);
        if (over)
            surface(b, 15, Glass::Clear, false, pressed == action);
        if (p == 4) {
            image(art + "proj" + to_string(i), x, y - 19, 49, 38);
            text(e.title, x + 64, y - 10, 15, fg, true);
            text(e.sub, x + 64, y + 11, 12, dim);
            text(times[i], right - 27, y, 12, dim, false, 1);
            icon("next", right - 14, y - 8, 16, dim);
        } else if (p == 3) {
            bool done = s.checked[i];
            if (done) {
                rect({x, y - 10, 20, 20}, ice, 10);
                icon("check", x + 2, y - 8, 16, 0x081927);
            } else {
                rect({x, y - 10, 20, 20}, ice, 10, 163);
                rect({x + 1, y - 9, 18, 18}, 0x1d1933, 9);
            }
            text(e.title, x + 34, y, 14, done ? dim : fg);
            Color colors[] = {accent, ice, s.jupiter ? 0xe1baffu : 0xb1b8f6u};
            rect({right - 68, y - 12, 68, 24}, colors[i], 12, 32);
            text(e.sub, right - 34, y, 12, colors[i], true, 2);
        } else {
            if (p == 1) {
                rect({x, y - 17, 34, 34}, ice, 17, 27);
                icon(i == 0   ? "code"
                     : i == 1 ? "cube"
                              : "study",
                     x + 8, y - 9, 18,
                     i == 0 ? ice : accent);
            } else
                icon(icons[p], x + 7, y - 10, 20, ice);
            text(e.title, x + 45, y, 14);
            if (full || b.w > 344)
                text(e.sub, right, y, 12, dim, false, 1);
        }
    }
    void list(int p, Box b, bool full = false) {
        surface(b, 25, Glass::Smoke);
        int x = b.x + 24, count = items[p].size(), right = b.x + b.w - 22;
        heading(full  ? nav[p]
             : p == 4 ? "Recent projects"
             : p == 3 ? "Today's tasks"
                      : "Recent conversations",
             x, b.y + 32, 17);
        int dest = Page + (full ? 0 : p);
        Box link{right - 78, b.y + 16, 84, 32};
        bool hot = hit(link, dest);
        if (hot)
            surface(link, 16, Glass::Clear, true, pressed == dest);
        text(full ? "Back" : "View all", right - 21, b.y + 32, 13, hot ? fg : ice, false, 1);
        icon("next", right - 16, b.y + 24, 16, ice);
        int rh = full ? 74 : (b.h - 66) / count;
        for (int i = 0; i < count; i++) {
            int y = b.y + 53 + i * rh;
            if (i)
                divider(x, y, b.w - 48);
            row(p, i, {b.x + 12, y + 1, b.w - 24, rh - 2}, full);
        }
    }
    void graph(Box b) {
        surface(b, 25, Glass::Smoke);
        int x = b.x + 24, y = b.y, right = b.x + b.w - 21;
        heading("Knowledge retention", x, y + 32, 17);
        Box period{right - 88, y + 16, 88, 32};
        surface(period, 16, Glass::Clear, hit(period, Period), pressed == Period);
        text(s.month ? "30 days" : "7 days", right - 53, y + 32, 12, fg, false, 2);
        for (int i = 0; i < 4; i++)
            rect({right - 24 + i, y + 31 + i, 8 - 2 * i, 1}, 0xcfe8ff);
        text(s.month ? "81%" : "86%", x, y + 78, 34, fg, true);
        rect({x + 93, y + 66, 68, 25}, ice, 12, 34);
        icon("up", x + 102, y + 71, 14, ice);
        text(s.month ? "5 pp" : "8 pp", x + 122, y + 78, 12, ice, true);
        int plotH = b.h - 147;
        for (int i = 0; i < 3; i++)
            rect({x, y + 113 + i * (plotH - 26) / 2, b.w - 48, 1}, 0xe9f2ff, 0, 29);
        image(art + "trend" + to_string(s.month), x, y + 103, b.w - 48, plotH);
        for (int i = 0; i < 7; i++)
            text(days[s.month][i], x + 12 + i * (b.w - 72) / 6, y + b.h - 25, 11, dim, false, 2);
    }
    void dashboard(int x, int width) {
        surface({x, 83, width, 203}, 28, Glass::Hero);
        // The animated lights belong to the sky, never the text or the foreground subject.
        int span = std::max(1, width - 352 - 265);
        for (int i = 0; i < 29; ++i) {
            int sx = x + 352 + (i * 179 + 47) % span, sy = 99 + (i * 37) % 122;
            float glow = .5f + .5f * std::sin(s.seconds * (1.2 + .1 * (i % 6)) + i * 3.7);
            int a = int(210 * glow * glow);
            rect({sx, sy, 2, 2}, fg, 1, a);
            if (i % 4 == 0) {
                rect({sx - 3, sy, 7, 1}, ice, 0, a / 2);
                rect({sx, sy - 5, 1, 11}, accent, 0, a / 2);
            }
        }
        icon("spark", x + 27, 104, 18, accent);
        text("WEDNESDAY, DECEMBER 23", x + 54, 113, 11, accent, true);
        image(art + "welcome", x + 28, 132, s.jupiter ? 313 : 276, s.jupiter ? 45 : 39);
        text(s.summary(), x + 28, 191, 15, 0xe0e1f1);
        primary(x + 28, 218, "Start review", Review, 164);
        Box pause{x + 204, 218, 40, 40};
        bool hot = hit(pause, Motion);
        surface(pause, 20, Glass::Clear, hot, pressed == Motion);
        if (s.paused) {
            for (int i = 0; i < 10; i++)
                rect({pause.x + 16 + i, 231 + i * 2 / 3, 1, 14 - i * 4 / 3}, fg);
        } else
            for (int u : {pause.x + 15, pause.x + 22})
                rect({u, 232, 3, 12}, fg, 1);
        int ww = width - 20, l = ww * 55 / 100, height = (s.h - 352) * 53 / 100, y = 326 + height;
        list(4, {x, 306, l, height});
        graph({x + l + 20, 306, ww - l, height});
        list(3, {x, y, l, s.h - y - 26});
        Box lowerRight{x + l + 20, y, ww - l, s.h - y - 26};
        if (s.live) recent(lowerRight);
        else list(1, lowerRight);
    }
    void dialog() {
        rect({0, 0, s.w, s.h}, 0x010614, 0, 168);
        int h = s.modal == Search ? 376 : 258, x = (s.w - 500) / 2, y = (s.h - h) / 2;
        surface({x, y, 500, h}, 28, Glass::Modal);
        heading(s.title(), x + 28, y + 39, 20);
        roundButton({x + 440, y + 20, 38, 38}, Close, "close");
        if (s.modal == Search) {
            surface({x + 24, y + 73, 452, 42}, 21, Glass::Clear, true);
            icon("search", x + 37, y + 85, 18, dim);
            text(s.query.empty() ? "Type to search..." : s.query, x + 66, y + 94, 15,
                 s.query.empty() ? dim : fg);
            int i = 0;
            for (auto &[a, t] : s.results()) {
                int top = y + 128 + i++ * 44;
                Box b{x + 24, top, 452, 42};
                bool hot = hit(b, a);
                if (hot || i == 1)
                    surface(b, 18, i == 1 ? Glass::Selected : Glass::Clear, hot);
                text(t, x + 40, top + 21);
                icon("next", x + 442, top + 13, 16, dim);
            }
            if (!i)
                text("No results", x + 38, y + 153, 14, dim);
        } else {
            text(s.description(), x + 28, y + 99, 16);
            text(s.hint(), x + 28, y + 136, 14, s.modal == Review && s.revealed ? ice : dim);
            primary(x + 28, y + 190, s.cta(), s.ctaAction(), 197);
        }
    }

#include "chat_view.inc"

  public:
    Native(SDL_Renderer *r, State &s) : UI(r, s) {
        if (FT_Init_FreeType(&ft))
            throw std::runtime_error("FreeType");
        for (int i = 0; i < 2; i++)
            if (FT_New_Face(ft, fonts[i], 0, &face[i]))
                throw std::runtime_error(fonts[i]);
        if (FT_New_Face(ft, "/usr/share/fonts/noto/NotoSerif-Medium.ttf", 0, &face[2]) &&
            FT_New_Face(ft, fonts[0], 0, &face[2]))
            throw std::runtime_error("Display font");
        if (FT_New_Face(ft, "/usr/share/fonts/noto/NotoSansMono-Regular.ttf", 0, &face[3]) &&
            FT_New_Face(ft, fonts[0], 0, &face[3]))
            throw std::runtime_error("Mono font");
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    }
    ~Native() {
        releaseBackdrop();
        SDL_SetCursor(SDL_GetDefaultCursor());
        SDL_DestroyCursor(pointer);
        for (auto f : face)
            FT_Done_Face(f);
        FT_Done_FreeType(ft);
        for (auto &[_, g] : glyphs)
            SDL_DestroyTexture(g.t);
        for (auto &[_, t] : images)
            SDL_DestroyTexture(t);
    }
    void draw() override {
        if (s.live) chat.start();
        hitPage = s.page;
        hitKeys.clear();
        hitLinks.clear();
        hoverLink.clear();
        for (auto &row : chat.rows) hitKeys.push_back(row.key);
        setStyle();
        hits.clear();
        hand = false;
        if (hitModal != s.modal) pressed = 0;
        hitModal = s.modal;
        drawingBackdrop = s.modal != 0;
        auto *previous = SDL_GetRenderTarget(r);
        const bool capture = s.modal && prepareBackdrop();
        sidebar();
        int x = s.side() + 28, w = s.w - x - 28;
        if (s.live && s.page == 1)
            conversations(x, w);
        else if (s.page)
            list(s.page, {x, 90, w, 70 + 74 * (int)items[s.page].size()}, true);
        else
            dashboard(x, w);
        drawingBackdrop = false;
        if (capture) {
            // Repeated 2:1 filtering avoids bright, aliased fragments of labels.
            bool ready = true;
            for (size_t i = 1; i < layers.size(); ++i) {
                if (!SDL_SetRenderTarget(r, layers[i]) || !SDL_SetRenderScale(r, 1, 1) ||
                    !SDL_RenderTexture(r, layers[i - 1], nullptr, nullptr)) {
                    ready = false;
                    break;
                }
            }
            SDL_SetRenderTarget(r, previous);
            SDL_FRect dst{0, 0, float(s.w), float(s.h)};
            SDL_RenderTexture(r, layers.front(), nullptr, &dst);
            if (!ready) releaseBackdrop();
        }
        if (s.modal)
            dialog();
        auto cur = hand ? pointer : SDL_GetDefaultCursor();
        if (SDL_GetCursor() != cur)
            SDL_SetCursor(cur);
    }
    void event(SDL_Event &e) override {
        if (chatInput(e)) return;
        if (e.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
            mx = my = -1;
            pressed = 0;
        }
        if (e.type == SDL_EVENT_MOUSE_MOTION) {
            mx = e.motion.x;
            my = e.motion.y;
        }
        if ((e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
            e.button.button == SDL_BUTTON_LEFT) {
            mx = e.button.x;
            my = e.button.y;
            int a = actionAt(mx, my);
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                pressed = a;
                pressedKey = target(a);
            } else {
                if (a && a == pressed)
                    activate(a);
                pressed = 0;
            }
        }
    }
};
std::unique_ptr<UI> create(SDL_Window *, SDL_Renderer *r, State &s) { return std::make_unique<Native>(r, s); }
