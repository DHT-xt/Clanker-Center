// Projects: a group of conversations with a face of its own. Its chats hang from the workspace as a tree. Included in Native.
// OpenClaw only knows the group. That it is a project, and how it looks, is kept with this app's preferences.
static constexpr int ProjectsPage = 4, ProjectArts = 6;
struct Project {
    string id, picture; // The section of its group; empty picture: the ASCII effect
    int art = 0;
};
std::vector<Project> projects;
string project, lastPlace;           // The project that is open; where the chats shown last belong
std::map<string, string> lastChat;   // The chat each place was left on
float projectShown = 0;              // How far the sidebar has extended
Uint64 renamedAt = 0;                // Lists on their way may still carry the old name
int treeRoom = 0;                    // Width of the tree this frame
std::vector<string> hitProjects;
int projectScroll = 0, projectMost = 0;
Box projectBox{};
bool isProject(const string &section) const { return std::any_of(projects.begin(), projects.end(), [&](auto &p) { return p.id == section; }); }
Project *projectOf(const string &section) {
    const auto it = std::find_if(projects.begin(), projects.end(), [&](auto &p) { return p.id == section; });
    return it == projects.end() ? nullptr : &*it;
}
bool inProject() const { return s.live && s.page == ProjectsPage && !project.empty(); }
bool chatsPage() const { return s.page == 1 || inProject(); } // A page made of a list of chats and the open one
bool foldedSection(const string &id) const { return (inProject() && id != project) || chat.collapsed.contains(id); }
// Whether a chat belongs to the page that is open.
bool belongs(const Conversations::Session &row) const { return inProject() ? row.section == project : !isProject(row.section); }
string placeNow() const { return inProject() ? project : s.live && s.page == 1 ? "chats" : ""; }
std::vector<const Conversations::Section *> projectList() const { // In the order of the groups
    std::vector<const Conversations::Section *> v;
    for (auto &section : chat.sections) if (isProject(section.id)) v.push_back(&section);
    return v;
}
int unreadHere(bool inside) const {
    return std::count_if(chat.rows.begin(), chat.rows.end(), [&](auto &row) { return chat.unread(row) && row.state == "active" && isProject(row.section) == inside; });
}
int asksHere(bool inside) const {
    auto in = [&](auto &v) { const auto *row = chat.find(v.session); return (row && isProject(row->section)) == inside; };
    return std::count_if(chat.approvals.begin(), chat.approvals.end(), in) + std::count_if(chat.questions.begin(), chat.questions.end(), in);
}
// Each page keeps its own open chat: a project never shows one from outside, nor the other way round.
void followPlace() {
    if (!project.empty() && (!isProject(project) || (!chat.sections.empty() && SDL_GetTicks() - renamedAt > 4000 && std::none_of(chat.sections.begin(), chat.sections.end(), [&](auto &v) { return v.id == project; })))) project.clear();
    const string place = placeNow();
    if (place.empty()) return;
    const auto *row = chat.find(chat.key);
    if (place == lastPlace) {
        if (row && belongs(*row)) lastChat[place] = chat.key;
        return;
    }
    if (row && belongs(*row)) return void(lastPlace = place);
    if (chat.key.empty() && !inProject() && lastChat[place].empty()) return void(lastPlace = place); // Nothing was chosen yet; that stays so.
    if (chat.rows.empty() || !chat.pending.empty() || chat.creating) return; // Not yet
    const Conversations::Session *next = nullptr;
    if (const auto *last = chat.find(lastChat[place]); last && belongs(*last) && last->state == "active") next = last;
    if (!next)
        for (auto &v : chat.rows)
            if (v.state == "active" && belongs(v) && (inProject() || listed(v)) && (!next || v.updated > next->updated)) next = &v;
    lastPlace = place;
    if (next) chat.open(string(next->key));
    else if (row || inProject()) chat.leave();
}
void enterProject(const string &id) {
    if (!isProject(id)) return;
    project = id;
    chat.listScroll = 0;
    chat.view = "active";
    s.act(Page + ProjectsPage);
}
void goTo(const string &key) { // Opens a chat on the page it belongs to
    const auto *row = chat.find(key);
    if (!row || !chat.online) return;
    if (isProject(row->section)) project = row->section, s.act(Page + ProjectsPage);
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
// The overview ----------------------------------------------------------------
void projectRow(const Conversations::Section &section, Box b, Box clip) {
    hitProjects.push_back(section.id);
    const int action = ProjectRow + int(hitProjects.size()) - 1, y = b.y + b.h / 2, right = b.x + b.w - 12;
    const bool over = hit(overlap(b, clip), action);
    glow(b, 15, over, pressed == action);
    projectFace(*projectOf(section.id), {b.x + 12, y - 23, 64, 46});
    int many = 0, fresh = 0;
    bool busy = false;
    const Conversations::Session *last = nullptr;
    for (auto &row : chat.rows) {
        if (row.section != section.id || row.state != "active") continue;
        ++many, fresh += chat.unread(row), busy |= row.active;
        if (!last || row.updated > last->updated) last = &row;
    }
    text(fit(section.title, b.w - 230, 15, true), b.x + 92, y - 10, 15, fg, true);
    text(fit(to_string(many) + (many == 1 ? " chat" : " chats") + (last ? "  /  " + last->title : ""), b.w - 230, 12), b.x + 92, y + 11, 12, dim);
    if (busy) spinner(right - 40, y);
    else if (last) text(age(last->updated), right - 27, y, 12, dim, false, 1);
    if (fresh) unreadBall(right - 78, y, 9, fresh);
    icon("next", right - 14, y - 8, 16, dim);
}
void noProjects(Box b, bool full) {
    text(chat.online || !chat.rows.empty() ? "No projects yet" : "Connecting to OpenClaw…", b.x + 24, b.y + (full ? 84 : 80), 15, fg, true);
    text(fit("In Conversations, right-click a group and choose Create a new project.", b.w - 48, 13), b.x + 24, b.y + (full ? 108 : 104), 13, dim);
}
void projectsPage(int x, int w) {
    const auto list = projectList();
    const int tall = std::min(s.h - 116, list.empty() ? 150 : 70 + 74 * int(list.size()));
    const Box b{x, 90, w, tall};
    surface(b, 25, Glass::Smoke);
    heading("Projects", x + 24, 122, 17);
    if (!list.empty()) text(to_string(list.size()) + (list.size() == 1 ? " project" : " projects"), x + w - 24, 122, 12, dim, false, 1);
    projectBox = {x + 8, 142, w - 16, tall - 62};
    projectMost = std::max(0, 74 * int(list.size()) - projectBox.h);
    projectScroll = std::clamp(projectScroll, 0, projectMost);
    if (list.empty()) return noProjects(b, true);
    const SDL_Rect clip{projectBox.x, projectBox.y, projectBox.w, projectBox.h};
    for (int i = 0; i < int(list.size()); ++i) {
        const int y = projectBox.y + i * 74 - projectScroll;
        if (y + 74 <= projectBox.y || y >= projectBox.y + projectBox.h) continue;
        SDL_SetRenderClipRect(r, &clip);
        if (i) divider(x + 24, y, w - 48);
        projectRow(*list[i], {x + 12, y + 1, w - 24, 72}, projectBox);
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
    auto list = projectList();
    if (list.empty()) return noProjects(b, false);
    auto when = [&](auto *p) {
        long long at = 0;
        for (auto &row : chat.rows) if (row.section == p->id && row.state == "active") at = std::max(at, row.updated);
        return at;
    };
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
    if (!inProject()) return 0;
    const int full = s.w - s.side() - 56, tree = std::clamp(full * 27 / 100, 244, 310), pw = full - tree, side = panelWidth(pw);
    return side && pw - side - 14 < 420 ? 0 : tree;
}
int edge() const { return s.side() + treeRoom; } // Where the sidebar ends
void projectHeader(Box b, int i, Box clip) {
    const auto &section = chat.sections[i];
    const bool here = section.id == project, closed = foldedSection(section.id), over = hit(overlap(b, clip), ChatSection + i);
    const int cy = b.y + b.h / 2, cx = b.x + 12;
    int count = 0, fresh = 0;
    bool busy = false;
    for (auto &row : chat.rows)
        if (row.section == section.id && listed(row)) ++count, busy |= row.active, fresh += chat.unread(row);
    const bool add = here && chat.online && chat.write;
    const Box plus{b.x + b.w - 28, cy - 13, 26, 26};
    glow(b, 13, over && !(add && plus.has(mx, my)), pressed == ChatSection + i);
    for (int k = 0; k < 5; ++k)
        closed ? rect({cx - 2 + k, cy - 4 + k, 1, 9 - 2 * k}, ice) : rect({cx - 4 + k, cy - 2 + k, 9 - 2 * k, 1}, ice);
    projectFace(*projectOf(section.id), {b.x + 24, cy - 14, 38, 28});
    text(fit(section.title, b.w - 138, 14, true), b.x + 71, cy, 14, here ? fg : dim, true);
    if (busy && closed) spinner(b.x + b.w - 62, cy);
    else if (fresh && closed) unreadBall(b.x + b.w - 62, cy, 9, fresh);
    text(to_string(count), b.x + b.w - 36, cy, 12, dim, false, 1);
    if (add) addButton(plus, ChatSectionNew + i, true, clip, true);
}
// Children under the chat they came from. Depth counts from the project itself.
struct Twig { int row, depth; bool last; };
std::vector<Twig> twigsOf(const string &section) const {
    const auto rows = rowsOf(section);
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
        for (size_t k = 0; k < level.size(); ++k) {
            out.push_back({level[k], depth, k + 1 == level.size()});
            if (depth < 4) self(self, chat.rows[level[k]].key, depth + 1);
        }
    };
    grow(grow, "", 0);
    for (int i : rows) if (!done.contains(i)) out.push_back({i, 0, true}); // Never lose one
    return out;
}
void projectTree() {
    const int x = s.side() - 6, l = treeRoom + 14;
    rosterBox = {x, 17, l, s.h - 34};
    // The branch leaves the Projects row and turns into the open project.
    int from = 0;
    for (auto &row : navRows) if (row.page == ProjectsPage) from = row.box.y + row.box.h / 2;
    rosterHead(x, l, 26);
    rect({x + 20, 91, 7, 7}, chat.online ? ice : accent, 3);
    text(chat.online ? rosterCount() : chat.notice.empty() ? "Connecting…" : "Offline", x + 35, 94, 12, dim);
    chatButton({x + 15, 114, l - 30, 37}, ChatNew, chat.creating ? "Creating…" : "+  New chat", chat.online && chat.write && !chat.creating && chat.pending.empty(), true);
    const Box area{x + 14, 162, l - 24, s.h - 34 - 156};
    const int line = x + 3;
    int to = 0;
    roster(area);
    for (auto &slot : slots) if (slot.head && slot.id == project) to = slot.box.y + slot.box.h / 2;
    if (!from) return;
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
// Making and changing them -----------------------------------------------------
void openProjectForm(const string &section) {
    const auto *p = projectOf(section);
    Form f{.kind = "project", .key = section, .title = p ? "Project" : "New project", .note = p ? "The name is also the name of its group in OpenClaw." : "The group moves from Conversations to Projects, with its chats.", .submit = p ? "Save" : "Create", .picture = p ? p->picture : "", .fields = {{"Title", category(section), "Project name"}}};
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
// The group takes the new name at once; the Gateway's own list follows.
bool renameGroup(const string &from, const string &name) {
    const string old = "category:" + from, now = "category:" + name;
    if (name == from) return true;
    if (std::any_of(chat.sections.begin(), chat.sections.end(), [&](auto &v) { return v.id == now; })) return form.error = "A group with that name exists already", false;
    for (auto it = manual.begin(); it != manual.end();) { // The order chosen by hand goes along.
        const auto cut = it->first.find('\n');
        if (it->first.substr(cut + 1) != old) { ++it; continue; }
        auto node = manual.extract(it++);
        node.key() = node.key().substr(0, cut + 1) + now;
        manual.insert(std::move(node));
    }
    if (chat.collapsed.erase(old)) chat.collapsed.insert(now);
    if (auto *p = projectOf(old)) {
        p->id = now;
        renamedAt = SDL_GetTicks();
        for (auto &v : chat.sections) if (v.id == old) v.id = now, v.title = name;
        for (auto &row : chat.rows) if (row.section == old) row.section = now;
        if (project == old) project = now;
        if (lastPlace == old) lastPlace = now;
        if (auto node = lastChat.extract(old)) node.key() = now, lastChat.insert(std::move(node));
    }
    savePrefs();
    chat.request({{"op", "group"}, {"action", "rename"}, {"name", from}, {"value", name}});
    return true;
}
bool saveProject() { // From the form. False keeps it open.
    string id = form.key;
    const string name = Conversations::trimmed(form.fields[0].value);
    string picture = form.picture;
    const auto *old = projectOf(id);
    const bool fresh = !old;
    const string before = old ? old->picture : "";
    if (!picture.empty() && picture != before) { // A copy of its own, outside the project folder that Git sees
        auto whole = s.folder.empty() ? nullptr : decode(picture);
        if (!whole) return form.error = "That file is not a picture", false;
        SDL_DestroySurface(whole);
        const string folder = s.folder + "projects/", copy = folder + to_string(Conversations::now()) + picture.substr(std::min(picture.size(), picture.rfind('.')));
        if (!SDL_CreateDirectory(folder.c_str()) || !SDL_CopyFile(picture.c_str(), copy.c_str())) return form.error = "The picture could not be copied", false;
        picture = copy;
    }
    if (fresh) projects.push_back({id, picture, form.art});
    if (!renameGroup(category(id), name)) {
        if (fresh) projects.pop_back();
        if (picture != before && !picture.empty()) SDL_RemovePath(picture.c_str());
        return false;
    }
    id = "category:" + name;
    if (auto *p = projectOf(id)) p->picture = picture, p->art = form.art;
    if (!before.empty() && before != picture && before.starts_with(s.folder + "projects/")) SDL_RemovePath(before.c_str());
    chat.collapsed.erase(id);
    savePrefs();
    if (fresh) say(name + " is in Projects now", "open-project", {id});
    return true;
}
void dropProject(const string &id, bool quiet = false) { // The group and its chats stay as they are
    const auto *p = projectOf(id);
    if (!p) return;
    if (p->picture.starts_with(s.folder + "projects/")) SDL_RemovePath(p->picture.c_str());
    std::erase_if(projects, [&](auto &v) { return v.id == id; });
    if (project == id) project.clear();
    savePrefs();
    if (!quiet) say(category(id) + " is back in Conversations");
}
bool projectAction(int a) {
    if (a == Page + ProjectsPage) return project.clear(), false; // The menu always opens the overview.
    if (a >= ProjectRow) enterProject(pressedKey);
    else if (a >= ProjectArt && a < ProjectArt + ProjectArts) form.art = a - ProjectArt, form.picture.clear();
    else return false;
    return true;
}
bool projectInput(SDL_Event &e) { // The overview; inside a project the chat's own handlers do this
    if (!s.live || s.modal || s.page != ProjectsPage || inProject()) return false;
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_RIGHT) {
        const int a = actionAt(e.button.x, e.button.y);
        if (a >= ProjectRow && chat.write) {
            const string id = target(a);
            closeOverlays();
            menuSection = id;
            menuX = e.button.x, menuY = e.button.y;
        }
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL && !overlayOpen()) return projectScroll = std::clamp(projectScroll - int(std::lround(e.wheel.y * (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1) * 60)), 0, projectMost), true;
    return false;
}
