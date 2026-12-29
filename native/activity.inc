// Working indicators. Included in Native.
Uint64 fixedTick = 0; // Set by tests for repeatable frames.
Uint64 tick() const { return fixedTick ? fixedTick : SDL_GetTicks(); }
bool working() const { return chat.active || !chat.pending.empty(); }
void spinner(int cx, int cy) {
    if (ascii()) {
        auto &g = sheet(14);
        return asciiText(string(1, "|/-\\"[tick() / 110 % 4]), cx - g.w * .5f / scale, cy, 14, .95f);
    }
    int head = int(tick() / 90 % 8);
    for (int i = 0; i < 8; ++i) {
        float a = i * .78539816f;
        int age = (head - i + 8) % 8;
        rect({cx - 1 + int(std::lround(5 * std::cos(a))), cy - 1 + int(std::lround(5 * std::sin(a))), 2, 2}, ice,
             1, 255 - age * 29);
    }
}
struct Pose {
    float at, angle;
};
template <size_t N> static float pose(const Pose (&keys)[N], float t) {
    for (size_t i = 1; i < N; ++i)
        if (t <= keys[i].at) {
            float u = 1 - (t - keys[i - 1].at) / (keys[i].at - keys[i - 1].at);
            return keys[i].angle + (keys[i - 1].angle - keys[i].angle) * u * u;
        }
    return keys[N - 1].angle;
}
// Same silhouette and 2.4 s double snip as OpenClaw's own indicator (MIT).
void claw(int x, int y, int size) {
    if (ascii()) { // A small comet instead: three cells there, three back.
        const int at = int(tick() / 130 % 8), head = at < 4 ? at : 7 - at;
        string line = "    ";
        for (int i = 0; i < 4; ++i)
            line[i] = i == head ? '*' : std::abs(i - head) == 1 && (at < 4 ? i < head : i > head) ? '=' : std::abs(i - head) == 2 && (at < 4 ? i < head : i > head) ? '-' : '.';
        return asciiText(line, x - 3, y + size / 2, 12, .95f);
    }
    static constexpr Pose body[] = {{0, 0},    {.06f, 0}, {.10f, -4}, {.16f, 3}, {.22f, -4},
                                    {.26f, -4}, {.32f, 3}, {.42f, 0},  {1, 0}};
    static constexpr Pose jaw[] = {{0, -10},    {.06f, -10}, {.10f, -26}, {.16f, 4}, {.22f, -24},
                                   {.26f, -24}, {.32f, 4},   {.42f, -10}, {1, -10}};
    float t = tick() % 2400 / 2400.f, turn = pose(body, t), a = turn * .01745329f;
    auto part = [&](const char *name, float px, float py, float angle) {
        auto tex = texture(name);
        SDL_SetTextureColorMod(tex, ice >> 16, ice >> 8, ice);
        // Rotate the pivot with the claw, then the part around its pivot.
        float dx = px - .5f, dy = py - .5f;
        SDL_FPoint pivot{px * size, py * size};
        SDL_FRect d{x + size * (.5f + dx * std::cos(a) - dy * std::sin(a)) - pivot.x,
                    y + size * (.5f + dx * std::sin(a) + dy * std::cos(a)) - pivot.y, float(size), float(size)};
        SDL_RenderTextureRotated(r, tex, nullptr, &d, angle, &pivot, SDL_FLIP_NONE);
    };
    part("claw/body", .5f, .5f, turn);
    part("claw/jaw", 8.6f / 24, 11.f / 24, turn + pose(jaw, t));
}
static string elapsed(long long ms) {
    auto n = std::max(0LL, ms / 1000);
    auto two = [](long long v) { return (v < 10 ? "0" : "") + to_string(v); };
    return n < 60     ? to_string(n) + "s"
           : n < 3600 ? to_string(n / 60) + "m " + two(n % 60) + "s"
                      : to_string(n / 3600) + "h " + two(n / 60 % 60) + "m";
}
void workingLine(int x, int cy) {
    claw(x, cy - 11, 22);
    string label = chat.active ? "Working…" : "Sending…";
    text(label, x + 32, cy, 13, fg);
    if (chat.active && chat.since > 0)
        text("·  " + elapsed(Conversations::now() - chat.since), x + 40 + measure(label, 13), cy, 13, dim);
}
int cadence() const override { // Characters move in steps; only live content needs more frames.
    if (easing)
        return 12;
    if (s.modal == Search)
        return 120; // The cursor blinks.
    if (s.live && s.page == ProfilePage && !s.paused) return 33; // The fullest days of the year shimmer.
    if (!busyView() && s.page) return 66; // Only the turning mark
    return ascii() && !(s.live && s.page == AnkiPage && SDL_GetTicks() - cardMoved < 400) && !(chatsPage() && (modelsMoving || (pageShown() && SDL_GetTicks() - pageMoved < 700))) ? 66 : 32;
}
bool animated() const override { return (!s.paused && !s.modal) || busyView(); } // The mark in the corner always turns.
bool busyView() const { // Something besides the mark is moving.
    if (easing || s.modal == Search)
        return true;
    if (s.live && s.page == AnkiPage && !s.modal && (study.state == Study::Opening || study.state == Study::Busy || (study.card && !cardTexture) || SDL_GetTicks() - cardMoved < 400))
        return true;
    if (s.live && s.page == ProfilePage && !s.modal && mine.groups.is_null()) return true;
    if (s.live && s.page == UsagePage && !s.modal && (use.loading || !use.data.is_object() || (!use.open.empty() && use.detail.is_null()))) return true;
    if (!s.modal && courseBusy()) return true;
    if (!s.live || s.modal || (s.page > 1 && !chatOn()))
        return false;
    if (chatsPage() && pageShown() && SDL_GetTicks() - pageMoved < 700)
        return true;
    if (chatOn() && (modelsMoving || chat.dictation != Conversations::Quiet || !chat.speechId.empty()))
        return true;
    if (overlayOpen())
        return false;
    auto busy = [](auto &row) { return row.active; };
    if (!s.page)
        return std::any_of(chat.rows.begin(), chat.rows.begin() + std::min<size_t>(3, chat.rows.size()), busy);
    return working() || std::any_of(chat.rows.begin(), chat.rows.end(), busy);
}
