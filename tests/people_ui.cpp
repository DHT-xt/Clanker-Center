// Agents, right-click menus and their forms, with an inert helper. Usage: check-people picture [picture-folder]
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
int main(int argc, char **argv) {
    assert(argc > 1 && SDL_Init(SDL_INIT_VIDEO));
    using Json = Conversations::Json;
    constexpr int W = 1876, H = 998;
    const float k = H / 900.f;
    auto w = SDL_CreateWindow("People check", W, H, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    auto canvas = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, W, H);
    State s;
    s.live = true, s.page = 1, s.w = std::lround(W / k), s.h = std::lround(H / k);
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    bool present = true;
    view->watching = [&] { return present; };
    const char *args[] = {"/usr/bin/sleep", "90", nullptr};
    chat.started = true;
    chat.child = SDL_CreateProcess(args, true);
    chat.cast = [&](const Json &e) { view->peopleEvent(e); };
    auto row = [](const char *key, const char *title, const char *agent, const char *section, Json more = Json::object()) {
        Json v{{"key", key}, {"title", title}, {"model", "Opus 5.6"}, {"agent", agent}, {"active", false}, {"disabled", false}, {"updated", Conversations::now() - 60000 * (key[strlen(key) - 1] - '0')}, {"section", section}, {"started", 0}, {"unread", false}, {"mark", "1:0"}, {"id", string("s-") + key}, {"owner", "human:me"}};
        v.update(more);
        return v;
    };
    Json rows{row("agent:main:dashboard:0", "Clanker Center", "main", "category:Work"), row("agent:main:dashboard:1", "Glass and light", "main", "category:Work", {{"color", "cyan"}, {"icon", "🧪"}}), row("agent:main:dashboard:2", "Library", "main", "ungrouped", {{"active", true}}),
              row("agent:main:dashboard:3", "Later", "main", "ungrouped", {{"state", "snoozed"}, {"wake", Conversations::now() + 7200000}}), row("agent:nova:dashboard:4", "Song ideas", "nova", "ungrouped", {{"unread", true}}), row("agent:nova:dashboard:5", "Lyrics", "nova", "ungrouped")};
    auto list = [&] { chat.receive({{"type", "list"}, {"writable", true}, {"talker", false}, {"rows", rows}, {"sections", {{{"id", "ungrouped"}, {"title", "Other"}}, {{"id", "category:Work"}, {"title", "Work"}}, {{"id", "category:Empty"}, {"title", "Empty"}}}}}); };
    list();
    chat.receive({{"type", "people"}, {"agents", {{{"id", "main"}, {"name", "Clanker"}, {"emoji", ""}, {"face", argv[1]}}, {{"id", "nova"}, {"name", "Nova"}, {"emoji", "🎤"}, {"face", ""}}}}, {"me", {{"id", "me"}, {"name", "You"}, {"face", ""}}}, {"main", "main"}, {"origin", "http://127.0.0.1:18789"}});
    auto draw = [&](const string &name = {}) {
        SDL_SetRenderTarget(r, canvas), SDL_SetRenderScale(r, k, k), SDL_SetRenderDrawColor(r, 13, 16, 23, 255), SDL_RenderClear(r);
        view->draw();
        if (name.empty() || argc < 3) return;
        auto out = SDL_RenderReadPixels(r, nullptr);
        assert(out && SDL_SavePNG(out, (string(argv[2]) + "/" + name + ".png").c_str()));
        SDL_DestroySurface(out);
    };
    auto rest = [&](int ms) { for (const auto t = SDL_GetTicks(); SDL_GetTicks() - t < Uint64(ms); SDL_Delay(8)) draw(); };
    auto move = [&](float x, float y) { SDL_Event e{}; e.type = SDL_EVENT_MOUSE_MOTION, e.motion.x = x, e.motion.y = y, view->event(e); };
    auto button = [&](int which, float x, float y) { for (auto t : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) { SDL_Event e{}; e.type = t, e.button.button = which, e.button.x = x, e.button.y = y, view->event(e); } draw(); };
    auto find = [&](int action) { Box out{}; for (auto &[box, a] : view->hits) if (a == action) out = box; return out; };
    auto press = [&](Box b) { assert(b.w > 0), move(b.x + b.w / 2, b.y + b.h / 2), button(SDL_BUTTON_LEFT, b.x + b.w / 2, b.y + b.h / 2); };
    auto named = [&](std::vector<string> &names, int base, const string &what) { // By meaning
        for (size_t i = 0; i < names.size(); ++i) if (names[i] == what) return find(base + int(i));
        fprintf(stderr, "Missing %s\n", what.c_str());
        abort();
    };
    auto entry = [&](const string &id) { return named(view->menuGroups, Native::ChatMenu, id); };
    auto agent = [&](const string &id) { return named(view->hitAgents, Native::AgentPick, id); };
    auto key = [&](SDL_Keycode code) { SDL_Event e{}; e.type = SDL_EVENT_KEY_DOWN, e.key.key = code, view->event(e), draw(); };
    auto type = [&](const char *text) { SDL_Event e{}; e.type = SDL_EVENT_TEXT_INPUT, e.text.text = text, view->event(e), draw(); };
    auto sent = [&] {
        if (chat.queue.empty()) return Json(nullptr);
        const auto cut = chat.queue.rfind('\n', chat.queue.size() - 2);
        const Json j = Json::parse(chat.queue.substr(cut == string::npos ? 0 : cut + 1));
        chat.queue.clear();
        return j;
    };
    auto rowBox = [&](const string &id) { for (size_t i = 0; i < view->hitKeys.size(); ++i) if (view->hitKeys[i] == id) return find(Native::ChatRow + int(i)); return Box{}; };
    auto menu = [&](const string &id) { const Box b = rowBox(id); assert(b.w), move(b.x + 40, b.y + 20), button(SDL_BUTTON_RIGHT, b.x + 40, b.y + 20); assert(view->menuKey == id); };

    // Only this agent's active chats are listed. The name opens the tree; another agent brings its own chat.
    chat.open("agent:main:dashboard:0");
    rest(100);
    assert(rowBox("agent:main:dashboard:0").w && !rowBox("agent:nova:dashboard:5").w && !rowBox("agent:main:dashboard:3").w && view->rosterCount() == "3 conversations");
    press(find(Native::AgentButton));
    assert(view->agentMenu);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(150), draw("tree-" + to_string(look));
    chat.queue.clear();
    press(agent("agent\nnova"));
    assert(chat.agent == "nova" && !view->agentMenu && chat.key == "agent:nova:dashboard:4" && sent()["key"] == "agent:nova:dashboard:4");
    draw("nova");
    assert(!rowBox("agent:main:dashboard:0").w && rowBox("agent:nova:dashboard:5").w);
    chat.newChat();
    assert(sent()["agent"] == "nova"), chat.creating = false;
    press(find(Native::AgentButton)), press(agent("agent\nmain"));
    assert(chat.key == "agent:main:dashboard:0"); // Back where it was left
    press(find(Native::AgentButton)), press(agent("view\nsnoozed"));
    rest(50);
    assert(rowBox("agent:main:dashboard:3").w && !rowBox("agent:main:dashboard:1").w);
    menu("agent:main:dashboard:3");
    chat.queue.clear();
    press(entry("wake"));
    assert(sent() == Json({{"op", "session"}, {"key", "agent:main:dashboard:3"}, {"action", "snooze"}, {"value", nullptr}}));
    press(find(Native::AgentButton)), press(agent("view\nactive"));
    chat.queue.clear();

    // The menu of a conversation: entries as in the Control UI, letters, submenus by hovering.
    menu("agent:main:dashboard:1");
    for (auto id : {"pin", "rename", "unread", "link", "sub:open", "child", "sub:owner", "sub:group", "sub:snooze", "archive", "sub:advanced"}) assert(entry(id).w);
    const Box advanced = entry("sub:advanced");
    move(advanced.x + 30, advanced.y + 10), rest(260);
    assert(view->menuPath == std::vector<string>{"sub:advanced"});
    const Box look = entry("sub:look");
    move(look.x + 30, look.y + 10), rest(260);
    assert(view->menuPath.size() == 2);
    for (int i = 0; i < State::Looks; ++i) s.theme = i, rest(120), draw("menu-" + to_string(i));
    press(entry("color:pink"));
    assert(sent()["value"] == "pink" && view->menuKey.empty());
    menu("agent:main:dashboard:1"), key(SDLK_P);
    assert(sent()["action"] == "pin");
    menu("agent:main:dashboard:1"), press(entry("sub:snooze"));
    draw("snooze");
    assert(view->menuPath == std::vector<string>{"sub:snooze"});
    press(entry("snooze-at"));
    assert(view->form.open && view->form.kind == "snooze" && view->wantsText());
    view->form.fields[0].value = "yesterday";
    key(SDLK_RETURN);
    assert(view->form.open && !view->form.error.empty() && chat.queue.empty());
    view->form.fields[0].value = "2031-01-15 09:30";
    key(SDLK_RETURN);
    assert(!view->form.open && sent()["value"].get<long long>() > Conversations::now());
    // Renaming: letters go to the form, not to the menu or the message box.
    menu("agent:main:dashboard:1"), key(SDLK_R);
    assert(view->form.kind == "rename" && view->form.fields[0].value == "Glass and light");
    key(SDLK_HOME), type("Ótimo "), key(SDLK_END), key(SDLK_BACKSPACE);
    draw("rename");
    key(SDLK_RETURN);
    assert(sent() == Json({{"op", "session"}, {"key", "agent:main:dashboard:1"}, {"action", "rename"}, {"value", "Ótimo Glass and ligh"}}) && chat.draft().text.empty());
    // Marked unread while it is open, it stays so until it is opened again.
    chat.sessionId = "x", chat.loading = chat.syncing = false;
    menu("agent:main:dashboard:0"), key(SDLK_U);
    assert(sent()["value"] == true);
    rows[0]["unread"] = true, rows[0]["mark"] = "1:9", list();
    view->acknowledge();
    assert(view->unreadChats() == 2 && chat.queue.empty());
    chat.open("agent:main:dashboard:1"), chat.open("agent:main:dashboard:0");
    chat.sessionId = "x", chat.loading = chat.syncing = false, chat.queue.clear();
    view->acknowledge();
    assert(sent()["op"] == "seen");
    // Archiving moves on to the next chat and can be undone; a working one asks first.
    menu("agent:main:dashboard:0"), key(SDLK_A);
    assert(sent() == Json({{"op", "session"}, {"key", "agent:main:dashboard:0"}, {"action", "archive"}, {"value", true}}));
    const Json first = rows[0];
    rows.erase(0), list();
    chat.receive({{"type", "menu-done"}, {"action", "archive"}, {"key", "agent:main:dashboard:0"}, {"value", true}});
    draw("undo");
    assert(chat.key == "agent:main:dashboard:1");
    chat.queue.clear();
    press(find(Native::ToastUndo));
    assert(sent()["keys"] == Json({"agent:main:dashboard:0"}));
    rows.insert(rows.begin(), first), list(), draw();
    menu("agent:main:dashboard:2"), press(entry("archive"));
    assert(view->confirm.open && chat.queue.empty());
    draw("archive-busy");
    SDL_Delay(380), press(find(Native::ChatConfirm));
    assert(sent()["action"] == "archive");
    menu("agent:main:dashboard:2"), move(5, 5), press(entry("sub:advanced"));
    const Box gone = entry("delete");
    move(gone.x + 9, gone.y + 9), button(SDL_BUTTON_LEFT, gone.x + 9, gone.y + 9);
    assert(!view->confirm.open || view->confirm.id.empty()); // Working chats cannot be deleted.
    view->closeOverlays(), draw();

    // The menu of a group.
    Box head{};
    for (size_t i = 0; i < chat.sections.size(); ++i) if (chat.sections[i].id == "category:Work") head = find(Native::ChatSection + int(i));
    auto group = [&] { move(head.x + 60, head.y + 12), button(SDL_BUTTON_RIGHT, head.x + 60, head.y + 12); assert(view->menuSection == "category:Work"); };
    group(), draw("group");
    for (auto id : {"defaults", "group-rename", "group-new", "group-archive", "group-delete"}) assert(entry(id).w);
    press(entry("group-archive"));
    assert(view->confirm.open && view->confirm.count == 2);
    draw("archive-all");
    chat.queue.clear();
    SDL_Delay(380), press(find(Native::ChatConfirm));
    assert(sent()["keys"] == Json({"agent:main:dashboard:0", "agent:main:dashboard:1"}));
    group(), press(entry("defaults"));
    assert(sent() == Json({{"op", "group-defaults"}, {"name", "Work"}}));
    chat.receive({{"type", "group-defaults"}, {"name", "Work"}, {"cwd", "/home/x"}, {"worktree", false}});
    draw("defaults");
    press(find(Native::FormToggle)), press(find(Native::FormSubmit));
    assert(sent() == Json({{"op", "group"}, {"action", "defaults"}, {"name", "Work"}, {"value", "/home/x"}, {"worktree", true}}));
    group(), press(entry("group-rename")), type(" 2"), key(SDLK_RETURN);
    assert(sent()["value"] == "Work 2");

    // A new agent: nothing without a name, an error keeps the form, success switches to it.
    press(find(Native::AgentButton)), press(agent("new\n"));
    key(SDLK_RETURN);
    assert(view->form.open && chat.queue.empty());
    type("Rin"), key(SDLK_TAB), type("🍊");
    view->form.picture = argv[1];
    for (int i = 0; i < State::Looks; ++i) s.theme = i, rest(100), draw("agent-" + to_string(i));
    press(find(Native::FormSubmit));
    const Json made = sent();
    assert(made["op"] == "agent-create" && made["name"] == "Rin" && made["emoji"] == "🍊" && made["picture"] == argv[1]);
    key(SDLK_RETURN);
    assert(chat.queue.empty()); // Asked once
    chat.receive({{"type", "menu-failed"}, {"action", "agent-create"}, {"text", "agent \"rin\" already exists"}});
    assert(view->form.open && !view->form.busy && !view->form.error.empty());
    assert(view->dismiss() && !view->form.open);
    s.w = 1120, s.h = 780;
    rest(60), menu("agent:main:dashboard:1"), press(entry("sub:advanced")), press(entry("sub:look")), rest(80), draw("small");
    for (auto &[box, a] : view->hits) if (a >= Native::ChatMenu && a < Native::ChatMenu + 200) assert(box.x >= 0 && box.x + box.w <= s.w && box.y >= 0 && box.y + box.h <= s.h);
    SDL_DestroyTexture(canvas);
    view.reset();
    SDL_DestroyRenderer(r), releaseModelDevice(), SDL_DestroyWindow(w), SDL_Quit();
    puts("OK: agents, portraits, session and group menus, forms, undo, unread by hand");
}
