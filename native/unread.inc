// Unread replies: a small red ball, made in each style's own material. Included in Native.
// OpenClaw keeps the read state, so a chat read here is also read in the Control UI, and the other way round.
std::function<bool()> watching = [this] { return bool(SDL_GetWindowFlags(SDL_GetRenderWindow(r)) & SDL_WINDOW_INPUT_FOCUS); };
int unreadChats(const string &section = {}) const {
    return std::count_if(chat.rows.begin(), chat.rows.end(), [&](auto &row) { return chat.unread(row) && row.state == "active" && (section.empty() || (row.section == section && listed(row))); });
}
void acknowledge() { // A reply counts as read only while its chat is really on the screen.
    if (chatOn() && transcriptBox.w > 0 && watching()) chat.acknowledge();
}
static SDL_FColor red(float k) { // 0 dark, 1 bright
    return {.36f + .64f * k, .02f + .30f * k * k, .06f + .30f * k * k, 1};
}
void unreadBall(float cx, float cy, float radius, int count = 0) { // A count is written on the ball
    if (ascii()) { // Few characters, large enough to read: an "@" (or the count) inside a ring lit from the top left.
        radius += count ? 1.5f : 2;
        ruby(cx, cy, radius - 1, 40, 0, {.46f, .03f, .07f, 1}, {.18f, .0f, .03f, 1});
        auto stamp = [&](const Sheet &g, char c, float x, float y, float lit) {
            put(g, c, x * scale - g.w * .5f, y * scale - g.h * (c == '*' ? .34f : .5f), 1); // The star sits high in its cell.
            for (size_t i = cells.size() - 4; i < cells.size(); ++i) cells[i].color = {1, .16f + .34f * lit, .20f + .32f * lit, .45f + .55f * lit};
        };
        const auto &ring = sheet(7);
        const int n = count ? 14 : 10;
        for (int i = 0; i < n; ++i) {
            const float a = i * 6.2831853f / n, lit = .5f - .5f * std::cos(a - .7853982f);
            stamp(ring, lit > .72f ? '*' : lit > .3f ? '+' : ':', cx + std::cos(a) * (radius - 1), cy + std::sin(a) * (radius - 1), lit);
        }
        flush(ring);
        if (!count) {
            const auto &core = sheet(int(std::lround(radius * 1.35f)));
            stamp(core, '@', cx, cy, .8f);
            flush(core);
        }
    } else
        ball(cx, cy, radius);
    if (count) {
        const string label = count > 99 ? "99" : to_string(count);
        const int size = count > 9 ? 10 : 12;
        text(label, cx + .7f, int(std::lround(cy)) + 1, size, 0x3a0208, true, 2);
        text(label, cx, int(std::lround(cy)), size, 0xffffff, true, 2);
    }
}
// The same red as the unread ball, for what stops something.
void redButton(Box b, int action, const string &label, bool can = true) {
    const bool over = can && hit(b, action), down = over && pressed == action;
    const float lit = warmth(b, over), k = ascii() ? 15.f : jupiter() ? b.h * .5f : 7.f, cut = std::min(k, b.h * .5f);
    std::vector<SDL_FPoint> in, out;
    for (auto [rim, list] : {std::pair{-.5f / scale, &in}, {.5f / scale, &out}}) {
        const float l = b.x - rim, t = b.y - rim, rr = b.x + b.w + rim, bb = b.y + b.h + rim;
        if (s.theme == State::Pso) *list = {{l + cut, t}, {rr - cut, t}, {rr, t + cut}, {rr, bb - cut}, {rr - cut, bb}, {l + cut, bb}, {l, bb - cut}, {l, t + cut}};
        else
            for (int i = 0; i < 40; ++i) {
                const int q = i / 10;
                const float a = (q - 1 + i % 10 / 9.f) * 1.5707963f, cx = q < 2 ? rr - cut : l + cut, cy = q == 1 || q == 2 ? bb - cut : t + cut;
                list->push_back({cx + std::cos(a) * cut, cy + std::sin(a) * cut});
            }
    }
    const float top = ascii() ? .56f : .78f, low = ascii() ? .12f : .34f;
    auto tone = [&](SDL_FPoint p, float alpha) {
        const float at = std::clamp((p.y - b.y) / b.h * .75f + (p.x - b.x) / b.w * .25f, 0.f, 1.f);
        auto c = red(std::clamp((top + (low - top) * at) + .16f * lit - (down ? .14f : 0), 0.f, 1.f));
        c.a = alpha * (can ? 1 : .4f);
        return c;
    };
    std::vector<SDL_Vertex> v{{{b.x + b.w * .5f, b.y + b.h * .5f}, tone({b.x + b.w * .5f, b.y + b.h * .5f}, 1), {}}};
    std::vector<int> ix;
    const int n = in.size();
    for (int i = 0; i < n; ++i) v.push_back({in[i], tone(in[i], 1), {}}), v.push_back({out[i], tone(out[i], 0), {}});
    for (int i = 0; i < n; ++i) {
        const int a = 1 + 2 * i, d = 1 + 2 * ((i + 1) % n);
        for (int j : {0, a, d, a, d, d + 1, a, d + 1, a + 1}) ix.push_back(j);
    }
    SDL_RenderGeometry(r, nullptr, v.data(), int(v.size()), ix.data(), int(ix.size()));
    if (ascii()) { // The ring of the ball, along the rim
        const auto &g = sheet(8);
        for (int i = 0, m = int((b.w - 14) * scale / g.w); i < m; ++i)
            for (int side : {0, 1}) {
                put(g, side ? '.' : i % 3 ? ':' : '+', (b.x + 7) * scale + float(i) * g.w, (side ? b.y + b.h - 4 : b.y + 4) * scale - g.h * .5f, 1);
                for (size_t c = cells.size() - 4; c < cells.size(); ++c) cells[c].color = {1, .34f, .38f, side ? .35f : .6f + .3f * lit};
            }
        flush(g);
    }
    text(label, b.x + b.w / 2, b.y + b.h / 2, 13, 0xffffff, true, 2);
}
// A filled circle with a soft outline, brighter towards the top left.
void ruby(float cx, float cy, float radius, int n, float turn, SDL_FColor light, SDL_FColor dark, float solid = 1) {
    std::vector<SDL_Vertex> v;
    auto tone = [&](float a, float alpha) {
        const float k = .5f - .5f * std::cos(a - .7853982f);
        return SDL_FColor{dark.r + (light.r - dark.r) * k, dark.g + (light.g - dark.g) * k, dark.b + (light.b - dark.b) * k, alpha * solid};
    };
    const float half = .6f / scale;
    for (int i = 0; i < n; ++i) {
        const float a = turn + i * 6.2831853f / n, b = turn + (i + 1) * 6.2831853f / n;
        auto at = [&](float angle, float d) { return SDL_FPoint{cx + std::cos(angle) * d, cy + std::sin(angle) * d}; };
        const SDL_FColor mid{(light.r + dark.r) / 2, (light.g + dark.g) / 2, (light.b + dark.b) / 2, solid};
        v.push_back({{cx, cy}, mid, {}});
        v.push_back({at(a, radius - half), tone(a, 1), {}});
        v.push_back({at(b, radius - half), tone(b, 1), {}});
        for (auto [angle, d, alpha] : {std::tuple{a, radius - half, 1.f}, {b, radius - half, 1.f}, {b, radius + half, 0.f}, {a, radius - half, 1.f}, {b, radius + half, 0.f}, {a, radius + half, 0.f}})
            v.push_back({at(angle, d), tone(angle, alpha), {}});
    }
    SDL_RenderGeometry(r, nullptr, v.data(), int(v.size()), nullptr, 0);
}
void ball(float cx, float cy, float radius) { // Jupiter: a smooth glass orb. PSO J318.5: a cut ruby.
    constexpr int most = 32;
    const int n = jupiter() ? most : 8;
    const float turn = jupiter() ? 0 : .3926991f;
    SDL_Vertex v[most * 6];
    int c = 0;
    auto at = [&](int i, float k) { const float a = turn + i * 6.2831853f / n; return SDL_FPoint{cx + std::cos(a) * radius * k, cy + std::sin(a) * radius * k}; };
    auto tone = [&](int i) { const float a = turn + i * 6.2831853f / n; return .5f - .5f * std::cos(a - .7853982f); }; // Lit from the top left
    auto draw = [&] { SDL_RenderGeometry(r, nullptr, v, c, nullptr, 0); c = 0; };
    // A faint red halo that also softens the outline.
    for (int i = 0; i < n; ++i) {
        const SDL_FColor in{1, .12f, .2f, .38f}, out{1, .12f, .2f, 0};
        const auto a = at(i, .98f), b = at(i + 1, .98f), d = at(i + 1, 1.6f), e = at(i, 1.6f);
        for (auto [p, k] : {std::pair{a, in}, {b, in}, {d, out}, {a, in}, {d, out}, {e, out}}) v[c++] = {p, k, {}};
    }
    draw();
    if (jupiter()) {
        const SDL_FPoint light{cx - radius * .3f, cy - radius * .35f};
        for (int i = 0; i < n; ++i) {
            v[c++] = {light, {1, .66f, .62f, 1}, {}};
            v[c++] = {at(i, 1), red(.25f + .45f * tone(i)), {}};
            v[c++] = {at(i + 1, 1), red(.25f + .45f * tone(i + 1)), {}};
        }
        return draw();
    }
    for (int i = 0; i < n; ++i) { // Flat facets around a flat table
        const auto side = red(.12f + .78f * tone(i) * tone(i + 1)), top = red(.62f + .2f * tone(i));
        const auto a = at(i, 1), b = at(i + 1, 1), d = at(i + 1, .52f), e = at(i, .52f);
        for (auto p : {a, b, d, a, d, e}) v[c++] = {p, side, {}};
        if (c + 9 > most * 6) draw();
        for (auto p : {SDL_FPoint{cx, cy}, e, d}) v[c++] = {p, top, {}};
    }
    draw();
}
