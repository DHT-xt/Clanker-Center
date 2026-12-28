#include "demo.hpp"
#include "frame_sync.hpp"
#include <cmath>
#include <cstdio>
#include <filesystem>
void must(bool ok) {
    if (!ok)
        throw std::runtime_error(SDL_GetError());
}
int main(int argc, char **argv) try {
    bool frames = argc > 1 && string(argv[1]) == "--frames";
    bool test = argc > 1 && string(argv[1]) == "--test";
    std::filesystem::current_path(std::filesystem::path(SDL_GetBasePath()).parent_path().parent_path());
    must(SDL_Init(SDL_INIT_VIDEO));
    State s;
#ifndef DEMO_B
    s.live = !test && !frames;
#endif
    SDL_Rect bounds{};
    if (!test && !frames && SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &bounds)) {
        s.w = std::min(s.w, int(bounds.w * .94));
        s.h = std::min(s.h, int(bounds.h * .89));
    }
    auto window = SDL_CreateWindow(
        (string("Clanker Center   —   ") + variant + "   •   Vulkan").c_str(), s.w, s.h,
        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | ((test || frames) ? SDL_WINDOW_HIDDEN : 0));
    must(window);
#ifndef DEMO_B
    // The compositor may use the desktop entry instead of the SDL window icon.
    if (auto *mark = SDL_LoadPNG("assets/eclipse/clanker-128.png")) {
        SDL_SetWindowIcon(window, mark);
        SDL_DestroySurface(mark);
    }
#endif
    SDL_SetWindowMinimumSize(window, 840, 580);
    auto r = SDL_CreateRenderer(window, "vulkan");
    must(r);
    must(string(SDL_GetRendererName(r)) == "vulkan");
    printf("%s | %s / %s\n", variant, SDL_GetCurrentVideoDriver(), SDL_GetRendererName(r));
    SDL_SetRenderVSync(r, frames ? 0 : 1);
    const FrameSync sync(r);
    auto ui = create(window, r, s);
#ifndef DEMO_B
    // Remember the chosen style. Checks and captures always start from the first one.
    string memory;
    if (s.live)
        if (char *folder = SDL_GetPrefPath("Clanker", "Center")) {
            s.folder = folder;
            s.reviews = -1;
            memory = s.folder + "style.txt";
            SDL_free(folder);
            s.theme = readLook(memory);
        }
    int saved = s.theme;
