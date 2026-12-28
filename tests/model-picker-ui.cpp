// Native UI fixture: no production chat settings are changed by this test.
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
int main() {
    assert(SDL_Init(SDL_INIT_VIDEO));
    auto win = SDL_CreateWindow("Model picker regression", 1400, 900, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(win, "vulkan");
    assert(r);
    State s; s.live = true; s.page = 1; s.w = 1400; s.h = 900; s.theme = State::Ascii;
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    chat.started = chat.online = chat.write = true;
    chat.disabled = false;
    chat.key = "model-ui";
    chat.sessionId = "fixture";
    chat.rows.push_back({"model-ui", "Model settings fixture", "GPT fixture", "main", false, false, 0});
    chat.sections.push_back({"ungrouped", "Other"});
    const char *args[] = {"/usr/bin/sleep", "40", nullptr};
    chat.child = SDL_CreateProcess(args, true);
    assert(chat.child);
    auto draw = [&] {
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255); SDL_RenderClear(r); view->draw(); SDL_RenderPresent(r);
    };
    auto click = [&](int action) {
        for (auto [box, a] : view->hits) if (a == action) {
            SDL_Event e{};
            e.button.button = SDL_BUTTON_LEFT; e.button.x = box.x + box.w / 2; e.button.y = box.y + box.h / 2;
            e.type = SDL_EVENT_MOUSE_BUTTON_DOWN; view->event(e);
            e.type = SDL_EVENT_MOUSE_BUTTON_UP; view->event(e);
            draw();
            return;
        }
        std::fprintf(stderr, "No action: %d\n", action); std::abort();
    };
    draw(); click(Native::ChatModelSettings);
    assert(view->chatModelMenu && view->wantsText() && chat.queue.contains("chat-model-options"));
    const auto options = Conversations::Json::parse(R"({"type":"chat-model-options","key":"model-ui","sessionId":"fixture","revision":"r1","selected":"openai/gpt-fixture","label":"GPT fixture","speed":true,"ultrafast":false,"thinking":"high","thinkingDefault":"high","effort":[{"id":"high","label":"high"},{"id":"ultra","label":"ultra"}],"models":[{"id":"openai/gpt-fixture","name":"GPT fixture","provider":"OpenAI","available":true,"manual":true},{"id":"anthropic/claude-fixture","name":"Claude fixture","provider":"Anthropic","available":true,"manual":true}]})");
    chat.receive(options); draw();
    SDL_Event e{}; e.type = SDL_EVENT_TEXT_INPUT; e.text.text = "claude"; view->event(e); draw();
    assert(view->modelPickerHits.size() == 1);
    click(Native::ChatModelChoice);
    assert(chat.queue.contains("anthropic/claude-fixture") && chat.modelSettings.saving && !chat.sendable());
    chat.receive(options); draw();
    click(Native::ChatModelsTab + 1); click(Native::ChatModelChoice + 2);
    assert(chat.queue.contains("\"field\":\"effort\"") && chat.queue.contains("\"value\":\"ultra\""));
    chat.receive(options); draw();
    click(Native::ChatModelsTab + 2); click(Native::ChatModelChoice + 2);
    assert(chat.queue.contains("\"field\":\"speed\"") && chat.queue.contains("\"value\":\"fast\""));
    assert(view->dismiss());
    // With live animation time advancing, an unhovered ASCII panel and its progress must not flash.
    auto stable = [&](double t, float x) {
        view->spaceTime = t; view->lightX = x; view->lightY = 65; view->lightOn = 1;
        SDL_SetRenderDrawColor(r, 9, 9, 11, 255); SDL_RenderClear(r);
        view->softSurface({50,60,340,140}, 20, Glass::Smoke, 0, false);
        view->asciiBar({78,100,220,20}, .55f);
        SDL_Rect area{24,32,393,195};
        auto out = SDL_RenderReadPixels(r, &area); assert(out);
        auto rgba = SDL_ConvertSurface(out, SDL_PIXELFORMAT_RGBA32); assert(rgba);
        std::vector<unsigned char> data;
        for (int y = 0; y < rgba->h; ++y) {
            auto p = static_cast<unsigned char *>(rgba->pixels) + y * rgba->pitch;
            data.insert(data.end(), p, p + rgba->w * 4);
        }
        SDL_DestroySurface(rgba); SDL_DestroySurface(out); SDL_RenderPresent(r);
        return data;
    };
    const auto reference = stable(.10, 60);
    for (int i = 1; i < 9; ++i) assert(stable(.10 + i * .21, 60 + i * 36) == reference);
    view.reset(); SDL_DestroyRenderer(r); SDL_DestroyWindow(win); SDL_Quit();
    puts("OK: native model search and actions; ASCII frame stable under pointer and time changes");
}
