// Interface styles: choosing one, what stays blocked, what is remembered and what may move.
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
int main() {
    assert(SDL_Init(SDL_INIT_VIDEO));
    auto w = SDL_CreateWindow("Style check", 1320, 840, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    State s;
    auto view = std::make_unique<Native>(r, s);
    std::filesystem::create_directories("build/style-check");
    float k = 1;
    auto draw = [&](const string &name = "") {
        SDL_SetRenderScale(r, k, k);
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
        SDL_RenderClear(r);
        view->draw();
        SDL_Rect area{0, 0, int(std::lround(s.w * k)), int(std::lround(s.h * k))};
        auto shot = SDL_RenderReadPixels(r, &area);
        assert(shot);
        auto image = SDL_ConvertSurface(shot, SDL_PIXELFORMAT_RGBA32);
        SDL_DestroySurface(shot);
        if (!name.empty())
            assert(SDL_SavePNG(image, ("build/style-check/" + name + ".png").c_str()));
        SDL_RenderPresent(r);
        return std::shared_ptr<SDL_Surface>(image, SDL_DestroySurface);
    };
    auto has = [&](int a) { return std::any_of(view->hits.begin(), view->hits.end(), [&](auto &h) { return h.second == a; }); };
    auto mouse = [&](Uint32 type, float x, float y) {
        SDL_Event e{};
        e.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) e.motion.x = x, e.motion.y = y;
        else e.button.button = SDL_BUTTON_LEFT, e.button.x = x, e.button.y = y;
        view->event(e);
    };
    auto click = [&](int action) {
        for (auto &[box, a] : view->hits)
            if (a == action) {
                const float x = box.x + box.w / 2.f, y = box.y + box.h / 2.f;
                mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
                mouse(SDL_EVENT_MOUSE_BUTTON_UP, x, y);
                mouse(SDL_EVENT_WINDOW_MOUSE_LEAVE, 0, 0);
                draw();
                return;
            }
        fprintf(stderr, "No target %d\n", action);
        abort();
    };
    auto pick = [&](int look) {
        const int page = s.page;
        click(Native::ProfileOpen); // The name in the corner grows a tree upwards.
        assert(view->cornerMenu && !has(Review) && !has(Page + 2)); // Everything behind the menu is inert.
        view->cornerSince = 0;
        draw();
        click(Native::CornerPick + int(view->cornerEntries().size()) - 1);
        assert(s.page == Native::SettingsPage && !view->cornerMenu);
        click(Theme + look);
        assert(s.theme == look);
        draw(string("settings-") + to_string(look));
        s.act(Page + page);
        draw();
    };
    // Pixels that differ inside a layout box.
    auto changed = [&](SDL_Surface *a, SDL_Surface *b, Box box) {
        int n = 0;
        for (int y = int(box.y * k); y < int((box.y + box.h) * k); ++y)
            for (int x = int(box.x * k); x < int((box.x + box.w) * k); ++x) {
                auto p = static_cast<Uint32 *>(a->pixels) + y * a->pitch / 4 + x, q = static_cast<Uint32 *>(b->pixels) + y * b->pitch / 4 + x;
                n += *p != *q;
            }
        return n;
    };
    view->fixedTick = 1000;
    draw();
    // Tasks, chart period, page and sidebar survive every change of style.
    click(s.rowAction(3, 0));
    click(Period);
    for (int look : {State::Jupiter, State::Ascii, State::Pso}) {
        pick(look);
        assert(s.todo() == 2 && s.month);
        draw(string("home-") + to_string(look));
        click(Review);
        assert(s.modal == Review && !has(Native::ProfileOpen) && !has(Page + 1));
        s.act(Theme + (look + 1) % State::Looks);
        assert(s.theme == look); // A dialog must be answered first.
        draw(string("dialog-") + to_string(look));
        click(Close);
        click(Page + 2);
        click(Collapse);
        draw(string("list-") + to_string(look));
        click(Collapse);
        click(Page);
    }
    // Escape, a click outside and changing pages close the menu without choosing.
    click(Native::ProfileOpen);
    assert(view->dismiss() && !view->cornerMenu);
    draw();
    click(Native::ProfileOpen);
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 300, 700);
    mouse(SDL_EVENT_MOUSE_BUTTON_UP, 300, 700);
    assert(!view->cornerMenu && s.theme == State::Pso && s.todo() == 2);
    draw();
    click(Native::ProfileOpen);
    s.act(Page + 3);
    draw();
    assert(!view->cornerMenu);
    s.act(Page);
    draw();
    // The black style really is black, with light lettering.
    pick(State::Ascii);
    for (float scale : {1.f, 998 / 900.f, .75f}) {
        k = scale;
        s.w = std::min(1320, int(1320 / scale));
        s.h = std::min(840, int(840 / scale));
        if (scale < 1) s.w = 1120, s.h = 780;
        auto first = draw(scale < 1 ? "narrow" : "");
        long dark = 0, tinted = 0, all = 0;
        for (int y = 0; y < first->h; ++y)
            for (int x = 0; x < first->w; ++x) {
                auto p = static_cast<Uint8 *>(first->pixels) + y * first->pitch + x * 4;
                dark += std::max({p[0], p[1], p[2]}) < 40;
                tinted += std::max({p[0], p[1], p[2]}) - std::min({p[0], p[1], p[2]}) > 40;
                ++all;
            }
        assert(dark > all * 85 / 100 && tinted < all / 200); // Only the logo keeps a little colour.
        // Over a full twinkle the sky and the planet move while lettering and controls stay untouched.
        const int x = s.side() + 28, wide = s.w - x - 28;
        long sky = 0, planet = 0, title = 0, words = 0;
        auto rest = first;
        for (int i = 0; i < 150; ++i) {
            view->fixedTick += 80;
            auto next = draw();
            sky += changed(rest.get(), next.get(), {0, 0, s.w, 16});
            planet += changed(rest.get(), next.get(), {x + wide - 330, 100, 270, 170});
            title += changed(rest.get(), next.get(), {s.side() + 72, 32, 130, 22});
            words += changed(rest.get(), next.get(), {x + 56, 226, 78, 24});       // Start review keeps its label readable
        }
        assert(sky > 500 && planet > 5000);
        printf("scale %.2f: sky %ld, planet %ld, label pixels %ld\n", scale, sky / 150, planet / 150, words / 150);
        assert(!title && words / 150 < 90);
    }
    // Paused means still, and the app can go back to sleep.
    assert(view->animated() && view->cadence() > 32);
    s.act(Motion);
    for (int i = 0; i < 25; ++i) view->fixedTick += 40, draw();
    auto a = draw();
    view->fixedTick += 4000;
    auto b = draw();
    assert(!view->animated() && !changed(a.get(), b.get(), {0, 0, s.w, s.h}));
    s.act(Motion);
    s.act(Review); // A dialog holds the sky still.
    for (int i = 0; i < 25; ++i) view->fixedTick += 40, draw();
    assert(!view->animated());
    s.act(Close);
    const string memory = "build/style-check/style.txt";
    for (int look : {State::Ascii, State::Jupiter, State::Pso})
        assert(writeLook(memory, look) && readLook(memory) == look);
    SDL_SaveFile(memory.c_str(), "Unknown", 7);
    assert(readLook(memory) == State::Pso && readLook("build/style-check/none") == State::Pso);
    view.reset();
    SDL_DestroyRenderer(r);
    releaseModelDevice();
    SDL_DestroyWindow(w);
    SDL_Quit();
    puts("OK: three styles from the menu, blocked by dialogs, state kept, black ASCII style moves without touching the text, pause");
}
