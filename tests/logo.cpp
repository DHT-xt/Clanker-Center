// The mark: the gear turns, faster while OpenClaw works, and stands still when paused; the C stays. Usage: check-logo
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
int main() {
    assert(SDL_Init(SDL_INIT_VIDEO));
    auto w = SDL_CreateWindow("Logo check", 1320, 840, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    auto canvas = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 1320, 840);
    State s;
    s.live = true, s.page = 1, s.w = 1320, s.h = 840;
    auto view = std::make_unique<Native>(r, s);
    view->chat.started = view->chat.online = true;
    Uint64 clock = 1000;
    auto part = [&](SDL_Rect area) { // One frame, and what is in that part of it
        view->fixedTick = clock += 100;
        SDL_SetRenderTarget(r, canvas), SDL_SetRenderScale(r, 1, 1), SDL_SetRenderDrawColor(r, 13, 16, 23, 255), SDL_RenderClear(r);
        view->draw();
        auto out = SDL_RenderReadPixels(r, &area);
        assert(out);
        std::vector<Uint8> data;
        for (int y = 0; y < out->h; ++y) data.insert(data.end(), static_cast<Uint8 *>(out->pixels) + y * out->pitch, static_cast<Uint8 *>(out->pixels) + y * out->pitch + out->w * 4);
        SDL_DestroySurface(out);
        return data;
    };
    auto differ = [](auto &a, auto &b) { int n = 0; for (size_t i = 0; i < a.size(); i += 4) n += std::abs(a[i] - b[i]) + std::abs(a[i + 1] - b[i + 1]) > 40; return n; };
    const SDL_Rect small{26, 28, 48, 48}, letter{41, 44, 9, 16};
    for (int look = 0; look < State::Looks; ++look) {
        s.theme = look, s.paused = false;
        part(small);
        const auto a = part(small);
        for (int i = 0; i < 6; ++i) part(small);
        const auto b = part(small);
        assert(differ(a, b) > 60 && view->animated());
        const auto c = part(letter), d = part(letter);
        assert(differ(c, d) == 0);
        s.paused = true;
        part(small);
        const auto e = part(small), f = part(small);
        assert(differ(e, f) == 0);
    }
    s.paused = false;
    auto speed = [&] { part(small); const double was = view->gearTurn; part(small); return view->gearTurn - was; };
    const double calm = speed();
    view->chat.active = true;
    assert(calm > 0 && speed() > calm * 2);
    // The large one: blue only in the mouth of the C, nothing outside its circle.
    int blue = 0;
    for (float y = -1.2f; y <= 1.2f; y += .02f)
        for (float x = -1.2f; x <= 1.2f; x += .02f) {
            const auto m = Native::markAt(x, y, .3f, 1);
            assert(m.light >= 0 && m.light <= 1 && (std::hypot(x, y) < 1.03f || !m.light));
            if (m.blue) ++blue, assert(x > .15f && std::abs(y) < .2f);
        }
    assert(blue > 40);
    SDL_DestroyTexture(canvas);
    view.reset();
    SDL_DestroyRenderer(r), releaseModelDevice(), SDL_DestroyWindow(w), SDL_Quit();
    puts("OK: the mark turns in every style, hurries while working, rests when paused");
}
