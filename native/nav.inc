// The sidebar's page list. Learning is a folder that opens like a tree; its applications can be dragged out to stand
// beside Overview and the others, and back in. Included in Native.
static constexpr int AnkiPage = 7;
bool learningOpen = false;
int ankiSpot = -1; // Place among the workspace pages, or -1 inside Learning
float treeShown = 0;
struct NavRow {
    int action, page;
    Box box;
    bool child = false;
};
std::vector<NavRow> navRows;
bool navHeld = false, navDrag = false;
int navX = 0, navY = 0, navDrop = -2; // Where it would land: -2 nowhere, -1 Learning, else a workspace place
Json_t prefs;
void loadPrefs() {
    if (s.folder.empty() || prefs.is_object()) return;
    prefs = Json_t::object();
    if (auto *data = static_cast<char *>(SDL_LoadFile((s.folder + "workspace.json").c_str(), nullptr))) {
        if (auto j = Json_t::parse(data, nullptr, false); j.is_object()) prefs = j;
        SDL_free(data);
    }
    auto get = [&](const char *key, auto fallback) {
        try {
            return prefs.value(key, fallback);
        } catch (const Json_t::exception &) {
            return fallback;
        }
    };
    learningOpen = get("learningOpen", false);
    ankiSpot = std::clamp(get("ankiPlace", -1), -1, 5);
    if (get("places", 1) < 2 && ankiSpot >= 2) ++ankiSpot; // Usage came in between
    treeShown = learningOpen;
    chat.agent = get("agent", string{"main"});
    for (auto &v : get("collapsed", std::vector<string>{})) chat.collapsed.insert(v);
    savedFolds = chat.collapsed;
    for (auto &v : get("filed", std::vector<string>{})) filed.insert(v);
    std::map<string, std::vector<string>> legacy; // Until 0.20 the groups inside a project were groups of OpenClaw.
    if (const auto it = prefs.find("projects"); it != prefs.end() && it->is_array())
        for (auto &v : *it) try {
                const string home = v.value("home", v.value("group", string{}));
                if (!home.starts_with("category:")) continue;
                // Before 0.19 a project was a single group. That group becomes its home.
                Project p{v.value("id", "project:" + home.substr(9)), v.value("title", home.substr(9)), v.value("picture", string{}), home, std::clamp(v.value("art", 0), 0, ProjectArts - 1)};
                legacy[p.id] = v.value("groups", std::vector<string>{});
                for (auto &pin : v.value("pins", Json_t::array())) p.pins.push_back({pin.at("path"), pin.at("name"), pin.at("view"), pin.value("from", "local:" + pin.at("path").get<string>())});
                if (!projectBy(p.id)) projects.push_back(std::move(p));
            } catch (const Json_t::exception &) {
            }
    loadPlaces(legacy);
    findGuest();
    fontPick = get("font", string{}) == fontNames[1];
    if (fontPick) useFont();
    if (const auto it = prefs.find("order"); it != prefs.end() && it->is_object())
        for (auto &[key, list] : it->items())
            if (list.is_array())
                for (auto &v : list)
                    if (v.is_string()) manual[key].push_back(v);
    study.chat = get("studyChat", string{});
    study.assistant = get("assistant", true);
    study.light = get("lightCards", false);
    if (get("dueDay", 0LL) == today()) study.due = get("due", -1);
}
// The groups inside projects have a file of their own: a window of an older version, still open, cannot write over it.
void loadPlaces(const std::map<string, std::vector<string>> &legacy) {
    Json_t saved = Json_t::object();
    if (auto *data = static_cast<char *>(SDL_LoadFile((s.folder + "project-groups.json").c_str(), nullptr))) {
        if (auto j = Json_t::parse(data, nullptr, false); j.is_object()) saved = j;
        SDL_free(data);
    }
    try {
        if (saved.contains("placed")) placed = saved["placed"].get<std::map<string, string>>();
        const auto known = saved.value("projects", Json_t::object());
        for (auto &p : projects) {
            if (known.contains(p.id)) {
                for (auto &g : known[p.id]) p.groups.push_back({g.at("id"), g.at("name"), g.value("from", string{})});
                continue;
            }
            if (const auto it = legacy.find(p.id); it != legacy.end())
                for (auto &from : it->second)
                    if (from.starts_with("category:")) p.groups.push_back({newSub(), from.substr(9), from}), carryOver(from, p.groups.back().id);
        }
    } catch (const Json_t::exception &) {
    }
}
void savePlaces() {
    Json_t all = Json_t::object();
    for (auto &p : projects) {
        all[p.id] = Json_t::array();
        for (auto &g : p.groups) all[p.id].push_back({{"id", g.id}, {"name", g.name}, {"from", g.from}});
    }
    const string text = Json_t{{"projects", all}, {"placed", placed}}.dump(2), path = s.folder + "project-groups.json";
    if (SDL_SaveFile((path + ".new").c_str(), text.data(), text.size())) SDL_RenamePath((path + ".new").c_str(), path.c_str());
}
void savePrefs() {
    if (s.folder.empty() || !prefs.is_object()) return;
    prefs["learningOpen"] = learningOpen;
    prefs["ankiPlace"] = ankiSpot;
    prefs["places"] = 2;
    prefs["agent"] = chat.agent;
    prefs["order"] = manual;
    prefs["collapsed"] = savedFolds = chat.collapsed;
    prefs["filed"] = filed;
    prefs["font"] = fontNames[fontPick];
    prefs["projects"] = Json_t::array();
    for (auto &p : projects) {
        Json_t pins = Json_t::array();
        for (auto &v : p.pins) pins.push_back({{"path", v.path}, {"name", v.name}, {"view", v.view}, {"from", v.from}});
        prefs["projects"].push_back({{"id", p.id}, {"title", p.title}, {"home", p.home}, {"pins", pins}, {"picture", p.picture}, {"art", p.art}});
    }
    prefs["studyChat"] = study.chat;
    prefs["assistant"] = study.assistant;
    prefs["lightCards"] = study.light;
    prefs["due"] = study.due;
    prefs["dueDay"] = today();
    savePlaces();
    const string text = prefs.dump(2), path = s.folder + "workspace.json";
    if (SDL_SaveFile((path + ".new").c_str(), text.data(), text.size())) SDL_RenamePath((path + ".new").c_str(), path.c_str());
}
static long long today() { // Local day number
    std::time_t t = std::time(nullptr);
    auto *l = std::localtime(&t);
    return l->tm_year * 400LL + l->tm_yday;
}
void countPill(int cx, int cy, const string &label) {
    const int w = std::max(24, measure(label, 12, 1) + 12);
    rect({cx - w / 2, cy - 11, w, 22}, ice, 11, 36);
    text(label, cx, cy, 12, ice, true, 2);
}
void branch(int x, int top, int bottom, int to, bool last) { // The line that ties a child to its folder
    if (ascii()) {
        auto &g = sheet(11);
        for (float y = top * scale; y < bottom * scale - g.h * .6f; y += g.h * .8f) put(g, '|', x * scale - g.w * .5f, y, .5f);
        put(g, last ? '`' : '|', x * scale - g.w * .5f, bottom * scale - g.h * .45f, .6f);
        for (float px = x * scale + g.w * .5f; px < to * scale; px += g.w) put(g, '-', px, bottom * scale - g.h * .5f, .5f);
        return flush(g);
    }
    rect({x, top, 1, bottom - top + 1}, ice, 0, 90);
    rect({x, bottom, to - x, 1}, ice, 0, 90);
}
int folderTall() const { return int(std::lround((ankiSpot < 0 ? 72 : 36) * treeShown)); } // Study, and Anki unless it was dragged out
int navPitch = 42; // Height of one row
static bool workspaceRow(const NavRow &row) { return !row.child && (row.page < 4 || row.page == UsagePage); }
void navLabel(const NavRow &row, Box b, bool strong) {
    const int cy = b.y + b.h / 2, size = row.child ? 17 : 20;
    icon(icons[row.page], s.compact ? b.x + (b.w - size) / 2 : b.x + 13, cy - size / 2, size, strong ? fg : dim);
    if (!s.compact) text(nav[row.page], b.x + 44, cy, row.child ? 13 : 14, strong ? 0xffffff : 0xe2e0f2, strong);
}
void sidebarPages() {
    const int w = s.side(), left = s.compact ? 22 : 28, wide = s.compact ? 44 : w - 30;
    if (s.live) {
        const float target = learningOpen ? 1 : 0;
        treeShown += (target - treeShown) * (1 - std::exp(-frameTime / .06f));
        if (std::abs(treeShown - target) < .01f) treeShown = target;
        else easing = true;
    }
    navRows.clear();
    std::vector<int> pages = s.live ? std::vector<int>{0, 1, UsagePage, 2, 3} : std::vector<int>{0, 1, 2, 3};
    if (s.live && ankiSpot >= 0) pages.insert(pages.begin() + std::min(ankiSpot, 5), AnkiPage);
    // Every row fits above the daily progress, also in the smallest window.
    const int room = s.h - 262 - 105 - 44 - 36, rows = int(pages.size()) + 4;
    navPitch = s.compact ? 42 : std::clamp(room / rows, 33, 42);
    const int tall = navPitch - 2;
    int y = 105, treeTop = 0;
    for (int p : pages) {
        navRows.push_back({p == 2 && s.live ? NavLearning : Page + p, p, {left, y, wide, tall}});
        y += navPitch;
        if (p == 2 && s.live) {
            treeTop = y;
            int at = y - 2;
            if (treeShown > .02f)
                for (int child : {CoursePage, AnkiPage}) {
                    if (child == AnkiPage && ankiSpot >= 0) continue;
                    navRows.push_back({Page + child, child, {s.compact ? left + 3 : left + 26, at, s.compact ? 38 : wide - 26, 34}, true});
                    at += 36;
                }
            y += folderTall();
        }
    }
    const int create = y + 44;
    if (!s.compact) {
        text("WORKSPACE", 39, 92, 10, ice, true);
        text("CREATE", 39, create - 13, 10, ice, true);
    }
    for (int p = 4; p < 7; ++p) navRows.push_back({Page + p, p, {left, create + (p - 4) * navPitch, wide, tall}});
    for (const auto &row : navRows) {
        const Box b = row.box;
        if (row.child) { // Slides out from under its folder
            const SDL_Rect clip{0, treeTop - 4, w + 20, folderTall() + 4};
            SDL_SetRenderClipRect(r, &clip);
            if (!s.compact) branch(left + 23, row.page == CoursePage ? treeTop - 6 : b.y - 18, b.y + b.h / 2, b.x + 6, row.page == AnkiPage || ankiSpot >= 0);
        }
        const bool folder = row.action == NavLearning, inside = folder && ((s.page == AnkiPage && ankiSpot < 0) || s.page == CoursePage) && !learningOpen;
        const bool here = row.page == s.page || inside, over = (row.child && treeShown < .9f ? false : hit(b, row.action)) && !navDrag;
        const bool moving = navDrag && row.page == AnkiPage;
        if (!moving) here ? surface(b, b.h / 2, Glass::Selected, over, pressed == row.action) : glow(b, b.h / 2, over, pressed == row.action);
        if (navDrag && navDrop == -1 && folder) rect({b.x, b.y, b.w, b.h}, ice, 20, 45);
        if (!moving) navLabel(row, b, here);
        const int cy = b.y + b.h / 2, cx = w - 28;
        if (row.page == 1 && s.live) {
            const int fresh = unreadHere(false);
            if (s.compact && fresh) unreadBall(56, b.y + 6, 6);
            const int asks = asksHere(false);
            if (!s.compact && fresh) unreadBall(!asks ? cx : w - 52, cy, 10, fresh);
            if (!s.compact && asks) {
                rect({w - 40, cy - 11, 24, 22}, accent, 11);
                text(to_string(asks), cx, cy, 12, 0x16152e, true, 2);
            }
        }
        if (row.page == TasksPage && s.live && s.compact && tasksDue()) unreadBall(56, b.y + 6, 6);
        if (row.page == ProjectsPage && s.live)
            if (const int fresh = unreadHere(true) + asksHere(true)) s.compact ? unreadBall(56, b.y + 6, 6) : unreadBall(cx, cy, 10, fresh);
        if (s.compact || moving) {
        } else if (folder) {
            const int tx = cx - 1;
            for (int k = 0; k < 5; ++k)
                treeShown > .5f ? rect({tx - 4 + k, cy - 2 + k, 9 - 2 * k, 1}, over ? fg : ice) : rect({tx - 2 + k, cy - 4 + k, 1, 9 - 2 * k}, over ? fg : ice);
            if (treeShown < .5f && ankiSpot < 0 && study.due > 0) countPill(cx - 30, cy, study.due > 999 ? "999+" : to_string(study.due));
        } else if (row.page == CoursePage) {
            if (const int due = coursesDue()) countPill(cx, cy, to_string(due));
        } else if (row.page == AnkiPage && study.due > 0) countPill(cx, cy, study.due > 999 ? "999+" : to_string(study.due));
        else if (row.page == TasksPage && s.live) {
            if (const int due = tasksDue()) unreadBall(cx, cy, 10, due); // All topics together
        } else if (row.page == 3 || (row.page == 2 && !s.live)) countPill(cx, cy, row.page == 2 ? "4" : to_string(s.todo()));
        if (row.child) SDL_SetRenderClipRect(r, nullptr);
    }
}
void navGhost() { // The dragged application, above everything else
    if (!navDrag) return;
    if (navDrop >= 0) {
        const int left = s.compact ? 22 : 28, wide = s.compact ? 44 : s.side() - 30;
        int seen = 0, y = 105;
        for (auto &row : navRows)
            if (workspaceRow(row)) {
                if (seen++ == navDrop) break;
                y = row.box.y + navPitch + (row.page == 2 ? folderTall() : 0);
            }
        rect({left + 4, y - 3, wide - 8, 3}, ascii() ? fg : ice, 1);
    }
    const Box b{mx - 24, my - 20, s.compact ? 44 : 150, 40};
    rect(b, base, 20);
    surface(b, 20, Glass::Selected, true);
    navLabel({Page + AnkiPage, AnkiPage, b}, b, true);
    hand = true;
}
bool navInput(SDL_Event &e) {
    if (!s.live || s.modal || overlayOpen()) {
        navHeld = navDrag = false;
        return false;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
        navHeld = e.button.x < s.side() && actionAt(e.button.x, e.button.y) == Page + AnkiPage;
        navX = e.button.x;
        navY = e.button.y;
        return false;
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION && navHeld) {
        mx = e.motion.x;
        my = e.motion.y;
        if (!navDrag && std::hypot(mx - navX, my - navY) > 7) {
            navDrag = true;
            pressed = 0;
        }
        if (!navDrag) return false;
        navDrop = -2;
        if (mx > s.side() + 60) return true; // Let go outside to leave it where it was.
        int place = 0;
        for (auto &row : navRows) {
            if (!workspaceRow(row)) continue;
            const float part = (my - row.box.y) / float(navPitch);
            const int tail = row.page == 2 ? folderTall() : 0;
            if (row.page == 2 && part > .25f && my < row.box.y + (tail ? navPitch + tail : navPitch * 3 / 4)) {
                navDrop = -1;
                return true;
            }
            if (part > .5f) ++place;
        }
        navDrop = place;
        return true;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE && navDrag) {
        navHeld = navDrag = false;
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && navHeld) {
        navHeld = false;
        if (!navDrag) return false;
        navDrag = false;
        if (navDrop != -2) {
            ankiSpot = navDrop;
            if (navDrop == -1) learningOpen = true;
            savePrefs();
        }
        return true;
    }
    return false;
}
