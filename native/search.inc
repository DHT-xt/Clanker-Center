// Terminal-style search: a prompt at the top of the window that opens into a list. Included in Native.
struct Found {
    string kind, label, detail, id;
    int action = 0, score = 0;
    string key() const { return kind + '\n' + id + '\n' + to_string(action); }
};
std::vector<Found> found;
int searchAt = 0, searchTop = 0, searchLines = 9;
size_t searchCaret = 0;
bool searchOpen = false;
Uint64 searchTyped = 0;
Box searchBar() const {
    // Centred on the window; only when the title is in the way does it use the gap.
    const int left = edge() + 268, right = s.w - 28, half = std::min(s.w / 2 - left, right - s.w / 2);
    const int w = half >= 150 ? std::min(560, half * 2) : std::min(560, right - left), mid = half >= 150 ? s.w / 2 : (left + right) / 2;
    return {mid - w / 2, 22, w, 40};
}
// Lower case without accents, plus where each folded character starts in the original.
static string folded(const string &value, std::vector<size_t> *starts = nullptr) {
    static constexpr const char *plain[] = {"aaaaaaaceeeeiiiidnooooo", "ouuuuyts"}; // U+00E0..F6, U+00F8..FF
    string out;
    for (const char *p = value.c_str(); *p;) {
        const size_t at = p - value.c_str();
        Uint32 c = SDL_StepUTF8(&p, nullptr);
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c >= 0xc0 && c <= 0xde && c != 0xd7) c += 32;
        if (c >= 0xe0 && c <= 0xf6) c = plain[0][c - 0xe0];
        else if (c >= 0xf8 && c <= 0xff) c = plain[1][c - 0xf8];
        if (c >= 0x300 && c <= 0x36f) continue; // Combining accents
        if (starts) starts->push_back(at);
        out += c < 128 ? char(c) : '\x7f';
    }
    if (starts) starts->push_back(value.size());
    return out;
}
void lookUp() {
    std::vector<string> words;
    for (size_t at = 0; at < s.query.size();) {
        size_t end = std::min(s.query.find(' ', at), s.query.size());
        if (end > at) words.push_back(folded(s.query.substr(at, end - at)));
        at = end + 1;
    }
    std::vector<Found> list;
    auto add = [&](Found f) {
        const string label = folded(f.label), all = label + ' ' + folded(f.detail) + ' ' + f.kind;
        for (auto &w : words)
            if (all.find(w) == string::npos) return;
        if (!words.empty()) {
            const auto at = label.find(words[0]);
            f.score = at == 0 ? 0 : at == string::npos ? 3 : label[at - 1] == ' ' ? 1 : 2;
        }
        list.push_back(std::move(f));
    };
    if (s.live)
        for (size_t i = 0; i < chat.rows.size(); ++i)
            if (!words.empty() || i < 5) {
                auto &row = chat.rows[i];
                if (row.state != "active") continue;
                add({"chat", row.title, sectionLabel(row.section), row.key});
            }
    for (int p = 0; p < (s.live ? 12 : 7); ++p)
        if (!s.live || p != 2) add({"page", nav[p], p == 7 || p == 11 ? "Learning" : "", "", Page + p}); // Learning itself is only a folder.
    if (s.live)
        for (auto &p : projects)
            add({"project", p.title, "", p.id});
    if (s.live)
        for (auto &c : courses)
            add({"study", c.title, "", c.id});
    if (s.live && !words.empty())
        for (auto &t : tasksOf()) add({"task", t.title, t.date == dayNow() ? "Today" : studyDay(t.date), t.topic + '\n' + to_string(t.day)});
    if (s.live)
        for (auto &f : chat.details.files)
            add({"file", f.name, folderOf(f.path), f.id});
    for (int p = s.live ? 3 : 1; p < 7 && !words.empty(); ++p)
        for (int i = 0; i < int(items[p].size()) && !(s.live && (p == ProjectsPage || p == TasksPage)); ++i)
            add({folded(nav[p]).substr(0, 8), items[p][i].title, items[p][i].sub, "", s.rowAction(p, i)});
    for (int i = 0; i < State::Looks; ++i)
        add({"style", State::lookName[i], State::lookNote[i], "", Theme + i});
    if (s.live && chat.online && chat.write)
        add({"run", "New chat", "", "", ChatNew});
    add({"run", s.paused ? "Resume animation" : "Pause animation", "", "", Motion});
    std::stable_sort(list.begin(), list.end(), [](auto &a, auto &b) { return a.score < b.score; });
    found = std::move(list);
    searchAt = std::clamp(searchAt, 0, std::max(0, int(found.size()) - 1));
}
void searchChanged() {
    searchAt = searchTop = 0;
    searchTyped = tick();
    s.revision++;
    lookUp();
}
void openFound(const Found &f) {
    s.modal = 0;
    s.revision++;
    if (f.kind == "chat") {
        goTo(f.id);
    } else if (f.kind == "task") {
        openTask(f.id.substr(0, f.id.find('\n')), std::atoi(f.id.c_str() + f.id.find('\n') + 1));
    } else if (f.kind == "study") {
        openCourse(f.id);
    } else if (f.kind == "project") {
        enterProject(f.id);
    } else if (f.kind == "file") {
        if (!chatsPage()) goTo(chat.key);
        for (auto &v : chat.details.files)
            if (v.id == f.id) {
                if (v.view == "none") saveFile(v.id);
                else showDoc(v.id, v.name);
                break;
            }
    } else if (f.action == ChatNew) {
        if (!inProject()) s.act(Page + 1);
        chat.newChat(inProject() ? category(nowProject()->home) : "");
    } else {
        projectAction(f.action), taskAction(f.action), courseAction(f.action);
        s.act(f.action);
    }
}
void moveFound(int by) {
    const int n = found.size();
    if (n) searchAt = (searchAt + by % n + n) % n;
}
bool searchInput(SDL_Event &e) override {
    auto step = [&](size_t at, int by) {
        do at += by;
        while (at > 0 && at < s.query.size() && (s.query[at] & 0xc0) == 0x80);
        return at;
    };
    auto insert = [&](const string &text) {
        string clean;
        for (char c : text)
            if (c == '\n' || c == '\t') clean += ' ';
            else if ((unsigned char)c >= 32 && c != 127) clean += c;
        if (clean.empty() || s.query.size() + clean.size() > 200) return;
        s.query.insert(searchCaret, clean);
        searchCaret += clean.size();
        searchChanged();
    };
    if (!searchOpen) { // The first key may arrive before the first frame.
        searchOpen = true;
        searchCaret = s.query.size();
        searchChanged();
    }
    searchCaret = std::min(searchCaret, s.query.size());
    if (e.type == SDL_EVENT_TEXT_INPUT) {
        insert(e.text.text);
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL) {
        searchTop = std::clamp(searchTop - int(std::lround(e.wheel.y * 2)), 0, std::max(0, int(found.size()) - searchLines));
        searchAt = std::clamp(searchAt, searchTop, std::max(searchTop, std::min(int(found.size()), searchTop + searchLines) - 1));
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION) { // Only a real movement takes the selection from the keyboard.
        const int a = actionAt(e.motion.x, e.motion.y);
        if (a >= SearchPick && a - SearchPick < int(found.size()) && (int(e.motion.x) != mx || int(e.motion.y) != my))
            searchAt = a - SearchPick;
        return false;
    }
    if (e.type != SDL_EVENT_KEY_DOWN || e.key.key == SDLK_ESCAPE)
        return false;
    const auto k = e.key.key;
    const bool ctrl = e.key.mod & SDL_KMOD_CTRL;
    searchTyped = tick();
    if (k == SDLK_UP || k == SDLK_DOWN) moveFound(k == SDLK_UP ? -1 : 1);
    else if (k == SDLK_PAGEUP || k == SDLK_PAGEDOWN)
        searchAt = std::clamp(searchAt + (k == SDLK_PAGEUP ? -searchLines : searchLines), 0, std::max(0, int(found.size()) - 1));
    else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
        if (!e.key.repeat && searchAt < int(found.size())) {
            const auto chosen = found[searchAt];
            openFound(chosen);
        }
    } else if (k == SDLK_TAB) {
        if (searchAt < int(found.size())) {
            s.query = found[searchAt].label;
            searchCaret = s.query.size();
            searchChanged();
        }
    } else if (k == SDLK_LEFT) searchCaret = searchCaret ? step(searchCaret, -1) : 0;
    else if (k == SDLK_RIGHT) searchCaret = searchCaret < s.query.size() ? step(searchCaret, 1) : searchCaret;
    else if (k == SDLK_HOME) searchCaret = 0;
    else if (k == SDLK_END) searchCaret = s.query.size();
    else if (k == SDLK_BACKSPACE && searchCaret) {
        size_t from = step(searchCaret, -1);
        if (ctrl) // One word back
            while (from && (s.query[from] == ' ' || s.query[from - 1] != ' ')) --from;
        s.query.erase(from, searchCaret - from);
        searchCaret = from;
        searchChanged();
    } else if (k == SDLK_DELETE && searchCaret < s.query.size()) {
        s.query.erase(searchCaret, step(searchCaret, 1) - searchCaret);
        searchChanged();
    } else if (ctrl && k == SDLK_U) {
        s.query.erase(0, searchCaret);
        searchCaret = 0;
        searchChanged();
    } else if (ctrl && k == SDLK_V) {
        if (char *text = SDL_GetClipboardText()) {
            insert(text);
            SDL_free(text);
        }
    }
    return true;
}
int promptText(int x, int cy, int size) {
    const string who = shortName() + "@clanker";
    for (auto [part, color] : {std::pair{who.c_str(), ice}, {":", dim}, {"~", accent}, {"$ ", dim}}) {
        text(part, x, cy, size, color, 3);
        x += measure(part, size, 3);
    }
    return x;
}
// The ">" of a terminal, from the same font as the prompt. Returns where the prompt may start.
int chevron(int x, int cy, int size, Color c) {
    text(">", x, cy, size, c, 3);
    return x + 2 * measure(">", size, 3);
}
// Pressed into the surface, in every style: dark inside, shaded from the top left, lit at the lower right lip.
void sunkenBar(Box b, float lit) {
    const float radius = jupiter() ? b.h * .5f : ascii() ? 14.f : 9.f;
    const Color deep = ascii() ? 0x030304 : jupiter() ? 0x0a0511 : 0x060713, floor = ascii() ? 0x101012 : jupiter() ? 0x180c26 : 0x0e1030;
    // A thin highlight below the rim and a wider inward shadow above it, never an outer glow.
    softEdge({b.x - 1, b.y - 1, b.w + 2, b.h + 2}, radius + 1, 2, .26f, .85f, true);
    softShape(b, radius, deep, blend(floor, ice, .035f * lit), 1);
    softEdge(b, radius, 13, .07f, .95f, true);
    softEdge(b, radius, 4, .21f, .90f, true);
    if (!ascii())
        return;
    const auto &g = sheet(8);
    field(g, b, [&](int col, int row, float x, float y) { // Light collects as characters along the lower lip.
        float nx, ny;
        const float d = edgeDistance(b, radius, x, y, nx, ny), fall = 1 + d / 9;
        if (d > -1 || d < -9)
            return;
        const float v = std::max(0.f, (nx + ny) * .70711f) * fall * .66f * (.75f + .5f * noise(col, row));
        if (v > .1f)
            put(g, shade(v), col * g.w, row * g.h, .1f + (.28f + .16f * lit) * v);
    });
    flush(g);
}
// ASCII Void: a plain terminal window. Black, flat, square, one thin line around it.
void flatTerminal(Box b, Color line) {
    rect(b, 0x000000);
    for (Box edge : {Box{b.x, b.y, b.w, 1}, Box{b.x, b.y + b.h - 1, b.w, 1}, Box{b.x, b.y, 1, b.h}, Box{b.x + b.w - 1, b.y, 1, b.h}})
        rect(edge, line);
}
void terminalBox(Box b) {
    if (ascii()) {
        flatTerminal(b, 0x6e6e74);
        rect({b.x, b.y + 29, b.w, 1}, 0x3a3a3e);
        return;
    }
    const int radius = jupiter() ? 16 : 9;
    softEdge(b, radius, 14, 0, .8f, false);
    rect({b.x - 1, b.y - 1, b.w + 2, b.h + 2}, ice, radius + 1, 95);
    softShape(b, radius, jupiter() ? 0x241734 : 0x1a1c40, jupiter() ? 0x140c22 : 0x0e1028, 1);
}
void searchPrompt() {
    const Box b = searchBar();
    const bool over = hit(b, Search);
    const float lit = warmth(b, over);
    if (ascii()) flatTerminal(b, blend(0x4a4a4f, 0xb4b4ba, lit));
    else sunkenBar(b, lit);
    const int cy = b.y + b.h / 2, x = promptText(chevron(b.x + 17, cy, 13, blend(fg, ice, .25f * lit)), cy, 13);
    const int hint = b.w >= 330 ? 62 : 0;
    int from = x;
    if (ascii()) { // The resting block cursor of a terminal that waits for you
        const int cell = std::ceil(glyph('0', 13, 3).advance);
        rect({x, cy - 8, cell, 16}, fg, 0, over || s.paused || tick() / 530 % 2 == 0 ? 235 : 0);
        from += cell + 7;
    }
    text(fit("search", b.x + b.w - 20 - hint - from, 13, 3), from, cy, 13, dim, 3);
    if (hint) text("ctrl+k", b.x + b.w - 14, cy, 12, dim, 3, 1);
}
void terminal() {
    if (!searchOpen) {
        searchOpen = true;
        searchCaret = s.query.size();
        searchTyped = tick();
        searchAt = searchTop = 0;
    }
    lookUp();
    searchLines = std::clamp((s.h - 200) / 28, 4, 9);
    searchTop = std::clamp(searchTop, std::max(0, searchAt - searchLines + 1), std::max(0, searchAt));
    searchTop = std::min(searchTop, std::max(0, int(found.size()) - searchLines));
    const int n = std::clamp(int(found.size()), 1, searchLines);
    rect({0, 0, s.w, s.h}, ascii() ? 0x000000 : 0x010614, 0, ascii() ? 170 : 120);
    hit({0, 0, s.w, s.h}, Close);
    const Box bar = searchBar();
    const int w = std::min(std::max(bar.w, 640), s.w - 40), mid = std::clamp(bar.x + bar.w / 2, w / 2 + 20, s.w - w / 2 - 20);
    const Box b{mid - w / 2, 14, w, 30 + 50 + n * 28 + 42};
    hit(b, SearchFrame);
    hand = false;
    terminalBox(b);
    text("clanker - search", b.x + b.w / 2, b.y + 15, 12, dim, 3, 2);
    text("[x]", b.x + b.w - 14, b.y + 15, 12, dim, 3, 1);
    hit({b.x + b.w - 44, b.y, 44, 30}, Close);
    if (!ascii()) sunkenBar({b.x + 10, b.y + 30, b.w - 20, 42}, 0);
    // Prompt, with a block cursor that rests solid while typing.
    const int cy = b.y + 51, start = promptText(chevron(b.x + (ascii() ? 18 : 26), cy, 15, fg), cy, 15), room = b.x + b.w - 26 - start;
    const string before = s.query.substr(0, searchCaret), after = s.query.substr(searchCaret);
    const float cell = glyph('0', 15, 3).advance;
    const int offset = std::max(0, measure(before, 15, 3) + int(cell) + 2 - room);
    SDL_Rect clip{start, b.y + 32, room, 38};
    SDL_SetRenderClipRect(r, &clip);
    text(s.query, start - offset, cy, 15, fg, 3);
    if (s.query.empty()) text("chats, pages, files, styles...", start + cell + 6, cy, 15, dim, 3);
    if (tick() - searchTyped < 500 || tick() / 530 % 2 == 0) {
        const int x = start - offset + measure(before, 15, 3);
        rect({x, cy - 10, int(std::ceil(cell)), 20}, ice);
        if (!after.empty()) {
            const char *p = after.c_str(), *first = p;
            SDL_StepUTF8(&p, nullptr);
            text(string(first, p), x, cy, 15, 0x06070f, 3);
        }
    }
    SDL_SetRenderClipRect(r, nullptr);
    int y = b.y + 80;
    if (found.empty())
        text(fit("search: nothing found for '" + s.query + "'", b.w - 40, 13, 3), b.x + 18, y + 14, 13, dim, 3);
    const string word = folded(s.query.substr(0, s.query.find(' ')));
    for (int i = searchTop; i < std::min(int(found.size()), searchTop + searchLines); ++i, y += 28) {
        const auto &f = found[i];
        const bool here = i == searchAt;
        const Box row{b.x + 8, y, b.w - 16, 28};
        hit(row, SearchPick + i);
        if (here) rect(row, ice, jupiter() ? 5 : 0); // Inverse video, as terminals do
        const Color main = here ? 0x06070f : fg, soft = here ? 0x33344a : dim;
        const int left = b.x + 18;
        text(here ? ">" : " ", left, y + 14, 13, main, 3);
        text(f.kind, left + 18, y + 14, 13, soft, 3);
        const int from = left + 100, wide = b.x + b.w - 20 - from, side = f.detail.empty() ? 0 : std::min(measure(f.detail, 12, 3), wide * 2 / 5);
        const string label = fit(f.label, wide - side - 16, 13, 3);
        text(label, from, y + 14, 13, main, 3);
        std::vector<size_t> starts;
        const auto at = word.empty() ? string::npos : folded(label, &starts).find(word);
        if (at != string::npos) { // Underline what matched.
            const string head = label.substr(0, starts[at]), match = label.substr(starts[at], starts[std::min(at + word.size(), starts.size() - 1)] - starts[at]);
            rect({from + measure(head, 13, 3), y + 22, measure(match, 13, 3), 1}, here ? 0x06070f : ice);
        }
        if (side) text(fit(f.detail, side, 12, 3), b.x + b.w - 20, y + 14, 12, soft, 3, 1);
    }
    y = b.y + b.h - 22;
    text(fit("up/down select   enter open   tab complete   esc close", b.w - 110, 12, 3), b.x + 18, y, 12, dim, 3);
    text(found.empty() ? "0/0" : to_string(searchAt + 1) + "/" + to_string(found.size()), b.x + b.w - 18, y, 12, dim, 3, 1);
}
