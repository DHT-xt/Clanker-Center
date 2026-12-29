// Projects, folded groups, the corner menu, Settings and fonts, with an inert helper and preferences of its own.
// Usage: check-projects picture preference-folder/ [picture-folder] [Anthropic-named test fonts...]
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <source_location>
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
        view->chat.pins = [&](const Json &e) { view->pinEvent(e); };
        list();
        view->chat.receive({{"type", "people"}, {"agents", {{{"id", "main"}, {"name", "Clanker"}, {"emoji", ""}, {"face", argv[1]}}}}, {"me", {{"id", "me"}, {"name", "Nina"}, {"theirName", "Nina"}, {"face", argv[1]}}}, {"main", "main"}, {"origin", "http://127.0.0.1:18789"}});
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
    auto press = [&](Box b, int which = SDL_BUTTON_LEFT, std::source_location at = std::source_location::current()) { if (b.w <= 0) fprintf(stderr, "Nothing to press, line %u\n", at.line()); assert(b.w > 0), move(b.x + b.w / 3, b.y + b.h / 2), button(which, b.x + b.w / 3, b.y + b.h / 2); };
    auto head = [&](const string &id) { for (size_t i = 0; i < view->chat.sections.size(); ++i) if (view->chat.sections[i].id == id) return find(Native::ChatSection + int(i)); return Box{}; };
    auto chatBox = [&](const string &id) { for (size_t i = 0; i < view->hitKeys.size(); ++i) if (view->hitKeys[i] == "agent:main:dashboard:" + id) return find(Native::ChatRow + int(i)); return Box{}; };
    auto card = [&](const string &id) { for (size_t i = 0; i < view->hitProjects.size(); ++i) if (view->hitProjects[i] == id) return find(Native::ProjectRow + int(i)); return Box{}; };
    auto pid = [&](const string &title) { for (auto &p : view->projects) if (p.title == title) return p.id; return string{"-"}; };
    auto pin = [&](const string &path) { for (size_t i = 0; i < view->hitPins.size(); ++i) if (view->hitPins[i] == path) return find(Native::PinRow + int(i)); return Box{}; };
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

    // A group becomes a project from its right-click menu. Its chats leave the list and get a page.
    press(chatBox("o1"));
    history();
    press(head("category:Harbor"), SDL_BUTTON_RIGHT);
    assert(view->menuSection == "category:Harbor" && entry("project").w && !entry("sub:project").w);
    draw("group-menu");
    press(entry("project"));
    assert(view->form.open && view->form.kind == "project" && view->form.fields[0].value == "Harbor");
    press(find(Native::ProjectArt + 4));
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(150), draw("form-" + to_string(look));
    press(find(Native::FormSubmit));
    assert(!view->form.open && view->owned("category:Harbor") && view->projects[0].art == 4);
    draw("created");
    assert(!head("category:Harbor").w && !chatBox("l1").w && head("category:Clanker Center").w && view->rosterCount() == "4 conversations");
    assert(view->unreadHere(true) == 1 && view->unreadHere(false) == 0);
    // The title belongs to the project alone: changing it leaves the groups of OpenClaw as they are.
    view->openProjectForm("category:Clanker Center");
    view->form.picture = argv[1];
    draw();
    type(" 2");
    view->chat.queue.clear();
    press(find(Native::FormSubmit));
    assert(view->projects[1].title == "Clanker Center 2" && view->projects[1].home == "category:Clanker Center" && !view->chat.queue.contains("rename") && view->projects[1].picture.starts_with(argv[2]));
    view->toast = {};
    // The preferences of 0.18, where a project was a group, are still read.
    {
        view->poll();
        Json old{{"collapsed", Json::array()}, {"projects", {{{"group", "category:Harbor"}, {"picture", ""}, {"art", 4}, {"groups", {"category:Clanker Center"}}}}}};
        const string path = string(argv[2]) + "workspace.json", now = [&] { auto *d = static_cast<char *>(SDL_LoadFile(path.c_str(), nullptr)); string v = d; SDL_free(d); return v; }();
        const string text = old.dump();
        SDL_SaveFile(path.c_str(), text.data(), text.size());
        launch(), rest(60);
        assert(view->projects.size() == 1 && view->projects[0].title == "Harbor" && view->projects[0].holds("category:Harbor") && view->projects[0].art == 4);
        // Groups that 0.19 made in OpenClaw look the same at once and are joined to the project's group.
        assert(view->projects[0].groups.size() == 1 && view->projects[0].groups[0].from == "category:Clanker Center" && view->chat.find(key("c1"))->section == view->projects[0].groups[0].id);
        view->chat.queue.clear(), view->pollPlaces();
        assert(view->chat.queue.contains("\"absorb\"") && view->placed[key("c1")] == view->projects[0].groups[0].id);
        SDL_RemovePath((string(argv[2]) + "project-groups.json").c_str());
        SDL_SaveFile(path.c_str(), now.data(), now.size());
        launch(), rest(60);
        assert(view->projects.size() == 2);
        press(chatBox("o1")), history();
    }
    const string harbor = pid("Harbor"), center = pid("Clanker Center 2");

    // The page is an overview. A project opens as chats hanging from the sidebar.
    draw();
    press(find(Page + Native::ProjectsPage));
    assert(s.page == Native::ProjectsPage && !view->inProject() && card(harbor).w && !view->chatOn());
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(150), draw("overview-" + to_string(look));
    press(card(harbor), SDL_BUTTON_RIGHT);
    draw();
    assert(entry("project-drop").w && entry("project-group").w && !entry("group-new").w && !entry("group-delete").w);
    draw("project-menu");
    view->closeOverlays();
    draw();
    const int before = view->edge();
    press(card(harbor));
    rest(400);
    assert(view->inProject() && view->chat.key == key("l1") && view->edge() > before + 200);
    history();
    assert(chatBox("l1").w && chatBox("l3").w && !chatBox("o1").w && !chatBox("c1").w && card(center).w);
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
    view->runMenu("child"); // Made inside a project, it stays in the project.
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
    // Groups inside the project exist only here: in OpenClaw every chat of the project stays in its one group.
    auto gid = [&](const string &project, const string &name) { for (auto &g : view->projectBy(project)->groups) if (g.name == name) return g.id; return string{"-"}; };
    auto names = [&](const string &project) { std::vector<string> v; for (auto &g : view->projectBy(project)->groups) v.push_back(g.name); return v; };
    draw();
    view->chat.queue.clear();
    press(find(Native::ProjectGroupNew));
    assert(view->form.open && view->form.kind == "project-group");
    type("Shaders");
    press(find(Native::FormSubmit));
    draw();
    const string shaders = gid(harbor, "Shaders");
    assert(!view->form.open && head(shaders).w && view->chat.queue.empty());
    press(find(Native::ProjectGroupNew));
    type("Shaders"); // One of each name in a project
    press(find(Native::FormSubmit));
    assert(view->form.open && !view->form.error.empty());
    view->closeOverlays(), draw();
    press(chatBox("l2"), SDL_BUTTON_RIGHT);
    rest(60);
    view->runMenu("sub:group"), draw();
    assert(entry("group:" + shaders).w);
    press(entry("group:" + shaders));
    draw();
    assert(view->chat.queue.empty() && chatBox("l2").x > chatBox("l1").x && chatBox("l3").x > chatBox("l2").x); // Its child goes along.
    for (auto &v : rows) if (v["title"] == "Market stalls") v["section"] = "pinned", v["category"] = "Harbor"; // Pinned stays in the project.
    list(), rest(60);
    assert(view->chat.find(key("l2"))->section == shaders && view->chat.find(key("l3"))->section == shaders && chatBox("l4").w);
    // A new chat made in the group is created in the project's group of OpenClaw and appears here.
    for (size_t k = 0; k < view->chat.sections.size(); ++k) if (view->chat.sections[k].id == shaders) press(find(Native::ChatSectionNew + int(k)));
    assert(view->chat.queue.contains("\"category\":\"Harbor\"") && view->birth == shaders);
    rows.push_back(row("l5", "Caustics", "category:Harbor", 1));
    list(), view->chat.receive({{"type", "created"}, {"key", key("l5")}}), view->pollPlaces(), draw();
    assert(view->chat.find(key("l5"))->section == shaders);
    rows.erase(rows.size() - 1), view->placed.erase(key("l5")), list();
    press(chatBox("l1")), history(), draw();
    // A group of Conversations joins the project: its chats move into the one group, and the emptied one goes.
    groups.push_back({{"id", "category:Sounds"}, {"title", "Sounds"}});
    rows.push_back(row("n1", "Wind loops", "category:Sounds", 70));
    list(), rest(60);
    press(card(harbor), SDL_BUTTON_RIGHT);
    rest(60);
    view->runMenu("sub:add"), draw();
    assert(entry("take:category:Sounds").w && !entry("take:category:Harbor").w);
    draw("project-add-group");
    press(entry("take:category:Sounds"));
    draw();
    const string sounds = gid(harbor, "Sounds");
    assert(head(sounds).w && chatBox("n1").w);
    view->chat.queue.clear(), view->pollPlaces();
    assert(view->chat.queue.contains("\"absorb\"") && view->chat.queue.contains("\"name\":\"Sounds\"") && view->chat.queue.contains("\"category\":\"Harbor\""));
    rows.back()["section"] = "category:Harbor", groups.erase(groups.size() - 1), list(), draw();
    assert(chatBox("n1").w && view->chat.find(key("n1"))->section == sounds); // Also before the answer
    view->absorbEvent({{"type", "absorbed"}, {"name", "Sounds"}, {"keys", {key("n1"), key("old")}}});
    assert(view->placed[key("old")] == sounds && view->subOf(sounds)->from.empty());
    view->chat.queue.clear(), view->pollPlaces();
    assert(view->chat.queue.empty());
    { // Dragging changes the order of groups, and moves one to another project.
        auto mouse = [&](SDL_EventType t, float x, float y) { SDL_Event e{}; e.type = t, e.button.button = SDL_BUTTON_LEFT, e.button.x = x, e.button.y = y, view->event(e); };
        auto drag = [&](Box a, auto to) {
            mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, a.x + 60, a.y + 15);
            move(a.x + 60, a.y + 30), draw(), draw();
            const Box b = to();
            assert(b.w);
            move(b.x + 60, b.y + 4), draw();
            assert(view->carry.on && view->carry.valid);
            mouse(SDL_EVENT_MOUSE_BUTTON_UP, b.x + 60, b.y + 4), draw();
        };
        drag(head(sounds), [&] { return head(shaders); });
        assert(names(harbor) == (std::vector<string>{"Sounds", "Shaders"}) && view->chat.queue.empty());
        drag(head(sounds), [&] { return card(center); }); // Another project is another group in OpenClaw.
        assert(names(harbor) == std::vector<string>{"Shaders"} && names(center) == std::vector<string>{"Sounds"});
        assert(view->chat.queue.contains("\"place\"") && view->chat.queue.contains("\"category\":\"Clanker Center\"") && view->chat.queue.contains(key("old")));
        rows.back()["section"] = "category:Clanker Center", list(), draw();
        assert(view->chat.find(key("n1"))->section == sounds);
    }
    press(head(shaders), SDL_BUTTON_RIGHT);
    rest(60);
    assert(entry("project-leave").w && entry("sub:project").w && entry("group-delete").w && !entry("project").w && !entry("defaults").w);
    draw("subgroup-menu");
    view->closeOverlays();
    draw();
    // Something made in the chat is attached to the project and starts from the tree.
    const string page = string(argv[2]) + "wave.html";
    SDL_SaveFile(page.c_str(), "<h1>Wave</h1>", 13);
    view->chat.messages.push_back({"m9", "The demo is ready.", false, {{"The demo is ready. It opens in the browser as well.", {}, false}, {"", {"local:" + page, "wave.html", "text/html", false, 0, 0, 1300, false}, true}}});
    view->chat.messages.back().parts[1].media.doc = true;
    view->chat.revision++;
    view->panelMode = 2;
    draw();
    Box button9{};
    for (size_t i = 0; i < view->hitAttach.size(); ++i) if (view->hitAttach[i] == "local:" + page) button9 = find(Native::PinFile + int(i));
    assert(button9.w);
    move(-1, -1), rest(150), draw("attach");
    view->chat.queue.clear();
    press(button9);
    assert(view->chat.queue.contains("\"attach\"") && view->chat.queue.contains(harbor));
    view->chat.receive({{"type", "attached"}, {"id", "local:" + page}, {"to", harbor}, {"path", page}, {"name", "wave.html"}, {"view", "html"}});
    view->chat.receive({{"type", "attached"}, {"id", "local:/x/Lagoon.x86_64"}, {"to", harbor}, {"path", "/x/Lagoon.x86_64"}, {"name", "Lagoon.x86_64"}, {"view", "app"}});
    draw();
    assert(view->attached("local:" + page) && pin(page).w && pin(page).y > find(Native::ChatNew).y && pin(page).y < card(harbor).y);
    view->toast = {};
    move(-1, -1);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(200), draw("project-full-" + to_string(look));
    view->chat.queue.clear();
    press(pin(page));
    assert(view->chat.doc.open && view->chat.doc.id == "local:" + page && view->chat.queue.contains("\"pins\"") && view->panelWidth(1200) > 0);
    view->chat.closeDoc(), view->panelDoc = false, view->panelMode = 0;
    draw();
    view->chat.receive({{"type", "pins"}, {"items", {{{"path", "/x/Lagoon.x86_64"}, {"lost", true}, {"view", "none"}}}}});
    press(pin("/x/Lagoon.x86_64"));
    assert(!view->chat.doc.open && view->toast.text.contains("no longer"));
    press(pin("/x/Lagoon.x86_64"), SDL_BUTTON_RIGHT);
    assert(entry("pin-rename").w);
    press(entry("pin-drop"));
    draw();
    assert(!pin("/x/Lagoon.x86_64").w && pin(page).w);
    view->toast = {};
    // Another project in the tree opens that project. The row in the menu goes back to the overview.
    press(card(center));
    draw();
    assert(view->project == center && view->chat.key == key("c1") && !pin(page).w);
    history();
    press(find(Page + 1)); // Conversations brings back its own chat.
    draw();
    assert(s.page == 1 && view->chat.key == key("o1") && view->edge() == s.side());
    history();
    press(find(Page + Native::ProjectsPage));
    assert(!view->inProject());
    // An empty project of its own, not made from any group.
    view->chat.queue.clear();
    press(find(Native::ProjectNew));
    type("Fluid Lab");
    press(find(Native::FormSubmit));
    rest(400);
    assert(view->inProject() && view->nowProject()->title == "Fluid Lab" && view->chat.queue.contains("\"create\"") && view->chat.key.empty());
    draw("project-empty");
    view->chat.queue.clear();
    press(find(Native::ChatNew));
    assert(view->chat.queue.contains("\"category\":\"Fluid Lab\""));
    view->chat.creating = false;
    press(card(pid("Fluid Lab")), SDL_BUTTON_RIGHT);
    press(entry("project-drop"));
    assert(view->confirm.open);
    view->confirm.shown = 0;
    draw();
    press(find(Native::ChatConfirm));
    assert(view->projects.size() == 2 && !view->inProject());
    view->toast = {};
    draw();
    press(card(center));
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
    assert(view->project == harbor && !s.modal);
    history();
    view->goTo(key("o2"));
    draw();
    assert(s.page == 1 && view->chat.key == key("o2"));
    history();

    // All of it comes back after closing. A project can return to Conversations with its chats.
    view->poll();
    launch();
    rest(60);
    assert(view->projects.size() == 2 && view->projects[0].art == 4 && view->projects[0].pins.size() == 1 && view->projects[0].groups.size() == 1 && SDL_GetPathInfo(view->projects[1].picture.c_str(), nullptr));
    const string photo = view->projects[1].picture;
    s.page = 0;
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(120), draw("home-" + to_string(look));
    view->moveGroup(gid(center, "Sounds"), ""); // Out of the project it has to be a group of OpenClaw again.
    assert(view->chat.queue.contains("\"create\"") && view->chat.queue.contains("\"value\":\"Sounds\""));
    rows.back()["section"] = "category:Sounds", groups.push_back({{"id", "category:Sounds"}, {"title", "Sounds"}}), list();
    view->dropProject(center);
    s.page = 1;
    draw();
    assert(head("category:Clanker Center").w && head("category:Sounds").w && !SDL_GetPathInfo(photo.c_str(), nullptr));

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
    // Study: a subject becomes topics, topics become days, and a day is a lesson with a test.
    view->fontPick = 0, view->useFont();
    s.theme = State::Ascii;
    view->learningOpen = true;
    rest(300);
    view->chat.course = [&](const Json &e) { view->courseEvent(e); };
    press(find(Page + Native::CoursePage));
    assert(s.page == Native::CoursePage && !view->inCourse());
    draw("study-empty");
    press(find(Native::CourseNew));
    type("C++");
    assert(view->chat.queue.contains("\"models\""));
    Json many = Json::array();
    for (const char *name : {"Opus 5.5", "Opus 5.6", "Sonnet 5.6", "Haiku 5.5", "Fable 5.2", "Fable 5", "Opus 5", "Sonnet 5"}) many.push_back({{"id", string("anthropic/") + name}, {"name", name}, {"provider", "Anthropic"}});
    view->chat.receive({{"type", "models"}, {"first", "Opus 5.5"}, {"items", many}});
    draw("study-form");
    press(find(Native::CourseModel)); // The default is what a new chat gets; any other can be chosen.
    assert(view->form.list && find(Native::CourseModelPick + 2).w && !find(Native::CourseModelPick + 8).w);
    { SDL_Event e{}; e.type = SDL_EVENT_MOUSE_WHEEL, e.wheel.y = -9, view->event(e), draw(); }
    assert(find(Native::CourseModelPick + 8).w);
    { SDL_Event e{}; e.type = SDL_EVENT_MOUSE_WHEEL, e.wheel.y = 9, view->event(e), draw(); }
    draw("study-models");
    press(find(Native::CourseModelPick + 2));
    assert(!view->form.list && view->form.model == "anthropic/Opus 5.6");
    view->chat.queue.clear();
    press(find(Native::FormSubmit));
    assert(view->chat.queue.contains("\"course-new\"") && view->chat.queue.contains("\"C++\"") && view->chat.queue.contains("anthropic/Opus 5.6"));
    const string id = view->courseId, talk = key("t1");
    Json one{{"id", id}, {"folder", "/x"}, {"subject", "C++"}, {"note", ""}, {"chat", ""}, {"model", "anthropic/Opus 5.6"}, {"created", 1}, {"start", ""}, {"span", ""}, {"week", 5}, {"minutes", 40}, {"off", Json::array()}, {"error", ""}, {"title", "C++"}, {"summary", ""}, {"topics", Json::array()}, {"recommend", {{"span", ""}, {"why", ""}}}, {"days", Json::array()}};
    auto tell = [&] { view->chat.receive({{"type", "courses"}, {"today", "2027-01-06"}, {"items", {one}}}); };
    tell();
    view->chat.receive({{"type", "course-prompt"}, {"id", id}, {"text", "C++ please"}});
    view->chat.queue.clear();
    rest(400);
    assert(view->inCourse() && view->courseBusy() && view->chat.key.empty()); // No other chat shows here.
    view->pollCourse(); // Asks for a conversation of its own, then says it there.
    assert(view->courseMaking == id && view->chat.queue.contains("Study: C++") && view->chat.queue.contains("\"category\":\"Study\"") && view->chat.queue.contains("\"model\":\"anthropic/Opus 5.6\""));
    rows.push_back(row("t1", "Study: C++", "ungrouped", 0));
    list();
    view->chat.receive({{"type", "created"}, {"key", talk}});
    view->pollCourse();
    draw();
    assert(view->courseNow()->chat == talk && view->chat.key == talk && view->chat.queue.contains("\"course-chat\""));
    one["chat"] = talk;
    view->chat.receive({{"type", "history"}, {"key", talk}, {"id", "sid"}, {"older", false}, {"reset", true}, {"more", false}, {"model", "Opus 5.6"}, {"disabled", false}, {"active", false}, {"started", 0}, {"canStop", false}, {"messages", Json::array()}});
    view->pollCourse();
    assert(view->chat.pending == talk && view->chat.submitted == "C++ please" && view->courseAsks.empty());
    view->chat.receive({{"type", "accepted"}, {"key", talk}, {"canStop", true}});
    rest(60), draw("study-topics-busy");
    auto say = [&](Json m, bool active) { view->chat.receive({{"type", "history"}, {"key", talk}, {"id", "sid"}, {"older", false}, {"reset", true}, {"more", false}, {"model", "Opus 5.6"}, {"disabled", false}, {"active", active}, {"started", 0}, {"canStop", false}, {"messages", m}}); };
    Json words = Json::array({{{"id", "a"}, {"text", "C++ please"}, {"user", true}}, {{"id", "b"}, {"text", "I separated C++ into six topics, from types to templates. Untick what you know already, then choose the time."}, {"user", false}}});
    say(words, false);
    one["title"] = "C++ from zero", one["summary"] = "From the first program to writing your own templates, with small exercises for games along the way.";
    one["topics"] = {{{"id", "a"}, {"title", "Types and variables"}, {"why", "Everything else stands on how values are stored."}, {"hours", 2}}, {{"id", "b"}, {"title", "Functions and scope"}, {"why", "Splitting work into small pieces keeps programs readable."}, {"hours", 3}}, {{"id", "c"}, {"title", "Pointers and references"}, {"why", "They explain how memory is shared, and where most early mistakes come from."}, {"hours", 5}}, {{"id", "d"}, {"title", "Classes and lifetime"}, {"why", "Objects that clean up after themselves are the heart of modern C++."}, {"hours", 6}}, {{"id", "e"}, {"title", "Smart pointers"}, {"why", "Ownership becomes visible in the type."}, {"hours", 3}}, {{"id", "f"}, {"title", "Templates"}, {"why", "One piece of code for many types."}, {"hours", 4.5}}};
    one["recommend"] = {{"span", "month"}, {"why", "About 24 hours of work fits four weeks with room for review."}};
    tell();
    // The time it takes follows the days a week, the time a day and the topics that stay.
    assert(view->planSpan == 3 && view->needOf(*view->courseNow()).label == "9 weeks"); // 23.5 h and reviews are 41 sessions of 40 min, five a week
    draw();
    press(find(Native::CourseWeek + 2)), press(find(Native::CourseMinutes + 2));
    assert(view->needOf(*view->courseNow()).label == "4 weeks" && !view->planWords(*view->courseNow(), view->needOf(*view->courseNow())).second);
    press(find(Native::CourseSpan)); // A week cannot hold it, and that is said.
    assert(view->planWords(*view->courseNow(), view->needOf(*view->courseNow())).second);
    move(-1, -1), draw("study-short");
    press(find(Native::CourseSpan + 3));
    press(find(Native::CourseWeek + 1)), press(find(Native::CourseMinutes + 1));
    auto topic = [&](const string &what) { for (size_t i = 0; i < view->hitTopics.size(); ++i) if (view->hitTopics[i] == what) return find(Native::CourseTopic + int(i)); return Box{}; };
    move(-1, -1), draw();
    view->chat.queue.clear();
    press(topic("a"));
    assert(view->chat.queue.contains("\"course-topic\"") && view->courseNow()->off.contains("a"));
    one["off"] = {"a"}, tell();
    press(find(Native::CourseSpan + 2)), press(find(Native::CourseSpan + 1)), press(find(Native::CourseWeek));
    assert(view->planSpan == 1 && view->planWeek == 3);
    move(-1, -1);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(200), draw("study-topics-" + to_string(look));
    view->chat.queue.clear();
    press(find(Native::CourseMake));
    assert(view->chat.queue.contains("\"month\"") && view->chat.queue.contains("\"week\":3") && view->chat.queue.contains(view->datePlus(0)));
    // The plan arrives and today's day opens by itself.
    const char *titles[] = {"What a function is", "Parameters and copies", "What a pointer holds", "References", "Pointers and arrays", "Review: functions and pointers", "Your first class"}, *dates[] = {"2027-01-04", "2027-01-05", "2027-01-06", "2027-01-08", "2027-01-11", "2027-01-13", "2027-01-15"};
    for (int i = 0; i < 7; ++i) one["days"].push_back({{"n", i + 1}, {"date", dates[i]}, {"title", titles[i]}, {"topics", {i < 2 ? "b" : "c"}}, {"goals", {"Read an address with &", "Follow a pointer with *"}}, {"review", i == 5}, {"ready", i < 3}, {"done", i < 2}, {"score", i < 2 ? 4 : 0}, {"total", i < 2 ? 5 : 0}});
    tell();
    assert(view->courseDay == 3);
    Json test = {{{"q", "What does `&x` give?"}, {"options", {"The value of x", "The address of x", "A copy of x"}}, {"answer", 1}, {"why", "`&` asks where something lives, not what it holds."}},
                 {{"q", "What does this print?\n```cpp\nint x = 4;\nint *p = &x;\n*p = 9;\nstd::cout << x;\n```"}, {"options", {"`4`", "`9`", "An address"}}, {"answer", 1}, {"why", "`*p` is x itself."}}};
    Json day{{"type", "course-day"}, {"id", id}, {"day", 3}, {"ready", true}, {"lesson", "## Where a value lives\nEvery variable has a place in memory. `&x` asks for that place, and a **pointer** is a variable that keeps it.\n```cpp\nint lives = 3;\nint *p = &lives;   // p holds the address\n*p = 2;            // lives is 2 now\n```\nReading or writing through `*p` reaches the original, not a copy."}, {"test", test}, {"answers", Json::array()}, {"error", ""}};
    view->chat.receive(day);
    draw();
    auto choice = [&](int q, int k) { return find(Native::CourseOption + q * 8 + k); };
    assert(choice(0, 1).w && !find(Native::CourseCheck).w); // Every question first
    move(-1, -1);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(200), draw("study-day-" + to_string(look));
    press(choice(0, 1));
    view->courseScroll = 9999, draw(), draw();
    press(choice(1, 0));
    view->chat.receive(day); // The same day again keeps the choices.
    assert(view->lesson.picks == (std::vector<int>{1, 0}));
    draw(), draw();
    view->chat.queue.clear();
    press(find(Native::CourseCheck));
    assert(view->chat.queue.contains("\"answers\":[1,0]"));
    one["days"][2]["done"] = true, one["days"][2]["score"] = 1, one["days"][2]["total"] = 2, tell();
    day["answers"] = {1, 0}, view->chat.receive(day);
    view->courseScroll = 9999, draw(), draw();
    move(-1, -1);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(200), draw("study-checked-" + to_string(look));
    view->chat.queue.clear();
    press(choice(0, 0).w ? choice(0, 0) : find(Native::CourseMistakes));
    assert(view->chat.queue.contains("mistakes"));
    press(find(Native::CourseNext));
    assert(view->courseDay == 4);
    view->chat.receive({{"type", "course-day"}, {"id", id}, {"day", 4}, {"ready", false}, {"lesson", ""}, {"test", Json::array()}, {"answers", Json::array()}, {"error", ""}});
    draw("study-unprepared");
    press(find(Native::CoursePrepare));
    assert(view->chat.queue.contains("\"step\":\"day\""));
    // Its chat stays out of Conversations; opening it from elsewhere leads here. A small window shows one side at a time.
    assert(!view->listed(*view->chat.find(talk)));
    s.w = 1120, s.h = 780, rest(200);
    assert(view->courseSide.w == 0 && find(Native::CourseTalk).w);
    draw("study-small");
    press(find(Native::CourseTalk));
    assert(view->courseSide.w && view->chatOn() && find(Native::ChatSend).w == 0);
    press(find(Native::CourseTalk));
    assert(!view->courseSide.w);
    s.w = std::lround(W / k), s.h = std::lround(H / k);
    press(find(Page + 1));
    draw();
    assert(s.page == 1 && view->chat.key != talk && !chatBox("t1").w);
    history();
    view->goTo(talk);
    draw();
    assert(view->inCourse() && view->chat.key == talk);
    say(words, false);
    // Tasks: what Study and Anki ask for. Each topic has its own ball, the menu adds them up.
    view->chat.activity = [&](const Json &e) { view->activityEvent(e); };
    Json two = one;
    two["id"] = "s2", two["chat"] = "", two["title"] = "Japanese grammar";
    const char *when[] = {"2027-01-05", "2027-01-07", "2027-01-08", "2027-01-09", "2027-01-12", "2027-01-25"}, *what[] = {"Particles wa and ga", "Verb groups", "Te-form", "Counting things", "Review: particles", "Casual speech"};
    two["days"] = Json::array();
    for (int i = 0; i < 6; ++i) two["days"].push_back({{"n", i + 1}, {"date", when[i]}, {"title", what[i]}, {"topics", Json::array()}, {"goals", Json::array()}, {"review", i == 4}, {"ready", true}, {"done", false}, {"score", 0}, {"total", 0}});
    auto both = [&] { view->chat.receive({{"type", "courses"}, {"today", "2027-01-08"}, {"items", {one, two}}}); };
    both();
    view->study.due = 499, view->study.state = Native::Study::Idle;
    assert(view->tasksDue("s2") == 3 && view->tasksDue(id) == 1 && view->tasksDue("anki") == 1 && view->tasksDue() == 5);
    s.page = 0, rest(60);
    assert(s.tasks == 4 && s.summary().contains("499 reviews and 4 tasks"));
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(150), draw("tasks-home-" + to_string(look));
    s.theme = State::Ascii;
    press(find(Page + Native::TasksPage));
    rest(400);
    assert(view->onTasks() && !view->taskOpen && !view->inCourse());
    auto topicRow = [&](const string &id) { for (size_t i = 0; i < view->hitTaskTopics.size(); ++i) if (view->hitTaskTopics[i] == id) return find(Native::TaskTopic + int(i)); return Box{}; };
    auto taskRow = [&](const string &id) { for (size_t i = 0; i < view->hitTasks.size(); ++i) if (view->hitTasks[i] == id) return find(Native::TaskRow + int(i)); return Box{}; };
    auto dateBox = [&](const string &id) { for (size_t i = 0; i < view->hitTaskDates.size(); ++i) if (view->hitTaskDates[i] == id) return find(Native::TaskDate + int(i)); return Box{}; };
    assert(topicRow("s2").w && topicRow(id).w && topicRow("anki").w && taskRow("anki\n0").w && taskRow("s2\n1").w);
    move(-1, -1);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(200), draw("tasks-" + to_string(look));
    press(topicRow("s2"));
    assert(!taskRow("anki\n0").w && taskRow("s2\n3").w && find(Native::TaskResume).w);
    press(dateBox("2027-01-12")); // The calendar narrows the list to a day.
    assert(view->taskDate == "2027-01-12" && taskRow("s2\n5").w && !taskRow("s2\n3").w);
    draw("tasks-date");
    press(find(Native::TaskNextMonth));
    assert(!dateBox("2027-01-12").w && dateBox("2027-02-12").w);
    press(find(Native::TaskPrevMonth));
    press(topicRow(id));
    view->chat.queue.clear();
    press(taskRow(id + "\n4")); // Answered right here
    assert(view->onTasks() && view->taskOpen && view->inCourse() && view->courseDay == 4 && view->chat.queue.contains("\"course-day\""));
    draw();
    assert(view->chat.key == talk);
    day["day"] = 4, day["answers"] = Json::array(), view->chat.receive(day);
    rest(60), draw("tasks-answer");
    one["days"][3]["done"] = true, one["days"][3]["score"] = 2, one["days"][3]["total"] = 2, both();
    day["answers"] = {1, 1}, view->chat.receive(day), draw();
    assert(view->tasksDue() == 4 && view->tasksOf({}, true).size() == 1);
    press(find(Native::TaskBack));
    draw();
    assert(view->onTasks() && !view->taskOpen);
    s.w = 1120, s.h = 780, rest(200), draw("tasks-small");
    s.w = std::lround(W / k), s.h = std::lround(H / k);
    // The day is announced once.
    view->toast = {}, view->deeds.known = true, view->pollTasks();
    assert(view->toast.text == "4 tasks for today, 1 for tomorrow");
    view->toast = {}, view->pollTasks();
    assert(view->toast.text.empty());
    // In OpenClaw the chats of Study and Anki get groups; here nothing changes.
    view->study.chat = key("o2"), view->filed.clear(), view->chat.queue.clear();
    view->fileChats(), view->fileChats(), view->fileChats();
    assert(view->chat.queue.contains("\"category\":\"Study\"") && view->chat.queue.contains("\"category\":\"Anki\"") && view->filed.size() == 2);
    for (auto &v : rows) if (v["key"] == talk) v["section"] = "category:Study", v["category"] = "Study"; else if (v["key"] == key("o2")) v["section"] = "category:Anki", v["category"] = "Anki";
    groups.push_back({{"id", "category:Study"}, {"title", "Study"}}), groups.push_back({{"id", "category:Anki"}, {"title", "Anki"}});
    list();
    press(find(Page + 1)), draw(), history(), draw();
    assert(!head("category:Study").w && !head("category:Anki").w && chatBox("o2").w && !chatBox("t1").w);
    // The profile opens with a year of days.
    Json days = Json::array();
    for (int i = 0; i < 360; ++i) if (i < 6 || (i * 7919) % 11 < 4) days.push_back({{"date", view->dateAdd("2027-01-08", -i)}, {"study", i % 3 == 0}, {"reviews", i % 5 == 0}, {"cards", i % 4 ? (i * 37) % 160 + 1 : 0}});
    view->chat.receive({{"type", "activity"}, {"today", "2027-01-08"}, {"streak", 6}, {"best", 12}, {"total", 214}, {"active", 133}, {"days", days}, {"anki", {{"found", true}, {"fresh", true}, {"waiting", 499}}}});
    s.page = Native::ProfilePage;
    draw();
    move(view->mineBox.x + 700, view->mineBox.y + 170);
    draw();
    assert(view->usageHint.contains("\n"));
    move(-1, -1);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(200), draw("streak-" + to_string(look));
    for (int i = 0; i < 3; ++i) rest(450), draw("shimmer-" + to_string(i));
    press(find(Page + Native::CoursePage));
    assert(!view->inCourse());
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(200), draw("study-list-" + to_string(look));
    press(find(Native::CourseRow), SDL_BUTTON_RIGHT);
    press(entry("course-delete"));
    view->confirm.shown = 0, draw();
    view->chat.queue.clear();
    press(find(Native::ChatConfirm));
    assert(view->chat.queue.contains("\"course-delete\"") && view->chat.queue.contains(id));
    puts("OK: folded groups, projects from groups, photo and effects, overview, tree, chats, drag, panel, search, relaunch, corner menu, settings, fonts, groups and apps in projects, study, tasks, streak");
    view.reset();
    SDL_DestroyTexture(canvas);
    SDL_DestroyRenderer(r);
    releaseModelDevice();
    SDL_DestroyWindow(w);
    SDL_Quit();
}
