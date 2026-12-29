// The profile page: name and picture, whether OpenClaw follows them, and everything that is connected. Included in Native.
static constexpr int ProfilePage = 9;
struct Mine {
    string name, photo, theirName, theirPhoto, folder, git;
    bool syncName = false, syncPhoto = false, known = false;
    std::vector<string> unsent;
    Json_t groups;
    long long at = 0;
    bool loading = false;
    Uint64 asked = 0;
    int scroll = 0, most = 0;
} mine;
inline static string minePicked; // Guarded by faceLock
Box mineBox{};
string userName() const { return !mine.name.empty() ? mine.name : !mine.theirName.empty() ? mine.theirName : "You"; }
string shortName() const { // As a terminal would show it
    const string who = folded(userName());
    return who.substr(0, std::min(who.find(' '), size_t(14)));
}
void askConnections() {
    mine.loading = true;
    mine.asked = SDL_GetTicks();
    chat.tell({{"op", "connections"}});
}
void profileEvent(const Json_t &e) {
    if (e.at("type") == "connections") {
        mine.groups = e.at("groups");
        mine.at = e.at("at");
        mine.loading = false;
        return;
    }
    mine.known = true;
    mine.name = e.at("name"), mine.photo = e.at("photo"), mine.folder = e.at("folder"), mine.git = e.at("git");
    mine.syncName = e.at("syncName"), mine.syncPhoto = e.at("syncPhoto"), mine.unsent = e.at("unsent").get<std::vector<string>>();
    chat.faces["me"] = mine.photo.empty() ? mine.theirPhoto : mine.photo;
    if (const string note = e.at("note"); !note.empty()) say(note);
}
void pollProfile() {
    chat.profile = [this](const Json_t &e) { profileEvent(e); };
    if (!chat.child) return void(mine.asked = 0);
    if (!mine.known && !mine.asked) mine.asked = 1, chat.tell({{"op", "profile"}});
    string file;
    if (std::lock_guard lock(faceLock); !minePicked.empty()) file = std::exchange(minePicked, "");
    if (!file.empty()) chat.tell({{"op", "profile-photo"}, {"path", file}});
    if (s.page != ProfilePage) return;
    const auto now = SDL_GetTicks();
    static constexpr Uint64 every = 30000;
    if (mine.loading ? now - mine.asked > 40000 : mine.groups.is_null() || now - mine.asked > every || (chat.online && mine.groups.size() == 1 && now - mine.asked > 1500)) askConnections();
}
// A switch: on or off at a glance, in the material of each style.
void toggleSwitch(Box b, bool on, bool over) {
    if (ascii()) {
        rect(b, on ? 0xe8e8ec : 0x1a1a1d, b.h / 2);
        frameless(b, on || over ? 0xffffff : 0x5a5a60);
        const float x = on ? b.x + b.w - b.h / 2.f : b.x + b.h / 2.f;
        rect({int(x) - b.h / 2 + 4, b.y + 4, b.h - 8, b.h - 8}, on ? 0x101012 : 0x8a8a92, (b.h - 8) / 2);
        return;
    }
    surface(b, b.h / 2, on ? Glass::Ice : Glass::Clear, over);
    const int knob = b.h - 8;
    rect({on ? b.x + b.w - knob - 4 : b.x + 4, b.y + 4, knob, knob}, on ? ink : dim, knob / 2);
}
void frameless(Box b, Color c) { // A round one-pixel rim
    const float k = b.h * .5f;
    std::vector<SDL_FPoint> p;
    for (int i = 0; i <= 40; ++i) {
        const float a = i * 6.2831853f / 40, cx = std::cos(a) >= 0 ? b.x + b.w - k : b.x + k;
        p.push_back({cx + std::cos(a) * k, b.y + k + std::sin(a) * k});
    }
    color(neutral(c), 150);
    SDL_RenderLines(r, p.data(), int(p.size()));
}
bool mineHit(Box b, int action) { return hit(overlap(b, mineBox), action); }
bool mineButton(Box b, int action, const string &label, bool can = true) {
    const bool over = can && mineHit(b, action);
    surface(b, b.h / 2, Glass::Clear, over, pressed == action);
    text(label, b.x + b.w / 2, b.y + b.h / 2, 12, !can ? dim : over ? fg : ice, true, 2);
    return over;
}
int identityCard(int x, int y, int w) {
    const int tall = 560;
    const Box b{x, y, w, tall};
    surface(b, 25, Glass::Smoke);
    const int mid = x + w / 2, size = 132;
    const Box face{mid - size / 2, y + 28, size, size};
    const bool over = mineHit(face, ProfilePhoto);
    portrait("me", face.x, face.y, size, userName());
    if (over) { // The picture itself is the button.
        dotShade(mid, face.y + size / 2, size / 2);
        icon("edit", mid - 11, face.y + size / 2 - 11, 22, 0xffffff);
    }
    text(fit(userName(), w - 60, 24, true), mid, y + 190, 24, fg, true, 2);
    text(mine.name.empty() ? mine.theirName.empty() ? "Personal workspace" : "Name from OpenClaw" : "Personal workspace", mid, y + 216, 12, dim, 0, 2);
    const int bw = std::min(126, (w - 52) / 2);
    mineButton({mid - bw - 5, y + 236, bw, 34}, ProfileName, "Change name", mine.known);
    mineButton({mid + 5, y + 236, bw, 34}, ProfilePhoto, "Change photo", mine.known);
    int back = 0;
    if (!mine.photo.empty()) ++back;
    if (!mine.name.empty() && !mine.theirName.empty()) ++back;
    int cy = y + 288, at = mid - (back == 2 ? 150 : 72);
    for (auto [show, action, label] : {std::tuple{!mine.name.empty() && !mine.theirName.empty(), ProfileNameBack, "Use OpenClaw's name"}, {!mine.photo.empty(), ProfilePhotoBack, "Use OpenClaw's photo"}}) {
        if (!show) continue;
        const Box t{at, cy - 11, 144, 24};
        const bool hot = mineHit(t, action);
        text(label, t.x + 72, cy, 12, hot ? fg : ice, 0, 2);
        if (hot) rect({t.x + 10, cy + 9, 124, 1}, ice, 0, 150);
        at += 154;
    }
    cy = y + 316;
    divider(x + 20, cy, w - 40);
    text("Also change in OpenClaw", x + 22, cy + 22, 13, fg, true);
    if (!mine.theirPhoto.empty()) portrait("theirs", x + w - 48, cy + 9, 26, "");
    text(fit(mine.theirName.empty() ? "No name there yet" : mine.theirName, w - 236, 12), x + w - (mine.theirPhoto.empty() ? 22 : 56), cy + 22, 12, dim, 0, 1);
    cy += 44;
    for (auto [what, label, note, on, action] : {std::tuple{"name", "Name", "Changing it here changes it there", mine.syncName, ProfileSyncName}, {"photo", "Photo", "Changing it here changes it there", mine.syncPhoto, ProfileSyncPhoto}}) {
        const Box row{x + 10, cy, w - 20, 54};
        const bool hot = mine.known && mineHit(row, action), waits = std::ranges::contains(mine.unsent, string(what));
        glow(row, 15, hot, pressed == action);
        text(label, row.x + 12, row.y + 18, 14, fg, true);
        text(fit(waits ? "Waiting for OpenClaw" : on ? note : "Only changes in Clanker Center", row.w - 92, 12), row.x + 12, row.y + 37, 12, waits ? accent : dim);
        toggleSwitch({row.x + row.w - 60, row.y + 15, 46, 24}, on, hot);
        cy += 58;
    }
    divider(x + 20, cy + 6, w - 40);
    const bool safe = mine.git == "safe" || mine.git == "no-git";
    icon(safe ? "check" : "close", x + 20, cy + 22, 15, safe ? ice : 0xff8f86);
    text(fit(!mine.known ? "Reading your profile…" : safe ? "Kept only on this computer" : "Git can see the private folder!", w - 70, 13), x + 43, cy + 30, 13, safe ? fg : Color(0xff8f86), true);
    text(fit(!safe ? "Run tools/protect-private.sh and check .gitignore" : mine.git == "safe" ? "In private/, which Git ignores" : "In private/", w - 70, 12), x + 43, cy + 49, 12, dim);
    return tall;
}
int connectionCards(int x, int y, int w) {
    const int start = y;
    const Json_t none = Json_t::array();
    const auto &groups = mine.groups.is_array() ? mine.groups : none;
    if (groups.empty()) {
        surface({x, y, w, 160}, 25, Glass::Smoke);
        spinner(x + w / 2, y + 66);
        text("Looking at what is connected…", x + w / 2, y + 96, 13, dim, 0, 2);
        return 160;
    }
    static const std::map<string, Color> tones{{"on", 0x7fe0a0}, {"warn", 0xffc48a}, {"off", 0x77777f}};
    for (auto &g : groups) {
        const auto &rows = g.at("rows");
        if (rows.empty()) continue;
        const int tall = 54 + int(rows.size()) * 58 + 6;
        const Box b{x, y, w, tall};
        if (b.y < mineBox.y + mineBox.h && b.y + b.h > mineBox.y) {
            surface(b, 22, Glass::Smoke);
            text(g["title"].get<string>(), x + 20, y + 26, 16, fg, true);
            text(g["note"].get<string>(), x + 30 + measure(g["title"], 16, 1), y + 27, 12, dim);
            int cy = y + 54;
            for (auto &v : rows) {
                const string state = v["state"], detail = v["detail"];
                const int line = cy + 26, right = x + w - 20;
                rect({x + 18, line - 17, 34, 34}, ice, 11, state == "off" ? 12 : 26);
                icon(v["icon"].get<string>(), x + 26, line - 9, 18, state == "off" ? dim : ice);
                text(fit(v["name"].get<string>(), w / 2, 14, true), x + 66, line - 9, 14, state == "off" ? dim : fg, true);
                string how = v["how"];
                if (const auto since = v.value("since", 0LL); since) how += " since " + clockTime(since);
                text(fit(how, w - 200, 12), x + 66, line + 11, 12, dim);
                const string word = state == "on" ? "On" : state == "warn" ? "Check" : "Off";
                const int ww = measure(word, 11, true);
                text(word, right, line - 9, 11, state == "off" ? dim : fg, true, 1);
                dotOf(right - ww - 10, line - 9, 4, tones.at(state));
                if (!detail.empty()) text(fitEnd(detail, w - 100 - measure(fit(how, w - 200, 12), 12), 11), right, line + 11, 11, dim, 0, 1);
                const Box all{x + 8, cy, w - 16, 54};
                if (overlap(all, mineBox).has(mx, my) && !drawingBackdrop && !detail.empty() && measure(detail, 11) > w - 100 - measure(fit(how, w - 200, 12), 12)) usageHint = wrapped(detail, 460), usageHintX = mx, usageHintY = my;
                cy += 58;
            }
        }
        y += tall + 14;
    }
    return y - start;
}
string wrapped(const string &value, int width) {
    string out;
    for (auto &l : wrap(value, width, 12)) out += (out.empty() ? "" : "\n") + value.substr(l.start, l.end - l.start);
    return out;
}
void dotShade(float cx, float cy, float radius) { ruby(cx, cy, radius, 56, 0, {0, 0, 0, 1}, {0, 0, 0, 1}, .55f); }
void profilePage(int x, int w) {
    usageHint.clear();
    mineBox = {x - 14, 84, w + 28, s.h - 94};
    const int left = std::clamp(w * 30 / 100, 292, 380), top = mineBox.y + 6 - mine.scroll;
    const SDL_Rect clip{mineBox.x, mineBox.y, mineBox.w, mineBox.h};
    SDL_SetRenderClipRect(r, &clip);
    const int days = streakCard(x, top, w) + 14; // What was done comes first.
    const int a = days + identityCard(x, std::max(top + days, mineBox.y + 6 - std::max(0, 560 + 12 - mineBox.h)), left); // Stays in view while the list moves
    const int c = days + connectionCards(x + left + 14, top + days + 44, w - left - 14) + 44;
    // Heading of the list, with the time it was read
    text("Connections", x + left + 24, top + days + 20, 18, fg, true);
    const string when = mine.loading ? "Reading…" : mine.at ? "Read at " + clockTime(mine.at) : "";
    text(when, x + w - 100, top + days + 21, 12, dim, 0, 1);
    mineButton({x + w - 88, top + days + 5, 84, 30}, ProfileRefresh, "Refresh", !mine.loading);
    SDL_SetRenderClipRect(r, nullptr);
    mine.most = std::max(0, std::max(a, c) + 12 - mineBox.h);
    mine.scroll = std::clamp(mine.scroll, 0, mine.most);
    if (mine.most) {
        const int thumb = std::max(36, mineBox.h * mineBox.h / (mineBox.h + mine.most));
        rect({x + w + 9, mineBox.y + (mineBox.h - thumb) * mine.scroll / mine.most, 4, thumb}, ice, 2, 120);
    }
    usageTooltip();
}
bool profileAction(int a) {
    if (a < ProfileOpen || a > ProfileRefresh) return false;
    if (a == ProfileOpen) closeOverlays(), cornerMenu = true, cornerSince = tick();
    else if (a == ProfileRefresh) askConnections();
    else if (a == ProfileName) openForm({.kind = "me", .title = "Change your name", .note = mine.syncName ? "OpenClaw gets it too." : "Only in Clanker Center.", .fields = {{"Name", userName(), "Your name"}}});
    else if (a == ProfileNameBack) chat.tell({{"op", "profile-name"}, {"value", ""}});
    else if (a == ProfilePhotoBack) chat.tell({{"op", "profile-photo"}, {"path", ""}});
    else if (a == ProfileSyncName) chat.tell({{"op", "profile-sync"}, {"what", "name"}, {"on", !mine.syncName}});
    else if (a == ProfileSyncPhoto) chat.tell({{"op", "profile-sync"}, {"what", "photo"}, {"on", !mine.syncPhoto}});
    else if (a == ProfilePhoto) {
        static constexpr SDL_DialogFileFilter kinds[] = {{"Pictures", "png;jpg;jpeg;webp"}};
        SDL_ShowOpenFileDialog([](void *, const char *const *files, int) {
            if (std::lock_guard lock(faceLock); files && *files) minePicked = *files;
        }, nullptr, SDL_GetRenderWindow(r), kinds, 1, nullptr, false);
    }
    return true;
}
bool profileInput(SDL_Event &e) {
    if (!s.live || s.page != ProfilePage || s.modal || overlayOpen()) return false;
    if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) return chat.tell({{"op", "profile-photo"}, {"path", e.drop.data}}), true;
    int by = 0;
    if (e.type == SDL_EVENT_MOUSE_WHEEL) by = -int(std::lround(e.wheel.y * (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1) * 70));
    else if (e.type == SDL_EVENT_KEY_DOWN) {
        const auto k = e.key.key;
        by = k == SDLK_DOWN ? 60 : k == SDLK_UP ? -60 : k == SDLK_PAGEDOWN ? mineBox.h - 60 : k == SDLK_PAGEUP ? 60 - mineBox.h : k == SDLK_HOME ? -mine.most : k == SDLK_END ? mine.most : 0;
    }
    if (!by) return false;
    mine.scroll = std::clamp(mine.scroll + by, 0, mine.most);
    return true;
}
