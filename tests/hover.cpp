// Hover and search: highlights ease instead of blinking, stay inside their control, and dialogs isolate what is behind.
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
using Shot = std::shared_ptr<SDL_Surface>;
int main() {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    assert(SDL_Init(SDL_INIT_VIDEO));
    auto w = SDL_CreateWindow("Hover check", 1320, 840, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    State s;
    s.live = true;
    s.page = 1;
    s.paused = true;
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    chat.started = chat.online = chat.write = chat.talk = true;
    chat.disabled = false;
    for (auto title : {"Clanker Center", "Glass and light", "Notas de São Paulo", "C++ study plan", "Vulkan playground", "Material library"}) {
        int i = chat.rows.size();
        chat.rows.push_back({to_string(i), title, "OpenClaw", "main", false, false, Conversations::now() - i * 3700000LL, i < 3 ? "category:Clanker Center" : "ungrouped"});
    }
    chat.sections = {{"category:Clanker Center", "Clanker Center"}, {"ungrouped", "Other"}};
    chat.key = "0";
    chat.sessionId = "x";
    chat.messages = {{"q", "Hello", true}, {"a", "Hi there.", false}};
    view->fixedTick = 1000;
    auto paint = [&](int ms) {
        view->fixedTick += ms;
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
        SDL_RenderClear(r);
        view->draw();
    };
    auto shot = [&](int ms, SDL_Rect area) {
        paint(ms);
        auto out = SDL_RenderReadPixels(r, &area);
        assert(out);
        Shot image(SDL_ConvertSurface(out, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
        SDL_DestroySurface(out);
        SDL_RenderPresent(r);
        return image;
    };
    auto settle = [&] {
        for (int i = 0; i < 25; ++i) paint(40), SDL_RenderPresent(r);
        assert(!view->easing);
    };
    auto move = [&](float x, float y) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = x, e.motion.y = y;
        if (s.modal != Search || !view->searchInput(e)) view->event(e);
    };
    auto press = [&](float x, float y) {
        SDL_Event e{};
        e.button.button = SDL_BUTTON_LEFT, e.button.x = x, e.button.y = y;
        for (auto t : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) e.type = t, view->event(e);
    };
    auto box = [&](int action) {
        for (auto &[b, a] : view->hits)
            if (a == action) return b;
        fprintf(stderr, "No target %d\n", action);
        abort();
    };
    auto change = [](const Shot &a, const Shot &b, SDL_Rect in) { // Largest and total change of any channel
        int most = 0;
        long sum = 0;
        for (int y = in.y; y < in.y + in.h; ++y)
            for (int x = in.x; x < in.x + in.w; ++x)
                for (int c = 0; c < 3; ++c) {
                    int d = std::abs(int(static_cast<Uint8 *>(a->pixels)[y * a->pitch + x * 4 + c]) - int(static_cast<Uint8 *>(b->pixels)[y * b->pitch + x * 4 + c]));
                    most = std::max(most, d);
                    sum += d;
                }
        return std::pair{most, sum};
    };
    auto rectOf = [](Box b) { return SDL_Rect{b.x, b.y, b.w, b.h}; };
    const SDL_Rect all{0, 0, 1320, 840};
    std::filesystem::create_directories("build/style-check");
    for (int look = 0; look < State::Looks; ++look) {
        s.theme = look;
        move(-1, -1);
        settle();
        const Box row = box(Native::ChatRow + 1), next = box(Native::ChatRow + 2), head = box(Native::ChatSection), plus = box(Native::ChatSectionNew), attach = box(Native::ChatAttach);
        const auto rest = shot(0, all);
        // Entering a row at 165 frames per second: small steps up to a clearly visible highlight.
        move(row.x + 150, row.y + row.h / 2);
        auto before = rest;
        long largest = 0;
        for (int i = 0; i < 26; ++i) {
            auto now = shot(6, all);
            largest = std::max(largest, change(before, now, rectOf(row)).second);
            before = now;
        }
        settle();
        const auto lit = shot(0, all);
        const long full = change(rest, lit, rectOf(row)).second;
        assert(full > row.w * row.h && largest < full * 22 / 100);
        // The neighbour keeps every pixel of its text; only the soft pointer light may reach it.
        const auto [spill, _] = change(rest, lit, {next.x + 8, next.y + 8, next.w - 16, next.h - 16});
        assert(spill < 14);
        // Racing across everything never flashes: no frame changes as much as one full highlight.
        long worst = 0;
        before = lit;
        for (int i = 0; i < 45; ++i) {
            move(60 + (i * 97) % 480, 110 + (i * 61) % 460);
            auto now = shot(6, all);
            worst = std::max(worst, change(before, now, {250, 230, 320, 590}).second);
            before = now;
        }
        printf("%s: step %ld%% of a highlight, race %ld%%\n", State::lookName[look], largest * 100 / full, worst * 100 / full);
        assert(worst < full);
        // Add buttons: solid fill, and the header underneath stays at rest.
        for (Box b : {plus, attach}) {
            move(-1, -1);
            settle();
            const auto calm = shot(0, all);
            move(b.x + b.w / 2, b.y + b.h / 2);
            settle();
            const auto hot = shot(0, all);
            auto p = static_cast<Uint8 *>(hot->pixels) + (b.y + b.h / 2 - 9) * hot->pitch + (b.x + b.w / 2) * 4;
            assert(std::max({p[0], p[1], p[2]}) > 185); // Opaque light disc, not a veil
            if (b.x == plus.x) assert(change(calm, hot, {head.x + 90, head.y + 4, 90, head.h - 8}).first < 26);
        }
        move(plus.x + 13, plus.y + 13);
        settle();
        auto image = shot(0, all);
        SDL_SavePNG(image.get(), ("build/style-check/hover-" + to_string(look) + ".png").c_str());
        // Behind a dialog and behind search nothing reacts to the pointer.
        for (int modal : {Review, Search}) {
            move(-1, -1);
            settle();
            s.act(modal);
            for (int i = 0; i < 4; ++i) paint(0);
            const auto base = shot(0, all);
            for (auto [x, y] : {std::pair{90, 160}, {110, 250}, {400, 600}, {60, 800}}) {
                move(x, y);
                for (int i = 0; i < 3; ++i) paint(0);
                auto now = shot(0, all);
                assert(change(base, now, {0, 480, 330, 360}).first == 0);
                assert(SDL_GetCursor() == SDL_GetDefaultCursor());
            }
            assert(!view->wantsText());
            s.act(Close);
        }
    }
    // Search -----------------------------------------------------------------
    auto key = [&](SDL_Keycode k, SDL_Keymod mod = SDL_KMOD_NONE) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = k, e.key.mod = mod;
        return view->searchInput(e);
    };
    auto type = [&](const char *text) {
        SDL_Event e{};
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.text = text;
        assert(view->searchInput(e));
    };
    auto save = [&](const char *name) {
        auto image = shot(10, all);
        SDL_SavePNG(image.get(), (string("build/style-check/") + name + ".png").c_str());
    };
    move(-1, -1);
    s.theme = State::Pso;
    paint(0);
    const Box bar = box(Search);
    assert(std::abs(bar.x + bar.w / 2 - s.w / 2) <= 1 && bar.y < 30); // Centred at the very top
    assert(std::none_of(view->hits.begin(), view->hits.end(), [](auto &h) { return h.second == SwitchTheme; }) && bar.x + bar.w <= s.w - 28); // The style is chosen in Settings.
    press(bar.x + 40, bar.y + 20);
    assert(s.modal == Search);
    settle();
    save("search-empty");
    assert(view->found.size() > 10 && view->animated() && view->cadence() >= 100);
    // Typing before the first frame is kept too, accents do not matter, and arrows wrap around.
    s.act(Close);
    paint(0);
    s.act(Search);
    type("sao");
    assert(s.query == "sao" && view->found[0].label == "Notas de São Paulo");
    key(SDLK_U, SDL_KMOD_CTRL);
    type("glass");
    assert(view->found.size() >= 2 && view->found[0].kind == "chat");
    key(SDLK_DOWN);
    assert(view->searchAt == 1);
    key(SDLK_UP);
    key(SDLK_UP);
    assert(view->searchAt == int(view->found.size()) - 1);
    key(SDLK_DOWN);
    assert(view->searchAt == 0);
    save("search-glass");
    // Editing in the middle, by word, and by whole UTF-8 characters.
    key(SDLK_HOME);
    type("é ");
    assert(s.query == "é glass");
    key(SDLK_BACKSPACE), key(SDLK_BACKSPACE);
    assert(s.query == "glass");
    key(SDLK_END), type(" light"), key(SDLK_BACKSPACE, SDL_KMOD_CTRL);
    assert(s.query == "glass ");
    key(SDLK_BACKSPACE), key(SDLK_TAB);
    assert(s.query == "Glass and light");
    key(SDLK_U, SDL_KMOD_CTRL);
    type("zzzz");
    save("search-none");
    assert(view->found.empty() && key(SDLK_RETURN) && s.modal == Search);
    key(SDLK_U, SDL_KMOD_CTRL);
    // The mouse selects by moving, the wheel scrolls, a click opens.
    paint(0);
    const int total = view->found.size();
    assert(total > view->searchLines);
    const Box third = box(Native::SearchPick + 2);
    move(third.x + 200, third.y + 14);
    assert(view->searchAt == 2);
    key(SDLK_DOWN);
    paint(0);
    move(third.x + 200, third.y + 14);
    assert(view->searchAt == 3); // A pointer at rest does not fight the keyboard.
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL, wheel.wheel.y = -50;
    assert(view->searchInput(wheel));
    paint(0);
    assert(view->searchTop == total - view->searchLines);
    key(SDLK_U, SDL_KMOD_CTRL);
    type("learning");
    paint(0);
    const Box first = box(Native::SearchPick);
    press(first.x + 200, first.y + 14);
    assert(!s.modal && s.page == Native::AnkiPage);
    paint(0);
    // A style can be chosen by typing it. Escape and a click outside close without choosing.
    s.act(Search), type("void"), key(SDLK_RETURN);
    assert(!s.modal && s.theme == State::Ascii && s.page == Native::AnkiPage);
    save("search-closed-void");
    s.act(Search), type("clan");
    save("search-void");
    assert(!key(SDLK_ESCAPE));
    press(700, 800);
    assert(!s.modal && s.page == Native::AnkiPage);
    // A conversation opens in the chat. An inert child keeps the request here.
    const char *idle[] = {"sleep", "20", nullptr};
    chat.child = SDL_CreateProcess(idle, true);
    paint(0);
    s.act(Search), type("study plan"), key(SDLK_RETURN);
    assert(s.page == 1 && chat.key == "3" && chat.queue.find("\"select\"") != string::npos);
    s.theme = State::Jupiter;
    s.act(Search), type("ma");
    save("search-jupiter");
    s.act(Close);
    // Always clear of the title and the style button.
    for (auto [wide, compact] : {std::pair{1120, false}, {1120, true}, {1320, false}, {1692, false}, {2560, false}}) {
        s.w = wide, s.compact = compact;
        const Box b = view->searchBar();
        assert(b.w >= 280 && b.x >= s.side() + 268 && b.x + b.w <= wide - 28);
    }
    view.reset();
    SDL_DestroyRenderer(r);
    releaseModelDevice();
    SDL_DestroyWindow(w);
    SDL_Quit();
    puts("OK: eased hover, no spill, solid add buttons, isolation, terminal search by keyboard and mouse");
}
