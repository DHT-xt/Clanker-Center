// The Clanker mark in characters: a turning gear, a still "C" and a blue pointer in its mouth. Included in Native.
// assets/ascii/generate.py draws the icon of the application from the same shape.
double gearTurn = 0; // Radians. The gear hurries a little while OpenClaw is working.
Uint64 gearTick = 0;
static constexpr SDL_FColor markBlue{.33f, .76f, .95f, 1};
void turnGear() {
    const auto now = tick();
    const bool busy = s.live && (working() || std::any_of(chat.rows.begin(), chat.rows.end(), [](auto &row) { return row.active; }));
    if (gearTick && now > gearTick && !s.paused && !s.modal) gearTurn = std::fmod(gearTurn + std::min<Uint64>(now - gearTick, 200) / 1000. * (busy ? .9 : .28), 6.283185307179586);
    gearTick = now;
}
struct Inked {
    float light = 0; // 0 is empty
    bool blue = false;
};
// One point of the mark; the tips of the teeth lie at distance 1. Light comes from the top left and does not turn.
static Inked markAt(float x, float y, float turn, float pulse) {
    const float d = std::hypot(x, y);
    if (d > 1.02f) return {};
    const float lit = d > 0 ? (-x - y) / d * .7071f : 0;
    if (d > .655f) {
        constexpr float step = .5235988f; // Twelve teeth
        const float a = std::atan2(y, x) - turn, off = std::abs(std::remainder(a, step));
        const float wide = .165f - .06f * std::clamp((d - .8f) / .2f, 0.f, 1.f); // Teeth narrow towards the tip.
        if (d > .80f && off > wide) return {};
        const float edge = std::abs(d - .73f) / .075f, bevel = d > .80f ? .72f : .62f - .12f * std::min(1.f, edge * edge);
        return {std::clamp(bevel + .27f * lit, .3f, 1.f)};
    }
    if (x > .2f && x < .57f && std::abs(y) < (x - .2f) * .36f) return {.80f + .20f * pulse, true};
    if (d > .27f && d < .55f && !(x > 0 && std::abs(y) < x * .56f)) {
        const float mid = (d - .41f) / .14f; // Rounded like a tube
        return {std::clamp(.80f + .24f * lit * (mid > 0 ? 1.f : -.6f) - .16f * mid * mid, .3f, 1.f)};
    }
    return {};
}
void markLarge(float cx, float cy, float radius) {
    static constexpr char steps[] = ".:-=+*%#@";
    const auto &g = sheet(std::max(6, int(std::lround(radius / 18))));
    const float pulse = .5f + .5f * std::sin(float(std::fmod(spaceTime, 1000.)) * 2.4f), x0 = std::round(cx * scale), y0 = std::round(cy * scale), rr = radius * scale;
    const int cols = int(rr / g.w) + 1, rows = int(rr / g.h) + 1;
    for (int row = -rows; row <= rows; ++row)
        for (int col = -cols; col <= cols; ++col) {
            float light = 0, blue = 0;
            int full = 0;
            for (float v : {-.3f, 0.f, .3f}) // Several looks per cell keep the turning teeth smooth.
                for (float u : {-.3f, .3f}) {
                    const auto at = markAt((col + u) * g.w / rr, (row + v) * g.h / rr, float(gearTurn), pulse);
                    if (at.light > 0) ++full, light += at.light, blue += at.blue;
                }
            if (full < 3) continue;
            light /= full;
            const float part = full / 6.f, tone = light * (.45f + .55f * part);
            put(g, steps[std::clamp(int(tone * 9), 0, 8)], x0 + (col - .5f) * g.w, y0 + (row - .5f) * g.h, 1);
            const float bright = .30f + .70f * tone;
            const bool pointer = blue * 2 >= full;
            for (size_t i = cells.size() - 4; i < cells.size(); ++i)
                cells[i].color = pointer ? SDL_FColor{markBlue.r * bright, markBlue.g * bright, markBlue.b * bright, 1} : SDL_FColor{bright * .97f, bright * .98f, bright, 1};
        }
    flush(g);
}
// Where a shaded picture has no room: every tooth is one character, and the C is a letter.
void markSmall(float cx, float cy, float radius) {
    const auto &g = sheet(std::max(8, int(std::lround(radius * .46f))));
    const float ring = radius - g.h * .36f / scale;
    for (int i = 0; i < 24; ++i) {
        const bool tooth = i % 2 == 0;
        const float a = float(gearTurn) + i * .2617994f, d = tooth ? ring : ring * .80f, lit = .5f - .5f * std::cos(a - .7853982f);
        put(g, tooth ? '#' : '.', (cx + std::cos(a) * d) * scale - g.w * .5f, (cy + std::sin(a) * d) * scale - g.h * (tooth ? .5f : .68f), 1);
        const float bright = tooth ? .52f + .48f * lit : .45f;
        for (size_t k = cells.size() - 4; k < cells.size(); ++k) cells[k].color = {bright * .97f, bright * .98f, bright, 1};
    }
    flush(g);
    const float pulse = .5f + .5f * std::sin(float(std::fmod(spaceTime, 1000.)) * 2.4f), k = .82f + .18f * pulse;
    text("C", cx, int(std::lround(cy)), int(std::lround(radius * 1.12f)), 0xf6f7fb, true, 2);
    const auto &p = sheet(std::max(8, int(std::lround(radius * .56f))));
    put(p, '<', (cx + radius * .32f) * scale - p.w * .5f, cy * scale - p.h * .5f, 1);
    for (size_t i = cells.size() - 4; i < cells.size(); ++i) cells[i].color = {markBlue.r * k, markBlue.g * k, markBlue.b * k, 1};
    flush(p);
}
