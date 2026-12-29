// Dragging in the conversation list: groups change places, chats change places or groups. Included in Native.
// OpenClaw keeps the order of groups. It has none for the chats inside one, so that order is kept by this app.
struct Slot { // One header or chat of the list, as laid out this frame
    bool head;
    string id, section;
    Box box;
};
std::vector<Slot> slots;
struct Carry {
    bool held = false, on = false, group = false, valid = false, into = false; // Into: on a header, not between chats
    string id{}, section{}, to{}, before{};
    int x = 0, y = 0, line = 0, scroll = 0;
} carry;
std::map<string, std::vector<string>> manual; // "agent\nsection" -> chats in the order chosen by hand
string manualKey(const string &section) const { return chat.agent + '\n' + section; }
std::vector<int> rowsOf(const string &section) const {
    std::vector<int> out;
    for (int i = 0; i < int(chat.rows.size()); ++i)
        if (chat.rows[i].section == section && listed(chat.rows[i])) out.push_back(i);
    const auto it = manual.find(manualKey(section));
    if (it == manual.end() || chat.view != "active") return out;
    std::map<string, int> place;
    for (auto &key : it->second) place.emplace(key, int(place.size()));
    // Chats that came after the order was chosen stand on top, newest first.
    auto rank = [&](int i) { const auto p = place.find(chat.rows[i].key); return p == place.end() ? -1 : p->second; };
    std::stable_sort(out.begin(), out.end(), [&](int a, int b) { return rank(a) < rank(b); });
    return out;
}
bool sectionShown(const string &id) const { // Empty groups only take room where they can be filled.
    if (owned(id) || onlyOpenClaw(id)) return false; // It lives in a project, or only matters in OpenClaw.
    if (!rowsOf(id).empty()) return true;
    if (chat.view != "active") return false;
    if (carry.on && !carry.group) return id.starts_with("category:") || id == "ungrouped";
    return id.starts_with("category:") && (chat.agents.size() < 2 || chat.agent == chat.agents.front().id);
}
void aim(Box b) { // Where letting go would put it
    carry.valid = carry.into = false;
    if (mx < b.x - 40 || mx > b.x + b.w + 60 || slots.empty()) return;
    if (carry.group && inProject()) return aimTree(b);
    if (carry.group) {
        carry.before.clear();
        carry.line = slots.back().box.y + slots.back().box.h + 2;
        for (auto &v : slots)
            if (v.id != "pinned" && my < v.box.y + v.box.h / 2) {
                carry.before = v.id, carry.line = v.box.y - 3;
                break;
            }
        carry.valid = true;
        return;
    }
    const auto *row = chat.find(carry.id);
    if (!row) return;
    size_t i = 0;
    while (i < slots.size() && my >= slots[i].box.y + slots[i].box.h + 2) ++i;
    const bool below = i == slots.size();
    const auto &at = slots[below ? i - 1 : i];
    carry.to = at.section;
    auto after = [&](size_t k) { return k + 1 < slots.size() && !slots[k + 1].head ? slots[k + 1].id : string{}; };
    if (at.head) {
        carry.into = true;
        carry.before = after(below ? i - 1 : i);
        carry.line = at.box.y + at.box.h + 1;
    } else if (below || my >= at.box.y + at.box.h / 2) carry.before = after(below ? i - 1 : i), carry.line = at.box.y + at.box.h + 1;
    else carry.before = at.id, carry.line = at.box.y - 2;
    const string &from = row->section;
    carry.valid = carry.to == from || carry.to.starts_with("category:") || isSub(carry.to) || (carry.to == "pinned" && !row->child) || (carry.to == "ungrouped" && from != "work" && from != "groups");
}
void dropCarry() {
    if (!carry.valid) return;
    if (carry.group && inProject()) return dropTree();
    if (carry.group) {
        auto &list = chat.sections;
        const auto from = std::find_if(list.begin(), list.end(), [&](auto &v) { return v.id == carry.id; });
        if (from == list.end() || carry.before == carry.id) return;
        // Which one follows it now? Dropping it there changes nothing.
        auto next = std::find_if(from + 1, list.end(), [&](auto &v) { return sectionShown(v.id); });
        if (carry.before == (next == list.end() ? string{} : next->id)) return;
        const auto moved = *from;
        list.erase(from);
        list.insert(std::find_if(list.begin(), list.end(), [&](auto &v) { return !carry.before.empty() && v.id == carry.before; }), moved);
        return chat.request({{"op", "group"}, {"action", "order"}, {"name", carry.id}, {"before", carry.before}});
    }
    auto row = std::find_if(chat.rows.begin(), chat.rows.end(), [&](auto &v) { return v.key == carry.id; });
    if (row == chat.rows.end()) return;
    std::vector<string> now, keys;
    for (int i : rowsOf(carry.to)) now.push_back(chat.rows[i].key);
    for (auto &key : now) if (key != carry.id) keys.push_back(key);
    keys.insert(std::find(keys.begin(), keys.end(), carry.before == carry.id ? string{} : carry.before), carry.id);
    if (carry.before == carry.id) keys = now; // Let go where it was
    const bool moves = row->section != carry.to, sorted = manual.contains(manualKey(carry.to));
    if (!moves && keys == now) return;
    if (moves && !(chat.online && chat.write)) return say("OpenClaw is offline. The chat stays where it was.");
    if (moves)
        if (auto old = manual.find(manualKey(row->section)); old != manual.end()) std::erase(old->second, carry.id);
    // Dropped on a header, a chat just joins the group, which goes on sorting by itself.
    if (!moves || !carry.into || sorted) manual[manualKey(carry.to)] = keys;
    savePrefs();
    if (!moves) return;
    const string key = carry.id, to = carry.to;
    if (to == "pinned") row->section = to, sessionDo(key, "pin", true);
    else place(key, to); // At once; the Gateway's own list follows.
}
bool arrangeInput(SDL_Event &e) {
    if (!chatOn() || !chatsPage() || overlayOpen() || chat.view != "active") {
        carry = {};
        return false;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
        carry = {};
        const int x = e.button.x, y = e.button.y, a = actionAt(x, y);
        if (!rosterBox.has(x, y)) return false;
        const bool row = a >= ChatRow && a < ChatLink, head = (a >= ChatSection && a < ChatRow) || (a >= ProjectRow && a < PinRow);
        if (!row && !head) return false;
        carry.id = target(a);
        carry.group = head;
        carry.held = !carry.id.empty() && (row || (carry.id != "pinned" && chat.online && chat.write));
        carry.x = x, carry.y = y;
        return false; // A click still opens the chat or folds the group.
    }
    if (!carry.held) return false;
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
        mx = e.motion.x, my = e.motion.y;
        if (!carry.on && std::hypot(mx - carry.x, my - carry.y) > 7) {
            carry.on = true;
            carry.scroll = chat.listScroll;
            pressed = 0;
        }
        return carry.on;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
        const bool on = carry.on;
        if (on) {
            mx = e.button.x, my = e.button.y;
            aim(rosterBox);
            if (carry.group) chat.listScroll = carry.scroll;
            dropCarry();
        }
        carry = {};
        return on;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE && carry.on) {
        if (carry.group) chat.listScroll = carry.scroll;
        carry = {};
        return true;
    }
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) carry = {};
    return false;
}
void carryMarks(Box b) { // Inside the list: where it would land
    if (!carry.on) return;
    if (my < b.y + 26 || my > b.y + b.h - 26) { // Near an edge the list goes on.
        chat.listScroll = std::max(0, chat.listScroll + (my < b.y + 26 ? -9 : 9));
        easing = true;
    }
    aim(b);
    if (!carry.valid) return;
    if (carry.into)
        for (auto &v : slots)
            if (v.head && v.section == carry.to) frameLine(v.box, ice, 190);
    if (!carry.into || carry.group) {
        const int left = b.x + (carry.group ? 2 : 8);
        rect({left, carry.line - 1, b.w - 18, 3}, ascii() ? fg : ice, 1);
        rect({left - 2, carry.line - 3, 7, 7}, ascii() ? fg : ice, 3);
    }
}
void carryGhost() {
    if (!carry.on) return;
    string label;
    if (carry.group) {
        for (auto &v : chat.sections) if (v.id == carry.id) label = v.title;
        if (const auto *p = projectBy(carry.id)) label = p->title;
    } else if (auto *row = chat.find(carry.id)) label = row->title;
    label = fit(label, 210, 14, true);
    const Box b{mx + 12, my - 18, measure(label, 14, true) + 52, 36};
    rect(b, base, 15);
    surface(b, 15, Glass::Selected, true);
    icon(carry.group ? projectBy(carry.id) ? "project" : "folder" : "chat", b.x + 12, b.y + 10, 16, carry.valid ? ice : dim);
    text(label, b.x + 37, b.y + 18, 14, carry.valid ? fg : dim, true);
    hand = true;
}
