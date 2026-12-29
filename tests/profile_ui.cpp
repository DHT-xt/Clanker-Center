// Dragging chats and groups, and the profile page, with an inert helper. Usage: check-profile picture [picture-folder]
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
int main(int argc, char **argv) {
    assert(argc > 1 && SDL_Init(SDL_INIT_VIDEO));
    using Json = Conversations::Json;
    constexpr int W = 1876, H = 998;
    const float k = H / 900.f;
    auto w = SDL_CreateWindow("Profile check", W, H, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    auto canvas = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, W, H);
    State s;
    s.live = true, s.page = 1, s.w = std::lround(W / k), s.h = std::lround(H / k);
    char temp[] = "/tmp/clanker-profile-XXXXXX";
    assert(mkdtemp(temp));
    s.folder = string(temp) + "/";
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    view->watching = [] { return false; };
    const char *args[] = {"/usr/bin/sleep", "90", nullptr};
    chat.started = true;
    chat.child = SDL_CreateProcess(args, true);
    chat.cast = [&](const Json &e) { view->peopleEvent(e); };
    chat.profile = [&](const Json &e) { view->profileEvent(e); };
    Json rows = Json::array(), sections{{{"id", "pinned"}, {"title", "Pinned"}}, {{"id", "category:A"}, {"title", "Alpha"}}, {{"id", "category:B"}, {"title", "Beta"}}, {{"id", "ungrouped"}, {"title", "Other"}}, {{"id", "category:C"}, {"title", "Gamma"}}};
    auto add = [&](const string &id, const char *section, Json more = Json::object()) {
        Json v{{"key", "agent:main:dashboard:" + id}, {"title", "Chat " + id}, {"model", "Opus 5.6"}, {"agent", "main"}, {"active", false}, {"disabled", false}, {"updated", Conversations::now() - 60000LL * rows.size()}, {"section", section}, {"started", 0}};
        v.update(more), rows.push_back(v);
    };
    add("p1", "pinned"), add("a1", "category:A"), add("a2", "category:A"), add("a3", "category:A"), add("b1", "category:B"), add("o1", "ungrouped"), add("kid", "ungrouped", {{"child", true}});
    auto list = [&] { chat.receive({{"type", "list"}, {"writable", true}, {"talker", false}, {"rows", rows}, {"sections", sections}}); };
    list();
    chat.receive({{"type", "people"}, {"agents", {{{"id", "main"}, {"name", "Clanker"}, {"emoji", ""}, {"face", ""}}}}, {"me", {{"id", "me"}, {"name", "You"}, {"face", ""}, {"theirName", ""}, {"theirFace", ""}}}, {"main", "main"}});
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
    auto button = [&](Uint32 type, float x, float y, int which = SDL_BUTTON_LEFT) { SDL_Event e{}; e.type = type, e.button.button = which, e.button.x = x, e.button.y = y, view->event(e); };
    auto find = [&](int action) { for (auto &[box, a] : view->hits) if (a == action) return box; return Box{}; };
    auto press = [&](Box b) { assert(b.w > 0), move(b.x + b.w / 2, b.y + b.h / 2), button(SDL_EVENT_MOUSE_BUTTON_DOWN, b.x + b.w / 2, b.y + b.h / 2), button(SDL_EVENT_MOUSE_BUTTON_UP, b.x + b.w / 2, b.y + b.h / 2), draw(); };
    auto slot = [&](const string &id) { for (auto &v : view->slots) if (v.id == id || v.id == "agent:main:dashboard:" + id) return v.box; fprintf(stderr, "No slot %s\n", id.c_str()); abort(); };
    auto drag = [&](const string &id, float y, const string &name = {}) { // y: where on the list to let go
        const Box b = slot(id);
        move(b.x + 50, b.y + 12), button(SDL_EVENT_MOUSE_BUTTON_DOWN, b.x + 50, b.y + 12), move(b.x + 54, b.y + 24), draw(), move(b.x + 60, y), draw(name);
        button(SDL_EVENT_MOUSE_BUTTON_UP, b.x + 60, y), draw();
    };
    auto order = [&] { string out; for (auto &v : view->slots) out += (v.head ? "|" + v.id.substr(v.id.find(':') + 1) : v.id.substr(21)) + " "; return out; };
    auto sent = [&] { if (chat.queue.empty()) return Json(nullptr); const auto cut = chat.queue.rfind('\n', chat.queue.size() - 2); const Json j = Json::parse(chat.queue.substr(cut == string::npos ? 0 : cut + 1)); chat.queue.clear(); return j; };
    auto low = [&](const string &id) { const Box b = slot(id); return b.y + b.h - 6.f; };
    auto high = [&](const string &id) { return slot(id).y + 6.f; };
    draw();
    assert(order() == "|pinned p1 |A a1 a2 a3 |B b1 |ungrouped o1 kid |C ");
    chat.queue.clear();
    // To the end of its group, and back up: only the order changes, and OpenClaw is not asked for anything.
    drag("a1", low("a3"), "drag-chat");
    assert(order() == "|pinned p1 |A a2 a3 a1 |B b1 |ungrouped o1 kid |C " && chat.queue.empty() && chat.key.empty());
    drag("a1", high("a2"));
    assert(order().contains("|A a1 a2 a3 "));
    drag("a3", low("a1"));
    assert(order().contains("|A a1 a3 a2 "));
    // Into another group at an exact place; onto a header it joins, sorted by time as before.
    drag("a3", low("b1"));
    assert(sent() == Json({{"op", "move"}, {"key", "agent:main:dashboard:a3"}, {"category", "B"}}) && order().contains("|A a1 a2 |B b1 a3 "));
    for (auto &v : rows) if (v["title"] == "Chat a3") v["section"] = "category:B";
    list(), draw();
    assert(order().contains("|B b1 a3 ")); // The Gateway's list keeps the place.
    drag("o1", slot("category:C").y + 15);
    assert(sent()["category"] == "C" && !view->manual.contains("main\ncategory:C"));
    drag("o1", slot("ungrouped").y + 15);
    assert(sent()["category"] == "");
    drag("a1", low("p1"));
    assert(sent() == Json({{"op", "session"}, {"key", "agent:main:dashboard:a1"}, {"action", "pin"}, {"value", true}}));
    list(), draw(), chat.queue.clear();
    drag("kid", low("p1")); // A child session cannot be pinned.
    assert(chat.queue.empty() && order().contains("kid"));
    // A new chat stands on top of an order made by hand. The order survives a restart and can be given up.
    add("a9", "category:A"), list(), draw();
    assert(order().contains("|A a1 a9 a2 ")); // a1 came back to the group, so it counts as new as well.
    {
        State other;
        other.live = true, other.folder = s.folder;
        Native again(r, other);
        again.chat.started = true, again.draw();
        assert(again.manual == view->manual && !again.manual.empty());
    }
    const Box head = slot("category:A");
    button(SDL_EVENT_MOUSE_BUTTON_UP, head.x + 60, head.y + 12, SDL_BUTTON_RIGHT), draw();
    for (size_t i = 0; i < view->menuGroups.size(); ++i) if (view->menuGroups[i] == "group-sort") { press(find(Native::ChatMenu + int(i))); break; }
    assert(!view->manual.contains("main\ncategory:A") && order().contains("|A a1 a2 a9 "));
    // Groups: only headers while one is carried.
    const Box beta = slot("category:B");
    move(beta.x + 50, beta.y + 12), button(SDL_EVENT_MOUSE_BUTTON_DOWN, beta.x + 50, beta.y + 12), move(beta.x + 50, beta.y + 30), draw();
    assert(order() == "|pinned |A |B |ungrouped |C ");
    move(beta.x + 50, high("category:A")), draw("drag-group");
    button(SDL_EVENT_MOUSE_BUTTON_UP, beta.x + 50, high("category:A")), draw();
    assert(sent() == Json({{"op", "group"}, {"action", "order"}, {"name", "category:B"}, {"before", "category:A"}}) && order().starts_with("|pinned p1 |B b1 a3 |A "));
    // Letting go outside, or Escape, leaves everything as it was. A click still opens and folds.
    const string was = order();
    const Box a2 = slot("a2");
    for (bool escape : {false, true}) {
        move(a2.x + 50, a2.y + 12), button(SDL_EVENT_MOUSE_BUTTON_DOWN, a2.x + 50, a2.y + 12), move(a2.x + 50, a2.y + 60), draw();
        assert(view->carry.on);
        if (escape) assert(view->dismiss() && !view->carry.on);
        move(900, 400), button(SDL_EVENT_MOUSE_BUTTON_UP, 900, 400), draw();
        assert(order() == was && chat.queue.empty());
    }
    press(slot("a2"));
    assert(chat.key == "agent:main:dashboard:a2");
    press(slot("category:A"));
    assert(chat.collapsed.contains("category:A"));

    // The corner with the name leads to the profile.
    chat.queue.clear();
    press(find(Native::ProfileOpen));
    assert(view->cornerMenu && s.page != Native::ProfilePage);
    rest(260);
    press(find(Native::CornerPick));
    assert(s.page == Native::ProfilePage && !view->cornerMenu);
    view->pollProfile();
    assert(chat.queue.contains("\"profile\"") && chat.queue.contains("\"connections\""));
    draw("profile-loading");
    Json mine{{"type", "profile"}, {"name", ""}, {"photo", ""}, {"syncName", false}, {"syncPhoto", false}, {"unsent", Json::array()}, {"folder", "/x/private"}, {"git", "safe"}, {"note", ""}};
    chat.receive(mine);
    auto row = [](const char *name, const char *how, const char *state, const char *detail, const char *icon) { return Json{{"name", name}, {"how", how}, {"state", state}, {"detail", detail}, {"icon", icon}}; };
    chat.receive({{"type", "connections"}, {"at", Conversations::now()}, {"groups", {{{"title", "Clanker Center"}, {"note", "What this app talks to by itself"}, {"rows", {row("OpenClaw Gateway", "Connected to 127.0.0.1:18789, on this computer, with your Gateway token", "on", "Version 2026.12.18  ·  answers in 3 ms  ·  may: read, write, approvals, questions, talk", "home"), row("Anki", "Opens your collection directly while you study", "on", "/home/x/.local/share/Anki2/User 1/collection.anki2", "cards")}}},
        {{"title", "AI accounts"}, {"note", "Through OpenClaw"}, {"rows", {row("Anthropic", "Your Pro plan, through the Claude app on this computer", "on", "14 models", "users"), row("OpenAI", "Signed in with your account, Plus plan", "on", "me@example.com  ·  9 models", "users")}}},
        {{"title", "Direct AI connections"}, {"note", "By API key or token"}, {"rows", {row("xAI", "Access token: expired", "warn", "", "link")}}}, {{"title", "Windows and devices"}, {"note", "Signed in to your OpenClaw"}, {"rows", {row("laptop", "Paired, not connected now", "off", "Linux", "window")}}}}}});
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(150), draw("profile-" + to_string(look));
    chat.queue.clear();
    press(find(Native::ProfileSyncName));
    assert(sent() == Json({{"op", "profile-sync"}, {"what", "name"}, {"on", true}}));
    press(find(Native::ProfileName));
    assert(view->form.open && view->form.fields[0].value == "You" && view->wantsText());
    view->form.fields[0].value = " Mika ";
    chat.online = false; // The own name does not need OpenClaw.
    press(find(Native::FormSubmit));
    assert(sent() == Json({{"op", "profile-name"}, {"value", "Mika"}}));
    chat.online = true;
    mine["name"] = "Mika", mine["photo"] = argv[1], mine["syncName"] = true, mine["unsent"] = Json{"name"}, mine["note"] = "Saved here. OpenClaw gets it when it is back.";
    chat.receive(mine);
    rest(150), draw("profile-own");
    assert(view->userName() == "Mika" && chat.faces["me"] == argv[1]);
    press(find(Native::ProfilePhotoBack));
    assert(sent() == Json({{"op", "profile-photo"}, {"path", ""}}));
    { std::lock_guard lock(Native::faceLock); Native::minePicked = "/tmp/me.png"; }
    view->pollProfile();
    assert(sent()["path"] == "/tmp/me.png");
    s.page = 0, draw("home-own");
    s.compact = true, s.page = Native::ProfilePage, s.w = 1120, s.h = 780, rest(100), draw("profile-small");
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL, wheel.wheel.y = -50, view->event(wheel), draw();
    assert(view->mine.scroll == view->mine.most && view->mine.most > 0);
    SDL_DestroyTexture(canvas);
    view.reset();
    std::filesystem::remove_all(temp);
    SDL_DestroyRenderer(r), releaseModelDevice(), SDL_DestroyWindow(w), SDL_Quit();
    puts("OK: chats and groups by dragging, order kept, profile page, name and picture");
}
