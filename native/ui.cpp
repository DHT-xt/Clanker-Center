#include "demo.hpp"
#include "conversations.hpp"
#include <ctime>
#include <cctype>
#include <cstring>
#include <functional>
#include <deque>
#include <filesystem>
#include <mutex>
#include <set>
#include <thread>
#include <unistd.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_MULTIPLE_MASTERS_H
#include FT_TRUETYPE_TABLES_H
#include <cmath>
#include <map>
using Color = unsigned;
constexpr Color fg = 0xf6f5ff;
#include "glass.hpp"
#include "pictures.hpp"
#include "model.hpp"
struct Glyph {
    SDL_Texture *t;
    int x, y, w, h; // Physical pixels
    float advance;  // Layout units
    bool color;
};
// Destroying this device while the interface renderer is alive crashes the NVIDIA driver,
// so it outlives the view and main releases it last.
static std::unique_ptr<ModelGpu> modelDevice;
void releaseModelDevice() { modelDevice.reset(); }
class Native : public UI {
    FT_Library ft{};
    FT_Face face[4]{}, fallback[4]{}; // Regular, bold, display, mono; symbols, emoji, Japanese and Chinese
    Color dim{}, ice{}, accent{};
    string art;
    Color ink = 0x16152e, base = 0x1c1c34; // Lettering on primary buttons; the panel behind quiet text
    bool jupiter() const { return s.theme == State::Jupiter; }
    void setStyle() {
        const bool jup = jupiter(), plain = ascii();
        glass.deco = !jup;
        art = jup ? "visions/jupiter/" : "visions/pso/";
        dim = plain ? 0x9c9ca3 : jup ? 0xd0c4db : 0xb3b9ce;
        ice = plain ? 0xe4e4e8 : jup ? 0x88e7e0 : 0xc5c8ff;
        accent = plain ? 0xffffff : jup ? 0xffb6d7 : 0xe2e2fc;
        ink = plain ? 0xffffff : 0x16152e;
        base = plain ? 0x111113 : 0x1c1c34;
    }
    // The black theme has no tints. Warnings keep their red.
    bool keepColor = false;
    Color neutral(Color c) const {
        const int red = c >> 16 & 255, green = c >> 8 & 255, blue = c & 255;
        if (!ascii() || keepColor || red > green + 40)
            return c;
        const int v = (red * 3 + green * 6 + blue) / 10;
        return Color(v << 16 | v << 8 | v);
    }
    std::map<Uint64, Glyph> glyphs;
    std::map<string, SDL_Texture *> images, sized;
    float scale = 1; // Physical pixels per layout unit
    std::vector<std::pair<Box, int>> hits;
    int mx = -1, my = -1, pressed = 0;
    int hitModal = 0;
    bool hand = false, drawingBackdrop = false;
    SDL_Cursor *pointer = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
    void color(Color c, int a = 255) { SDL_SetRenderDrawColor(r, c >> 16, c >> 8, c, a); }
    void rect(Box b, Color c, int radius = 0, int alpha = 255) {
        c = neutral(c);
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
#include "sharp.inc"
#include "ascii.inc"
#include "motion.inc"
    int lookPage = 0, lastPage = 0, treeLast = 0;
    using Json_t = nlohmann::json;
    void swatch(int x, int y, int look) {
        const Color ground[] = {0x1b1b3f, 0x24303f, 0x0a0a0c}, mark[] = {0xc5c8ff, 0x88e7e0, 0xf4f4f6};
        keepColor = true; // Each sample shows its own style.
        rect({x, y, 18, 18}, 0x9a9aa8, look == State::Pso ? 4 : 9, 150);
        rect({x + 1, y + 1, 16, 16}, ground[look], look == State::Pso ? 3 : 8);
        if (look == State::Ascii)
            text("*", x + 9, y + 11, 15, 0xffffff, 3, 2);
        else {
            rect({x + 5, y + 5, 8, 8}, mark[look], look == State::Pso ? 1 : 4);
            if (look == State::Jupiter)
                rect({x + 9, y + 4, 5, 5}, 0xffb6d7, 2);
        }
        keepColor = false;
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
        const int pw = std::lround(s.w * scale), ph = std::lround(s.h * scale);
        if (!layers[0] || layers[0]->w != pw || layers[0]->h != ph) {
            releaseBackdrop();
            int w = pw, h = ph;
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
        SDL_SetRenderScale(r, scale, scale);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        return true;
    }
    void surface(Box b, int k, Glass::Kind kind, bool hot = false, bool down = false) {
        const float heat = kind == Glass::Smoke || kind == Glass::Hero || kind == Glass::Modal ? 0 : warmth(b, hot);
        down &= !drawingBackdrop;
        if (ascii()) return softSurface(b, k, kind, heat, down);
        if (kind == Glass::Well) kind = Glass::Clear;
        // Glass also reacts to pointer proximity outside the control's bounds.
        const float lamp = drawingBackdrop ? 0 : lightOn;
        bool hero = kind == Glass::Hero, backed = hero || kind == Glass::Smoke || kind == Glass::Modal;
        if (backed) {
            for (int i = 1; i <= 5; i++)
                rect({b.x - i, b.y + i, b.w + 2 * i, b.h + i}, 0x00020b, k + i, 14);
            auto *map = kind == Glass::Modal ? layers.back() : texture(art + (hero ? "hero" : "frost"));
            if (map) glass.draw(r, b, k, kind, map, s.w, s.h, lightX, lightY, lamp);
        }
        glass.draw(r, b, k, kind, nullptr, s.w, s.h, lightX, lightY, lamp, heat, down);
    }
    void icon(const string &key, int x, int y, int size = 18, Color tint = fg) {
        SDL_FColor c{((tint >> 16) & 255) / 160.f, ((tint >> 8) & 255) / 171.f, (tint & 255) / 188.f, 1};
        image(key, x, y, size, size, &c);
    }
    void divider(int x, int y, int w) {
        if (ascii()) return asciiLine(x, y, w, .24f);
        rect({x, y, w, 1}, ice, 0, 33);
    }
    void progress(Box b, float part) {
        if (ascii()) return asciiBar(b, part);
        rect(b, ice, b.h / 2, 47);
        if (part > 0)
            rect({b.x, b.y, int(b.w * part), b.h}, ice, b.h / 2);
    }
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
        if (jupiter())
            for (int k = 1; k < 6; k++)
                rect({x - k, y - k + 2, width + 2 * k, 40 + k * 2}, ice, 20 + k, 8);
        surface(b, 20, Glass::Ice, over, down);
        text(str, x + 19, y + 20, 14, ascii() ? ink : 0x0f2443, true);
        icon("arrow", x + width - 35, y + 11, 18, ascii() ? ink : 0x102849);
    }
    void sidebar() {
        if (ascii()) starfield();
        else image(art + "sky", 0, 0, s.w, s.h);
        int w = s.side(), left = s.compact ? 10 : 17, mid = s.compact ? 44 : 119;
        const float wanted = treeRoom ? 1 : 0;
        projectShown += (wanted - projectShown) * (1 - std::exp(-frameTime / .05f));
        if (std::abs(projectShown - wanted) < .012f || !s.live) projectShown = wanted;
        else easing = true;
        if (treeRoom) treeLast = treeRoom;
        surface({left, 17, w - 8 + int(std::lround(treeLast * projectShown)), s.h - 34}, 30, Glass::Smoke); // A project makes it longer
        if (s.compact)
            markSmall(44, 52, 22);
        else {
            markSmall(50, 52, 23);
            text("Clanker", 77, 52, 18, fg, true);
            text("Center", 152, 52, 18, accent);
        }
        sidebarPages();
        if (!s.compact) {
            int y = s.h - 253;
            for (int side : {-1, 1}) {
                if (ascii()) {
                    asciiLine(mid + (side < 0 ? -79 : 14), y + 16, 65, .5f);
                    continue;
                }
                rect({mid + (side < 0 ? -79 : 14), y + 15, 65, 1}, accent, 0, 94);
                if (!jupiter()) rect({mid + (side < 0 ? -63 : 19), y + 18, 44, 1}, ice, 0, 88);
            }
            icon("spark", mid - 8, y + 8, 16, accent);
            if (ascii()) asciiWave({mid - 80, y + 32, 160, 46});
            else image(art + "badge", mid - 80, y + 37, 160, 35);
            text("Daily progress", 39, y + 105, 13, fg, true);
            // Live, today's share of the tasks; otherwise the three examples.
            const int done = s.live ? int(tasksOf({}, true).size()) : 3 - s.todo(), all = s.live ? done + tasksDue() : 3;
            text(to_string(done) + " / " + to_string(all), w - 16, y + 105, 13, ice, true, 1);
            int span = w - 55;
            progress({39, y + 126, span, 6}, all ? done / float(all) : 0);
            divider(37, s.h - 93, w - 50);
        }
        int avatarX = s.compact ? mid - 20 : 35;
        const Box own{s.compact ? avatarX - 4 : 27, s.h - 82, s.compact ? 48 : w - 28, 52};
        cornerFrom = own;
        const bool here = cornerMenu || s.page == ProfilePage || s.page == SettingsPage, onMe = hit(own, ProfileOpen);
        if (here) surface(own, 24, Glass::Selected, onMe);
        else glow(own, 24, onMe, pressed == ProfileOpen);
        const string me = s.live ? userName() : "You";
        portrait("me", avatarX, s.h - 76, 40, me);
        if (!s.compact) {
            text(fit(me, w - 110, 14, true), 87, s.h - 66, 14, fg, true);
            text("Personal workspace", 87, s.h - 46, 12, dim);
        }
        w = edge();
        roundButton({w + 16, 22, 40, 40}, Collapse, "panel");
        if (inProject()) heading(fit(nowProject()->title, 176, 21, true), w + 72, 42, 21);
        else if (inCourse() && !onTasks()) heading("Study", w + 72, 42, 21);
        else heading(nav[s.page], w + 72, 42, 23);
        if (treeRoom && projectShown > .9f) onTasks() ? taskTree() : inCourse() ? courseTree() : projectTree();
        searchPrompt();
    }
    void row(int p, int i, Box b, bool full) {
        const auto &e = items[p][i];
        int x = b.x + 12, y = b.y + b.h / 2, right = b.x + b.w - 12;
        int action = s.rowAction(p, i);
        bool over = hit(b, action);
        glow(b, 15, over, pressed == action);
        if (p == 4) {
            if (ascii()) thumbnail(i, {x, y - 19, 49, 38});
            else image(art + "proj" + to_string(i), x, y - 19, 49, 38);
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
            Color colors[] = {accent, ice, ascii() ? 0xc4c4cau : jupiter() ? 0xe1baffu : 0xb1b8f6u};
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
        glow(link, 16, hot, pressed == dest);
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
        if (ascii()) asciiChart({x, y + 106, b.w - 48, plotH - 8});
        else image(art + "trend" + to_string(s.month), x, y + 103, b.w - 48, plotH);
        for (int i = 0; i < 7; i++)
            text(days[s.month][i], x + 12 + i * (b.w - 72) / 6, y + b.h - 25, 11, dim, false, 2);
    }
    void dashboard(int x, int width) {
        surface({x, 83, width, 203}, 28, Glass::Hero);
        if (ascii()) {
            // The planet keeps to the right; the text on the left always stays clear of its rings.
            const float radius = std::min(80.f, (width - 380) / 5.2f);
            planet({x + 356, 90, width - 366, 189}, x + width - 48 - radius * 2.1f, 184, radius);
        }
        // The animated lights belong to the sky, never the text or the foreground subject.
        int span = std::max(1, width - 352 - 265);
        for (int i = 0; i < 29 && !ascii(); ++i) {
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
        string date = s.live ? studyDay(dayNow(), true) : "Wednesday, December 23";
        for (auto &c : date) c = std::toupper((unsigned char)c);
        text(date, x + 54, 113, 11, accent, true);
        // Only the word is painted. The name is whatever this person is called, and never part of the program.
        const string me = s.live ? userName() : "You", name = me == "You" ? "" : ", " + me;
        if (ascii()) text(fit("Welcome" + name, std::min(560, width - 300), 34, true), x + 27, 152, 34, fg, true);
        else {
            image(art + "welcome", x + 28, 132, jupiter() ? 313 : 276, jupiter() ? 45 : 39);
            if (!name.empty()) heading(fit(name, std::min(400, width - 460), 34, true), x + (jupiter() ? 192 : 174), 150, 34);
        }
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
        if (s.live) recentProjects({x, 306, l, height});
        else list(4, {x, 306, l, height});
        graph({x + l + 20, 306, ww - l, height});
        if (s.live) tasksCard({x, y, l, s.h - y - 26});
        else list(3, {x, y, l, s.h - y - 26});
        Box lowerRight{x + l + 20, y, ww - l, s.h - y - 26};
        if (s.live) recent(lowerRight);
        else list(1, lowerRight);
    }
    void dialog() {
        if (s.modal == Search) return terminal();
        rect({0, 0, s.w, s.h}, 0x010614, 0, 168);
        const int h = 258, x = (s.w - 500) / 2, y = (s.h - h) / 2;
        surface({x, y, 500, h}, 28, Glass::Modal);
        heading(s.title(), x + 28, y + 39, 20);
        roundButton({x + 440, y + 20, 38, 38}, Close, "close");
        text(s.description(), x + 28, y + 99, 16);
        text(s.hint(), x + 28, y + 136, 14, s.modal == Review && s.revealed ? ice : dim);
        primary(x + 28, y + 190, s.cta(), s.ctaAction(), 197);
    }

#include "chat_view.inc"
#include "fonts.inc"
#include "settings.inc"
#include "logo.inc"
#include "nav.inc"

  public:
    Native(SDL_Renderer *r, State &s) : UI(r, s) {
        if (FT_Init_FreeType(&ft))
            throw std::runtime_error("FreeType");
        for (int i = 0; i < 2; i++)
            if (FT_New_Face(ft, fonts[i], 0, &noto[i]))
                throw std::runtime_error(fonts[i]);
            else face[i] = noto[i];
        if (FT_New_Face(ft, "/usr/share/fonts/noto/NotoSerif-Medium.ttf", 0, &face[2]) &&
            FT_New_Face(ft, fonts[0], 0, &face[2]))
            throw std::runtime_error("Display font");
        if (FT_New_Face(ft, "/usr/share/fonts/noto/NotoSansMono-Regular.ttf", 0, &face[3]) &&
            FT_New_Face(ft, fonts[0], 0, &face[3]))
            throw std::runtime_error("Mono font");
        // Optional: a missing file only means those symbols stay blank.
        const char *extra[] = {"NotoSansSymbols2-Regular.ttf", "NotoSansSymbols-Regular.ttf", "NotoColorEmoji.ttf"};
        for (int i = 0; i < 3; i++)
            if (FT_New_Face(ft, (string("/usr/share/fonts/noto/") + extra[i]).c_str(), 0, &fallback[i]))
                fallback[i] = nullptr;
        for (const char *path : {"/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc", "/usr/share/fonts/TTF/NotoSansJP-Regular.ttf", "/usr/share/fonts/adobe-source-han-sans/SourceHanSans.ttc", "/usr/share/fonts/TTF/odosung.ttc"})
            if (!fallback[3] && FT_New_Face(ft, path, 0, &fallback[3]))
                fallback[3] = nullptr;
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    }
    ~Native() {
        releaseBackdrop();
        SDL_SetCursor(SDL_GetDefaultCursor());
        SDL_DestroyCursor(pointer);
        SDL_DestroyCursor(beam);
        dropCard();
        hushCard();
        closePicture();
        releaseSized();
        releaseSheets();
        releasePictures();
        releaseFaces();
        releaseModels();
        closeAudio();
        if (pageTexture) SDL_DestroyTexture(pageTexture);
        FT_Done_Face(face[2]);
        FT_Done_Face(face[3]);
        for (auto f : {noto[0], noto[1], guest[0], guest[1]})
            if (f) FT_Done_Face(f);
        for (auto f : fallback)
            if (f) FT_Done_Face(f);
        FT_Done_FreeType(ft);
        for (auto &[_, t] : images)
            SDL_DestroyTexture(t);
    }
    void draw() override {
        if (s.live) chat.start();
        float now = 1, unused;
        SDL_GetRenderScale(r, &now, &unused);
        if (now != scale) {
            // Lettering and artwork are cached at exact screen pixels.
            releaseSized();
            releaseSheets();
            scale = now;
            laidOut = -1;
            layoutWidth = 0;
        }
        ++frame;
        beginMotion();
        if (s.modal != Search) searchOpen = false;
        hitPage = s.page;
        hitKeys.clear();
        hitLinks.clear();
        hitMedia.clear();
        hitModels.clear();
        hitTools.clear();
        hitSpeech.clear();
        hitSteps.clear();
        hitFilesTouched.clear();
        hitActivity.clear();
        hitPreview.clear();
        hitSave.clear();
        hitProjects.clear();
        hitPins.clear();
        hitAttach.clear();
        hitCourses.clear();
        hitTopics.clear();
        hitDays.clear();
        hitTaskTopics.clear();
        hitTasks.clear();
        hitTaskDates.clear();
        panelHint.clear();
        modelsMoving = false;
        hoverLink.clear();
        for (auto &row : chat.rows) hitKeys.push_back(row.key);
        setStyle();
        advanceSpace();
        turnGear();
        hits.clear();
        hand = false;
        if (hitModal != s.modal) pressed = 0;
        hitModal = s.modal;
        if (s.modal || lookPage != s.page) cornerMenu = false;
        lookPage = s.page;
        if (s.modal || (!chatOn() && !cornerMenu && !form.open && !(s.live && (s.page == ProjectsPage || s.page == CoursePage)))) closeOverlays();
        fragments.clear();
        if (s.live) loadPrefs();
        if (s.live && s.page == 2) { // Learning is a folder here, not a page.
            learningOpen = true;
            s.page = lastPage;
        }
        lastPage = s.page;
        hitPage = s.page;
        if (s.live) followPlace();
        treeRoom = treeWidth();
        if (!inProject() && s.page != 1) rosterBox = {};
        s.reviews = s.live ? study.due : 4;
        s.tasks = s.live ? tasksDue() - tasksDue("anki") : -1; // The reviews are named on their own.
        drawingBackdrop = s.modal || overlayOpen();
        viewBoxes.clear();
        auto *previous = SDL_GetRenderTarget(r);
        const bool capture = s.modal && prepareBackdrop();
        sidebar();
        int x = edge() + 28, w = s.w - x - 28;
        if (s.live && chatsPage())
            conversations(x, w);
        else if (s.live && s.page == AnkiPage)
            studyPage(x, w);
        else if (s.live && s.page == UsagePage)
            usagePage(x, w);
        else if (s.live && s.page == ProfilePage)
            profilePage(x, w);
        else if (s.page == SettingsPage)
            settingsPage(x, w);
        else if (onTasks())
            tasksPage(x, w);
        else if (s.live && s.page == CoursePage)
            coursePage(x, w);
        else if (s.live && s.page == ProjectsPage)
            projectsPage(x, w);
        else if (s.page)
            list(s.page, {x, 90, w, 70 + 74 * (int)items[s.page].size()}, true);
        else
            dashboard(x, w);
        drawingBackdrop = false;
        if (overlayOpen()) overlay();
        settleModels();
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
        navGhost();
        carryGhost();
        toastLine();
        auto cur = hand ? pointer : overText ? beam : SDL_GetDefaultCursor();
        overText = false;
        if (SDL_GetCursor() != cur)
            SDL_SetCursor(cur);
    }
    void event(SDL_Event &e) override {
        if (formInput(e) || menuInput(e) || pictureInput(e) || navInput(e) || questionInput(e) || studyInput(e) || usageInput(e) || profileInput(e) || projectInput(e) || taskInput(e) || courseInput(e) || arrangeInput(e) || selectionInput(e) || panelInput(e) || modelInput(e) || chatInput(e)) return;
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
