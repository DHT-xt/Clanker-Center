// The menu that grows from the name in the lower-left corner, and the Settings page. Included in Native.
static constexpr int SettingsPage = 10;
bool cornerMenu = false;
Uint64 cornerSince = 0;
Box cornerFrom{}; // The name it grows from
struct CornerEntry { const char *label, *note; int page; };
std::vector<CornerEntry> cornerEntries() const {
    std::vector<CornerEntry> v;
    if (s.live) v.push_back({"profile", "name, photo, connections", ProfilePage});
    v.push_back({"settings", "theme, font", SettingsPage});
    return v;
}
// A terminal to look at, a menu to click: the trunk rises from the prompt and each branch is a button.
void cornerTree() {
    shield();
    const auto list = cornerEntries();
    constexpr int rowH = 38, foot = 40, w = 356;
    const int h = foot + int(list.size()) * rowH + 14;
    const float grown = smooth((tick() - cornerSince) / 170.f);
    if (grown < 1) easing = true;
    const Box whole{std::max(12, cornerFrom.x), cornerFrom.y - 10 - h, w, h};
    const int up = std::max(foot, int(std::lround(h * grown)));
    const Box b{whole.x, whole.y + whole.h - up, w, up};
    hit(b, ChatMenu + 999); // Clicks on the frame do nothing.
    hand = false;
    for (int i = 1; i <= 6; ++i) frameFill({b.x - i, b.y - i + 3, b.w + 2 * i, b.h + 2 * i}, 0x000000, 26);
    frameFill(b, 0x050507, 252);
    frameLine(b, ice, ascii() ? 120 : 90);
    const int base = b.y + b.h - 21, trunk = b.x + 26;
    const SDL_Rect clip{b.x, b.y, b.w, b.h};
    SDL_SetRenderClipRect(r, &clip);
    string typed;
    for (int i = 0; i < int(list.size()); ++i) { // The first branch is the one closest to the name.
        const Box row{b.x + 44, base - 19 - (i + 1) * rowH + 2, b.w - 54, rowH - 4};
        const int cy = row.y + row.h / 2, action = CornerPick + i;
        const bool over = grown > .6f && hit(row, action), last = i + 1 == int(list.size());
        const int below = i ? cy + rowH : base - 12;
        if (ascii()) {
            auto &g = sheet(12);
            for (float y = below * scale - g.h * .7f; y > cy * scale; y -= g.h * .8f) put(g, '|', trunk * scale - g.w * .5f, y, .6f);
            put(g, last ? '.' : '+', trunk * scale - g.w * .5f, cy * scale - g.h * (last ? .62f : .5f), .8f);
            for (float x = trunk * scale + g.w * .5f; x < (row.x + 4) * scale; x += g.w) put(g, '-', x, cy * scale - g.h * .5f, .6f);
            flush(g);
        } else {
            rect({trunk, cy, 1, below - cy}, ice, 0, 130);
            rect({trunk, cy, row.x + 2 - trunk, 1}, ice, 0, 130);
        }
        if (over) {
            typed = string("open ") + list[i].label;
            frameFill(row, ice, pressed == action ? 60 : 36);
        }
        text(over ? ">" : " ", row.x + 10, cy, 14, fg, 3);
        text(list[i].label, row.x + 26, cy, 14, over ? 0xffffff : fg, 3);
        text(list[i].note, row.x + row.w - 10, cy, 11, dim, 3, 1);
    }
    string who = folded(userName());
    who = who.substr(0, std::min(who.find(' '), size_t(14)));
    const string prompt = who + "@clanker ~ $ ";
    text(prompt, b.x + 18, base, 13, dim, 3);
    const int at = b.x + 18 + measure(prompt, 13, 3);
    text(typed, at, base, 13, fg, 3);
    if (s.paused || tick() / 530 % 2 == 0) rect({at + measure(typed, 13, 3) + 1, base - 8, 8, 15}, ice, 0, 210);
    SDL_SetRenderClipRect(r, nullptr);
}
// Settings -------------------------------------------------------------------
void themeSample(Box b, int look) { // A small window in the colours of that style, whatever the current one is
    const Color ground[] = {0x15153a, 0x16283a, 0x09090b}, pane[] = {0x2a2a58, 0x2c4a5c, 0x18181b}, mark[] = {0xc5c8ff, 0x88e7e0, 0xf0f0f4}, second[] = {0x6a6cc0, 0xffb6d7, 0x66666e};
    const int k = look == State::Pso ? 3 : 8;
    keepColor = true;
    rect(b, 0x9a9aa8, k + 1, 70);
    rect({b.x + 1, b.y + 1, b.w - 2, b.h - 2}, ground[look], k);
    const Box side{b.x + 8, b.y + 8, b.w / 5, b.h - 16}, main{b.x + 16 + b.w / 5, b.y + 8, b.w - b.w / 5 - 24, b.h - 16};
    rect(side, pane[look], k - 1);
    rect(main, pane[look], k - 1);
    for (int i = 0; i < 4; ++i) rect({side.x + 6, side.y + 9 + i * 11, side.w - 12, 4}, i ? second[look] : mark[look], look == State::Pso ? 0 : 2, i ? 150 : 255);
    if (look == State::Ascii) {
        const char *art[] = {"  .:-=+*#%@#*+=-:.", " .:=*#%@@%#+-:.  .", ".-+*##*+=-:.  .:-="};
        for (int i = 0; i < 3; ++i) text(string(art[i]).substr(0, std::max(4, (main.w - 20) / 8)), main.x + 10, main.y + 16 + i * 14, 12, 0xb8b8c0, 3);
    } else {
        rect({main.x + 10, main.y + 11, main.w * 45 / 100, 6}, mark[look], look == State::Pso ? 0 : 3);
        rect({main.x + 10, main.y + 25, main.w * 70 / 100, 4}, second[look], look == State::Pso ? 0 : 2, 170);
        rect({main.x + 10, main.y + 35, main.w * 58 / 100, 4}, second[look], look == State::Pso ? 0 : 2, 170);
    }
    rect({main.x + main.w - 44, main.y + main.h - 20, 34, 12}, mark[look], look == State::Pso ? 2 : 6);
    keepColor = false;
}
void settingsPage(int x, int w) {
    // Theme
    const int gap = 14, tile = (w - 48 - gap * (State::Looks - 1)) / State::Looks;
    surface({x, 90, w, 316}, 25, Glass::Smoke);
    heading("Theme", x + 24, 122, 18);
    for (int i = 0; i < State::Looks; ++i) {
        const Box b{x + 24 + i * (tile + gap), 150, tile, 178};
        const bool over = hit(b, Theme + i), now = s.theme == i;
        now ? surface(b, 18, Glass::Selected, over, pressed == Theme + i) : surface(b, 18, Glass::Clear, over, pressed == Theme + i);
        themeSample({b.x + 14, b.y + 14, b.w - 28, 100}, i);
        text(State::lookName[i], b.x + 16, b.y + 134, 14, fg, true);
        text(fit(State::lookNote[i], b.w - 60, 12), b.x + 16, b.y + 155, 12, dim);
        if (now) icon("check", b.x + b.w - 34, b.y + 136, 17, ice);
    }
    const Box moves{x + 14, 342, w - 28, 50};
    const bool hot = hit(moves, Motion);
    glow(moves, 15, hot, pressed == Motion);
    text("Background animation", moves.x + 12, moves.y + 16, 14, fg, true);
    text(s.paused ? "Paused" : "Stars, waves and the sky keep moving", moves.x + 12, moves.y + 35, 12, dim);
    toggleSwitch({moves.x + moves.w - 60, moves.y + 13, 46, 24}, !s.paused, hot);
    // Font
    surface({x, 424, w, 232}, 25, Glass::Smoke);
    heading("Font", x + 24, 456, 18);
    for (int i = 0; i < 2; ++i) {
        const Box b{x + 14, 482 + i * 80, w - 28, 74};
        const bool here = i == 0 || guest[0], now = here && (fontPick == 1 && guest[0] ? 1 : 0) == i;
        const Box add{b.x + b.w - 124, b.y + 19, 110, 36};
        const bool over = here ? hit(b, SettingsFont + i) : false;
        now ? surface(b, 16, Glass::Selected, over, pressed == SettingsFont + i) : glow(b, 16, over, pressed == SettingsFont + i);
        askRadio(b.x + 22, b.y + 37, now, false);
        const int own = i ? guest[0] ? 6 : 5 : 5; // Each one is written in itself.
        text(fontNames[i], b.x + 46, b.y + 25, 17, here ? fg : dim, own);
        if (here) {
            text(i ? "Yours" : "Always here", b.x + 46, b.y + 50, 12, dim);
            const string sample = "The quick brown fox jumps over 0123456789  ·  Olá, ação";
            const int left = b.x + 210, room = b.w - 250;
            string part = sample;
            while (!part.empty() && measure(part, 16, own) > room) {
                do part.pop_back();
                while (!part.empty() && (part.back() & 0xc0) == 0x80);
                if (!part.empty() && (unsigned char)part.back() >= 0xc0) part.pop_back();
            }
            text(part, left, b.y + 37, 16, now ? fg : 0xc8c8d4, own);
            if (now) icon("check", b.x + b.w - 34, b.y + 28, 17, ice);
        } else {
            text(fit("Not on this computer. Anthropic does not offer it for download; add the files if you have them.", b.w - 190, 12), b.x + 46, b.y + 50, 12, dim);
            chatButton(add, SettingsFontAdd, "Add files…", s.live);
        }
    }
}
bool settingsAction(int a) {
    if (a >= CornerPick && a < CornerPick + 8) {
        const auto list = cornerEntries();
        closeOverlays();
        if (a - CornerPick < int(list.size())) s.act(Page + list[a - CornerPick].page);
    } else if (a >= SettingsFont && a < SettingsFont + 2) pickFont(a - SettingsFont);
    else if (a == SettingsFontAdd) addFonts();
    else return false;
    return true;
}
