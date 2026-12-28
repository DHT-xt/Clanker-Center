// Pictures and 3D views share one outline per style: cut corners in PSO J318.5, round ones in the others. Included in Native.
std::vector<SDL_FPoint> outline(Box b, float grow = 0) const {
    const float small = std::min(b.w, b.h), k = std::min(small * .24f, jupiter() ? 18.f : s.theme == State::Pso ? 13.f : 14.f) + grow * (s.theme == State::Pso ? .59f : 1);
    const float l = b.x - grow, t = b.y - grow, rr = b.x + b.w + grow, bb = b.y + b.h + grow;
    if (s.theme == State::Pso) return {{l + k, t}, {rr - k, t}, {rr, t + k}, {rr, bb - k}, {rr - k, bb}, {l + k, bb}, {l, bb - k}, {l, t + k}};
    std::vector<SDL_FPoint> p;
    constexpr int steps = 9;
    for (auto [cx, cy, from] : {std::tuple{rr - k, t + k, -1.5707963f}, {rr - k, bb - k, 0.f}, {l + k, bb - k, 1.5707963f}, {l + k, t + k, 3.1415927f}})
        for (int i = 0; i <= steps; ++i) {
            const float a = from + 1.5707963f * i / steps;
            p.push_back({cx + std::cos(a) * k, cy + std::sin(a) * k});
        }
    return p;
}
static SDL_FColor tint(Color c, float alpha) { return {(c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, alpha}; }
// Fills the outline with a colour or a picture; `at` is where the whole picture would lie. Edges fade over one pixel.
void frameFill(Box b, SDL_Texture *t, SDL_FRect at, SDL_FColor c) {
    const float half = .5f / scale;
    const auto in = outline(b, -half), out = outline(b, half);
    const int n = in.size();
    std::vector<SDL_Vertex> v;
    std::vector<int> ix;
    auto add = [&](SDL_FPoint p, float alpha) {
        SDL_FColor k = c;
        k.a *= alpha;
        v.push_back({p, k, {at.w ? (p.x - at.x) / at.w : 0, at.h ? (p.y - at.y) / at.h : 0}});
    };
    add({b.x + b.w * .5f, b.y + b.h * .5f}, 1);
    for (int i = 0; i < n; ++i) add(in[i], 1), add(out[i], 0);
    for (int i = 0; i < n; ++i) {
        const int a = 1 + 2 * i, d = 1 + 2 * ((i + 1) % n);
        for (int j : {0, a, d, a, d, d + 1, a, d + 1, a + 1}) ix.push_back(j);
    }
    SDL_RenderGeometry(r, t, v.data(), int(v.size()), ix.data(), int(ix.size()));
}
void frameFill(Box b, Color c, int alpha = 255) { frameFill(b, nullptr, {}, tint(neutral(c), alpha / 255.f)); }
void frameLine(Box b, Color c, int alpha, float width = 1) {
    const SDL_FColor full = tint(neutral(c), alpha / 255.f), none = tint(neutral(c), 0);
    const float half = .5f / scale, at[] = {-half, half, width - half, width + half};
    std::vector<SDL_Vertex> v;
    std::vector<int> ix;
    int n = 0;
    for (int k = 0; k < 4; ++k) {
        const auto ring = outline(b, at[k]);
        n = ring.size();
        for (auto p : ring) v.push_back({p, k == 1 || k == 2 ? full : none, {}});
    }
    for (int k = 0; k < 3; ++k)
        for (int i = 0; i < n; ++i) {
            const int a = k * n + i, d = k * n + (i + 1) % n;
            for (int j : {a, d, d + n, a, d + n, a + n}) ix.push_back(j);
        }
    SDL_RenderGeometry(r, nullptr, v.data(), int(v.size()), ix.data(), int(ix.size()));
}
void framePicture(Box b, SDL_Texture *t) {
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    frameFill(b, t, snapped(b.x, b.y, pixels(b.w), pixels(b.h)), {1, 1, 1, 1});
}
// Draws inside a part of the current clipping area, and puts that area back.
template <class F> void within(Box b, F &&draw) {
    SDL_Rect old{};
    const bool had = SDL_RenderClipEnabled(r);
    SDL_GetRenderClipRect(r, &old);
    const Box part = had ? overlap(b, {old.x, old.y, old.w, old.h}) : b;
    if (part.w <= 0 || part.h <= 0) return;
    const SDL_Rect now{part.x, part.y, part.w, part.h};
    SDL_SetRenderClipRect(r, &now);
    draw();
    SDL_SetRenderClipRect(r, had ? &old : nullptr);
}
// Controls on top of a picture or model: flat, quiet and the same in every style.
bool flatTool(Box t, const char *art, int action, Box clip, bool on = false, bool enabled = true) {
    const bool hot = enabled && hit(overlap(t, clip), action);
    const Color ground = ascii() ? 0x1c1c1f : 0x171a2a;
    rect(t, on ? 0xe6e6ee : hot ? 0x3a3c4a : ground, 8, on || hot ? 255 : 225);
    icon(art, t.x + (t.w - 16) / 2, t.y + (t.h - 16) / 2, 16, on ? 0x101018 : !enabled ? 0x6c6c78 : fg);
    return hot;
}
