// Test-only access to the native widget tree. Never issue a live send or create.
#include "ui.cpp"
#include <cassert>
#include <cstdio>
int main(int argc, char **argv) {
    assert(SDL_Init(SDL_INIT_VIDEO));
    auto w = SDL_CreateWindow("Chat UI check", 1320, 840, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    State s;
    s.live = true;
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    auto draw = [&](const char *preview = nullptr) {
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
        SDL_RenderClear(r);
        view->draw();
        if (preview) {
            auto shot = SDL_RenderReadPixels(r, nullptr);
            assert(shot && SDL_SavePNG(shot, preview));
            SDL_DestroySurface(shot);
        }
        SDL_RenderPresent(r);
    };
    auto wait = [&](auto ready) {
        auto t = SDL_GetTicks();
        while (!ready() && SDL_GetTicks() - t < 18000) {
            view->poll();
            SDL_Delay(20);
        }
        if (!ready()) {
            fprintf(stderr, "Status: %s\n", chat.notice.c_str());
            abort();
        }
        draw();
    };
    auto click = [&](int x, int y) {
        SDL_Event e{};
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = x;
        e.button.y = y;
        for (auto t : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
            e.type = t;
            view->event(e);
        }
        e.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
        view->event(e);
        draw();
    };
    auto clickAction = [&](int action) {
        for (auto &[box, a] : view->hits)
            if (a == action && box.w > 0 && box.h > 0)
                return click(box.x + box.w / 2, box.y + box.h / 2);
        fprintf(stderr, "No visible target %d\n", action);
        abort();
    };
    if (argc == 2) {
        draw();
        wait([&] { return chat.online && !chat.rows.empty(); });
        printf("OK: live list, %zu web sessions\n", chat.rows.size());
        size_t placed = 0;
        for (auto &section : chat.sections) {
            auto n = std::count_if(chat.rows.begin(), chat.rows.end(), [&](auto &v) { return v.section == section.id; });
            printf("  %s: %zd\n", section.title.c_str(), n);
            placed += n;
        }
        assert(placed == chat.rows.size());
        click(94, 167);
        assert(s.page == 1);
        auto row =
            std::find_if(chat.rows.begin(), chat.rows.end(), [&](auto &v) { return v.key == argv[1]; });
        assert(row != chat.rows.end());
        chat.reveal = argv[1];
        draw();
        clickAction(Native::ChatRow + int(row - chat.rows.begin()));
        wait([&] { return chat.key == argv[1] && !chat.loading && !chat.messages.empty(); });
        assert(view->wantsText());
        auto n = chat.messages.size();
        printf("OK: live messages=%zu, scrollPx=%d, history=%d\n", n, chat.maxScroll, chat.more);
        if (chat.active) {
            assert(view->animated() && chat.since > 0);
            printf("OK: live run, elapsed %s\n", Native::elapsed(chat.now() - chat.since).c_str());
        }
        if (chat.more) {
            clickAction(Native::ChatOlder);
            wait([&] { return !chat.fetching && chat.messages.size() > n; });
            printf("OK: backfill=%zu\n", chat.messages.size() - n);
        }
        SDL_Event e{};
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.text = "Olá, ação 123";
        view->event(e);
        draw();
        assert(chat.draft().text == "Olá, ação 123");
        e = {};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = SDLK_RETURN;
        e.key.mod = SDL_KMOD_SHIFT;
        view->event(e);
        assert(chat.draft().text.ends_with("\n"));
        s.act(Search);
        draw();
        assert(!view->wantsText());
        click(940, 40);
        assert(!s.jupiter && s.modal == Search);
        s.act(Close);
        draw();
        click(940, 40);
        assert(s.jupiter && chat.draft().text == "Olá, ação 123\n");
        s.act(Page);
        draw();
        assert(!view->wantsText());
        s.act(Page + 1);
        draw();
        assert(view->wantsText());
        assert(chat.queue.empty() && chat.pending.empty());
        puts("OK: input, modal isolation, draft and theme");
    } else {
        chat.started = chat.online = chat.write = true;
        chat.disabled = false;
        s.page = 1;
        for (auto title : {"Clanker Center", "Glass and light", "Project notes", "C++ study plan",
                           "Vulkan playground", "Material library"}) {
            int i = chat.rows.size();
            chat.rows.push_back({to_string(i), title, "OpenClaw", "main", false, false,
                                 (long long)std::time(nullptr) * 1000 - i * 3760000LL,
                                 i == 0 || i == 2 ? "category:Clanker Center" : i == 4 ? "category:Harbor" : "ungrouped"});
        }
        chat.sections = {{"category:Harbor", "Harbor"}, {"category:Clanker Center", "Clanker Center"},
                         {"category:Ideas", "Ideas"}, {"ungrouped", "Other"}};
        chat.rows[4].active = true;
        chat.key = "0";
        chat.sessionId = "demo";
        chat.focused = true;
        chat.model = "OpenClaw";
        chat.messages = {
            {"1", "Compare the two visual directions for Clanker Center.", true},
            {"2",
             "PSO uses cut corners and a silver-violet palette. Jupiter pairs soft glass with a green aurora "
             "and a serif headline.\n\nSwitch themes beside Search to compare them without leaving this "
             "conversation.\n\n## References\n- Guide: [SDL3 documentation](https://wiki.libsdl.org/SDL3/FrontPage)\n"
             "- Artwork: https://www.jpl.nasa.gov/galleries/visions-of-the-future/.\n"
             "1. **Bold**, `inline code` and [a local file](file:///etc/passwd)\n```cpp\nauto claw = wave();\n```",
             false},
            {"3", "Can I keep my draft while I switch?", true},
            {"4", "Yes. Each conversation keeps its own draft while this window is open.", false}};
        chat.messages.push_back({"5", "Great, now tidy up the sidebar.", true});
        chat.active = true;
        chat.since = chat.now() - 73000;
        view->fixedTick = 24000 + 240;
        draw("build/gateway-check/chat-pso.png");
        assert(view->animated());
        std::vector<string> opened;
        view->openLink = [&](const string &url) { opened.push_back(url); return true; };
        auto links = view->hitLinks;
        assert(std::count(links.begin(), links.end(), "https://wiki.libsdl.org/SDL3/FrontPage") == 1);
        assert(std::count(links.begin(), links.end(), "https://www.jpl.nasa.gov/galleries/visions-of-the-future/") == 1);
        assert(std::none_of(links.begin(), links.end(), [](auto &u) { return u.starts_with("file"); }));
        clickAction(Native::ChatLink);
        assert(opened == std::vector<string>{links[0]});
        // A target that changes between press and release must not fire.
        view->pressedKey = "https://other.example/";
        view->activate(Native::ChatLink);
        assert(opened.size() == 1);
        auto has = [&](int a) { return std::any_of(view->hits.begin(), view->hits.end(), [&](auto &h) { return h.second == a; }); };
        assert(has(Native::ChatRow) && has(Native::ChatRow + 2));
        clickAction(Native::ChatSection + 1);
        assert(!has(Native::ChatRow) && !has(Native::ChatRow + 2) && has(Native::ChatRow + 1));
        clickAction(Native::ChatSection + 1);
        assert(has(Native::ChatRow));
        for (auto [ms, name] : {std::pair{0, "0s"}, {73000, "1m 13s"}, {3720000, "1h 02m"}})
            assert(Native::elapsed(ms) == name);
        for (int i = 0; i < 24; ++i) {
            view->fixedTick = 24000 + i * 50;
            draw(("build/gateway-check/claw-" + to_string(100 + i) + ".png").c_str());
        }
        view->fixedTick = 24000 + 240;
        s.jupiter = true;
        draw("build/gateway-check/chat-jupiter.png");
        chat.active = false;
        chat.rows[4].active = false;
        draw();
        assert(!view->animated());
        chat.draft().text = "Olá!";
        chat.draft().caret = 5;
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = SDLK_RETURN;
        view->event(e);
        assert(chat.pending == "0");
        chat.receive({{"type", "accepted"}, {"key", "0"}, {"canStop", true}});
        assert(chat.draft().text.empty());
        chat.receive({{"type", "stream"}, {"key", "0"}, {"text", "Resposta parcial"}});
        draw();
        assert(chat.stream == "Resposta parcial");
        chat.receive({{"type", "offline"}});
        assert(!chat.sendable());
        draw();
        puts("OK: simulated send/stream/offline and safe fixture previews");
    }
    view.reset();
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(w);
    SDL_Quit();
}
