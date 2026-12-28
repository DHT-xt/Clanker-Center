// The Usage page and the model line, on the fixture that tests/usage.test.mjs leaves. Usage: check-usage [picture-folder]
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <fstream>
int main(int argc, char **argv) {
    assert(SDL_Init(SDL_INIT_VIDEO));
    using Json = Conversations::Json;
    std::ifstream file("build/usage-fixture.json");
    const Json fixture = Json::parse(file);
    constexpr int W = 1876, H = 998;
    const float k = H / 900.f;
    auto w = SDL_CreateWindow("Usage check", W, H, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    auto canvas = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, W, H);
    State s;
    s.live = true;
    s.w = std::lround(W / k), s.h = std::lround(H / k);
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    auto &use = view->use;
    view->watching = [] { return false; };
    chat.started = chat.online = chat.write = true;
    const char *args[] = {"/usr/bin/sleep", "60", nullptr};
    chat.child = SDL_CreateProcess(args, true);
    for (int i = 0; i < 3; ++i) chat.rows.push_back({"agent:main:dashboard:" + to_string(i), "Clanker Center", "OpenClaw", "main", false, false, Conversations::now(), "ungrouped"});
    chat.sections = {{"ungrouped", "Other"}};
    auto draw = [&](const string &name = {}) {
        SDL_SetRenderTarget(r, canvas);
        SDL_SetRenderScale(r, k, k);
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
        SDL_RenderClear(r);
        view->draw();
        if (name.empty() || argc < 2) return;
        auto out = SDL_RenderReadPixels(r, nullptr);
        assert(out && SDL_SavePNG(out, (string(argv[1]) + "/" + name + ".png").c_str()));
        SDL_DestroySurface(out);
    };
    auto rest = [&](int ms) { for (const auto t = SDL_GetTicks(); SDL_GetTicks() - t < Uint64(ms); SDL_Delay(8)) draw(); };
    auto press = [&](Box b) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION, e.motion.x = b.x + b.w / 2, e.motion.y = b.y + b.h / 2, view->event(e);
        for (auto t : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) e = {}, e.type = t, e.button.button = SDL_BUTTON_LEFT, e.button.x = b.x + b.w / 2, e.button.y = b.y + b.h / 2, view->event(e);
        draw();
    };
    auto find = [&](int action) { for (auto &[box, a] : view->hits) if (a == action) return box; return Box{}; };
    auto item = [&](const string &what) { // By meaning, not by position
        for (size_t i = 0; i < view->hitUsage.size(); ++i)
            if (view->hitUsage[i] == what) if (const Box b = find(Native::UsageItem + int(i)); b.w > 0) return b;
        return Box{};
    };
    auto click = [&](const string &what) { const Box b = item(what); if (!b.w) fprintf(stderr, "No target %s\n", what.c_str()), abort(); press(b); };
    auto sent = [&] { // The last request; the queue starts over
        const auto cut = chat.queue.rfind('\n', chat.queue.size() - 2);
        const Json j = Json::parse(chat.queue.substr(cut == string::npos ? 0 : cut + 1));
        chat.queue.clear();
        return j;
    };
    draw();
    const Box here = find(Page + Native::UsagePage), talks = find(Page + 1), learning = find(Native::NavLearning);
    assert(here.w && talks.y < here.y && here.y < learning.y); // Under Conversations
    press(here);
    assert(s.page == Native::UsagePage);
    draw("loading");
    view->pollUsage();
    assert(use.loading && sent()["op"] == "usage");
    chat.receive(fixture["report"]);
    assert(!use.loading);
    for (int look = 0; look < State::Looks; ++look) {
        s.theme = look;
        use.scroll = 0;
        rest(250);
        for (int page = 0; page < 3; ++page) {
            draw("usage-" + to_string(look) + "-" + to_string(page));
            use.scroll += view->usageBox.h - 40;
            draw();
        }
    }
    use.scroll = 0;
    draw();
    // The wheel moves the page and stops at its end.
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL, wheel.wheel.y = -3;
    view->event(wheel);
    assert(use.scroll == 210);
    wheel.wheel.y = -900, view->event(wheel), draw();
    assert(use.scroll == use.most && use.most > 600);
    use.scroll = 0, draw();
    // Measure and split change the page itself, nothing is asked again.
    click("tokens"), assert(!use.cost), click("cost"), assert(use.cost), click("split\n2"), assert(use.split == 2 && chat.queue.empty());
    use.scroll = 620, rest(60);
    draw("providers");
    click("split\n1");
    // Ranges, a day, a model: each narrows the report, a second click lets go.
    use.scroll = 0, draw();
    click("range\n7d");
    assert(sent()["range"] == "7d" && use.loading && use.data.is_object()); // The old numbers stay until the new ones are here.
    chat.receive(fixture["report"]), draw();
    const string model = fixture["report"]["models"][0]["query"];
    click("query\n" + model);
    assert(sent()["query"] == model);
    chat.receive(fixture["report"]), draw("filtered");
    click("query\n" + model);
    assert(sent()["query"] == "");
    chat.receive(fixture["report"]);
    use.scroll = 620, draw();
    click("day\n2026-12-20");
    assert(sent()["days"] == Json({"2026-12-20"}));
    chat.receive(fixture["report"]), draw();
    click("clear");
    assert(sent()["days"].empty());
    chat.receive(fixture["report"]);
    while (!item("zone").w) use.scroll += 100, draw();
    click("zone");
    assert(sent()["utc"] == true);
    click("zone"), chat.queue.clear();
    chat.receive(fixture["report"]);
    // Sessions: sorting, the next page, details, and the way to the conversation.
    use.scroll = 0, draw();
    while (!item("sort\ntokens").w && use.scroll < use.most) use.scroll += 120, draw();
    click("sort\ntokens");
    assert(sent()["sort"] == "tokens");
    chat.receive(fixture["report"]), draw();
    click("sort\ntokens");
    assert(sent()["ascending"] == true);
    chat.receive(fixture["report"]);
    use.sort = "cost";
    use.scroll += 100, draw();
    const string first = fixture["report"]["rows"][0]["key"];
    click("session\n" + first);
    assert(sent()["op"] == "usage-session" && use.open == first);
    Json other = fixture["session"];
    other["key"] = "agent:main:someone";
    chat.receive(other);
    assert(use.detail.is_null()); // An answer for another session is not shown here.
    chat.receive(fixture["session"]);
    draw();
    use.scroll += item("session\n" + first).y - view->usageBox.y - 10;
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(200), draw("session-" + to_string(look));
    click("grow\n1");
    assert(use.cumulative);
    click("chat\n" + first);
    assert(s.page == 1 && chat.key == first);
    // A failure keeps the last good report.
    s.page = Native::UsagePage;
    chat.receive({{"type", "usage-error"}, {"text", "Gateway busy"}});
    draw();
    assert(use.data.is_object() && use.error == "Gateway busy");
    // A year has its heatmap; an empty range says so.
    Json year = fixture["report"];
    for (int i = 0; i < 335; ++i) {
        Json d = year["daily"][i % 30];
        const std::time_t t = 1766966400 + i * 86400LL;
        char date[16];
        std::strftime(date, sizeof date, "%Y-%m-%d", std::gmtime(&t));
        d["date"] = date;
        year["daily"].insert(year["daily"].begin() + i, d);
    }
    chat.receive(year);
    use.open.clear();
    use.scroll = 960, rest(100);
    draw("year");
    Json none = fixture["report"];
    none["total"]["tokens"] = 0, none["messages"] = 0, none["models"] = Json::array(), none["rows"] = Json::array();
    chat.receive(none), draw("empty");
    // Smallest window: every page is reachable above the daily progress, dragging Anki counts Usage as a place.
    s.w = 1120, s.h = 780;
    view->learningOpen = true, view->ankiSpot = -1;
    chat.receive(fixture["report"]);
    rest(400);
    draw("small");
    assert(find(Page + 6).y + find(Page + 6).h <= s.h - 253);
    const Box anki = find(Page + Native::AnkiPage), task = find(Page + 3);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN, e.button.button = SDL_BUTTON_LEFT, e.button.x = anki.x + 20, e.button.y = anki.y + 10, view->event(e);
    for (int step = 1; step <= 2; ++step) e = {}, e.type = SDL_EVENT_MOUSE_MOTION, e.motion.x = 90, e.motion.y = step == 1 ? anki.y + 25 : task.y + task.h - 2, view->event(e);
    e = {}, e.type = SDL_EVENT_MOUSE_BUTTON_UP, e.button.button = SDL_BUTTON_LEFT, e.button.x = 90, e.button.y = task.y + task.h - 2, view->event(e);
    rest(50);
    assert(view->ankiSpot == 5 && find(Page + Native::AnkiPage).y > find(Page + 3).y);
    s.w = std::lround(W / k), s.h = std::lround(H / k);

    // The model line: model, effort, and speed only where there is one. No typing hints.
    s.page = 1;
    chat.key = "agent:main:dashboard:0", chat.sessionId = "x", chat.model = "GPT-6.3 Astra", chat.disabled = chat.loading = chat.syncing = false;
    chat.messages = {{"q", "Hello", true}};
    view->modelAskedFor.clear();
    chat.queue.clear();
    view->pollModel();
    assert(sent()["op"] == "chat-model-options"); // Asked for by itself
    view->pollModel();
    assert(chat.queue.empty());
    Json options{{"type", "chat-model-options"}, {"key", chat.key}, {"sessionId", "x"}, {"revision", "1"}, {"selected", "openai/gpt-6.3-astra"}, {"label", "GPT-6.3 Astra"}, {"speed", true}, {"ultrafast", false}, {"thinking", "high"}, {"thinkingDefault", "medium"}, {"fast", ""}, {"effectiveFast", "standard"},
                 {"effort", {{{"id", "low"}, {"label", "low"}}, {{"id", "high"}, {"label", "high"}}}}, {"models", {{{"id", "openai/gpt-6.3-astra"}, {"name", "GPT-6.3 Astra"}, {"provider", "OpenAI"}, {"available", true}, {"manual", true}}}}};
    chat.receive(options);
    for (int look = 0; look < State::Looks; ++look) s.theme = look, rest(150), draw("line-gpt-" + to_string(look));
    assert(find(Native::ChatEffortWord).w && find(Native::ChatSpeedWord).w && find(Native::ChatEffortWord).x > find(Native::ChatModelSettings).x);
    press(find(Native::ChatSpeedWord));
    assert(view->chatModelMenu && view->modelTab == 2);
    view->dismiss(), draw();
    press(find(Native::ChatEffortWord));
    assert(view->modelTab == 1);
    view->dismiss();
    options["speed"] = false, options["label"] = chat.model = "Opus 5.6", options["thinking"] = "";
    chat.receive(options), draw("line-claude");
    assert(find(Native::ChatEffortWord).w && !find(Native::ChatSpeedWord).w);
    chat.dictation = Conversations::Recording, chat.dictationRate = 16000;
    draw("line-voice"); // Speaking keeps its own words.
    chat.dictation = Conversations::Quiet;
    SDL_DestroyTexture(canvas);
    view.reset();
    SDL_DestroyRenderer(r);
    releaseModelDevice();
    SDL_DestroyWindow(w);
    SDL_Quit();
    puts("OK: usage page, filters, sessions, details, small window, model line with effort and speed");
}
