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
