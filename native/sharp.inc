// Lettering and artwork rasterized for the exact pixels they cover. Included in Native.
SDL_Texture *upload(SDL_Surface *surface) {
    auto t = SDL_CreateTextureFromSurface(r, surface);
    if (t)
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}
static SDL_Surface *loadPng(const string &name) {
    auto raw = SDL_LoadPNG(("assets/" + name + ".png").c_str());
    if (!raw)
        throw std::runtime_error(name);
    auto png = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(raw);
    if (!png)
        throw std::runtime_error(name);
    return png;
}
SDL_Texture *texture(const string &name) {
    auto &t = images[name];
    if (!t) {
        auto png = loadPng(name);
        t = upload(png);
        SDL_DestroySurface(png);
    }
    return t;
}
// Area average in premultiplied alpha. Bilinear minification drops pixels and looks jagged.
static SDL_Surface *shrink(SDL_Surface *src, int w, int h) {
    auto out = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (!out)
        return nullptr;
    const double sx = double(src->w) / w, sy = double(src->h) / h;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double x0 = x * sx, x1 = x0 + sx, y0 = y * sy, y1 = y0 + sy, sum[4]{}, area = 0;
            for (int v = int(y0); v < std::min<double>(src->h, y1); ++v)
                for (int u = int(x0); u < std::min<double>(src->w, x1); ++u) {
                    double k = (std::min(u + 1., x1) - std::max<double>(u, x0)) *
                               (std::min(v + 1., y1) - std::max<double>(v, y0));
                    auto p = static_cast<Uint8 *>(src->pixels) + v * src->pitch + u * 4;
                    for (int c = 0; c < 3; ++c)
                        sum[c] += k * p[c] * p[3];
                    sum[3] += k * p[3];
                    area += k;
                }
            auto q = static_cast<Uint8 *>(out->pixels) + y * out->pitch + x * 4;
            for (int c = 0; c < 3; ++c)
                q[c] = sum[3] > 0 ? Uint8(std::lround(std::min(255., sum[c] / sum[3]))) : 0;
            q[3] = area > 0 ? Uint8(std::lround(sum[3] / area)) : 0;
        }
    return out;
}
void releaseSized() {
    for (auto &[_, g] : glyphs)
        if (g.t)
            SDL_DestroyTexture(g.t);
    glyphs.clear();
    for (auto &[_, t] : sized)
        SDL_DestroyTexture(t);
    sized.clear();
}
int pixels(float v) const { return std::max(1, int(std::lround(v * scale))); }
SDL_FRect snapped(float x, float y, int pw, int ph) const {
    return {std::round(x * scale) / scale, std::round(y * scale) / scale, pw / scale, ph / scale};
}
SDL_Texture *fitted(const string &name, int pw, int ph) {
    auto &t = sized[name + '@' + to_string(pw) + 'x' + to_string(ph)];
    if (!t) {
        auto png = loadPng(name);
        if (pw < png->w && ph < png->h)
            if (auto small = shrink(png, pw, ph)) {
                SDL_DestroySurface(png);
                png = small;
            }
        t = upload(png);
        SDL_DestroySurface(png);
    }
    return t;
}
void image(const string &name, int x, int y, int w = 19, int h = 19, const SDL_FColor *tint = nullptr) {
    // Full-window art changes size with every resize step, so let the GPU filter it.
    const bool large = w > 700;
    const int pw = pixels(w), ph = pixels(h);
    auto t = large ? texture(name) : fitted(name, pw, ph);
    SDL_FColor c = tint ? *tint : SDL_FColor{1, 1, 1, 1};
    SDL_SetTextureColorModFloat(t, c.r, c.g, c.b);
    auto d = snapped(x, y, pw, ph);
    SDL_RenderTexture(r, t, nullptr, &d);
}
// Fonts: regular, bold, display serif, mono, condensed regular. Phase is a quarter-pixel offset.
Glyph &glyph(Uint32 ch, int size, int font, int phase = 0) {
    const Uint64 key = ch | Uint64(font) << 21 | Uint64(phase) << 24 | Uint64(size) << 26;
    if (auto it = glyphs.find(key); it != glyphs.end())
        return it->second;
    auto &out = glyphs[key] = {};
    if (ch == 0xfe0e || ch == 0xfe0f || ch == 0x200d || ch == 0x200b || (ch >= 0x1f3fb && ch <= 0x1f3ff))
        return out; // Joiners and variation marks have no shape of their own.
    auto f = face[font == 4 ? 0 : font];
    if (ch > 127 && !FT_Get_Char_Index(f, ch))
        // Pictographs prefer the colour font, everything else the symbol fonts.
        for (int i = 0; i < 3; ++i)
            if (auto other = fallback[ch >= 0x1f000 ? 2 - i : i]; other && FT_Get_Char_Index(other, ch)) {
                f = other;
                break;
            }
    if (FT_HAS_COLOR(f) && f->num_fixed_sizes) {
        if (FT_Select_Size(f, 0) || FT_Load_Char(f, ch, FT_LOAD_RENDER | FT_LOAD_COLOR) ||
            f->glyph->bitmap.pixel_mode != FT_PIXEL_MODE_BGRA)
            return out;
        auto &b = f->glyph->bitmap;
        const int ph = pixels(size * 1.15f), pw = std::max(1, int(std::lround(double(ph) * b.width / b.rows)));
        auto big = SDL_CreateSurface(b.width, b.rows, SDL_PIXELFORMAT_RGBA32);
        if (!big)
            return out;
        for (unsigned y = 0; y < b.rows; ++y)
            for (unsigned x = 0; x < b.width; ++x) {
                auto p = b.buffer + int(y) * b.pitch + x * 4;
                auto q = static_cast<Uint8 *>(big->pixels) + y * big->pitch + x * 4;
                for (int c = 0; c < 3; ++c)
                    q[c] = p[3] ? std::min(255, p[2 - c] * 255 / p[3]) : 0;
                q[3] = p[3];
            }
        if (auto small = shrink(big, pw, ph)) {
            out = {upload(small), 0, int(std::lround(ph * .82)), pw, ph, (pw + 1) / scale, true};
            SDL_DestroySurface(small);
        }
        SDL_DestroySurface(big);
        return out;
    }
    const auto em = FT_F26Dot6(std::lround(size * scale * 64));
    FT_Set_Char_Size(f, font == 4 ? FT_F26Dot6(em * .76) : em, em, 72, 72);
    if (FT_Load_Char(f, ch, FT_LOAD_TARGET_LIGHT | FT_LOAD_NO_BITMAP))
        return out;
    auto g = f->glyph;
    out.advance = g->linearHoriAdvance / 65536.f / scale;
    FT_Outline_Translate(&g->outline, phase * 16, 0);
    if (FT_Render_Glyph(g, FT_RENDER_MODE_LIGHT))
        return out;
    auto &b = g->bitmap;
    if (b.width && b.rows) {
        std::vector<Uint32> data(b.width * b.rows);
        for (unsigned y = 0; y < b.rows; y++)
            for (unsigned x = 0; x < b.width; x++)
                data[y * b.width + x] = 0xffffffu | (Uint32(b.buffer[int(y) * b.pitch + x]) << 24);
        out.t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, b.width, b.rows);
        SDL_UpdateTexture(out.t, nullptr, data.data(), b.width * 4);
        SDL_SetTextureBlendMode(out.t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(out.t, SDL_SCALEMODE_NEAREST); // Always drawn one to one.
    }
    out.x = g->bitmap_left;
    out.y = g->bitmap_top;
    out.w = b.width;
    out.h = b.rows;
    return out;
}
float drawGlyph(Uint32 ch, float x, float baseline, int size, int font, Color c) {
    const float px = x * scale, whole = std::floor(px);
    auto &g = glyph(ch, size, font, std::min(3, int((px - whole) * 4)));
    if (g.t) {
        SDL_SetTextureColorMod(g.t, g.color ? 255 : c >> 16, g.color ? 255 : c >> 8, g.color ? 255 : c);
        SDL_FRect d{(whole + g.x) / scale, (std::round(baseline * scale) - g.y) / scale, g.w / scale, g.h / scale};
        SDL_RenderTexture(r, g.t, nullptr, &d);
    }
    return g.advance;
}
void text(const string &str, float x, int cy, int sz = 14, Color c = fg, int font = 0, int align = 0) {
    auto ptr = str.c_str();
    if (align) {
        float width = 0;
        while (*ptr)
            width += glyph(SDL_StepUTF8(&ptr, nullptr), sz, font).advance;
        x -= width / align;
        ptr = str.c_str();
    }
    while (*ptr)
        x += drawGlyph(SDL_StepUTF8(&ptr, nullptr), x, cy + sz * .36f, sz, font, c);
}
void heading(string label, int x, int y, int size) {
    // Keep body copy at full width; only display type is tracked and condensed.
    const bool deco = !s.jupiter;
    const int px = deco ? size + 2 : size;
    if (deco)
        for (auto &c : label)
            c = std::toupper((unsigned char)c);
    float left = x;
    auto ptr = label.c_str();
    while (*ptr)
        left += drawGlyph(SDL_StepUTF8(&ptr, nullptr), left, y + px * .35f, px, deco ? 4 : 2, deco ? fg : 0xffdeed) +
                (deco ? 1.45f : 0.f);
}
