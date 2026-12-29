// Portraits, the agent at the top of the conversation list, the right-click menus and their small forms. Included in Native.
std::map<string, SDL_Texture *> faces;
void releaseFaces() {
    for (auto &[_, t] : faces) if (t) SDL_DestroyTexture(t);
    faces.clear();
}
string agentName(const string &id) const {
    for (auto &a : chat.agents) if (a.id == id) return a.name;
    return id.empty() || chat.agents.empty() ? "OpenClaw" : id;
}
// A round portrait: "me" or "agent:<id>". Without a picture, the initial on a quiet disc.
void portrait(const string &who, float x, float y, float size, const string &name) {
    const float cx = x + size / 2, cy = y + size / 2, rr = size / 2;
    const int px = std::max(8, int(std::lround(size * scale)));
    SDL_Texture *t = nullptr;
    if (const auto it = chat.faces.find(who); it != chat.faces.end() && !it->second.empty()) {
        const string key = it->second + '@' + to_string(px);
        if (auto old = faces.find(key); old != faces.end()) t = old->second;
        else {
            if (auto whole = decode(it->second)) { // The middle square, resampled once for this size
                const int side = std::min(whole->w, whole->h);
                if (auto square = SDL_CreateSurface(side, side, SDL_PIXELFORMAT_RGBA32)) {
                    const SDL_Rect from{(whole->w - side) / 2, (whole->h - side) / 2, side, side};
                    SDL_SetSurfaceBlendMode(whole, SDL_BLENDMODE_NONE);
                    SDL_BlitSurface(whole, &from, square, nullptr);
                    if (auto small = shrink(square, px, px)) t = upload(small), SDL_DestroySurface(small);
                    SDL_DestroySurface(square);
                }
                SDL_DestroySurface(whole);
            }
            if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR), SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
            faces[key] = t;
        }
    }
    constexpr int n = 56;
    std::vector<SDL_Vertex> v;
    std::vector<int> ix;
    const float half = .5f / scale;
    const SDL_FColor c = t ? SDL_FColor{1, 1, 1, 1} : tint(neutral(blend(base, ice, .26f)), 1);
    auto add = [&](float px, float py, float alpha) {
        SDL_FColor k = c;
        k.a *= alpha;
        v.push_back({{px, py}, k, {(px - x) / size, (py - y) / size}});
    };
    add(cx, cy, 1);
    for (int i = 0; i < n; ++i) {
        const float a = i * 6.2831853f / n;
        for (float edge : {-half, half}) add(cx + std::cos(a) * (rr + edge), cy + std::sin(a) * (rr + edge), edge < 0 ? 1 : 0);
        const int u = 1 + 2 * i, w = 1 + 2 * ((i + 1) % n);
        for (int j : {0, u, w, u, w, w + 1, u, w + 1, u + 1}) ix.push_back(j);
    }
    SDL_RenderGeometry(r, t, v.data(), int(v.size()), ix.data(), int(ix.size()));
    if (!t && !name.empty()) {
        const char *p = name.c_str(), *first = p;
        SDL_StepUTF8(&p, nullptr);
        string letter(first, p);
        if (letter.size() == 1) letter[0] = std::toupper((unsigned char)letter[0]);
        text(letter, cx, int(std::lround(cy)), std::max(9, int(size * .44f)), fg, true, 2);
    }
}
bool listed(const Conversations::Session &row) const { return row.state == chat.view && !courseOf(row.key) && (chat.agents.size() < 2 || row.agent == chat.agent); }
int countRows(const string &agent, const string &state) const {
    return std::count_if(chat.rows.begin(), chat.rows.end(), [&](auto &row) { return row.state == state && (agent.empty() || row.agent == agent); });
}
// Agents ---------------------------------------------------------------------
bool agentMenu = false;
std::map<string, string> agentLast; // The chat each agent was left on
std::vector<string> hitAgents;
void showAgent(const string &id) {
    closeOverlays();
    if (id == chat.agent && chat.view == "active") return;
    if (id != chat.agent) agentLast[chat.agent] = chat.key;
    chat.agent = id;
    chat.view = "active";
    chat.listScroll = 0;
    savePrefs();
    if (auto *now = chat.find(chat.key); now && now->agent == id && belongs(*now)) return;
    const Conversations::Session *next = nullptr;
    if (auto *last = chat.find(agentLast[id]); last && last->state == "active" && belongs(*last)) next = last;
    for (auto &row : chat.rows)
        if (!next || (next->key != agentLast[id] && row.updated > next->updated))
            if (listed(row) && belongs(row)) next = &row;
    if (next) chat.open(string(next->key));
    else chat.leave();
}
void showView(const string &view) {
    closeOverlays();
    chat.view = view;
    chat.listScroll = 0;
    chat.request({{"op", "view"}, {"archived", view == "archived"}});
}
int headTop = 92; // Where the header of the list was drawn
void rosterHead(int x, int l, int y = 92) { // Whose conversations these are; the name opens the tree of agents
    headTop = y;
    const Box who{x + 10, y, l - 58, 48};
    const bool over = hit(who, AgentButton);
    agentMenu ? surface(who, 20, Glass::Selected, over, pressed == AgentButton) : glow(who, 20, over, pressed == AgentButton);
    portrait("agent:" + chat.agent, x + 16, y + 6, 36, agentName(chat.agent));
    const string name = fit(agentName(chat.agent), l - 142, 16, true);
    text(name, x + 62, y + 24, 16, fg, true);
    const int cx = x + 62 + measure(name, 16, true) + 14;
    for (int k = 0; k < 4; ++k) agentMenu ? rect({cx - k, y + 22 + k, 1 + 2 * k, 1}, over ? fg : ice) : rect({cx - 3 + k, y + 22 + k, 7 - 2 * k, 1}, over ? fg : ice);
    const Box again{x + l - 42, y + 9, 30, 30};
    const bool hot = hit(again, ChatRefresh);
    glow(again, 15, hot, pressed == ChatRefresh);
    icon("rotate", again.x + 7, again.y + 7, 16, hot ? fg : ice);
}
void agentTree() {
    shield();
    hitAgents.clear();
    const int n = chat.agents.size(), w = std::max(272, rosterBox.w - 16);
    Box b = panel(rosterBox.w ? rosterBox.x + 8 : 270, rosterBox.w ? headTop + 54 : 146, w, 34 + n * 46 + 44 + 14 + 26 + 3 * 34 + 10);
    text("Agents", b.x + 18, b.y + 20, 12, dim, true);
    int y = b.y + 34;
    auto line = [&](int cy, bool last) { branch(b.x + 24, b.y + 32, cy, b.x + 36, last); };
    auto target = [&](const string &what) {
        hitAgents.push_back(what);
        return AgentPick + int(hitAgents.size()) - 1;
    };
    for (auto &a : chat.agents) {
        const Box row{b.x + 38, y + 2, b.w - 48, 42};
        const int action = target("agent\n" + a.id);
        const bool over = hit(row, action), here = a.id == chat.agent;
        line(row.y + 21, false);
        here ? surface(row, 14, Glass::Selected, over, pressed == action) : glow(row, 14, over, pressed == action);
        portrait("agent:" + a.id, row.x + 7, row.y + 6, 30, a.name);
        const int fresh = std::count_if(chat.rows.begin(), chat.rows.end(), [&](auto &v) { return v.agent == a.id && v.state == "active" && chat.unread(v); }), many = countRows(a.id, "active");
        text(fit(a.name, row.w - 96, 14, true), row.x + 46, row.y + 14, 14, fg, true);
        text(to_string(many) + (many == 1 ? " chat" : " chats"), row.x + 46, row.y + 30, 11, dim);
        if (fresh) unreadBall(row.x + row.w - 44, row.y + 21, 8, fresh);
        if (here) icon("check", row.x + row.w - 26, row.y + 13, 16, ice);
        y += 46;
    }
    const Box add{b.x + 38, y + 2, b.w - 48, 34};
    const int action = target("new\n");
    const bool can = chat.online && chat.write, over = can && hit(add, action);
    line(add.y + 17, true);
    glow(add, 14, over, pressed == action);
    icon("plus", add.x + 14, add.y + 9, 16, can ? ice : dim);
    text("New agent…", add.x + 46, add.y + 17, 14, can ? fg : dim);
    y += 46;
    divider(b.x + 14, y, b.w - 28);
    text("Show", b.x + 18, y + 18, 12, dim, true);
    y += 30;
    for (auto [label, id, art] : {std::tuple{"Active", "active", "chat"}, {"Snoozed", "snoozed", "clock"}, {"Archived", "archived", "archive"}}) {
        const Box row{b.x + 10, y, b.w - 20, 32};
        const int pick = target(string("view\n") + id);
        const bool hot = hit(row, pick), here = chat.view == id;
        here ? surface(row, 13, Glass::Selected, hot, pressed == pick) : glow(row, 13, hot, pressed == pick);
        icon(art, row.x + 12, row.y + 8, 16, ice);
        text(label, row.x + 40, row.y + 16, 13, fg);
        if (string(id) != "archived" || here) text(to_string(countRows(chat.agents.size() < 2 ? "" : chat.agent, id)), row.x + row.w - 14, row.y + 16, 12, dim, 0, 1);
        y += 34;
    }
}
// Forms ----------------------------------------------------------------------
struct Form {
    struct Field { string label, value, hint; };
    bool open = false, busy = false, toggle = false;
    string kind{}, key{}, title{}, note{}, toggleLabel{}, submit = "Save", picture{}, error{};
    std::vector<Field> fields{};
    int at = 0, art = 0, scroll = 0;
    bool list = false; // The models are open
    string model{}, extra{};
    size_t caret = 0;
    Uint64 typed = 0;
} form;
inline static std::mutex faceLock;
inline static string facePicked;
void openForm(Form f) {
    closeOverlays();
    form = std::move(f);
    form.open = true;
    form.caret = form.fields.empty() ? 0 : form.fields[0].value.size();
    chat.focused = false;
}
void formPanel() {
    shield();
    rect({0, 0, s.w, s.h}, 0x010614, 0, 150);
    const bool art = form.kind == "agent", face = form.kind == "project";
    const bool models = form.kind == "course";
    const int h = 118 + (models ? 68 + (form.list ? 6 * 34 + 10 : 0) : 0) + int(form.fields.size()) * 68 + (form.toggleLabel.empty() ? 0 : 38) + (art ? 62 : 0) + (face ? 130 : 0) + (form.note.empty() ? 0 : 22) + 20;
    Box b = panel((s.w - 480) / 2, (s.h - h) / 2, 480, h);
    heading(form.title, b.x + 26, b.y + 34, 19);
    int y = b.y + 60;
    if (!form.note.empty()) text(fit(form.note, b.w - 52, 12), b.x + 26, y + 2, 12, dim), y += 22;
    if (art) {
        const Box pick{b.x + 26, y, b.w - 52, 52};
        const bool over = !form.busy && hit(pick, FormPicture);
        glow(pick, 18, over, pressed == FormPicture);
        if (!form.picture.empty()) chat.faces["new:"] = form.picture;
        else chat.faces.erase("new:");
        portrait("new:", pick.x + 4, pick.y + 4, 44, form.fields[0].value.empty() ? "?" : form.fields[0].value);
        text(form.picture.empty() ? "Choose a picture…" : "Change the picture…", pick.x + 62, pick.y + 18, 14, over ? fg : ice, true);
        text(form.picture.empty() ? "Optional. It is cut to a circle." : fitEnd(form.picture, pick.w - 80, 11), pick.x + 62, pick.y + 36, 11, dim);
        y += 62;
    }
    if (face) y = projectForm(b, y);
    for (int i = 0; i < int(form.fields.size()); ++i, y += 68) {
        const auto &f = form.fields[i];
        text(f.label, b.x + 28, y + 10, 12, dim, true);
        const Box field{b.x + 26, y + 22, b.w - 52, 38};
        const bool over = hit(field, FormField + i), here = form.at == i;
        surface(field, 12, Glass::Well, over || here);
        const string before = f.value.substr(0, here ? std::min(form.caret, f.value.size()) : 0);
        const int room = field.w - 30, shift = std::max(0, measure(before, 14) - room + 4);
        within({field.x + 12, field.y, field.w - 24, field.h}, [&] {
            if (f.value.empty()) text(f.hint, field.x + 16, field.y + 19, 14, dim);
            text(f.value, field.x + 14 - shift, field.y + 19, 14, fg);
            if (here && !form.busy && (tick() - form.typed < 500 || tick() / 530 % 2 == 0)) rect({field.x + 14 - shift + measure(before, 14), field.y + 10, 1, 18}, ice);
        });
    }
    if (models) y = courseModels(b, y);
    if (!form.toggleLabel.empty()) {
        const Box row{b.x + 26, y, b.w - 52, 32};
        const bool over = hit(row, FormToggle);
        glow(row, 12, over);
        askRadio(row.x + 8, row.y + 16, form.toggle, true);
        text(form.toggleLabel, row.x + 34, row.y + 16, 13, fg);
        y += 38;
    }
    if (!form.error.empty()) text(fit(form.error, b.w - 270, 12), b.x + 26, b.y + b.h - 36, 12, 0xff9aa8);
    chatButton({b.x + b.w - 236, b.y + b.h - 54, 98, 36}, ChatDismiss, "Cancel", !form.busy);
    const bool need = form.kind != "rename" && form.kind != "icon" && form.kind != "defaults";
    chatButton({b.x + b.w - 128, b.y + b.h - 54, 102, 36}, FormSubmit, form.busy ? "Working…" : form.submit, !form.busy && (chat.online || form.kind == "me" || form.kind == "pin" || form.kind == "course") && (!need || !Conversations::trimmed(form.fields[0].value).empty()), true);
}
void submitForm() {
    if (form.busy || form.fields.empty()) return;
    const string value = Conversations::trimmed(form.fields[0].value);
    const bool need = form.kind != "rename" && form.kind != "icon" && form.kind != "defaults";
    if (need && value.empty()) return;
    form.error.clear();
    if (form.kind == "agent") {
        form.busy = true;
        chat.request({{"op", "agent-create"}, {"name", value}, {"emoji", form.fields[1].value}, {"picture", form.picture}});
        return;
    }
    if (form.kind == "snooze") {
        int y, mo, d, h = 9, mi = 0;
        std::tm t{};
        if (sscanf(value.c_str(), "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) >= 3) t.tm_year = y - 1900, t.tm_mon = mo - 1, t.tm_mday = d, t.tm_hour = h, t.tm_min = mi, t.tm_isdst = -1;
        const long long at = t.tm_mday ? std::mktime(&t) * 1000LL : 0;
        if (at <= Conversations::now()) return void(form.error = "Use a future date, as 2027-01-15 09:00");
        sessionDo(form.key, "snooze", at);
    } else if (form.kind == "me") chat.tell({{"op", "profile-name"}, {"value", value}});
    else if (form.kind == "rename" || form.kind == "icon") sessionDo(form.key, form.kind, value);
    else if (form.kind == "group-rename") {
        if (isSub(form.key) ? !renameSub(form.key, value) : !renameGroup(form.key, value)) return;
    }
    else if (form.kind == "project") {
        if (!saveProject()) return;
    }
    else if (form.kind == "project-group") {
        if (!saveProjectGroup()) return;
    }
    else if (form.kind == "pin") {
        for (auto &v : projectBy(project)->pins) if (v.path == form.key) v.name = value;
        savePrefs();
    }
    else if (form.kind == "course") {
        const string note = form.fields[1].value, model = form.model;
        closeOverlays();
        return startCourse(value, note, model);
    }
    else if (form.kind == "group-new") chat.request({{"op", "group"}, {"action", "create"}, {"value", value}, {"move", form.key}});
    else if (form.kind == "defaults") chat.request({{"op", "group"}, {"action", "defaults"}, {"name", form.key}, {"value", value}, {"worktree", form.toggle}});
    closeOverlays();
}
bool formInput(SDL_Event &e) {
    if (!form.open) return false;
    if (std::lock_guard lock(faceLock); !facePicked.empty()) form.picture = std::exchange(facePicked, "");
    if (form.list && e.type == SDL_EVENT_MOUSE_WHEEL) return form.scroll = std::max(0, form.scroll - int(std::round(e.wheel.y * 2))), true;
    if (form.fields.empty() || form.busy) return e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_TEXT_INPUT;
    auto &f = form.fields[form.at];
    form.caret = std::min(form.caret, f.value.size());
    auto insert = [&](string more) {
        std::erase_if(more, [](char c) { return c == '\n' || c == '\r' || c == '\t'; });
        if (f.value.size() + more.size() > 500) return;
        f.value.insert(form.caret, more);
        form.caret += more.size();
    };
    auto step = [&](size_t at, int by) {
        do at += by;
        while (at > 0 && at < f.value.size() && (f.value[at] & 0xc0) == 0x80);
        return at;
    };
    if (e.type == SDL_EVENT_TEXT_INPUT) return insert(e.text.text), form.typed = tick(), true;
    if (e.type != SDL_EVENT_KEY_DOWN) return false;
    form.typed = tick();
    const auto k = e.key.key;
    const bool ctrl = e.key.mod & SDL_KMOD_CTRL;
    if (k == SDLK_RETURN || k == SDLK_KP_ENTER) submitForm();
    else if (k == SDLK_TAB) form.at = (form.at + 1) % int(form.fields.size()), form.caret = form.fields[form.at].value.size();
    else if (k == SDLK_BACKSPACE && ctrl) f.value.erase(0, form.caret), form.caret = 0;
    else if (k == SDLK_BACKSPACE && form.caret) { const auto at = step(form.caret, -1); f.value.erase(at, form.caret - at), form.caret = at; }
    else if (k == SDLK_DELETE && form.caret < f.value.size()) f.value.erase(form.caret, step(form.caret, 1) - form.caret);
    else if (k == SDLK_LEFT && form.caret) form.caret = step(form.caret, -1);
    else if (k == SDLK_RIGHT && form.caret < f.value.size()) form.caret = step(form.caret, 1);
    else if (k == SDLK_HOME) form.caret = 0;
    else if (k == SDLK_END) form.caret = f.value.size();
    else if (ctrl && k == SDLK_V) {
        if (char *p = SDL_GetClipboardText()) insert(p), SDL_free(p);
    }
    return true;
}
// Menus ----------------------------------------------------------------------
struct Entry {
    string id, label;
    const char *art = "";
    string key{}, side{}, face{};
    bool danger = false, can = true, check = false, rule = false; // A rule is a line above the entry.
    Color dot = 0;
    bool more() const { return id.starts_with("sub:"); }
};
std::vector<string> menuPath; // Open submenus, outermost first
string menuWait;
Uint64 menuSince = 0;
static constexpr std::pair<const char *, Color> rowColors[] = {{"red", 0xf0616d}, {"blue", 0x6ea8ff}, {"green", 0x63d08b}, {"yellow", 0xf2d35e}, {"purple", 0xb48cff}, {"orange", 0xf59a4c}, {"pink", 0xff8ac2}, {"cyan", 0x5fd8e6}};
static Color rowColor(const string &name) {
    for (auto &[id, c] : rowColors) if (name == id) return c;
    return 0;
}
string chatAddress(const string &key) const { // The same address the Control UI copies
    string path = key.starts_with("agent:") ? key.substr(6) : key;
    std::replace(path.begin(), path.end(), ':', '/');
    return chat.origin + "/chat/" + path;
}
std::vector<std::pair<string, long long>> snoozeTimes() const {
    const long long now = Conversations::now();
    const std::time_t t = now / 1000;
    std::tm today = *std::localtime(&t);
    auto at = [&](int days, int hour) {
        std::tm v = today;
        v.tm_mday += days, v.tm_hour = hour, v.tm_min = v.tm_sec = 0, v.tm_isdst = -1;
        return std::mktime(&v) * 1000LL;
    };
    std::vector<std::pair<string, long long>> out{{"In 1 hour", now + 3600000}, {"In 3 hours", now + 10800000}};
    if (at(0, 18) - now > 3600000) out.push_back({"This evening", at(0, 18)});
    out.push_back({"Tomorrow", at(1, 9)});
    const int monday = (8 - today.tm_wday) % 7 ? (8 - today.tm_wday) % 7 : 7;
    if (monday != 1) out.push_back({"Next week", at(monday, 9)});
    return out;
}
string groupLabel(const Conversations::Section &section) const { // Where it is, when it belongs to a project
    const auto *p = projectOf(section.id);
    return !p ? section.title : p->home == section.id ? p->title : p->title + " / " + section.title;
}
string sectionLabel(const string &id) const {
    for (auto &v : chat.sections) if (v.id == id && (isSub(id) || id.starts_with("category:"))) return groupLabel(v);
    return {};
}
std::vector<Entry> chatEntries(const Conversations::Session &row, const string &sub) {
    const bool main = row.key.ends_with(":main"), old = row.state == "archived";
    if (sub.empty()) {
        std::vector<Entry> v;
        if (!row.child && !old) v.push_back({"pin", row.pinned ? "Unpin session" : "Pin session", "pin", "P"});
        v.push_back({"rename", "Rename…", "edit", "R"});
        v.push_back({"unread", chat.unread(row) ? "Mark as read" : "Mark as unread", chat.unread(row) ? "eye" : "circle", "U"});
        v.push_back({"link", "Copy link", "link", "C"});
        v.push_back({"sub:open", "Open in", "external"});
        v.push_back({"child", "New child session", "plus"});
        if (chat.agents.size() + 1 > 1) v.push_back({"sub:owner", "Assign to…", "users"}), v.back().rule = true;
        v.push_back({"sub:group", "Move to group", "folder"});
        if (row.state == "snoozed") v.push_back({"wake", "Wake session", "clock", "", clockTime(row.wake)});
        else if (!main && !old) v.push_back({"sub:snooze", "Snooze", "clock"});
        v.push_back({"archive", main ? "Main chat stays" : old ? "Restore session" : "Archive session", "archive", main ? "" : "A"});
        v.back().can = !main;
        v.push_back({"sub:advanced", "Advanced", "settings"});
        v.back().rule = true;
        return v;
    }
    if (sub == "sub:open") return {{"browser", "OpenClaw in the browser", "globe"}};
    if (sub == "sub:owner") {
        std::vector<Entry> v{{"owner:human:" + chat.me, "Me", "", "", "", "me"}};
        for (auto &a : chat.agents) v.push_back({"owner:agent:" + a.id, a.name, "", "", "", "agent:" + a.id});
        for (auto &e : v) e.check = e.id == "owner:" + row.owner, e.can = !e.check;
        return v;
    }
    if (sub == "sub:group") {
        std::vector<Entry> v;
        for (auto &section : chat.sections)
            if (isSub(section.id) || (section.id.starts_with("category:") && !onlyOpenClaw(section.id) && (!owned(section.id) || projectOf(section.id)->home == section.id))) v.push_back({"group:" + section.id, groupLabel(section), projectOf(section.id) && projectOf(section.id)->home == section.id ? "project" : "folder"}), v.back().check = row.section == section.id;
        v.push_back({"group-new", "New group…", "plus"});
        v.back().rule = v.size() > 1;
        if (isSub(row.section)) v.push_back({"group:" + projectOf(row.section)->home, "Remove from group", "close"}); // It stays in the project.
        else if (row.section.starts_with("category:")) v.push_back({"group:ungrouped", owned(row.section) ? "Remove from project" : "Remove from group", "close"});
        return v;
    }
    if (sub == "sub:snooze") {
        std::vector<Entry> v;
        for (auto &[label, at] : snoozeTimes()) v.push_back({"snooze:" + to_string(at), label, "clock", "", clockTime(at)});
        v.push_back({"snooze-at", "Choose another time…", "edit"});
        v.back().rule = true;
        return v;
    }
    if (sub == "sub:advanced") {
        std::vector<Entry> v{{"sub:look", "Icon & color", "palette"}, {"fork", "Fork session", "fork"}, {"sub:copy", "Copy details", "copy"}, {"sub:send", "Send messages", "chat"}, {"sub:receive", "Receive messages", "chat"}};
        v.push_back({"delete", main ? "Main chat stays" : row.active ? "Stop it to delete" : "Delete…", "trash"});
        v.back().danger = v.back().rule = true;
        v.back().can = !main && !row.active;
        return v;
    }
    if (sub == "sub:look") {
        std::vector<Entry> v{{"icon", row.icon.empty() ? "Choose an emoji…" : "Change the emoji…", "edit"}};
        if (!row.icon.empty()) v.push_back({"icon-none", "No icon", "close"});
        for (auto &[id, c] : rowColors) {
            string label = id;
            label[0] -= 32;
            v.push_back({string("color:") + id, label});
            v.back().dot = c, v.back().check = row.color == id, v.back().rule = &c == &rowColors[0].second;
        }
        v.push_back({"color:", "No color", "circle"});
        v.back().check = row.color.empty();
        return v;
    }
    if (sub == "sub:copy") return {{"copy-id", "Session ID", "copy"}, {"copy-text", "Conversation as Markdown", "file"}};
    if (sub == "sub:send" || sub == "sub:receive") {
        std::vector<Entry> v;
        const string kind = sub.substr(4), now = kind == "send" ? row.send : row.receive;
        for (auto [id, label] : {std::pair{"always", "Always"}, {"ask", "Ask first"}, {"never", "Never"}}) v.push_back({kind + ":" + id, label, now == id ? "check" : ""}), v.back().check = now == id;
        return v;
    }
    return {};
}
std::vector<Entry> groupEntries(const string &sub) {
    if (menuSection.starts_with("course:")) return {{"course-delete", "Delete study…", "trash", "", "", "", true}};
    if (menuSection.starts_with("pin:")) {
        std::vector<Entry> v{{"pin-open", "Open", "play"}, {"pin-rename", "Rename…", "edit"}, {"pin-folder", "Open its folder", "folder"}, {"pin-drop", "Remove from project", "close"}};
        v[3].rule = true;
        return v;
    }
    const auto *p = projectBy(menuSection);
    const string section = p ? p->home : menuSection;
    const Entry sort{"group-sort", "Sort by recent again", "sort"};
    const bool sorted = manual.contains(manualKey(section));
    if (!section.starts_with("category:") && !isSub(section)) return {sort};
    std::vector<Entry> v;
    if (sub == "sub:add") { // Groups that are still in Conversations
        for (auto &one : chat.sections)
            if (one.id.starts_with("category:") && !owned(one.id) && !onlyOpenClaw(one.id)) v.push_back({"take:" + one.id, one.title, "folder"});
        return v;
    }
    const auto *in = projectOf(section);
    if (sub == "sub:project") {
        for (auto &one : projects) if (&one != in) v.push_back({"put:" + one.id, one.title, "project"});
        return v;
    }
    const bool any = std::any_of(chat.rows.begin(), chat.rows.end(), [&](auto &row) { return inSection(row, menuSection) && listed(row) && row.state == "active"; });
    if (p) {
        const bool free = std::any_of(chat.sections.begin(), chat.sections.end(), [&](auto &one) { return one.id.starts_with("category:") && !owned(one.id) && !onlyOpenClaw(one.id); });
        v = {{"project", "Photo, effect and title…", "palette"}, {"project-group", "New group…", "folder"}};
        v.back().rule = true;
        if (free) v.push_back({"sub:add", "Add a group from Conversations", "plus"});
        v.push_back({"defaults", "New session defaults", "settings"});
        if (sorted) v.push_back(sort);
        v.push_back({"group-archive", "Archive all", "archive"});
        v.back().rule = v.back().danger = true, v.back().can = any;
        v.push_back({"project-drop", "Delete project…", "trash"});
        v.back().danger = true;
        return v;
    }
    if (in) v.push_back({"project-leave", "Move to Conversations", "chat"});
    else v.push_back({"project", "Create a new project", "project"});
    if (int(projects.size()) > (in ? 1 : 0)) v.push_back({"sub:project", in ? "Move to another project" : "Move to a project", "project"});
    const size_t own = v.size();
    if (!in) v.push_back({"defaults", "New session defaults", "settings"}); // Those belong to groups of OpenClaw.
    v.push_back({"group-rename", "Rename group", "edit"});
    v[own].rule = true;
    if (!in) v.push_back({"group-new", "New group", "folder"});
    if (sorted) v.push_back(sort);
    v.push_back({"group-archive", "Archive all", "archive"});
    v.back().rule = v.back().danger = true, v.back().can = any;
    v.push_back({"group-delete", "Delete group", "trash"});
    v.back().danger = true;
    return v;
}
bool menuStands() const { // What the menu was opened for is still there
    if (menuSection.starts_with("course:")) return const_cast<Native *>(this)->courseBy(menuSection.substr(7));
    if (menuSection.starts_with("pin:")) return inProject() && std::any_of(nowProject()->pins.begin(), nowProject()->pins.end(), [&](auto &v) { return v.path == menuSection.substr(4); });
    return projectBy(menuSection) || std::any_of(chat.sections.begin(), chat.sections.end(), [&](auto &v) { return v.id == menuSection; });
}
void sessionMenu() { // Submenus open beside their entry, like a tree
    const auto *row = menuKey.empty() ? nullptr : chat.find(menuKey);
    if (menuSection.empty() ? !row : !menuStands()) return closeOverlays();
    const bool ready = (chat.online && chat.write) || menuSection.starts_with("pin:") || menuSection.starts_with("course:");
    shield();
    menuGroups.clear();
    int x = menuX, y = menuY;
    string now;
    bool inside = false;
    for (size_t level = 0; level <= menuPath.size(); ++level) {
        const string sub = level ? menuPath[level - 1] : "";
        const auto entries = row ? chatEntries(*row, sub) : groupEntries(sub);
        if (entries.empty()) break;
        int w = 150, h = 16;
        for (auto &e : entries) {
            w = std::max(w, 46 + measure(e.label, 14) + (e.key.empty() ? 0 : 34) + (e.side.empty() ? 0 : measure(e.side, 11) + 26) + (e.more() || e.check ? 30 : 14));
            h += 33 + (e.rule ? 9 : 0);
        }
        if (level && x + w > s.w - 10) x = std::max(10, menuLeft - w + 6); // No room on the right
        const Box b = panel(x, y, w, h);
        inside |= b.has(mx, my);
        menuLeft = b.x;
        int ty = b.y + 8, nextY = 0;
        for (auto &e : entries) {
            if (e.rule) divider(b.x + 12, ty + 3, b.w - 24), ty += 9;
            const Box item{b.x + 6, ty, b.w - 12, 32};
            menuGroups.push_back(e.id);
            const int action = ChatMenu + int(menuGroups.size()) - 1;
            const bool can = ready && e.can, over = can && hit(item, action), open = level < menuPath.size() && menuPath[level] == e.id;
            open ? surface(item, 11, Glass::Selected, over) : glow(item, 11, over, pressed == action);
            const Color c = !can ? dim : e.danger ? 0xff8f9b : fg;
            if (!e.face.empty()) portrait(e.face, item.x + 7, item.y + 5, 22, e.label);
            else if (e.dot) dotOf(item.x + 18, item.y + 16, 6, e.dot);
            else if (*e.art) icon(e.art, item.x + 10, item.y + 8, 16, c);
            text(e.label, item.x + 37, item.y + 16, 14, c);
            int right = item.x + item.w - 10;
            if (e.more()) icon("next", right - 13, item.y + 9, 14, dim), right -= 22;
            else if (e.check && *e.art == 0) icon("check", right - 15, item.y + 8, 15, ice), right -= 24;
            if (!e.key.empty()) {
                rect({right - 20, item.y + 7, 20, 18}, ice, 5, 34);
                text(e.key, right - 10, item.y + 16, 11, dim, 3, 2);
            }
            if (!e.side.empty()) text(e.side, right, item.y + 16, 11, dim, 0, 1);
            if (over) now = to_string(level) + (e.more() ? "+" : "-") + e.id;
            if (open) nextY = item.y - 8;
            ty += 33;
        }
        x = b.x + b.w - 6;
        y = nextY;
    }
    // Resting on an entry opens or closes what hangs from it; passing over others on the way does not.
    if (now != menuWait) menuWait = now, menuSince = SDL_GetTicks();
    if (!now.empty() && SDL_GetTicks() - menuSince > 140) openBranch(now[0] - '0', now[1] == '+' ? now.substr(2) : "");
    easing |= !now.empty() && SDL_GetTicks() - menuSince < 220;
}
int menuLeft = 0;
void openBranch(size_t level, const string &sub) {
    if (level < menuPath.size() && menuPath[level] == sub) return;
    if (menuPath.size() > level) menuPath.resize(level);
    if (!sub.empty() && menuPath.size() == level) menuPath.push_back(sub);
}
void dotOf(float cx, float cy, float radius, Color c) { // Colour a person chose keeps its colour in every style.
    const SDL_FColor k = tint(c, 1);
    ruby(cx, cy, radius, 24, 0, k, {k.r * .72f, k.g * .72f, k.b * .72f, 1});
}
void sessionDo(const string &key, const string &action, const Json_t &value) {
    chat.request({{"op", "session"}, {"key", key}, {"action", action}, {"value", value}});
}
void copyText(const string &value, const string &what) {
    SDL_SetClipboardText(value.c_str());
    say(what);
}
void runMenu(const string &id) {
    const string key = menuKey, section = menuSection;
    const auto *found = chat.find(key);
    if (id.starts_with("sub:")) { // Also by click
        for (size_t level = 0; level <= menuPath.size(); ++level)
            for (auto &e : found ? chatEntries(*found, level ? menuPath[level - 1] : "") : groupEntries(level ? menuPath[level - 1] : ""))
                if (e.id == id) return openBranch(level, id);
        return;
    }
    if (found) {
        const auto row = *found;
        auto after = [&](const char *head) { return id.substr(strlen(head)); };
        if (id == "rename") return openForm({.kind = "rename", .key = key, .title = "Rename session", .note = "Leave it empty to go back to the automatic name.", .fields = {{"Name", row.title, "Automatic name"}}});
        if (id == "icon") return openForm({.kind = "icon", .key = key, .title = "Session emoji", .fields = {{"Emoji", row.icon, "Paste or type one emoji"}}});
        if (const auto *p = projectOf(row.section); p && id == "group-new") return openForm({.kind = "project-group", .key = p->id, .title = "New group in " + p->title, .note = "This session moves into it.", .submit = "Create", .fields = {{"Name", "", "Group name"}}, .extra = key});
        if (id == "group-new") return openForm({.kind = "group-new", .key = key, .title = "New group", .note = "This session moves into it.", .submit = "Create", .fields = {{"Name", "", "Group name"}}});
        if (id == "snooze-at") {
            const std::time_t t = Conversations::now() / 1000 + 86400;
            char when[32];
            std::strftime(when, sizeof when, "%Y-%m-%d 09:00", std::localtime(&t));
            return openForm({.kind = "snooze", .key = key, .title = "Snooze until", .note = "Your local time.", .submit = "Snooze", .fields = {{"Date and time", when, "2027-01-15 09:00"}}});
        }
        if (id == "delete") return askDelete(true);
        if (id == "archive" && row.state != "archived" && row.active) return ask("archive-chat", key, row.title);
        closeOverlays();
        if (id == "pin") sessionDo(key, "pin", !row.pinned);
        else if (id == "unread") {
            const bool mark = !chat.unread(row);
            if (mark) chat.held = key; // Stays unread while this chat is open, until it is opened again.
            else chat.seen[key] = row.mark;
            sessionDo(key, "unread", mark);
        } else if (id == "link") copyText(chatAddress(key), "Link copied");
        else if (id == "browser") openLink(chatAddress(key));
        else if (id == "child" || id == "fork") sessionDo(key, id, owned(row.section) ? Json_t(row.category) : Json_t()), say(id == "fork" ? "Forking…" : "Creating a child session…");
        else if (id.starts_with("owner:")) sessionDo(key, "owner", after("owner:"));
        else if (id.starts_with("group:")) place(key, after("group:"));
        else if (id.starts_with("snooze:")) sessionDo(key, "snooze", std::stoll(after("snooze:")));
        else if (id == "wake") sessionDo(key, "snooze", nullptr);
        else if (id == "archive") sessionDo(key, "archive", row.state != "archived");
        else if (id.starts_with("color:")) sessionDo(key, "color", after("color:"));
        else if (id == "icon-none") sessionDo(key, "icon", "");
        else if (id == "copy-id") copyText(row.id, "Session ID copied");
        else if (id == "copy-text") sessionDo(key, "markdown", nullptr), say("Reading the conversation…");
        else if (id.starts_with("send:")) sessionDo(key, "send", after("send:"));
        else if (id.starts_with("receive:")) sessionDo(key, "receive", after("receive:"));
        return;
    }
    if (section.starts_with("course:")) return ask("course", section.substr(7), courseBy(section.substr(7))->title);
    if (section.starts_with("pin:")) {
        const string path = section.substr(4);
        closeOverlays();
        if (id == "pin-open") openPin(path);
        else if (id == "pin-folder") openFile(path.substr(0, path.rfind('/')));
        else if (id == "pin-drop") dropPin(path);
        else for (auto &v : nowProject()->pins) if (v.path == path) return openForm({.kind = "pin", .key = path, .title = "Name in this project", .note = "The file keeps its own name.", .fields = {{"Name", v.name, "Name"}}});
        return;
    }
    const auto *p = projectBy(section);
    const string group = p ? p->home : section, name = isSub(group) ? subOf(group)->name : category(group);
    if (id == "group-sort") return closeOverlays(), manual.erase(manualKey(group)), savePrefs();
    if (id == "project") return openProjectForm(section);
    if (id == "project-drop") return ask("project", section, p->title);
    if (id == "project-group") return project = section, openForm({.kind = "project-group", .key = section, .title = "New group in " + p->title, .submit = "Create", .fields = {{"Name", "", "Group name"}}});
    if (id.starts_with("take:")) return closeOverlays(), moveGroup(id.substr(5), section), say(category(id.substr(5)) + " is in " + projectBy(section)->title + " now");
    if (id.starts_with("put:")) return closeOverlays(), moveGroup(section, id.substr(4)), say(name + " is in " + projectBy(id.substr(4))->title + " now", "open-project", {id.substr(4)});
    if (id == "project-leave") return closeOverlays(), moveGroup(section, ""), say(name + " is in Conversations now");
    if (id == "group-rename") return openForm({.kind = "group-rename", .key = isSub(group) ? group : name, .title = "Rename group", .fields = {{"Name", name, "Group name"}}});
    if (id == "group-new") return openForm({.kind = "group-new", .title = "New group", .submit = "Create", .fields = {{"Name", "", "Group name"}}});
    if (id == "group-delete") return askDelete(false);
    if (id == "group-archive") return ask("archive-group", section, p ? p->title : name);
    if (id == "defaults") {
        closeOverlays();
        chat.request({{"op", "group-defaults"}, {"name", name}});
    }
}
bool menuInput(SDL_Event &e) { // The letters shown beside the entries
    if (menuKey.empty() || form.open || confirm.open || e.type != SDL_EVENT_KEY_DOWN || e.key.repeat || (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT))) return false;
    const auto *row = chat.find(menuKey);
    if (!row || !chat.online || !chat.write) return false;
    for (auto &entry : chatEntries(*row, ""))
        if (entry.can && entry.key.size() == 1 && e.key.key == SDL_Keycode(std::tolower(entry.key[0]))) return runMenu(entry.id), true;
    return false;
}
// What just happened, with a way back --------------------------------------------
struct Toast {
    string text, undo;
    std::vector<string> keys;
    Uint64 at = 0;
} toast;
void say(const string &what, const string &undo = {}, std::vector<string> keys = {}) { toast = {what, undo, std::move(keys), SDL_GetTicks()}; }
void toastLine() {
    if (toast.text.empty() || drawingBackdrop) return;
    if (SDL_GetTicks() - toast.at > (toast.undo.empty() ? 3500u : 9000u)) return void(toast = {});
    const int w = std::min(s.w - 80, measure(toast.text, 13) + (toast.undo.empty() ? 40 : 112));
    const Box b{(s.w - w) / 2, s.h - 74, w, 40};
    frameFill(b, ascii() ? 0x0c0c0e : base, 250);
    frameLine(b, ice, 90);
    text(fit(toast.text, w - (toast.undo.empty() ? 30 : 104), 13), b.x + 20, b.y + 20, 13, fg);
    if (!toast.undo.empty()) chatButton({b.x + b.w - 78, b.y + 5, 70, 30}, ToastUndo, toast.undo.starts_with("open-") ? "Open" : "Undo");
    easing |= SDL_GetTicks() - toast.at > 3300;
}
void peopleEvent(const Json_t &e) {
    const string type = e.at("type");
    if (type == "people") {
        chat.agents.clear();
        for (auto &a : e.at("agents")) {
            chat.agents.push_back({a.at("id"), a.at("name"), a.at("emoji")});
            chat.faces["agent:" + a["id"].get<string>()] = a.at("face");
        }
        chat.me = e.at("me").value("id", string{});
        mine.theirName = e["me"].value("theirName", string{});
        chat.faces["theirs"] = mine.theirPhoto = e["me"].value("theirFace", string{});
        chat.faces["me"] = mine.photo.empty() ? e["me"].value("face", string{}) : mine.photo;
        chat.origin = e.value("origin", string{});
        if (std::none_of(chat.agents.begin(), chat.agents.end(), [&](auto &a) { return a.id == chat.agent; })) chat.agent = e.at("main");
    } else if (type == "clip") copyText(e.at("text"), "Conversation copied as Markdown");
    else if (type == "group-defaults")
        openForm({.toggle = e.at("worktree"), .kind = "defaults", .key = e.at("name"), .title = "New session defaults", .note = "For new sessions in this group.", .toggleLabel = "Give each session its own Git worktree", .fields = {{"Folder", e.at("cwd"), "The agent's workspace"}}});
    else if (type == "agent-created") {
        closeOverlays();
        showAgent(e.at("id"));
        say(agentName(e.at("id")) + " is ready");
    } else if (type == "menu-failed") {
        const string why = e.at("text");
        if (form.open && form.kind == "agent") form.busy = false, form.error = why;
        else say(e.at("action") == "owner" ? "Not reassigned: " + why : "That did not work: " + why);
    } else if (type == "menu-done") {
        const string action = e.at("action"), key = e.value("key", string{});
        const auto &value = e.at("value");
        if (action == "archive" && value == true) say("Session archived", "restore", {key}), moveOn(key);
        else if (action == "snooze" && value.is_number()) say("Snoozed until " + clockTime(value), "wake", {key}), moveOn(key);
        else if (action == "group-archive") {
            std::vector<string> keys = e.at("keys");
            const int lost = e.value("failed", 0);
            say(to_string(keys.size()) + (keys.size() == 1 ? " session archived" : " sessions archived") + (lost ? ", " + to_string(lost) + " kept" : ""), "restore", keys);
            for (auto &k : keys) moveOn(k);
        } else if (action == "group-create") {
            if (!key.empty()) place(key, "category:" + value.get<string>());
            if (const auto *p = projectOf("category:" + value.get<string>()); !p || p->home != "category:" + value.get<string>()) say("Group created"); // The home of a project is not worth a word.
        } else if (action == "group-defaults") say("Saved for new sessions in this group");
        else if (action == "owner") say("Reassigned");
    }
}
void moveOn(const string &gone) { // The open chat left the list: show the next one.
    if (gone != chat.key) return;
    const Conversations::Session *next = nullptr;
    for (auto &row : chat.rows)
        if (row.key != gone && listed(row) && belongs(row) && (!next || row.updated > next->updated)) next = &row;
    if (next) chat.open(string(next->key));
    else chat.leave();
}
bool peopleAction(int a) {
    if (a == AgentButton) {
        const bool open = agentMenu;
        closeOverlays();
        agentMenu = !open;
    } else if (a >= AgentPick && a < SearchFrame) {
        const auto cut = pressedKey.find('\n');
        const string kind = pressedKey.substr(0, cut), id = cut == string::npos ? "" : pressedKey.substr(cut + 1);
        if (kind == "agent") showAgent(id);
        else if (kind == "view") showView(id);
        else if (kind == "new") openForm({.kind = "agent", .title = "New agent", .submit = "Create", .fields = {{"Name", "", "What it is called"}, {"Emoji", "", "Optional"}}});
    } else if (a == FormSubmit) submitForm();
    else if (a == FormToggle) form.toggle = !form.toggle;
    else if (a == FormPicture) {
        static constexpr SDL_DialogFileFilter kinds[] = {{"Pictures", "png;jpg;jpeg;webp"}};
        SDL_ShowOpenFileDialog([](void *, const char *const *files, int) {
            if (std::lock_guard lock(faceLock); files && *files) facePicked = *files;
        }, nullptr, SDL_GetRenderWindow(r), kinds, 1, nullptr, false);
    } else if (a >= FormField && a < FormField + 4) form.at = a - FormField, form.caret = form.fields[form.at].value.size();
    else if (a == ToastUndo) {
        if (toast.undo == "restore") chat.request({{"op", "group"}, {"action", "restore"}, {"keys", toast.keys}});
        else if (toast.undo == "open-tasks") showTasks(""), s.act(Page + TasksPage);
        else if (toast.undo == "open-project") enterProject(toast.keys[0]);
        else if (toast.undo == "wake") sessionDo(toast.keys[0], "snooze", nullptr);
        toast = {};
    } else
        return false;
    return true;
}