#endif
    bool run = true;
    float scale = 1;
    auto render = [&](string file = "", int tw = 0, int th = 0) {
        sync.begin(); // The previous frame must be finished before its memory is written again.
        int w, h;
        must(SDL_GetRenderOutputSize(r, &w, &h));
        if (tw) {
            w = tw;
            h = th;
        }
        // Size controls in desktop units, then draw them with every physical pixel available.
        const float density = tw ? 1.f : std::max(1.f, SDL_GetWindowPixelDensity(window));
        const float dw = w / density, dh = h / density;
        scale = density * std::min({dw / 1120.f, dh / 780.f, std::max(1.f, std::min(dw / 1420.f, dh / 900.f))});
        int lw = std::lround(w / scale), lh = std::lround(h / scale);
        if (lw != s.w || lh != s.h) {
            s.w = lw;
            s.h = lh;
            s.revision++;
        }
        must(SDL_SetRenderScale(r, scale, scale));
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
        must(SDL_RenderClear(r));
        ui->draw();
        if (!file.empty()) {
            SDL_Rect area{0, 0, w, h};
            auto out = SDL_RenderReadPixels(r, &area);
            must(out);
            must(SDL_SavePNG(out, ("previews/" + string(variant, 1) + "-" + file + ".png").c_str()));
            SDL_DestroySurface(out);
        }
        must(SDL_RenderPresent(r));
    };
    auto dispatch = [&](SDL_Event e) {
        if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
            run = false;
        if (s.modal == Search && ui->searchInput(e))
            return;
        if (e.type == SDL_EVENT_KEY_DOWN) {
            auto k = e.key.key;
#ifndef DEMO_B
            if (k == SDLK_SPACE && !s.modal && !s.page && !e.key.repeat) {
                s.act(Motion);
                return;
            }
#endif
            if (k == SDLK_ESCAPE && ui->dismiss())
                return;
            if (k == SDLK_ESCAPE) {
                s.act(s.modal ? Close : Page);
                return;
            }
            if (!s.modal && k == SDLK_K && (e.key.mod & SDL_KMOD_CTRL)) {
                s.act(Search);
                return;
            }
            if (s.modal == Search) {
                if (k == SDLK_BACKSPACE && !s.query.empty()) {
                    auto pos = s.query.size() - 1;
                    while (pos > 0 && (s.query[pos] & 0xc0) == 0x80)
                        --pos;
                    s.query.resize(pos);
                    s.revision++;
                }
                if (k == SDLK_RETURN && !s.results().empty())
                    s.act(s.results().front().first);
                return;
            }
            if (k == SDLK_RETURN && s.modal) {
                s.act(s.ctaAction());
                return;
            }
            if (!s.modal && !ui->wantsText() && !ui->ownsKeys() && k >= SDLK_1 && k <= SDLK_7) {
                s.act(Page + k - SDLK_1);
                return;
            }
        }
        if (e.type == SDL_EVENT_TEXT_INPUT && s.modal == Search) {
            if (SDL_utf8strlen(s.query.c_str()) < 24) {
                s.query += e.text.text;
                s.revision++;
            }
            return;
        }
        ui->event(e);
    };
    if (frames) {
        for (int i = 0; i < 120; i++) {
            s.seconds = i / 24.;
            render("frame-" + to_string(1000 + i));
        }
    } else if (test) {
        auto check = [](bool ok, const char *step) {
            if (!ok)
                throw std::runtime_error(step);
        };
        auto click = [&](float x, float y) {
            SDL_Event e{};
            e.type = SDL_EVENT_MOUSE_MOTION;
            e.motion.x = x;
            e.motion.y = y;
            dispatch(e);
            render();
            e = {};
            e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            e.button.button = SDL_BUTTON_LEFT;
            e.button.x = x;
            e.button.y = y;
            dispatch(e);
            e.type = SDL_EVENT_MOUSE_BUTTON_UP;
            dispatch(e);
            render();
        };
        render();
        render("home");
        click(350, 241);
        check(s.modal == Review, "review");
        render("review");
        click(535, 497);
        check(s.revealed, "answer");
        s.act(Close);
        render();
        click(310, 674);
        check(s.todo() == 2, "task");
        click(1230, 345);
        check(s.month, "period");
        click(86, 191);
        check(s.page == 2, "learning");
        render("learning");
        click(249, 32);
        check(s.compact, "menu");
        SDL_Event open{};
        open.type = SDL_EVENT_KEY_DOWN;
        open.key.key = SDLK_K;
        open.key.mod = SDL_KMOD_CTRL;
        dispatch(open);
        render();
        check(s.modal == Search, "search");
        SDL_Event e{};
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.text = "Harbor";
        dispatch(e);
        render("search");
        check(!s.results().empty(), "filter");
        s.act(Page);
        s.compact = false;
        render("compact", 960, 650);
        puts("OK: home, review, tasks, period, navigation, sidebar, search and scale");
    } else {
        render();
        SDL_Event e{};
        Uint64 previous = SDL_GetTicks();
        while (run) {
            bool moving =
                (s.animating() || ui->animated()) && !(SDL_GetWindowFlags(window) &
                                   (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED));
            bool received = moving || s.live ? SDL_WaitEventTimeout(&e, moving ? ui->cadence() : 90) : SDL_WaitEvent(&e);
            Uint64 now = SDL_GetTicks();
            if (moving && s.animating())
                s.seconds += std::min<Uint64>(now - previous, 100) / 1000.;
            previous = now;
            if (received)
                do {
                    SDL_ConvertEventToRenderCoordinates(r, &e);
                    dispatch(e);
                } while (SDL_PollEvent(&e));
            bool changed = ui->poll();
#ifndef DEMO_B
            if (s.theme != saved && !memory.empty()) {
                saved = s.theme;
                writeLook(memory, saved);
            }
#endif
            bool typing = s.modal == Search || ui->wantsText();
            if (typing != SDL_TextInputActive(window)) {
                if (typing) SDL_StartTextInput(window);
                else SDL_StopTextInput(window);
            }
            if (run && (changed || received || moving))
                render();
        }
    }
    ui.reset();
    SDL_DestroyRenderer(r);
#ifndef DEMO_B
    releaseModelDevice();
#endif
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
} catch (const std::exception &e) {
    fprintf(stderr, "Error: %s\n", e.what());
    return 1;
}
