// "ASCII Void": black soft-UI surfaces whose effects are all made of printable ASCII. Included in Native.
// Lettering stays ordinary. Characters are rasterized for exact pixels and drawn in one batch per call.
struct Sheet {
    SDL_Texture *t = nullptr;
    int w = 1, h = 1; // Physical pixels of one cell
};
std::map<int, Sheet> sheets;
std::vector<SDL_Vertex> cells;
std::vector<int> cellIndex;
double spaceTime = 0; // Seconds of animation; stands still while paused or behind a dialog.
Uint64 spaceTick = 0;
bool ascii() const { return s.theme == State::Ascii; }
static constexpr char ramp[] = " .:-=+*#%@";
static char shade(float v) { return ramp[std::clamp(int(v * 10), 0, 9)]; }
static float noise(int x, int y, int z = 0) {
    Uint32 h = Uint32(x) * 374761393u + Uint32(y) * 668265263u + Uint32(z) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffff) / 0x1000000;
}
static float smooth(float x) {
    x = std::clamp(x, 0.f, 1.f);
    return x * x * (3 - 2 * x);
}
void releaseSheets() {
    for (auto &[_, sheet] : sheets)
        if (sheet.t)
            SDL_DestroyTexture(sheet.t);
    sheets.clear();
}
Sheet &sheet(int size) {
    auto &out = sheets[size];
    if (out.t)
        return out;
    auto f = face[3];
    const int px = std::max(5, int(std::lround(size * scale)));
    FT_Set_Pixel_Sizes(f, 0, px);
    out.w = std::max(3, int(std::lround(px * .6f)));
    out.h = std::max(5, int(std::lround(px * 1.12f)));
    const int width = out.w * 95, base = int(std::lround(px * .84f));
    std::vector<Uint32> data(size_t(width) * out.h, 0x00ffffff);
    for (int i = 1; i < 95; ++i) {
        if (FT_Load_Char(f, 32 + i, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT))
            continue;
        auto g = f->glyph;
        for (unsigned y = 0; y < g->bitmap.rows; ++y)
            for (unsigned x = 0; x < g->bitmap.width; ++x) {
                const int cx = g->bitmap_left + int(x), cy = base - g->bitmap_top + int(y);
                if (cx >= 0 && cx < out.w && cy >= 0 && cy < out.h)
                    data[size_t(cy) * width + i * out.w + cx] = 0xffffffu | Uint32(g->bitmap.buffer[int(y) * g->bitmap.pitch + int(x)]) << 24;
            }
    }
    out.t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, width, out.h);
    if (!out.t || !SDL_UpdateTexture(out.t, nullptr, data.data(), width * 4))
        throw std::runtime_error(SDL_GetError());
    SDL_SetTextureBlendMode(out.t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(out.t, SDL_SCALEMODE_NEAREST);
    return out;
}
void put(const Sheet &g, char c, float x, float y, float alpha, float light = 1) { // Physical pixels
    if (c <= 32 || c > 126 || alpha <= .004f)
        return;
    const float u = float(c - 32) / 95, v = float(c - 31) / 95;
    const float l = std::round(x) / scale, t = std::round(y) / scale, w = g.w / scale, h = g.h / scale;
    const SDL_FColor col{light, light, light, std::min(1.f, alpha)};
    const int n = cells.size();
    cells.insert(cells.end(), {{{l, t}, col, {u, 0}}, {{l + w, t}, col, {v, 0}}, {{l + w, t + h}, col, {v, 1}}, {{l, t + h}, col, {u, 1}}});
    for (int j : {0, 1, 2, 0, 2, 3})
        cellIndex.push_back(n + j);
}
void flush(const Sheet &g) {
    if (!cells.empty())
        SDL_RenderGeometry(r, g.t, cells.data(), int(cells.size()), cellIndex.data(), int(cellIndex.size()));
    cells.clear();
    cellIndex.clear();
}
// Every cell of a layout box, on one grid shared by the whole window so neighbouring effects line up.
template <class F> void field(const Sheet &g, Box b, F &&f) {
    const int l = int(std::floor(b.x * scale / g.w)), t = int(std::floor(b.y * scale / g.h));
    const int right = int(std::ceil((b.x + b.w) * scale / g.w)), bottom = int(std::ceil((b.y + b.h) * scale / g.h));
    for (int row = t; row < bottom; ++row)
        for (int col = l; col < right; ++col)
            f(col, row, (col + .5f) * g.w / scale, (row + .5f) * g.h / scale);
}
void advanceSpace() {
    const auto now = tick();
    if (spaceTick && now > spaceTick && !s.paused && !s.modal)
        spaceTime += std::min<Uint64>(now - spaceTick, 200) / 1000.;
    spaceTick = now;
}
void starfield() {
    rect({0, 0, s.w, s.h}, 0x09090b);
    const int titleX = s.side() + 62;
    for (int layer = 0; layer < 3; ++layer) {
        auto &g = sheet(layer == 0 ? 9 : layer == 1 ? 11 : 14);
        const int count = s.w * s.h / (layer == 0 ? 2300 : layer == 1 ? 5200 : 15000);
        const float width = (s.w + 40) * scale, height = (s.h + 40) * scale;
        for (int i = 0; i < count; ++i) {
            const float drift = float(std::fmod(spaceTime * (1.2 + 1.7 * layer) * scale, double(width)));
            float x = std::fmod(noise(i, layer, 1) * width - drift + width, width) - 20 * scale, y = noise(i, layer, 2) * height - 20 * scale;
            const float lx = x / scale, ly = y / scale;
            if (ly < 70 && lx > titleX - 16 && lx < titleX + 250)
                continue; // The page title floats directly on the sky.
            if (!s.page && ly > 88 && ly < 212 && lx > s.side() + 44 && lx < s.side() + 392)
                continue; // A dot beside the welcome text would read as punctuation.
            // Twinkle in steps, as characters do.
            const float phase = float(std::fmod(spaceTime * (.22 + .5 * noise(i, layer, 3)) + noise(i, layer, 4) * 8, 1.));
            const float glow = .5f + .5f * std::sin(phase * 6.2831853f);
            const char *forms = layer == 0 ? "...'" : layer == 1 ? ".'+:" : ".+*+";
            const char c = forms[std::min(3, int(glow * 4))];
            put(g, c, x, y, (layer == 0 ? .26f : layer == 1 ? .4f : .55f) + .42f * glow * (layer ? 1.f : .5f));
        }
        flush(g);
    }
    // Now and then something falls through.
    const double period = 9, moment = std::fmod(spaceTime + 5, period);
    if (moment < 1.5) {
        auto &g = sheet(13);
        const int turn = int((spaceTime + 5) / period);
        const float head = float(moment / 1.5), fromX = (.1f + .6f * noise(turn, 7)) * s.w, fromY = 84 + noise(turn, 8) * s.h * .4f; // Below the title
        for (int i = 0; i < 16; ++i) {
            const float at = head * 560 - i * 9;
            if (at < 0)
                break;
            const float fade = (1 - i / 16.f) * std::min(1.f, 5 * (1 - head));
            put(g, i == 0 ? '*' : i < 3 ? '=' : i < 8 ? '-' : '.', (fromX + at) * scale, (fromY + at * .36f) * scale, fade * .9f);
        }
        flush(g);
    }
}
// Soft UI --------------------------------------------------------------------
static float edgeDistance(Box b, float radius, float x, float y, float &nx, float &ny) {
    const float cx = b.x + b.w * .5f, cy = b.y + b.h * .5f, hx = b.w * .5f - radius, hy = b.h * .5f - radius;
    const float dx = std::abs(x - cx) - hx, dy = std::abs(y - cy) - hy;
    const float ox = std::max(dx, 0.f), oy = std::max(dy, 0.f), len = std::sqrt(ox * ox + oy * oy);
    if (len > 0)
        nx = ox / len, ny = oy / len;
    else
        nx = dx > dy, ny = dx <= dy;
    if (x < cx) nx = -nx;
    if (y < cy) ny = -ny;
    return len + std::min(std::max(dx, dy), 0.f) - radius;
}
// A rounded shape lit from the top left. `inner` pixels in from the edge, `outer` pixels beyond it.
void softShape(Box b, float radius, Color light, Color dark, float alpha) {
    constexpr int steps = 10, n = steps * 4;
    SDL_Vertex v[1 + 2 * n];
    int ix[n * 9], c = 0;
    auto tone = [&](float x, float y, float a) {
        const float k = std::clamp(((x - b.x) / std::max(1, b.w) + (y - b.y) / std::max(1, b.h)) * .5f, 0.f, 1.f);
        auto mix = [&](int shift) { return (((light >> shift) & 255) * (1 - k) + ((dark >> shift) & 255) * k) / 255.f; };
        return SDL_FColor{mix(16), mix(8), mix(0), a};
    };
    const float mxx = b.x + b.w * .5f, myy = b.y + b.h * .5f;
    v[0] = {{mxx, myy}, tone(mxx, myy, alpha), {}};
    for (int i = 0; i < n; ++i) {
        const int q = i / steps;
        const float a = (q - 1 + i % steps / float(steps - 1)) * 1.57079633f;
        const float x = b.x + (q < 2 ? b.w - radius : radius), y = b.y + (q == 1 || q == 2 ? b.h - radius : radius);
        for (int k = 0; k < 2; ++k) {
            const float rr = radius - .5f + k, px = x + rr * std::cos(a), py = y + rr * std::sin(a);
            v[1 + 2 * i + k] = {{px, py}, tone(px, py, k ? 0 : alpha), {}};
        }
        const int u = 1 + 2 * i, w = 1 + 2 * ((i + 1) % n);
        for (int j : {0, u, w, u, w, w + 1, u, w + 1, u + 1})
            ix[c++] = j;
    }
    SDL_RenderGeometry(r, nullptr, v, 1 + 2 * n, ix, c);
}
// The shadow pair of soft UI: a light side and a dark side fading over `reach` pixels, outward or inward.
void softEdge(Box b, float radius, float reach, float light, float dark, bool sunken) {
    constexpr int steps = 10, n = steps * 4;
    SDL_Vertex v[2 * n];
    int ix[n * 6], c = 0;
    for (int i = 0; i < n; ++i) {
        const int q = i / steps;
        const float a = (q - 1 + i % steps / float(steps - 1)) * 1.57079633f, nx = std::cos(a), ny = std::sin(a);
        const float x = b.x + (q < 2 ? b.w - radius : radius), y = b.y + (q == 1 || q == 2 ? b.h - radius : radius);
        float lit = (-nx - ny) * .70711f;
        if (sunken) lit = -lit;
        const float tone = lit > 0 ? 1.f : 0.f, strength = lit > 0 ? lit * light : -lit * dark;
        const float far = sunken ? std::max(0.f, radius - reach) : radius + reach;
        v[2 * i] = {{x + nx * radius, y + ny * radius}, {tone, tone, tone, strength}, {}};
        v[2 * i + 1] = {{x + nx * far, y + ny * far}, {tone, tone, tone, 0}, {}};
        if (sunken && radius < reach) { // Keep the full depth even when the corner is tight.
            v[2 * i + 1].position.x -= nx * (reach - radius);
            v[2 * i + 1].position.y -= ny * (reach - radius);
        }
        const int u = 2 * i, w = 2 * ((i + 1) % n);
        for (int j : {u, w, w + 1, u, w + 1, u + 1})
            ix[c++] = j;
    }
    SDL_RenderGeometry(r, nullptr, v, 2 * n, ix, c);
}
// Slow rings spreading from the pointer.
void ripple(float distance, float strength, float &v, float &alpha) {
    const float k = strength * (.5f + .5f * std::sin(distance * .2f - float(spaceTime) * 3.2f));
    v = std::max(v, k * .7f);
    alpha = std::max(alpha, k * .16f);
}
void softGlow(Box b, int k, float strength, bool down) {
    const float radius = std::min({15.f, float(k), b.w * .5f, b.h * .5f});
    softShape(b, radius, down ? 0x0c0c0e : 0x29292d, down ? 0x161618 : 0x19191c, .95f * strength);
    const auto &g = sheet(8);
    field(g, b, [&](int col, int row, float x, float y) {
        float nx, ny, v = 0, alpha = 0;
        if (edgeDistance(b, radius, x, y, nx, ny) > -3)
            return;
        const float toward = std::hypot(x - lightX, y - lightY);
        ripple(toward, strength * lightOn * smooth(1 - toward / 110), v, alpha);
        if (v > .1f)
            put(g, shade(v), col * g.w, row * g.h, alpha);
    });
    flush(g);
}
void softSurface(Box b, int k, Glass::Kind kind, float hot, bool down) {
    if (b.w < 4 || b.h < 4)
        return;
    const bool panel = kind == Glass::Smoke || kind == Glass::Hero || kind == Glass::Modal;
    const bool sunken = kind == Glass::Selected || kind == Glass::Well || down;
    const float radius = std::min({panel ? 22.f : 15.f, float(k), b.w * .5f, b.h * .5f});
    const float reach = panel ? 13.f : 7.f;
    if (sunken) {
        softShape(b, radius, 0x030304, 0x0c0c0e, kind == Glass::Clear ? .8f : .92f);
        softEdge(b, radius, std::min(9.f, b.h * .3f), .13f, .95f, true);
    } else {
        softEdge(b, radius, reach, panel ? .17f : .2f, .95f, false);
        const float body = kind == Glass::Hero ? .5f : kind == Glass::Smoke ? .9f : 1.f;
        if (kind == Glass::Ice)
            softShape(b, radius, blend(0x34343a, 0x4a4a51, hot), blend(0x1c1c1f, 0x303035, hot), 1);
        else
            softShape(b, radius, panel ? 0x151517 : blend(0x1b1b1e, 0x29292d, hot), panel ? 0x0a0a0c : blend(0x0c0c0e, 0x18181b, hot), body);
    }
    const auto &g = sheet(panel ? 9 : 8);
    const float px = lightX, py = lightY, lamp = drawingBackdrop ? 0.f : lightOn;
    const int beat = int(spaceTime * 5);
    // Light catches the raised side as characters, thinning out with distance.
    const float band = panel ? 13.f : 8.f;
    Box area = sunken ? b : Box{b.x - int(band), b.y - int(band), b.w + 2 * int(band), b.h + 2 * int(band)};
    field(g, area, [&](int col, int row, float x, float y) {
        float nx, ny;
        const float d = edgeDistance(b, radius, x, y, nx, ny);
        const float toward = std::sqrt((x - px) * (x - px) + (y - py) * (y - py)), near = lamp * smooth(1 - toward / (panel ? 150.f : 90.f));
        float v = 0, alpha = 0;
        if (!sunken && d > 1.5f && d < band) {
            const float lit = (-nx - ny) * .70711f, fall = 1 - d / band;
            v = std::max(0.f, lit) * fall * .62f + near * fall * .45f;
            v *= .72f + .5f * noise(col, row, beat + int(noise(col, row) * 40));
            alpha = .16f + .5f * v;
        } else if (sunken && d < -1 && d > -9) {
            const float lit = (nx + ny) * .70711f, fall = 1 + d / 9;
            v = std::max(0.f, lit) * fall * .5f;
            alpha = .3f * v + .05f;
        }
        if (!panel && d < -3) {
            if (kind == Glass::Selected) { // A slow scan runs through the chosen item.
                // Strongest away from the label, which starts on the left.
                const float wave = .5f + .5f * std::sin((col + row * 2) * .42f - float(spaceTime) * 2.2f), side = b.w > 110 ? smooth((x - b.x) / b.w * 1.7f - .7f) : .35f;
                v = std::max(v, wave * .5f * side);
                alpha = std::max(alpha, wave * .3f * side);
            }
            if (kind == Glass::Ice) {
                const float sweep = std::fmod(float(spaceTime) * 85, b.w + 240.f) - 60, k = smooth(1 - std::abs(x + y * .5f - b.y * .5f - b.x - sweep) / 46);
                v = std::max(v, .1f + k * .6f);
                alpha = std::max(alpha, .05f + k * .15f);
            }
            if (hot > .01f)
                ripple(toward, near * hot, v, alpha);
        }
        if (v > .1f)
            put(g, shade(v), col * g.w, row * g.h, alpha);
    });
    flush(g);
}
// Small pieces ---------------------------------------------------------------
void asciiText(const string &str, float x, int cy, int size, float alpha) {
    auto &g = sheet(size);
    for (size_t i = 0; i < str.size(); ++i)
        put(g, str[i], x * scale + float(i) * g.w, cy * scale - g.h * .5f, alpha);
    flush(g);
}
void asciiLine(int x, int y, int w, float alpha) {
    auto &g = sheet(9);
    const int n = int(w * scale) / (g.w * 2);
    for (int i = 0; i < n; ++i)
        put(g, '-', x * scale + float(i) * 2 * g.w, y * scale - g.h * .5f, alpha * (.75f + .25f * noise(i, y, int(spaceTime * 2))));
    flush(g);
}
void asciiBar(Box b, float part) {
    auto &g = sheet(10);
    const int n = std::max(4, int(b.w * scale) / g.w), full = int(std::lround(part * (n - 2)));
    const float top = (b.y + b.h * .5f) * scale - g.h * .5f;
    for (int i = 0; i < n; ++i) {
        const int at = i - 1;
        const bool edge = i == 0 || i == n - 1;
        const char c = i == 0 ? '[' : edge ? ']' : at < full - 1 ? '=' : at == full - 1 ? '>' : '.';
        const bool pulse = at < full && at == int(spaceTime * 12) % std::max(1, n * 2);
        put(g, pulse ? '#' : c, b.x * scale + float(i) * g.w, top, edge ? .7f : at < full ? .95f : .3f);
    }
    flush(g);
}
// Planet with rings: every character is one ray against a lit, turning sphere.
void planet(Box b, float cx, float cy, float radius) {
    auto &g = sheet(7);
    const float turn = float(std::fmod(spaceTime * .2, 6.283185307179586)), ca = std::cos(-.3f), sa = std::sin(-.3f);
    field(g, b, [&](int col, int row, float x, float y) {
        const float u = (x - cx) / radius, v = (y - cy) / radius, d2 = u * u + v * v;
        const float tu = u * ca - v * sa, tv = u * sa + v * ca, ring = std::sqrt(tu * tu + tv * tv * 15.f);
        const bool onRing = ring > 1.32f && ring < 2.16f, front = tv > 0;
        float light = 0;
        if (d2 < 1) {
            const float z = std::sqrt(1 - d2), day = std::clamp(-u * .55f - v * .45f + z * .7f, 0.f, 1.f);
            const float lon = std::atan2(tu, z) + turn, bands = .5f + .5f * std::sin(tv * 12 + .55f * std::sin(lon * 2 + tv * 4) + .3f * std::sin(lon * 5));
            const float storm = smooth(1 - std::hypot(std::remainder(lon - 1.2f, 6.2831853f) * 1.1f, (tv - .42f) * 3.4f) * 2.f);
            light = .12f + day * (.34f + .26f * bands) + storm * day * .3f;
            if (front && ring > 1.02f && ring < 2.4f) light = 0; // Keep a dark seam between the disc and the rings
        }
        if (onRing && (d2 >= 1 || front)) {
            const float gap = std::abs(ring - 1.78f) < .06f ? 0.f : 1.f; // Fine grooves and one dark division
            const float glint = smooth(std::sin(std::atan2(tv * 3.9f, tu) - turn * 5) * 2 - 1); // One bright clump orbits
            const bool eclipsed = !front && u > .1f && u < 1.5f && d2 < 2.3f;
            light = gap * ((ring < 1.78f ? .74f : .5f) + .08f * std::sin(ring * 15) + .25f * glint) * (eclipsed ? .3f : 1.f);
        }
        if (light > .1f)
            put(g, shade(light), col * g.w, row * g.h, .45f + .55f * std::min(1.f, light));
    });
    flush(g);
}
void asciiWave(Box b) {
    auto &g = sheet(7);
    field(g, {b.x, b.y, b.w, b.h}, [&](int col, int row, float x, float y) {
        const float k = (x - b.x) / b.w, fade = std::sin(3.14159f * std::clamp(k, 0.f, 1.f));
        const float mid = b.y + b.h * .5f + b.h * .33f * std::sin(k * 11 - float(spaceTime) * 1.7f) * fade;
        const float v = (1 - std::abs(y - mid) / 13) * fade;
        if (v > .1f)
            put(g, shade(v), col * g.w, row * g.h, .2f + .75f * v);
    });
    flush(g);
}
void thumbnail(int kind, Box b) {
    softSurface(b, 9, Glass::Well, false, false);
    auto &g = sheet(7);
    const float t = float(spaceTime);
    field(g, {b.x + 4, b.y + 3, b.w - 8, b.h - 6}, [&](int col, int row, float x, float y) {
        const float u = (x - b.x) / b.w, v = (y - b.y) / b.h;
        float light;
        if (kind == 0) { // Hills under a moon
            const float hill = .62f + .13f * std::sin(u * 7 + 1), moon = 1 - std::hypot((u - .72f) * 1.3f, v - .3f) * 6;
            light = v > hill ? .35f + (v - hill) * 1.3f : std::max(moon, noise(col, row, int(t * .7f + noise(row, col) * 9)) > .95f ? .16f : 0.f);
        } else if (kind == 1) { // Stacked layers
            light = 0;
            for (int i = 0; i < 3; ++i) {
                const float d = std::abs(u - .5f) * .9f + std::abs(v - .3f - i * .2f) * 1.9f;
                if (d < .34f) light = .3f + i * .22f;
            }
        } else { // Fluid
            light = .5f + .5f * std::sin(u * 7 + 3 * std::sin(v * 4 + t * .8f) - t);
        }
        if (light > .1f)
            put(g, shade(light), col * g.w, row * g.h, .25f + .6f * std::min(1.f, light));
    });
    flush(g);
}
void asciiChart(Box b) {
    static constexpr float values[2][7] = {{.36f, .62f, .5f, .78f, .66f, .82f, .92f}, {.3f, .42f, .38f, .55f, .61f, .7f, .8f}};
    auto &g = sheet(9);
    auto at = [&](float k) {
        k = std::clamp(k, 0.f, 1.f) * 6;
        const int i = std::min(5, int(k));
        return b.y + b.h * (1 - (values[s.month][i] + (values[s.month][i + 1] - values[s.month][i]) * smooth(k - i)));
    };
    field(g, b, [&](int col, int row, float x, float y) {
        const float cell = g.h / scale, step = g.w / scale, k = (x - b.x - 12) / (b.w - 24);
        if (k < 0 || k > 1)
            return;
        const float line = at(k), slope = (at((x + step - b.x - 12) / (b.w - 24)) - line) / step;
        if (std::abs(y - line) <= cell * .5f)
            put(g, slope < -.35f ? '/' : slope > .35f ? '\\' : '=', col * g.w, row * g.h, .95f);
        else if (y > line) {
            const float depth = (y - line) / (b.y + b.h - line + 1), v = .42f * (1 - depth) * (.6f + .6f * noise(col, row, int(spaceTime * 2 + noise(col, row) * 5)));
            put(g, shade(v), col * g.w, row * g.h, .1f + .4f * (1 - depth));
        }
    });
    flush(g);
    auto &dot = sheet(15);
    for (int i = 0; i < 7; ++i) {
        const float x = b.x + 12 + (b.w - 24) * i / 6.f;
        put(dot, i == 6 && int(spaceTime * 2) % 2 ? '@' : 'o', x * scale - dot.w * .5f, at(i / 6.f) * scale - dot.h * .55f, 1);
    }
    flush(dot);
}
