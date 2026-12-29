// Projects: a place of their own, kept by this app. A project holds loose chats, groups of chats and the apps attached to it.
// OpenClaw knows nothing of projects, only of groups: there, every chat of a project is in one group, its home. The groups
// inside a project exist only here, as which chat is placed where. Included in Native.
static constexpr int ProjectsPage = 4, ProjectArts = 6;
struct Pin {
    string path, name, view, from{}; // From: the file or attachment it was in the chat
    bool lost = false;
};
struct Sub { // A group inside a project. From: a group of OpenClaw whose chats still have to join the home.
    string id, name, from{};
};
struct Project {
    string id, title, picture, home; // Empty picture: the ASCII effect. Home is a section, as "category:Name".
    int art = 0;
    std::vector<Sub> groups{};
    std::vector<Pin> pins{};
    bool holds(const string &section) const { return !section.empty() && (section == home || std::any_of(groups.begin(), groups.end(), [&](auto &g) { return g.id == section || g.from == section; })); }
};
std::vector<Project> projects;
string project, lastPlace;           // The project that is open; where the chats shown last belong
std::map<string, string> lastChat;   // The chat each place was left on
float projectShown = 0;              // How far the sidebar has extended
int treeRoom = 0;                    // Width of the tree this frame
std::vector<string> hitProjects, hitPins, hitAttach;
int projectScroll = 0, projectMost = 0;
Box projectBox{};
Project *projectBy(const string &id) {
    const auto it = std::find_if(projects.begin(), projects.end(), [&](auto &p) { return p.id == id; });
    return it == projects.end() ? nullptr : &*it;
}
const Project *projectBy(const string &id) const { return const_cast<Native *>(this)->projectBy(id); }
const Project *projectOf(const string &section) const { // The one that holds this group
    const auto it = std::find_if(projects.begin(), projects.end(), [&](auto &p) { return p.holds(section); });
    return it == projects.end() ? nullptr : &*it;
}
bool owned(const string &section) const { return projectOf(section); }
const Project *nowProject() const { return s.live && s.page == ProjectsPage && !project.empty() ? projectBy(project) : nullptr; }
bool inProject() const { return nowProject(); }
bool chatsPage() const { return s.page == 1 || inProject(); } // A page made of a list of chats and the open one
// Whether a chat belongs to the page that is open.
bool belongs(const Conversations::Session &row) const {
    if (inCourse()) return courseNow()->chat == row.key;
    if (courseOf(row.key)) return false;
    return projectOf(row.section) == nowProject();
}
string placeNow() const { return inProject() ? project : inCourse() ? "study:" + courseId : s.live && s.page == 1 ? "chats" : ""; }
bool inside(const string &key) const { const auto *row = chat.find(key); return row && owned(row->section); }
int unreadHere(bool within) const {
    return std::count_if(chat.rows.begin(), chat.rows.end(), [&](auto &row) { return chat.unread(row) && row.state == "active" && !courseOf(row.key) && owned(row.section) == within; });
}
int asksHere(bool within) const {
    auto in = [&](auto &v) { return !courseOf(v.session) && inside(v.session) == within; };
    return std::count_if(chat.approvals.begin(), chat.approvals.end(), in) + std::count_if(chat.questions.begin(), chat.questions.end(), in);
}
// Placing chats ----------------------------------------------------------------
std::map<string, string> placed; // Chat -> the group inside its project; empty: loose on purpose
static bool isSub(const string &section) { return section.starts_with("sub:"); }
const Sub *subOf(const string &section) const {
    for (auto &p : projects) for (auto &g : p.groups) if (g.id == section) return &g;
    return nullptr;
}
static string newSub() {
    static int count = 0;
    return "sub:" + to_string(Conversations::now()) + "-" + to_string(++count);
}
// Puts every chat where this app shows it. A chat made from another one starts beside it. A pinned chat stays in its
// project, on top; elsewhere Pinned is a section of its own.
void settle() {
    for (auto &p : projects)
        for (auto &g : p.groups) {
            const auto it = std::find_if(chat.sections.begin(), chat.sections.end(), [&](auto &v) { return v.id == g.id; });
            if (it == chat.sections.end()) chat.sections.push_back({g.id, g.name});
            else it->title = g.name;
        }
    for (auto &row : chat.rows) {
        if (row.category.empty()) {
            if (isSub(row.section)) row.section = row.pinned ? "pinned" : "ungrouped";
            continue;
        }
        const string group = "category:" + row.category;
        if (const auto *p = projectOf(group)) {
            string at;
            for (auto &g : p->groups) if (g.from == group) at = g.id;
            const auto *step = &row;
            for (int deep = 0; at.empty() && step && step->category == row.category && deep < 8; ++deep) {
                if (const auto it = placed.find(step->key); it != placed.end()) {
                    at = it->second.empty() ? p->home : it->second;
                    break;
                }
                step = step->parent.empty() ? nullptr : chat.find(step->parent);
            }
            row.section = !at.empty() && p->holds(at) ? at : p->home;
        } else if (group == "category:Anki" && row.key == study.chat) row.section = "ungrouped"; // Only OpenClaw shows it in that group.
        else row.section = row.pinned ? "pinned" : group;
    }
}
void place(const string &key, const string &section) { // Moves one chat, in OpenClaw only when its group there changes
    const auto row = std::find_if(chat.rows.begin(), chat.rows.end(), [&](auto &v) { return v.key == key; });
    if (row == chat.rows.end()) return;
    const auto *p = projectOf(section);
    if (p) placed[key] = section == p->home ? "" : section;
    else placed.erase(key);
    const string want = category(p ? p->home : section);
    if (row->category != want) chat.move(key, want);
    row->category = want, row->section = section;
    savePrefs();
}
std::vector<string> keysOf(const string &sub) const { // Also those that are not in the list now, as the archived ones
    std::set<string> keys;
    for (auto &row : chat.rows) if (row.section == sub) keys.insert(row.key);
    for (auto &[key, at] : placed) if (at == sub) keys.insert(key);
    return {keys.begin(), keys.end()};
}
string birth, birthFrom; // A new chat on its way into a group
void newInto(const string &section) {
    if (const auto *p = projectOf(section); p && isSub(section)) birth = section, birthFrom = chat.key, chat.newChat(category(p->home));
    else chat.newChat(category(section));
}
Uint64 absorbAsked = 0;
void pollPlaces() {
    if (!birth.empty() && !chat.creating) {
        if (chat.key != birthFrom && !chat.key.empty() && owned(birth)) placed[chat.key] = birth, chat.collapsed.erase(birth), savePrefs();
        birth.clear();
    }
    if (!chat.online || !chat.write || chat.rows.empty() || (absorbAsked && SDL_GetTicks() - absorbAsked < 45000)) return;
    for (auto &p : projects)
        for (auto &g : p.groups)
            if (!g.from.empty()) { // One at a time. Who was in it is written down first, so nothing depends on the answer.
                for (auto &row : chat.rows) if ("category:" + row.category == g.from) placed[row.key] = g.id;
                savePrefs();
                absorbAsked = SDL_GetTicks();
                return chat.request({{"op", "absorb"}, {"name", category(g.from)}, {"category", category(p.home)}});
            }
}
void absorbEvent(const Json_t &e) {
    if (e.at("type") != "absorbed") return; // Tried again later; until then it looks the same here.
    absorbAsked = 0;
    for (auto &p : projects)
        for (auto &g : p.groups)
            if (g.from == "category:" + e.at("name").get<string>()) {
                for (auto &key : e.at("keys")) placed[key] = g.id;
                g.from.clear();
            }
    savePrefs();
}
// Each page keeps its own open chat: a project never shows one from outside, nor the other way round.
void followPlace() {
    settle();
    if (!project.empty() && !projectBy(project)) project.clear();
    const string place = placeNow();
    if (place.empty()) return;
    const auto *row = chat.find(chat.key);
    if (place == lastPlace && !(row && courseOf(row->key) && !inCourse())) {
        if (row && belongs(*row)) lastChat[place] = chat.key;
        return;
    }
    if (row && belongs(*row)) return void(lastPlace = place);
    if (chat.key.empty() && s.page == 1 && lastChat[place].empty()) return void(lastPlace = place); // Nothing was chosen yet; that stays so.
    if (chat.rows.empty() || !chat.pending.empty() || chat.creating) return; // Not yet
    const Conversations::Session *next = nullptr;
    if (const auto *last = chat.find(lastChat[place]); last && belongs(*last) && last->state == "active") next = last;
    if (!next)
        for (auto &v : chat.rows)
            if (v.state == "active" && belongs(v) && (s.page != 1 || listed(v)) && (!next || v.updated > next->updated)) next = &v;
    lastPlace = place;
    if (next) chat.open(string(next->key));
    else if (row || s.page != 1) chat.leave();
}
void enterProject(const string &id) {
    if (!projectBy(id)) return;
    project = id;
    chat.listScroll = 0;
    chat.view = "active";
    chat.collapsed.erase(id);
    checkPins();
    s.act(Page + ProjectsPage);
}
void goTo(const string &key) { // Opens a chat on the page it belongs to
    const auto *row = chat.find(key);
    if (!row || !chat.online) return;
    if (const auto *c = courseOf(key)) return openCourse(c->id);
    if (const auto *p = projectOf(row->section)) project = p->id, chat.collapsed.erase(p->id), checkPins(), s.act(Page + ProjectsPage);
    else s.act(Page + 1);
    chat.collapsed.erase(row->section);
    lastPlace = placeNow();
    chat.open(string(key));
}
// Pictures --------------------------------------------------------------------
bool cover(Box b, const string &path) { // Fills the frame of the current style; what sticks out is cut
    const int pw = pixels(b.w), ph = pixels(b.h);
    const string key = path + '@' + to_string(pw) + 'x' + to_string(ph);
    if (!faces.contains(key)) {
        SDL_Texture *t = nullptr;
        if (auto whole = decode(path)) {
            const float k = std::min(whole->w / float(pw), whole->h / float(ph));
            const int w = std::max(1, int(pw * k)), h = std::max(1, int(ph * k));
            if (auto part = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32)) {
                const SDL_Rect from{(whole->w - w) / 2, (whole->h - h) / 2, w, h};
                SDL_SetSurfaceBlendMode(whole, SDL_BLENDMODE_NONE);
                SDL_BlitSurface(whole, &from, part, nullptr);
                if (auto small = shrink(part, pw, ph)) t = upload(small), SDL_DestroySurface(small);
                SDL_DestroySurface(part);
            }
            SDL_DestroySurface(whole);
        }
        faces[key] = t;
    }
    auto *t = faces[key];
    if (!t) return false;
    frameFill(b, t, {float(b.x), float(b.y), float(b.w), float(b.h)}, {1, 1, 1, 1});
    frameLine(b, ice, 70);
    return true;
}
void projectFace(const Project &p, Box b) {
    if (p.picture.empty() || !cover(b, p.picture)) thumbnail(p.art, b);
}
// Apps -------------------------------------------------------------------------
// Anything made in a chat can hang in its project and start from there. The file stays where it is; what only
// exists as an attachment is copied beside this app's preferences first.
void checkPins() { // Also lets the helper open them
    Json_t paths = Json_t::array();
    if (const auto *p = projectBy(project)) for (auto &v : p->pins) paths.push_back(v.path);
    if (!paths.empty()) chat.tell({{"op", "pins"}, {"paths", paths}});
    pinsAsked = SDL_GetTicks();
}
Uint64 pinsAsked = 0;
void pollPins() {
    if (inProject() && !nowProject()->pins.empty() && SDL_GetTicks() - pinsAsked > 5000) checkPins();
}
bool attached(const string &id) const {
    const auto *p = nowProject();
    return p && std::any_of(p->pins.begin(), p->pins.end(), [&](auto &v) { return v.from == id; });
}
void attach(const string &id) { // Or takes it out again
    if (!inProject()) return;
    for (auto &v : nowProject()->pins) if (v.from == id) return dropPin(string(v.path));
    chat.tell({{"op", "attach"}, {"id", id}, {"to", project}, {"folder", s.folder + "projects/files"}});
}
void dropPin(const string &path) {
    auto *p = projectBy(project);
    if (!p) return;
    string name;
    for (auto &v : p->pins) if (v.path == path) name = v.name;
    std::erase_if(p->pins, [&](auto &v) { return v.path == path; });
    savePrefs();
    say(name + " is no longer in " + p->title);
}
void pinEvent(const Json_t &e) {
    if (e.at("type").get<string>().starts_with("absorb")) return absorbEvent(e);
    if (e.at("type") == "attached") {
        auto *p = projectBy(e.at("to"));
        if (!p) return;
        const string path = e.at("path"), name = e.at("name");
        if (std::any_of(p->pins.begin(), p->pins.end(), [&](auto &v) { return v.path == path; })) return;
        p->pins.push_back({path, name, e.at("view"), e.at("id")});
        savePrefs();
        checkPins();
        chat.listScroll = 0;
        return say(name + " is under New chat now");
    }
    if (e.at("type") == "attach-failed") return say("That file could not be attached");
    for (auto &p : projects)
        for (auto &v : p.pins)
            for (auto &i : e.at("items"))
                if (i.at("path") == v.path) {
                    v.lost = i.at("lost");
                    if (!v.lost) v.view = i.at("view");
                }
}
void openPin(const string &path) {
    const auto *p = nowProject();
    if (!p) return;
    for (auto &v : p->pins)
        if (v.path == path) {
            if (v.lost) return say("The file is no longer at " + folderOf(path));
            if (v.view == "none") return void(openFile(path));
            chat.tell({{"op", "pins"}, {"paths", {path}}});
            return showDoc("local:" + path, v.name);
        }
}
static const char *pinArt(const string &view) { return view == "app" ? "window" : view == "model" ? "cube" : view == "html" ? "globe" : view == "text" ? "code" : view == "image" ? "eye" : "file"; }
// The overview ----------------------------------------------------------------
struct Tally { int chats = 0, fresh = 0; bool busy = false; const Conversations::Session *last = nullptr; };
Tally tally(const Project &p) const {
    Tally t;
    for (auto &row : chat.rows) {
        if (!p.holds(row.section) || row.state != "active") continue;
        ++t.chats, t.fresh += chat.unread(row), t.busy |= row.active;
        if (!t.last || row.updated > t.last->updated) t.last = &row;
    }
    return t;
}
static string many(size_t n, const string &one) { return to_string(n) + ' ' + one + (n == 1 ? "" : "s"); }
void projectRow(const Project &p, Box b, Box clip) {
    hitProjects.push_back(p.id);
    const int action = ProjectRow + int(hitProjects.size()) - 1, y = b.y + b.h / 2, right = b.x + b.w - 12;
    const bool over = hit(overlap(b, clip), action);
    glow(b, 15, over, pressed == action);
    projectFace(p, {b.x + 12, y - 23, 64, 46});
    const auto t = tally(p);
    string what = many(t.chats, "chat");
    if (!p.groups.empty()) what += "  ·  " + many(p.groups.size(), "group");
    if (!p.pins.empty()) what += "  ·  " + many(p.pins.size(), "app");
    text(fit(p.title, b.w - 230, 15, true), b.x + 92, y - 10, 15, fg, true);
    text(fit(what + (t.last ? "  /  " + t.last->title : ""), b.w - 230, 12), b.x + 92, y + 11, 12, dim);
    if (t.busy) spinner(right - 40, y);
    else if (t.last) text(age(t.last->updated), right - 27, y, 12, dim, false, 1);
    if (t.fresh) unreadBall(right - 78, y, 9, t.fresh);
    icon("next", right - 14, y - 8, 16, dim);
}
void noProjects(Box b, bool full) {
    text(chat.online || !chat.rows.empty() ? "No projects yet" : "Connecting to OpenClaw…", b.x + 24, b.y + (full ? 84 : 80), 15, fg, true);
    text(fit(full ? "Start an empty one, or right-click a group in Conversations to bring it here." : "Open Projects to start one.", b.w - 48, 13), b.x + 24, b.y + (full ? 108 : 104), 13, dim);
}
void projectsPage(int x, int w) {
    const int count = projects.size(), tall = std::min(s.h - 116, count ? 70 + 74 * count : 150);
    const Box b{x, 90, w, tall};
    surface(b, 25, Glass::Smoke);
    heading("Projects", x + 24, 122, 17);
    chatButton({x + w - 142, 104, 122, 34}, ProjectNew, "+  New project", chat.online && chat.write);
    projectBox = {x + 8, 142, w - 16, tall - 62};
    projectMost = std::max(0, 74 * count - projectBox.h);
    projectScroll = std::clamp(projectScroll, 0, projectMost);
    if (!count) return noProjects(b, true);
    const SDL_Rect clip{projectBox.x, projectBox.y, projectBox.w, projectBox.h};
    for (int i = 0; i < count; ++i) {
        const int y = projectBox.y + i * 74 - projectScroll;
        if (y + 74 <= projectBox.y || y >= projectBox.y + projectBox.h) continue;
        SDL_SetRenderClipRect(r, &clip);
        if (i) divider(x + 24, y, w - 48);
        projectRow(projects[i], {x + 12, y + 1, w - 24, 72}, projectBox);
    }
    SDL_SetRenderClipRect(r, nullptr);
    if (projectMost) {
        const int thumb = std::max(28, projectBox.h * projectBox.h / (projectBox.h + projectMost));
        rect({x + w - 8, projectBox.y + (projectBox.h - thumb) * projectScroll / projectMost, 3, thumb}, ice, 1, 110);
    }
}
void recentProjects(Box b) { // On the Overview
    surface(b, 25, Glass::Smoke);
    heading("Recent projects", b.x + 24, b.y + 32, 17);
    const Box link{b.x + b.w - 100, b.y + 16, 84, 32};
    const bool hot = hit(link, Page + ProjectsPage);
    glow(link, 16, hot, pressed == Page + ProjectsPage);
    text("View all", b.x + b.w - 43, b.y + 32, 13, hot ? fg : ice, false, 1);
    icon("next", b.x + b.w - 38, b.y + 24, 16, ice);
    if (projects.empty()) return noProjects(b, false);
    std::vector<const Project *> list;
    for (auto &p : projects) list.push_back(&p);
    auto when = [&](auto *p) { const auto t = tally(*p); return t.last ? t.last->updated : 0LL; };
    std::stable_sort(list.begin(), list.end(), [&](auto *a, auto *c) { return when(a) > when(c); });
    const int rh = (b.h - 66) / 3;
    for (int i = 0; i < std::min(3, int(list.size())); ++i) {
        const int y = b.y + 53 + i * rh;
        if (i) divider(b.x + 24, y, b.w - 48);
        projectRow(*list[i], {b.x + 12, y + 1, b.w - 24, rh - 2}, b);
    }
}
// The tree --------------------------------------------------------------------
// The sidebar grows by this much. The side panel comes first when the window is too narrow for both.
int treeWidth() const {
    const bool tree = inProject();
    if (!tree && !inCourse() && !onTasks()) return 0;
    const int full = s.w - s.side() - 56, wide = std::clamp(full * 27 / 100, 244, 310), pw = full - wide, side = tree ? panelWidth(pw) : 0;
    return side && pw - side - 14 < 420 ? 0 : wide;
}
int edge() const { return s.side() + treeRoom; } // Where the sidebar ends
struct Twig { int row, depth; }; // Children under the chat they came from
std::vector<Twig> twigsOf(const string &section) const {
    auto rows = rowsOf(section);
    std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) { return chat.rows[a].pinned > chat.rows[b].pinned; });
    std::vector<Twig> out;
    std::set<int> done;
    auto grow = [&](auto &&self, const string &parent, int depth) -> void {
        std::vector<int> level;
        for (int i : rows) {
            const string &from = chat.rows[i].parent;
            const bool known = !from.empty() && from != chat.rows[i].key && std::any_of(rows.begin(), rows.end(), [&](int k) { return chat.rows[k].key == from; });
            if ((known ? from : string{}) == parent && !done.contains(i)) level.push_back(i);
        }
        for (int i : level) done.insert(i);
        for (int i : level) {
            out.push_back({i, depth});
            if (depth < 3) self(self, chat.rows[i].key, depth + 1);
        }
    };
    grow(grow, "", 0);
    for (int i : rows) if (!done.contains(i)) out.push_back({i, 0}); // Never lose one
    return out;
}
struct Leaf { // One line of the tree
    enum Kind { Label, App, Head, Group, Chat, Hint } kind;
    int index = 0, depth = 0, h = 0;
    string id{}, section{};
};
std::vector<Leaf> leaves() const {
    std::vector<Leaf> v;
    const auto *open = nowProject();
    const bool moving = carry.on && carry.group; // Moving a group or project, only headers are in the way.
    if (!open) return v;
    if (!open->pins.empty() && !moving) {
        v.push_back({Leaf::Label, 0, 0, 24});
        for (int i = 0; i < int(open->pins.size()); ++i) v.push_back({Leaf::App, i, 0, 37, open->pins[i].path});
        v.push_back({Leaf::Label, 1, 0, 24});
    }
    for (int k = 0; k < int(projects.size()); ++k) {
        const auto &p = projects[k];
        v.push_back({Leaf::Head, k, -1, 46, p.id, p.home});
        if (&p != open || chat.collapsed.contains(p.id)) continue;
        const size_t before = v.size();
        for (auto &group : p.groups) {
            const auto at = std::find_if(chat.sections.begin(), chat.sections.end(), [&](auto &v) { return v.id == group.id; });
            if (at == chat.sections.end()) continue;
            v.push_back({Leaf::Group, int(at - chat.sections.begin()), 0, 37, group.id, group.id});
            if (!chat.collapsed.contains(group.id) && !moving)
                for (auto &t : twigsOf(group.id)) v.push_back({Leaf::Chat, t.row, t.depth + 1, 52, chat.rows[t.row].key, group.id});
        }
        if (!moving)
            for (auto &t : twigsOf(p.home)) v.push_back({Leaf::Chat, t.row, t.depth, 52, chat.rows[t.row].key, p.home});
        if (v.size() == before && !moving) v.push_back({Leaf::Hint, 0, 0, 40});
    }
    return v;
}
void triangle(int cx, int cy, bool closed) {
    for (int k = 0; k < 5; ++k)
        closed ? rect({cx - 2 + k, cy - 4 + k, 1, 9 - 2 * k}, ice) : rect({cx - 4 + k, cy - 2 + k, 9 - 2 * k, 1}, ice);
}
void projectHeader(Box b, const Project &p, Box clip) {
    hitProjects.push_back(p.id);
    const bool now = p.id == project, closed = !now || chat.collapsed.contains(p.id), add = now && chat.online && chat.write;
    const int cy = b.y + b.h / 2, action = ProjectRow + int(hitProjects.size()) - 1;
    const Box plus{b.x + b.w - 28, cy - 13, 26, 26};
    const bool over = hit(overlap(b, clip), action);
    glow(b, 13, over && !(add && plus.has(mx, my)), pressed == action);
    triangle(b.x + 12, cy, closed);
    projectFace(p, {b.x + 24, cy - 14, 38, 28});
    const auto t = tally(p);
    text(fit(p.title, b.w - 138, 14, true), b.x + 71, cy, 14, now ? fg : dim, true);
    if (t.busy && closed) spinner(b.x + b.w - 62, cy);
    else if (t.fresh && closed) unreadBall(b.x + b.w - 62, cy, 9, t.fresh);
    text(to_string(t.chats), b.x + b.w - 36, cy, 12, dim, false, 1);
    if (add) addButton(plus, ProjectGroupNew, true, clip, true);
}
void groupHeader(Box b, int i, Box clip) { // A group inside the project
    const auto &section = chat.sections[i];
    const bool closed = chat.collapsed.contains(section.id), add = chat.online && chat.write;
    const int cy = b.y + b.h / 2;
    int count = 0, fresh = 0;
    bool busy = false;
    for (int k : rowsOf(section.id)) ++count, busy |= chat.rows[k].active, fresh += chat.unread(chat.rows[k]);
    const Box plus{b.x + b.w - 28, cy - 13, 26, 26};
    const bool over = hit(overlap(b, clip), ChatSection + i);
    glow(b, 12, over && !(add && plus.has(mx, my)), pressed == ChatSection + i);
    triangle(b.x + 12, cy, closed);
    icon("folder", b.x + 25, cy - 8, 16, ice);
    text(fit(section.title, b.w - 128, 13, true), b.x + 49, cy, 13, count ? fg : dim, true);
    if (busy && closed) spinner(b.x + b.w - 62, cy);
    else if (fresh && closed) unreadBall(b.x + b.w - 62, cy, 9, fresh);
    text(to_string(count), b.x + b.w - 36, cy, 12, dim, false, 1);
    if (add) addButton(plus, ChatSectionNew + i, true, clip, true);
}
void pinRow(Box b, const Pin &v, Box clip) {
    hitPins.push_back(v.path);
    const int action = PinRow + int(hitPins.size()) - 1, cy = b.y + b.h / 2;
    const bool open = panelDoc && chat.doc.open && chat.doc.id == "local:" + v.path && panelMode != 2, over = hit(overlap(b, clip), action);
    open ? surface(b, 12, Glass::Selected, over, pressed == action) : glow(b, 12, over, pressed == action);
    icon(pinArt(v.view), b.x + 11, cy - 8, 16, v.lost ? dim : ice);
    text(fit(v.name, b.w - 74, 13, true), b.x + 37, cy, 13, v.lost ? dim : fg, true);
    if (v.lost) text("missing", b.x + b.w - 10, cy, 11, dim, 0, 1);
    else icon(v.view == "app" || v.view == "html" ? "play" : "eye", b.x + b.w - 26, cy - 7, 14, over ? fg : dim);
}
void projectRoster(Box b) {
    const auto list = leaves();
    int total = 0, focus = -1;
    for (auto &v : list) {
        if (v.kind == Leaf::Chat && v.id == chat.reveal) focus = total;
        total += v.h;
    }
    if (focus >= 0) chat.listScroll = std::clamp(chat.listScroll, std::max(0, focus + 52 - b.h), focus), chat.reveal.clear();
    const int limit = std::max(0, total - b.h);
    chat.listScroll = std::clamp(chat.listScroll, 0, limit);
    const SDL_Rect clip{b.x, b.y, b.w, b.h};
    SDL_SetRenderClipRect(r, &clip);
    slots.clear();
    headAt = 0;
    int y = b.y - chat.listScroll;
    std::array<int, 8> knot{}; // For each depth, where the next stem starts
    for (auto &v : list) {
        const int x = v.depth > 0 ? b.x + v.depth * 20 : b.x, left = v.kind == Leaf::Group || v.kind == Leaf::Chat || v.kind == Leaf::Hint ? x + 26 : b.x;
        const Box row{left, y, b.x + b.w - 7 - left, v.h - 3};
        const int cy = row.y + row.h / 2;
        const bool seen = y < b.y + b.h && y + v.h > b.y;
        if (left != b.x) {
            const int stem = x + 12;
            // The last one of its level ends the stem.
            bool last = true;
            for (const auto *n = &v + 1; n != list.data() + list.size() && n->depth >= v.depth; ++n) if (n->depth == v.depth) { last = false; break; }
            if (y - 600 < b.y + b.h && cy > b.y) branch(stem, knot[v.depth], cy, left + 2, last);
            knot[v.depth] = cy;
        }
        if (v.depth + 1 >= 0 && v.kind != Leaf::Label && v.kind != Leaf::App) knot[v.depth + 1] = row.y + row.h - (v.kind == Leaf::Head ? 8 : 5);
        if (v.kind == Leaf::Head || v.kind == Leaf::Group || v.kind == Leaf::Chat) slots.push_back({v.kind != Leaf::Chat, v.id, v.section, row});
        if (v.kind == Leaf::Head && v.id == project) headAt = cy;
        if (seen) switch (v.kind) {
            case Leaf::Label:
                if (!v.index) text("APPS", b.x + 6, y + 11, 10, ice, true);
                else text("CHATS", b.x + 6, y + 13, 10, ice, true);
                break;
            case Leaf::App: pinRow(row, nowProject()->pins[v.index], b); break;
            case Leaf::Head: projectHeader(row, projects[v.index], b); break;
            case Leaf::Group: groupHeader(row, v.index, b); break;
            case Leaf::Chat: chatRow(row, v.index, false, b); break;
            case Leaf::Hint: text("No chats here yet", left + 10, cy, 12, dim); break;
        }
        if (seen && carry.on && carry.id == v.id) rect(row, base, 13, 165); // The place it left
        y += v.h;
    }
    carryMarks(b);
    SDL_SetRenderClipRect(r, nullptr);
    if (limit) {
        const int thumb = std::max(28, b.h * b.h / total);
        rect({b.x + b.w - 3, b.y + (b.h - thumb) * chat.listScroll / limit, 3, thumb}, ice, 1, 100);
    }
}
int headAt = 0;
// The line from a page in the menu to what is open in the tree beside it.
void treeStem(int page, int to, Box area) {
    int from = 0;
    for (auto &row : navRows) if (row.page == page) from = row.box.y + row.box.h / 2;
    if (!from || !to) return;
    const int line = s.side() - 3;
    to = std::clamp(to, area.y + 8, area.y + area.h - 8);
    if (ascii()) {
        auto &g = sheet(11);
        for (float px = (s.compact ? 66 : s.side() - 2) * scale; px < line * scale - g.w * .5f; px += g.w) put(g, '-', px, from * scale - g.h * .5f, .5f);
        for (float y = std::min(from, to) * scale; y < std::max(from, to) * scale - g.h * .3f; y += g.h * .8f) put(g, '|', line * scale - g.w * .5f, y, .5f);
        put(g, '+', line * scale - g.w * .5f, from * scale - g.h * .5f, .6f);
        for (float px = line * scale + g.w * .5f; px < (area.x + 2) * scale; px += g.w) put(g, '-', px, to * scale - g.h * .5f, .5f);
        put(g, '+', line * scale - g.w * .5f, to * scale - g.h * .5f, .6f);
        return flush(g);
    }
    const int start = s.compact ? 66 : s.side() - 4;
    rect({start, from, std::max(1, line - start), 1}, ice, 0, 110);
    rect({line, std::min(from, to), 1, std::abs(to - from) + 1}, ice, 0, 110);
    rect({line, to, area.x - line + 2, 1}, ice, 0, 110);
}
void projectTree() {
    const int x = s.side() - 6, l = treeRoom + 14;
    rosterBox = {x, 17, l, s.h - 34};
    rosterHead(x, l, 26);
    rect({x + 20, 91, 7, 7}, chat.online ? ice : accent, 3);
    text(chat.online ? rosterCount() : chat.notice.empty() ? "Connecting…" : "Offline", x + 35, 94, 12, dim);
    const bool can = chat.online && chat.write;
    chatButton({x + 15, 114, l - 124, 37}, ChatNew, chat.creating ? "Creating…" : "+  New chat", can && !chat.creating && chat.pending.empty(), true);
    chatButton({x + l - 101, 114, 86, 37}, ProjectGroupNew, "+  Group", can);
    const Box area{x + 14, 162, l - 24, s.h - 34 - 156};
    projectRoster(area);
    treeStem(ProjectsPage, headAt, area);
}
// Making and changing them -----------------------------------------------------
// The key is a project, or the group that becomes one, or nothing for an empty project.
void openProjectForm(const string &key) {
    const auto *p = projectBy(key);
    Form f{.kind = "project", .key = key, .title = p ? "Project" : "New project", .note = p ? "" : key.empty() ? "Then add chats and groups to it." : "The chats of this group move from Conversations to the project.", .submit = p ? "Save" : "Create", .picture = p ? p->picture : "", .fields = {{"Title", p ? p->title : category(key), "Project name"}}};
    f.art = p ? p->art : int(projects.size()) % ProjectArts;
    openForm(std::move(f));
}
int projectForm(Box b, int y) { // Inside the form: a picture or one of the effects
    const Box pick{b.x + 26, y, b.w - 52, 66};
    const bool over = !form.busy && hit(pick, FormPicture);
    glow(pick, 18, over, pressed == FormPicture);
    const Box face{pick.x + 6, pick.y + 6, 76, 54};
    if (form.picture.empty() || !cover(face, form.picture)) thumbnail(form.art, face);
    text(form.picture.empty() ? "Choose a photo…" : "Change the photo…", pick.x + 98, pick.y + 24, 14, over ? fg : ice, true);
    text(form.picture.empty() ? "Or keep one of these ASCII effects" : "Or go back to an ASCII effect", pick.x + 98, pick.y + 44, 12, dim);
    y += 76;
    const int gap = 8, tw = (b.w - 52 - gap * (ProjectArts - 1)) / ProjectArts;
    for (int i = 0; i < ProjectArts; ++i) {
        const Box t{b.x + 26 + i * (tw + gap), y, tw, 44};
        const bool hot = !form.busy && hit(t, ProjectArt + i), now = form.picture.empty() && form.art == i;
        thumbnail(i, t);
        if (now || hot) frameLine(t, now ? fg : ice, now ? 255 : 130, now ? 2 : 1);
    }
    return y + 54;
}
bool groupExists(const string &name) const {
    return std::any_of(chat.sections.begin(), chat.sections.end(), [&](auto &v) { return v.id == "category:" + name; });
}
void carryOver(const string &old, const string &now) { // The order chosen by hand and the fold go along to a new id.
    for (auto it = manual.begin(); it != manual.end();) {
        const auto cut = it->first.find('\n');
        if (it->first.substr(cut + 1) != old) { ++it; continue; }
        auto node = manual.extract(it++);
        node.key() = node.key().substr(0, cut + 1) + now;
        manual.insert(std::move(node));
    }
    if (chat.collapsed.erase(old)) chat.collapsed.insert(now);
}
bool renameSub(const string &id, const string &name) {
    for (auto &p : projects)
        for (auto &g : p.groups)
            if (g.id == id) {
                if (std::any_of(p.groups.begin(), p.groups.end(), [&](auto &v) { return v.id != id && v.name == name; })) return form.error = "This project has a group with that name", false;
                g.name = name;
                savePrefs();
            }
    return true;
}
// The group takes the new name at once; the Gateway's own list follows.
bool renameGroup(const string &from, const string &name) {
    const string old = "category:" + from, now = "category:" + name;
    if (name == from) return true;
    if (groupExists(name)) return form.error = "A group with that name exists already", false;
    carryOver(old, now);
    if (owned(old)) {
        for (auto &p : projects) {
            if (p.home == old) p.home = now;
        }
        for (auto &v : chat.sections) if (v.id == old) v.id = now, v.title = name;
        for (auto &row : chat.rows) if (row.section == old) row.section = now, row.category = name;
    }
    savePrefs();
    chat.request({{"op", "group"}, {"action", "rename"}, {"name", from}, {"value", name}});
    return true;
}
bool saveProject() { // From the form. False keeps it open.
    const string title = Conversations::trimmed(form.fields[0].value);
    string picture = form.picture;
    auto *old = projectBy(form.key);
    const string before = old ? old->picture : "", root = s.folder + "projects/";
    if (!picture.empty() && picture != before) { // A copy of its own, outside the folder that Git sees
        auto whole = s.folder.empty() ? nullptr : decode(picture);
        if (!whole) return form.error = "That file is not a picture", false;
        SDL_DestroySurface(whole);
        const string copy = root + to_string(Conversations::now()) + picture.substr(std::min(picture.size(), picture.rfind('.')));
        if (!SDL_CreateDirectory(root.c_str()) || !SDL_CopyFile(picture.c_str(), copy.c_str())) return form.error = "The picture could not be copied", false;
        picture = copy;
    }
    if (old) {
        old->title = title, old->art = form.art, old->picture = picture;
        if (!before.empty() && before != picture && before.starts_with(root)) SDL_RemovePath(before.c_str());
        return savePrefs(), true;
    }
    string home = form.key;
    if (home.empty()) { // An empty one needs a home for its chats in OpenClaw.
        string name = title;
        for (int i = 2; groupExists(name) || owned("category:" + name); ++i) name = title + " " + to_string(i);
        home = "category:" + name;
        chat.request({{"op", "group"}, {"action", "create"}, {"value", name}});
    }
    const string id = "project:" + to_string(Conversations::now()) + "-" + to_string(projects.size());
    projects.push_back({id, title, picture, home, form.art});
    chat.collapsed.erase(home);
    savePrefs();
    if (form.key.empty()) enterProject(id);
    else say(title + " is in Projects now", "open-project", {id});
    return true;
}
void dropProject(const string &id) { // Its chats are in Conversations again, in the one group they have in OpenClaw.
    const auto *p = projectBy(id);
    if (!p) return;
    const string title = p->title, picture = p->picture;
    if (picture.starts_with(s.folder + "projects/")) SDL_RemovePath(picture.c_str());
    std::erase_if(placed, [&](auto &v) { return p->holds(v.second); });
    std::erase_if(projects, [&](auto &v) { return v.id == id; });
    if (project == id) project.clear();
    savePrefs();
    say(title + " was removed. Its chats are in Conversations");
}
// Moves a group into a project, to another one, or out to Conversations, where it has to be a group of OpenClaw.
void moveGroup(const string &section, const string &to, const string &before = {}) {
    Sub group;
    Project *from = nullptr;
    for (auto &p : projects)
        for (auto &g : p.groups) if (g.id == section) group = g, from = &p;
    auto *into = projectBy(to);
    if (from) std::erase_if(from->groups, [&](auto &g) { return g.id == section; });
    else {
        if (!into || !section.starts_with("category:")) return;
        group = {newSub(), category(section), section}; // Its chats join the home as soon as OpenClaw is there.
        carryOver(section, group.id);
        absorbAsked = 0;
    }
    if (into) {
        into->groups.insert(std::find_if(into->groups.begin(), into->groups.end(), [&](auto &g) { return g.id == before; }), group);
        if (from && from != into && group.from.empty()) sendGroup(group.id, into->home);
    } else {
        string name = group.name;
        for (int i = 2; group.from != "category:" + name && groupExists(name); ++i) name = group.name + " " + to_string(i);
        chat.request({{"op", "group"}, {"action", "create"}, {"value", name}});
        sendGroup(group.id, "category:" + name);
        carryOver(group.id, "category:" + name);
        if (!groupExists(name)) chat.sections.push_back({"category:" + name, name});
        std::erase_if(placed, [&](auto &v) { return v.second == group.id; });
    }
    lastPlace.clear(); // The open chat may have left this page with it.
    savePrefs();
}
void sendGroup(const string &sub, const string &section) { // All its chats, to another group of OpenClaw
    const auto keys = keysOf(sub);
    for (auto &row : chat.rows) if (std::ranges::contains(keys, row.key)) placed[row.key] = sub, row.category = category(section);
    if (!keys.empty()) chat.request({{"op", "place"}, {"keys", keys}, {"category", category(section)}});
}
void dropSub(const string &id) { // Its chats stay in the project, loose.
    for (auto &key : keysOf(id)) placed[key] = "";
    for (auto &p : projects) std::erase_if(p.groups, [&](auto &g) { return g.id == id; });
    savePrefs();
}
void newProjectGroup() { openForm({.kind = "project-group", .key = project, .title = "New group in " + nowProject()->title, .submit = "Create", .fields = {{"Name", "", "Group name"}}}); }
bool saveProjectGroup() {
    auto *p = projectBy(form.key);
    if (!p) return true;
    const string name = Conversations::trimmed(form.fields[0].value), id = newSub();
    if (std::any_of(p->groups.begin(), p->groups.end(), [&](auto &g) { return g.name == name; })) return form.error = "This project has a group with that name", false;
    p->groups.push_back({id, name}); // Only here: OpenClaw keeps all these chats in one group.
    chat.collapsed.erase(p->id);
    settle();
    if (!form.extra.empty()) place(form.extra, id);
    savePrefs();
    return true;
}
// Dragging inside the tree: projects change places, groups change places or projects.
void aimTree(Box b) {
    if (projectBy(carry.id)) {
        carry.before.clear();
        carry.line = b.y + b.h - 2;
        for (auto &v : slots) if (v.head && projectBy(v.id)) carry.line = v.box.y + v.box.h + 1;
        for (auto &v : slots)
            if (v.head && projectBy(v.id) && my < v.box.y + v.box.h / 2) {
                carry.before = v.id, carry.line = v.box.y - 2;
                break;
            }
        carry.valid = true;
        return;
    }
    const Slot *at = nullptr;
    for (auto &v : slots) if (my >= v.box.y - 2) at = &v;
    if (!at) return;
    if (const auto *p = projectBy(at->id)) { // On a project: it goes in, first
        carry.to = p->home, carry.into = true;
        carry.before = p->groups.empty() ? "" : p->groups.front().id;
        carry.line = at->box.y + at->box.h + 1;
    } else {
        const auto *p2 = projectOf(at->id);
        if (!p2) return;
        carry.to = p2->home;
        const auto it = std::find_if(p2->groups.begin(), p2->groups.end(), [&](auto &g) { return g.id == at->id; });
        const bool below = my >= at->box.y + at->box.h / 2;
        carry.before = !below ? at->id : it == p2->groups.end() || it + 1 == p2->groups.end() ? "" : (it + 1)->id;
        carry.line = below ? at->box.y + at->box.h + 1 : at->box.y - 2;
    }
    carry.valid = true;
}
void dropTree() {
    if (carry.before == carry.id) return;
    if (projectBy(carry.id)) {
        const auto from = std::find_if(projects.begin(), projects.end(), [&](auto &p) { return p.id == carry.id; });
        auto moved = std::move(*from);
        projects.erase(from);
        projects.insert(std::find_if(projects.begin(), projects.end(), [&](auto &p) { return p.id == carry.before; }), std::move(moved));
        return savePrefs();
    }
    if (const auto *p = projectOf(carry.to)) moveGroup(carry.id, string(p->id), carry.before);
}
bool projectAction(int a) {
    if (a == Page + ProjectsPage) return project.clear(), false; // The menu always opens the overview.
    if (a >= CourseRow) return false;
    if (a == ProjectNew) openProjectForm("");
    else if (a == ProjectGroupNew) { if (inProject()) newProjectGroup(); }
    else if (a >= PinFile) attach(pressedKey);
    else if (a >= PinRow) openPin(pressedKey);
    else if (a >= ProjectRow) {
        if (pressedKey != project || !inProject()) enterProject(pressedKey);
        else if (!chat.collapsed.erase(pressedKey)) chat.collapsed.insert(pressedKey);
    } else if (a >= ProjectArt && a < ProjectArt + ProjectArts) form.art = a - ProjectArt, form.picture.clear();
    else return false;
    return true;
}
bool projectInput(SDL_Event &e) { // Right click on a project, anywhere, or on something attached to it
    if (!s.live || s.modal || s.page != ProjectsPage) return false;
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_RIGHT) {
        const int a = actionAt(e.button.x, e.button.y);
        if (a >= ProjectRow && a < PinFile && !overlayOpen()) {
            const string id = target(a);
            closeOverlays();
            menuSection = a >= PinRow ? "pin:" + id : id;
            menuX = e.button.x, menuY = e.button.y;
            return true;
        }
        return !inProject();
    }
    if (inProject()) return false;
    if (e.type == SDL_EVENT_MOUSE_WHEEL && !overlayOpen()) return projectScroll = std::clamp(projectScroll - int(std::lround(e.wheel.y * (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1) * 60)), 0, projectMost), true;
    return false;
}
