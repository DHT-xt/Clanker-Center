// Menus, confirmations and the large 3D view. Included in Native. Everything behind them is inert.
string menuSection;
struct Confirm {
    bool open = false, chat = false;
    string id, title;
    int count = 0;
    Uint64 shown = 0;
    string act{}; // Empty: delete
} confirm;
bool overlayOpen() const { return themeMenu || chatModelMenu || !menuKey.empty() || !menuSection.empty() || confirm.open || !modelFull.empty() || peek.open || agentMenu || form.open; }
void closeOverlays() {
    themeMenu = false;
    chatModelMenu = false;
    menuKey.clear();
    menuSection.clear();
    menuPath.clear();
    menuWait.clear();
    agentMenu = false;
    form = {};
    modelFull.clear();
    confirm = {};
    if (peek.open) closePicture();
}
void askDelete(bool one) { // The chat or group whose menu is open
    Confirm c{true, one, one ? menuKey : menuSection, "", 0, SDL_GetTicks()};
    if (one) {
        auto row = chat.find(c.id);
        if (!row)
            return closeOverlays();
        c.title = row->title;
    } else {
        c.title = category(c.id);
        c.count = std::count_if(chat.rows.begin(), chat.rows.end(), [&](auto &v) { return v.section == c.id; });
    }
    closeOverlays();
    confirm = c;
}
void shield() {
    hit({0, 0, s.w, s.h}, ChatDismiss);
    hand = false;
}
Box panel(int x, int y, int w, int h) {
    Box b{std::clamp(x, 10, std::max(10, s.w - w - 10)), std::clamp(y, 10, std::max(10, s.h - h - 10)), w, h};
    rect(b, 0x0b0c1c, 14, ascii() ? 255 : 245);
    surface(b, 16, Glass::Smoke);
    hit(b, ChatMenu + 999); // Swallow clicks on the frame.
    hand = false;
    return b;
}
void menuItem(Box b, int action, const string &label, const char *art, bool danger = false, bool enabled = true) {
    bool over = enabled && hit(b, action);
    glow(b, 12, over, pressed == action);
    Color c = !enabled ? dim : danger ? 0xff9aa8 : fg;
    icon(art, b.x + 11, b.y + 8, 16, c);
    text(label, b.x + 38, b.y + 16, 14, c);
}
void ask(const string &act, const string &id, const string &title) {
    closeOverlays();
    confirm = {true, act == "archive-chat", id, title, 0, SDL_GetTicks(), act};
    confirm.count = std::count_if(chat.rows.begin(), chat.rows.end(), [&](auto &row) { return row.section == id && listed(row) && !row.active && !row.key.ends_with(":main"); });
}
void confirmation() {
    shield();
    rect({0, 0, s.w, s.h}, 0x010614, 0, 150);
    Box b = panel((s.w - 480) / 2, (s.h - 210) / 2, 480, 210);
    const bool store = !confirm.act.empty();
    heading(store ? confirm.chat ? "Archive this session?" : "Archive all?" : confirm.chat ? "Delete chat?" : "Delete group?", b.x + 26, b.y + 36, 20);
    text(fit(confirm.title, b.w - 52, 15, true), b.x + 26, b.y + 76, 15, fg, true);
    string line = confirm.chat ? "It is removed from OpenClaw. You cannot undo this."
                  : confirm.count ? to_string(confirm.count) + (confirm.count == 1 ? " chat stays and moves" : " chats stay and move") + " to Other."
                                  : "The group is empty.";
    if (store) line = confirm.chat ? "It is still working. You can restore it from Archived." : to_string(confirm.count) + (confirm.count == 1 ? " session goes" : " sessions go") + " to Archived. Working ones stay.";
    text(line, b.x + 26, b.y + 104, 13, dim);
    chatButton({b.x + b.w - 246, b.y + 150, 104, 38}, ChatCancel, "Cancel");
    Box yes{b.x + b.w - 130, b.y + 150, 104, 38};
    bool hot = hit(yes, ChatConfirm);
    rect(yes, hot ? 0xe5566c : 0xc23f55, ascii() ? 14 : jupiter() ? 19 : 7);
    text(store ? "Archive" : "Delete", yes.x + 52, yes.y + 19, 13, fg, true, 2);
}
void largeModel() {
    auto m = findMedia(modelFull);
    if (!m)
        return closeOverlays();
    shield();
    rect({0, 0, s.w, s.h}, ascii() ? 0x000000 : 0x010614, 0, 215);
    Box b{32, 28, s.w - 64, s.h - 56};
    drawModel(*m, b, b);
}
void lookMenu() {
    shield();
    Box b = panel(s.w - 320, 68, 292, 46 + State::Looks * 56 + 46);
    text("Interface style", b.x + 18, b.y + 22, 12, dim, true);
    int y = b.y + 38;
    for (int i = 0; i < State::Looks; ++i, y += 56) {
        Box item{b.x + 8, y, b.w - 16, 52};
        const bool over = hit(item, Theme + i), here = s.theme == i;
        here ? surface(item, 14, Glass::Selected, over, pressed == Theme + i) : glow(item, 14, over, pressed == Theme + i);
        swatch(item.x + 14, item.y + 17, i);
        text(State::lookName[i], item.x + 46, item.y + 18, 14, fg, true);
        text(State::lookNote[i], item.x + 46, item.y + 37, 12, dim);
        if (here)
            icon("check", item.x + item.w - 30, item.y + 18, 16, ice);
    }
    divider(b.x + 14, y + 3, b.w - 28);
    menuItem({b.x + 8, y + 8, b.w - 16, 32}, Motion, s.paused ? "Resume animation" : "Pause animation", s.paused ? "play" : "stop");
}
void overlay() {
    if (themeMenu)
        lookMenu();
    else if (chatModelMenu)
        chatSettingsMenu();
    else if (confirm.open)
        confirmation();
    else if (peek.open)
        largePicture();
    else if (!modelFull.empty())
        largeModel();
    else if (form.open)
        formPanel();
    else if (agentMenu)
        agentTree();
    else if (!menuSection.empty() || !menuKey.empty())
        sessionMenu();
}
