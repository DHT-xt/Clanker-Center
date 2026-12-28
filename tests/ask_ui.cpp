// Questions from the agent, pictures opened large, and corners and controls of pictures and 3D models.
// Usage: check-ask picture.jpg model.glb [picture-folder]
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
int main(int argc, char **argv) {
    assert(argc > 2 && SDL_Init(SDL_INIT_VIDEO));
    constexpr int W = 1876, H = 998;
    const float k = H / 900.f;
    auto w = SDL_CreateWindow("Question check", W, H, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    auto canvas = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, W, H);
    State s;
    s.live = true;
    s.page = 1;
    s.w = std::lround(W / k), s.h = std::lround(H / k);
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    using Json = Conversations::Json;
    view->watching = [] { return true; };
    chat.started = chat.online = chat.write = true;
    const char *args[] = {"/usr/bin/sleep", "60", nullptr};
    chat.child = SDL_CreateProcess(args, true);
    for (auto title : {"Clanker Center", "Modelling"}) chat.rows.push_back({to_string(chat.rows.size()), title, "OpenClaw", "main", false, false, Conversations::now(), "ungrouped"});
    chat.sections = {{"ungrouped", "Other"}};
    chat.key = "0", chat.sessionId = "x", chat.model = "GPT-6.3 Astra", chat.disabled = false, chat.focused = true;
    const string photo = argv[1], glb = argv[2];
    chat.modelPath["local:" + glb] = glb;
    chat.messages = {{"q", "Here is the reference", true, {{"Here is the reference", {}, false}, {"", {"file:" + photo, "reference.jpg", "image/file", true, 0, 0, 0}, true}}},
                     {"a", "The model is ready.", false, {{"The model is ready.", {}, false}, {"", {"local:" + glb, "rig.glb", "model/gltf-binary", false, 0, 0, 1000, true}, true}}}};
    auto draw = [&](const string &name = {}) {
        SDL_SetRenderTarget(r, canvas);
        SDL_SetRenderScale(r, k, k);
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
        SDL_RenderClear(r);
        view->draw();
        auto out = SDL_RenderReadPixels(r, nullptr);
        assert(out);
        if (!name.empty() && argc > 3) assert(SDL_SavePNG(out, (string(argv[3]) + "/" + name + ".png").c_str()));
        return std::shared_ptr<SDL_Surface>(out, SDL_DestroySurface);
    };
    auto rest = [&](int ms) { for (const auto t = SDL_GetTicks(); SDL_GetTicks() - t < Uint64(ms); SDL_Delay(10)) draw(); };
    auto mouse = [&](Uint32 type, float x, float y, int clicks = 1, float dx = 0, float dy = 0) {
        SDL_Event e{};
        e.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) e.motion.x = x, e.motion.y = y, e.motion.xrel = dx, e.motion.yrel = dy;
        else e.button.button = SDL_BUTTON_LEFT, e.button.x = x, e.button.y = y, e.button.clicks = clicks;
        view->event(e);
    };
    auto press = [&](float x, float y, int clicks = 1) { mouse(SDL_EVENT_MOUSE_MOTION, x, y), mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y, clicks), mouse(SDL_EVENT_MOUSE_BUTTON_UP, x, y, clicks), draw(); };
    auto find = [&](int action) { Box out{}; for (auto &[box, a] : view->hits) if (a == action) out = box; return out; };
    auto click = [&](int action) { const auto b = find(action); if (!b.w) fprintf(stderr, "No target %d\n", action), abort(); press(b.x + b.w / 2, b.y + b.h / 2); };
    auto key = [&](SDL_Keycode code, SDL_Keymod mod = 0) { SDL_Event e{}; e.type = SDL_EVENT_KEY_DOWN, e.key.key = code, e.key.mod = mod; view->event(e); };
    auto type = [&](const char *text) { SDL_Event e{}; e.type = SDL_EVENT_TEXT_INPUT, e.text.text = text; view->event(e); };
    rest(1200);
    for (int look = 0; look < State::Looks; ++look) {
        s.theme = look;
        rest(250);
        draw("chat-" + to_string(look));
    }
    // Corners: the outermost corner pixel of the picture shows what lies behind it, the middle of the edge does not.
    chat.scroll = chat.maxScroll;
    draw("pictures");
    const Box pic = find(Native::ChatMedia);
    assert(pic.w > 60);
    auto shot = draw();
    auto at = [&](std::shared_ptr<SDL_Surface> &m, float x, float y) { Uint8 c[4]; SDL_ReadSurfacePixel(m.get(), int(x * k), int(y * k), c, c + 1, c + 2, c + 3); return std::array{c[0], c[1], c[2]}; };
    const auto corner = at(shot, pic.x + 1.5f, pic.y + 1.5f), behind = at(shot, pic.x - 4, pic.y - 4);
    for (int c = 0; c < 3; ++c) assert(std::abs(corner[c] - behind[c]) < 24);
    // A click opens the picture over the whole window; wheel zooms at the pointer, dragging moves, double click toggles.
    click(Native::ChatMedia);
    assert(view->peek.open && view->overlayOpen());
    for (int i = 0; i < 100 && !view->peek.full; ++i) rest(20);
    assert(view->peek.full && view->peek.w > 0);
    const auto [fw, fh] = view->peekSize();
    assert(fw > s.w * .8f || fh > s.h * .8f);
    draw("picture");
    view->mx = 500, view->my = 400;
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL, wheel.wheel.y = 4;
    view->event(wheel);
    assert(view->peek.zoom > 1.8f);
    const float was = view->peek.x;
    draw();
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 700, 450), mouse(SDL_EVENT_MOUSE_MOTION, 660, 450, 1, -40, 0), mouse(SDL_EVENT_MOUSE_BUTTON_UP, 660, 450);
    assert(view->peek.open && view->peek.x < was);
    draw("picture-zoom");
    key(SDLK_0);
    assert(view->peek.zoom == 1);
    assert(view->dismiss() && !view->peek.open && !view->peek.full);
    // An attachment that is not sent yet opens the same way, and its cross still removes it.
    chat.draft().files.push_back({photo, "reference.jpg", 1000, true});
    draw();
    int tile = 0;
    for (auto &[box, a] : view->hits) if (a >= Native::ChatMedia && a < Native::ChatDetach && box.y > view->transcriptBox.y + view->transcriptBox.h) tile = a;
    assert(tile);
    rest(100);
    draw("attached");
    click(tile);
    assert(view->peek.open && chat.draft().files.size() == 1);
    press(3, s.h - 3); // Outside the picture
    assert(!view->peek.open);
    click(Native::ChatDetach);
    assert(chat.draft().files.empty());
    // 3D: a drag turns the model, a plain click opens it large.
    chat.scroll = 0;
    draw();
    const Box model = find(Native::ChatModel);
    assert(model.w > 200);
    const float mx = model.x + model.w / 2, my = model.y + model.h / 2;
    const float yaw = view->viewers.begin()->second.camera.yaw;
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, mx, my), mouse(SDL_EVENT_MOUSE_MOTION, mx + 60, my, 1, 60, 0), mouse(SDL_EVENT_MOUSE_BUTTON_UP, mx + 60, my);
    draw();
    assert(view->modelFull.empty() && view->viewers.begin()->second.camera.yaw != yaw);
    press(mx, my);
    assert(!view->modelFull.empty());
    s.theme = State::Ascii;
    rest(150);
    draw("model");
    assert(view->dismiss() && view->modelFull.empty());

    // Questions.
    auto ask = [&](const char *id, const char *session, bool multi, bool two) {
        Json one{{"id", "keep"}, {"header", "Cleanup"}, {"text", "May I keep only the versions on this list in `/work/models` and remove the first draft of the **Garden Bench** as well?"}, {"url", ""}, {"multi", multi}, {"other", true}, {"empty", false}, {"elsewhere", false},
                 {"options", {{{"label", "Keep the list (Recommended)"}, {"detail", "Move the earlier versions to the wastebasket, the first draft of the bench included. The files that the current models need stay."}, {"value", "keep"}},
                              {{"label", "Keep the V2 sketch as well"}, {"detail", "Also keep the archive of Garden Bench V2 with its sketch, and clean up the rest."}, {"value", "plan"}},
                              {{"label", "Only this chat"}, {"detail", "Clean up only Lamp V1 and V2 and Cup V1."}, {"value", "chat"}}}}};
        Json items{one};
        if (two) one["id"] = "again", items.push_back(one);
        chat.receive({{"type", "question"}, {"id", id}, {"session", session}, {"parent", ""}, {"message", ""}, {"expires", Conversations::now() + 900000}, {"items", items}});
    };
    ask("other", "1", false, false);
    draw();
    assert(!view->question() && !find(Native::AskSend).w); // It belongs to another chat; only the list says so.
    ask("mine", "0", false, false);
    rest(30);
    assert(view->question()->id == "mine" && view->askFocus && !chat.focused && view->wantsText());
    view->question()->shown = SDL_GetTicks();
    key(SDLK_2);
    assert(view->question()->items[0].picks.empty()); // Too soon to be meant for this
    rest(500);
    key(SDLK_1);
    for (int look = 0; look < State::Looks; ++look) {
        s.theme = look;
        rest(200);
        draw("question-" + to_string(look));
    }
    assert(view->question()->items[0].picks == std::set<int>{0});
    click(Native::AskPick + 1);
    assert(view->question()->items[0].picks == std::set<int>{1});
    click(Native::AskPick + 3), type("Só o"), type(" esboço");
    assert(view->question()->items[0].picks.empty() && view->question()->items[0].own == "Só o esboço");
    draw("question-own");
    key(SDLK_ESCAPE); // Folding keeps what was written.
    assert(view->dismiss() && view->askFolded);
    draw("question-folded");
    click(Native::AskFold);
    chat.queue.clear();
    click(Native::AskSend);
    assert(chat.queue.contains("\"op\":\"reply\"") && chat.queue.contains("\"id\":\"mine\"") && chat.queue.contains("\"keep\":[\"Só o esboço\"]") && chat.queue.contains("\"key\":\"0\""));
    chat.queue.clear();
    click(Native::AskFold), click(Native::AskFold);
    key(SDLK_RETURN);
    assert(chat.queue.empty()); // Sent once
    chat.receive({{"type", "question-end"}, {"id", "mine"}});
    draw();
    assert(!view->question() && !view->askTyping());
    // Several questions, several choices, and a draft that keeps the keyboard.
    chat.draft().text = "half a message", chat.focused = true;
    ask("many", "0", true, true);
    rest(550);
    assert(chat.focused && !view->askFocus);
    click(Native::AskPick), click(Native::AskPick + 2), click(Native::AskSend);
    assert(view->question()->step == 1 && chat.queue.empty());
    rest(500);
    click(Native::AskBack), assert(view->question()->step == 0);
    click(Native::AskSend), rest(500), click(Native::AskPick + 1), click(Native::AskSend);
    assert(chat.queue.contains("\"keep\":[\"keep\",\"chat\"]") && chat.queue.contains("\"again\":[\"plan\"]") && chat.draft().text == "half a message");
    chat.receive({{"type", "question-failed"}, {"id", "many"}});
    chat.queue.clear();
    draw();
    click(Native::AskSkip);
    assert(chat.queue.contains("\"cancel\":true"));
    s.w = 1120, s.h = 780;
    rest(100);
    draw("question-small");
    assert(view->transcriptBox.h > 60);
    SDL_DestroyTexture(canvas);
    view.reset();
    SDL_DestroyRenderer(r);
    releaseModelDevice();
    SDL_DestroyWindow(w);
    SDL_Quit();
    puts("OK: questions by mouse and keyboard, pictures and models opened large, corners");
}
