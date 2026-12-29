// Projects, folded groups, the corner menu, Settings and fonts, with an inert helper and preferences of its own.
// Usage: check-projects picture preference-folder/ [picture-folder] [Anthropic-named test fonts...]
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
int main(int argc, char **argv) {
    assert(argc > 2 && SDL_Init(SDL_INIT_VIDEO));
    using Json = Conversations::Json;
    constexpr int W = 1876, H = 998;
    const float k = H / 900.f;
    auto w = SDL_CreateWindow("Projects check", W, H, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    auto canvas = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, W, H);
    State s;
    std::unique_ptr<Native> view;
    const char *args[] = {"/usr/bin/sleep", "100", nullptr};
    auto row = [](const char *key, const char *title, const char *section, int age, Json more = Json::object()) {
        Json v{{"key", string("agent:main:dashboard:") + key}, {"title", title}, {"model", "Opus 5.6"}, {"agent", "main"}, {"active", false}, {"disabled", false}, {"updated", Conversations::now() - 60000 * age}, {"section", section}, {"started", 0}, {"unread", false}, {"mark", "1:0"}, {"id", string("s-") + key}, {"owner", "human:me"}};
        v.update(more);
        return v;
    };
    Json rows{row("l1", "Village lighting", "category:Harbor", 8), row("l2", "Water shader", "category:Harbor", 50, {{"active", true}}), row("l3", "Foam and shoreline", "category:Harbor", 55, {{"child", true}, {"parent", "agent:main:dashboard:l2"}}), row("l4", "Market stalls", "category:Harbor", 900, {{"unread", true}}),
              row("c1", "Glass and light", "category:Clanker Center", 30), row("c2", "ASCII mark", "category:Clanker Center", 2000), row("o1", "Groceries", "ungrouped", 5), row("o2", "Travel plans", "ungrouped", 400)};
    Json groups{{{"id", "category:Harbor"}, {"title", "Harbor"}}, {{"id", "category:Clanker Center"}, {"title", "Clanker Center"}}, {{"id", "ungrouped"}, {"title", "Other"}}};
    auto list = [&] { view->chat.receive({{"type", "list"}, {"writable", true}, {"talker", false}, {"rows", rows}, {"sections", groups}}); };
    auto launch = [&] { // As opening the application again
        const int theme = s.theme;
        view.reset();
        s = {};
        s.theme = theme, s.live = true, s.page = 1, s.folder = argv[2], s.w = std::lround(W / k), s.h = std::lround(H / k);
        view = std::make_unique<Native>(r, s);
        view->watching = [] { return false; };
        view->chat.started = true;
        view->chat.child = SDL_CreateProcess(args, true);
        view->chat.cast = [&](const Json &e) { view->peopleEvent(e); };
        list();
        view->chat.receive({{"type", "people"}, {"agents", {{{"id", "main"}, {"name", "Clanker"}, {"emoji", ""}, {"face", argv[1]}}}}, {"me", {{"id", "me"}, {"name", "You"}, {"face", argv[1]}}}, {"main", "main"}, {"origin", "http://127.0.0.1:18789"}});
    };
    auto draw = [&](const string &name = {}) {
        SDL_SetRenderTarget(r, canvas), SDL_SetRenderScale(r, k, k), SDL_SetRenderDrawColor(r, 13, 16, 23, 255), SDL_RenderClear(r);
        view->draw();
        if (name.empty() || argc < 4) return;
        auto out = SDL_RenderReadPixels(r, nullptr);
        assert(out && SDL_SavePNG(out, (string(argv[3]) + "/" + name + ".png").c_str()));
        SDL_DestroySurface(out);
    };
    auto rest = [&](int ms) { for (const auto t = SDL_GetTicks(); SDL_GetTicks() - t < Uint64(ms); SDL_Delay(8)) draw(); };
    auto move = [&](float x, float y) { SDL_Event e{}; e.type = SDL_EVENT_MOUSE_MOTION, e.motion.x = x, e.motion.y = y, view->event(e); };
    auto button = [&](int which, float x, float y) { for (auto t : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) { SDL_Event e{}; e.type = t, e.button.button = which, e.button.x = x, e.button.y = y, view->event(e); } draw(); };
    auto find = [&](int action) { Box out{}; for (auto &[box, a] : view->hits) if (a == action) out = box; return out; };
    auto press = [&](Box b, int which = SDL_BUTTON_LEFT) { assert(b.w > 0), move(b.x + b.w / 3, b.y + b.h / 2), button(which, b.x + b.w / 3, b.y + b.h / 2); };
    auto head = [&](const string &id) { for (size_t i = 0; i < view->chat.sections.size(); ++i) if (view->chat.sections[i].id == id) return find(Native::ChatSection + int(i)); return Box{}; };
    auto chatBox = [&](const string &id) { for (size_t i = 0; i < view->hitKeys.size(); ++i) if (view->hitKeys[i] == "agent:main:dashboard:" + id) return find(Native::ChatRow + int(i)); return Box{}; };
    auto card = [&](const string &id) { for (size_t i = 0; i < view->hitProjects.size(); ++i) if (view->hitProjects[i] == id) return find(Native::ProjectRow + int(i)); return Box{}; };
    auto entry = [&](const string &id) { for (size_t i = 0; i < view->menuGroups.size(); ++i) if (view->menuGroups[i] == id) return find(Native::ChatMenu + int(i)); return Box{}; };
    auto type = [&](const char *text) { SDL_Event e{}; e.type = SDL_EVENT_TEXT_INPUT, e.text.text = text, view->event(e), draw(); };
    auto key = [&](const char *id) { return string("agent:main:dashboard:") + id; };
    auto history = [&] {
        auto &chat = view->chat;
        Json m = Json::array();
        m.push_back({{"id", "a"}, {"text", "The water looks flat near the shore. Can you check the shader?"}, {"user", true}});
        m.push_back({{"id", "b"}, {"text", "The depth fade ends too early, so the foam never reaches the sand. I moved the fade to **1.8 m** and tied the foam to the wave height."}, {"user", false}});
        m.push_back({{"id", "c"}, {"text", "Better. Now the village at night."}, {"user", true}});
        chat.receive({{"type", "history"}, {"key", chat.key}, {"id", "sid"}, {"older", false}, {"reset", true}, {"more", false}, {"model", "Opus 5.6"}, {"disabled", false}, {"active", false}, {"started", 0}, {"canStop", false}, {"messages", m}});
    };

    // Folded groups stay folded: after opening a chat elsewhere, and after closing the application.
    launch();
    rest(120);
    press(head("category:Clanker Center"));
    assert(view->chat.collapsed.contains("category:Clanker Center"));
    view->poll();
    launch();
    rest(60);
    assert(view->chat.collapsed.contains("category:Clanker Center") && !chatBox("c1").w && chatBox("l1").w);
    view->chat.open(key("c2")); // As at start, when the last chat comes back
    assert(view->chat.collapsed.contains("category:Clanker Center"));
    view->goTo(key("c2")); // Asked for by the person: show where it is.
    draw();
    assert(chatBox("c2").w);

    // A group becomes a project from its right-click menu. It leaves the list and gets a page.
    press(chatBox("o1"));
    history();
    press(head("category:Harbor"), SDL_BUTTON_RIGHT);
    assert(view->menuSection == "category:Harbor" && entry("project").w);
    draw("group-menu");
    press(entry("project"));
    assert(view->form.open && view->form.kind == "project" && view->form.fields[0].value == "Harbor");
    press(find(Native::ProjectArt + 4));
    assert(view->form.art == 4);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(150), draw("form-" + to_string(look));
    press(find(Native::FormSubmit));
    assert(!view->form.open && view->isProject("category:Harbor") && view->projects[0].art == 4);
    draw("created");
    assert(!head("category:Harbor").w && !chatBox("l1").w && head("category:Clanker Center").w && view->rosterCount() == "4 conversations");
    assert(view->unreadHere(true) == 1 && view->unreadHere(false) == 0);
    // Another one, with a photo and a new title: the group is renamed with it.
    view->openProjectForm("category:Clanker Center");
    view->form.picture = argv[1];
    draw();
    type(" 2");
    view->chat.queue.clear();
    press(find(Native::FormSubmit));
    assert(view->isProject("category:Clanker Center 2") && view->chat.queue.contains("\"rename\"") && view->projects[1].picture.starts_with(argv[2]));
    for (auto &v : rows) if (v["section"] == "category:Clanker Center") v["section"] = "category:Clanker Center 2";
    groups[1] = {{"id", "category:Clanker Center 2"}, {"title", "Clanker Center 2"}};
    list();
    view->openProjectForm("category:Harbor"); // A title that is taken is refused.
    view->form.fields[0].value = "Clanker Center 2";
    draw();
    press(find(Native::FormSubmit));
    assert(view->form.open && !view->form.error.empty() && view->isProject("category:Harbor"));
    view->closeOverlays();
    view->toast = {};

    // The page is an overview. A project opens as chats hanging from the sidebar.
    draw();
    press(find(Page + Native::ProjectsPage));
    assert(s.page == Native::ProjectsPage && !view->inProject() && card("category:Harbor").w && !view->chatOn());
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(150), draw("overview-" + to_string(look));
    press(card("category:Harbor"), SDL_BUTTON_RIGHT);
    draw();
    assert(entry("project-drop").w && entry("group-delete").w && !entry("group-new").w);
    draw("project-menu");
    view->closeOverlays();
    draw();
    const int before = view->edge();
    press(card("category:Harbor"));
    rest(400);
    assert(view->inProject() && view->chat.key == key("l1") && view->edge() > before + 200);
    history();
    assert(chatBox("l1").w && chatBox("l3").w && !chatBox("o1").w && !chatBox("c1").w && head("category:Clanker Center 2").w);
    assert(chatBox("l3").x > chatBox("l2").x && chatBox("l3").y > chatBox("l2").y); // A child hangs from its chat.
    assert(chatBox("l1").x + chatBox("l1").w < view->edge() && view->editorBox.x > view->edge());
    move(-1, -1);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(200), draw("project-" + to_string(look));
    s.compact = true, rest(200), draw("project-compact"), s.compact = false, rest(200);
    { // A reply being written: Send adds to it, Stop ends it, and what was added waits below.
        auto &chat = view->chat;
        const auto kept = chat.messages;
        chat.active = chat.canStop = true, chat.since = Conversations::now() - 21000;
        chat.messages.push_back({"q", "Keep the lanterns warm.", true, {}, true});
        chat.live = {{"I am lowering the moonlight first, then the lanterns.", {}, false}};
        chat.draft().text = "And no fog near the pier", chat.draft().caret = 24, chat.revision++;
        draw();
        const Box send = find(Native::ChatSend), stop = find(Native::ChatStop);
        assert(send.w && stop.w && stop.y >= send.y + send.h && send.x == stop.x);
        for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(150), draw("working-" + to_string(look));
        press(stop); // What was not read yet comes back, unless something is being written.
        assert(chat.queue.contains("\"stop\"") && chat.draft().text == "And no fog near the pier");
        chat.active = chat.canStop = false, chat.live.clear(), chat.messages = kept, chat.draft() = {}, chat.revision++;
        draw();
    }
    // Everything a chat has works here: the agent, new chats in this project, menus, the side panel, dragging.
    press(find(Native::AgentButton));
    assert(view->agentMenu);
    rest(60), draw("project-agent");
    view->closeOverlays();
    draw();
    view->chat.queue.clear();
    press(find(Native::ChatNew));
    assert(view->chat.queue.contains("\"category\":\"Harbor\""));
    view->chat.creating = false;
    draw();
    press(chatBox("l4"), SDL_BUTTON_RIGHT);
    assert(view->menuKey == key("l4") && entry("pin").w && entry("sub:group").w);
    view->chat.queue.clear();
    press(entry("child")); // Made inside a project, it stays in the project.
    assert(view->chat.queue.contains("\"value\":\"Harbor\""));
    view->closeOverlays();
    draw();
    {
        const Box a = chatBox("l4"), b = chatBox("l1");
        auto mouse = [&](SDL_EventType t, float x, float y) { SDL_Event e{}; e.type = t, e.button.button = SDL_BUTTON_LEFT, e.button.x = x, e.button.y = y, view->event(e); };
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, a.x + 60, a.y + 20);
        move(a.x + 60, a.y - 20), draw(), move(b.x + 60, b.y + 3), draw();
        assert(view->carry.on && view->carry.valid);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, b.x + 60, b.y + 3), draw();
        assert(chatBox("l4").y < chatBox("l1").y && !view->manual.empty());
    }
    view->panelMode = 1;
    rest(60);
    assert(view->panelBox.w > 0 && find(Native::PanelToggle).w);
    draw("project-panel");
    view->panelMode = 0;
    draw();
    // A narrow window gives the tree's room to the chat while the panel is open, as in Conversations.
    s.w = 1120, s.h = 780;
    draw();
    assert(view->treeWidth() > 200 && view->transcriptBox.w > 400 && view->searchBar().x > view->edge() + 200);
    view->panelMode = 1;
    draw();
    assert(view->treeWidth() == 0);
    view->panelMode = 0;
    s.w = std::lround(W / k), s.h = std::lround(H / k);
    rest(300);
    // Another project in the tree opens that project. The row in the menu goes back to the overview.
    press(head("category:Clanker Center 2"));
    draw();
    assert(view->project == "category:Clanker Center 2" && view->chat.key == key("c1"));
    history();
    press(find(Page + 1)); // Conversations brings back its own chat.
    draw();
    assert(s.page == 1 && view->chat.key == key("o1") && view->edge() == s.side());
    history();
    press(find(Page + Native::ProjectsPage));
    assert(!view->inProject());
    press(card("category:Clanker Center 2"));
    draw();
    assert(view->chat.key == key("c1"));
    history();
    // The search finds projects, and a chat opens on the page it belongs to.
    s.act(Search);
    draw();
    s.query = "harb";
    view->lookUp();
    const auto it = std::find_if(view->found.begin(), view->found.end(), [](auto &f) { return f.kind == "project"; });
    assert(it != view->found.end());
    view->openFound(std::remove_cvref_t<decltype(*it)>(*it));
    draw();
    assert(view->project == "category:Harbor" && !s.modal);
    history();
    view->goTo(key("o2"));
    draw();
    assert(s.page == 1 && view->chat.key == key("o2"));
    history();

    // All of it comes back after closing. A project can return to Conversations with its chats.
    view->poll();
    launch();
    rest(60);
    assert(view->projects.size() == 2 && view->projects[0].art == 4 && SDL_GetPathInfo(view->projects[1].picture.c_str(), nullptr));
    const string photo = view->projects[1].picture;
    s.page = 0;
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(120), draw("home-" + to_string(look));
    view->dropProject("category:Clanker Center 2");
    s.page = 1;
    draw();
    assert(head("category:Clanker Center 2").w && !SDL_GetPathInfo(photo.c_str(), nullptr));

    // The name in the corner grows a tree upwards. It is used with the mouse.
    press(find(Native::ProfileOpen));
    assert(view->cornerMenu && s.page == 1);
    rest(300);
    const Box profile = find(Native::CornerPick), settings = find(Native::CornerPick + 1);
    assert(profile.w && settings.y < profile.y && profile.y + profile.h < view->cornerFrom.y);
    move(settings.x + 60, settings.y + 15);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(120), draw("corner-" + to_string(look));
    button(SDL_BUTTON_LEFT, 900, 300); // Beside it: closes, nothing else happens
    assert(!view->cornerMenu && s.page == 1);
    press(find(Native::ProfileOpen));
    rest(300);
    press(find(Native::CornerPick + 1));
    assert(s.page == Native::SettingsPage);
    // Fonts: what is missing is never pretended to be there.
    assert(!view->guest[0] && !find(Native::SettingsFont + 1).w && find(Native::SettingsFontAdd).w);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(120), draw("settings-" + to_string(look));
    press(find(Theme + State::Jupiter));
    assert(s.theme == State::Jupiter);
    press(find(Motion));
    assert(s.paused);
    press(find(Motion));
    view->takeFonts({fonts[0]});
    assert(!view->guest[0] && view->toast.text.contains("Noto Sans"));
    if (argc > 4) {
        const int width = view->measure("Clanker Center", 18);
        std::vector<string> files;
        for (int i = 4; i < argc; ++i) files.push_back(argv[i]);
        view->takeFonts(files);
        assert(view->fontPick == 1 && view->guest[0] && view->face[0] == view->guest[0] && view->face[1] == view->guest[1]);
        const int other = view->measure("Clanker Center", 18), bold = view->measure("Clanker Center", 18, 1);
        assert(other != width && bold != other);
        view->toast = {};
        rest(60), draw("settings-font");
        launch();
        draw();
        assert(view->fontPick == 1 && view->measure("Clanker Center", 18) == other);
        view->pickFont(0);
        assert(view->measure("Clanker Center", 18) == width);
        launch();
        draw();
        assert(!view->fontPick && view->guest[0]);
    }
    puts("OK: folded groups, projects from groups, photo and effects, overview, tree, chats, drag, panel, search, relaunch, corner menu, settings, fonts");
    view.reset();
    SDL_DestroyTexture(canvas);
    SDL_DestroyRenderer(r);
    releaseModelDevice();
    SDL_DestroyWindow(w);
    SDL_Quit();
}
