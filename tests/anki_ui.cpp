// The study page end to end: native view, real helper, real Anki library and Chromium, simulated Gateway.
// Works on a copy: tests/anki_ui.sh makes it. Usage: check-anki preferences-folder/ [picture-folder]
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
int main(int argc, char **argv) {
    assert(argc > 1 && SDL_getenv("CLANKER_ANKI"));
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    assert(SDL_Init(SDL_INIT_VIDEO));
    constexpr int W = 1876, H = 998;
    const float k = H / 900.f;
    auto w = SDL_CreateWindow("Study check", W, H, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    auto canvas = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, W, H);
    State s;
    s.live = true;
    s.folder = argv[1];
    s.w = std::lround(W / k), s.h = std::lround(H / k);
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    auto &study = view->study;
    view->watching = [] { return true; };
    chat.helper = "tests/study_gateway.mjs";
    auto draw = [&](const string &name = {}) {
        SDL_SetRenderTarget(r, canvas);
        SDL_SetRenderScale(r, k, k);
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
        SDL_RenderClear(r);
        view->draw();
        if (!name.empty() && argc > 2) {
            auto out = SDL_RenderReadPixels(r, nullptr);
            assert(out && SDL_SavePNG(out, (string(argv[2]) + "/" + name + ".png").c_str()));
            SDL_DestroySurface(out);
        }
    };
    auto wait = [&](const char *what, auto ready, int ms = 15000) {
        for (const auto t = SDL_GetTicks(); SDL_GetTicks() - t < Uint64(ms);) {
            view->poll();
            draw();
            if (ready()) return;
            SDL_Delay(8);
        }
        fprintf(stderr, "Timeout: %s (state %d, %s, %s)\n", what, int(study.state), study.detail.c_str(), chat.notice.c_str());
        abort();
    };
    auto rest = [&](int ms) { for (const auto t = SDL_GetTicks(); SDL_GetTicks() - t < Uint64(ms); SDL_Delay(10)) view->poll(), draw(); };
    auto mouse = [&](Uint32 type, float x, float y, int clicks = 1) {
        SDL_Event e{};
        e.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) e.motion.x = x, e.motion.y = y;
        else e.button.button = SDL_BUTTON_LEFT, e.button.x = x, e.button.y = y, e.button.clicks = clicks;
        view->event(e);
    };
    auto press = [&](float x, float y, int clicks = 1) { mouse(SDL_EVENT_MOUSE_MOTION, x, y), mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y, clicks), mouse(SDL_EVENT_MOUSE_BUTTON_UP, x, y, clicks); };
    auto place = [&](int action) {
        for (auto &[box, a] : view->hits) if (a == action && box.w > 0) return box;
        fprintf(stderr, "No target %d\n", action);
        abort();
    };
    auto click = [&](int action) { const auto b = place(action); press(b.x + b.w / 2, b.y + b.h / 2), draw(); };
    auto key = [&](SDL_Keycode code, SDL_Keymod mod = 0) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = code;
        e.key.mod = mod;
        view->event(e);
    };
    wait("list", [&] { return chat.online && !chat.rows.empty(); });

    // Learning is a folder: a click opens the tree and changes nothing else.
    assert(!view->learningOpen && s.page == 0);
    click(Native::NavLearning);
    rest(400);
    assert(view->learningOpen && s.page == 0 && view->treeShown == 1);
    const auto child = place(Page + Native::AnkiPage);
    assert(child.x > place(Native::NavLearning).x);
    // Drag Anki out, next to Overview; then let go outside, which changes nothing; then back into Learning.
    auto drag = [&](float x, float y, const string &name = {}) {
        const auto b = place(Page + Native::AnkiPage);
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, b.x + 20, b.y + 15);
        mouse(SDL_EVENT_MOUSE_MOTION, b.x + 30, b.y + 25);
        mouse(SDL_EVENT_MOUSE_MOTION, x, y);
        draw(name);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, x, y);
        rest(300);
    };
    drag(90, 145, "drag");
    assert(view->ankiSpot == 1 && s.page == 0 && place(Page + Native::AnkiPage).y == 147);
    drag(700, 400);
    assert(view->ankiSpot == 1);
    draw("outside");
    drag(90, 105 + 42 * 3 + 20);
    assert(view->ankiSpot == -1 && view->learningOpen);
    drag(90, 105 + 42 * 5 + 10);
    assert(view->ankiSpot == 4);
    { // Remembered by the next window.
        State other;
        other.live = true;
        other.folder = s.folder;
        Native again(r, other);
        again.chat.started = true;
        again.draw();
        assert(again.ankiSpot == 4 && again.learningOpen);
    }
    drag(90, 105 + 42 * 2 + 20);
    assert(view->ankiSpot == -1);

    // Select part of a reply.
    chat.open(chat.rows[0].key);
    s.page = 1;
    wait("history", [&] { return !chat.loading && !chat.messages.empty(); });
    rest(100);
    const Native::Fragment *first = nullptr;
    for (auto &f : view->fragments) if (f.line->body.starts_with("Waves carry")) first = &f;
    assert(first);
    const float x = first->x, y = first->y + 11;
    const auto &body = first->line->body;
    const int a = view->offsetX(*first->line, body.find("energy")), b = view->offsetX(*first->line, body.find(" matter"));
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x + a + 1, y), mouse(SDL_EVENT_MOUSE_MOTION, x + a + 60, y), mouse(SDL_EVENT_MOUSE_MOTION, x + b + 1, y), mouse(SDL_EVENT_MOUSE_BUTTON_UP, x + b + 1, y);
    draw("select");
    assert(view->selectedText() == "energy and not");
    place(Native::ChatSelectionCopy);
    press(x + a + 8, y), press(x + a + 8, y, 2);
    assert(view->selectedText() == "energy");
    press(x + a + 8, y), press(x + a + 8, y, 3); // The whole paragraph, although it is drawn on several lines
    assert(view->selectedText().starts_with("Waves carry energy") && view->selectedText().ends_with("where it was."));
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x + a, y), mouse(SDL_EVENT_MOUSE_MOTION, x + a, y + 60), mouse(SDL_EVENT_MOUSE_MOTION, x + 900, y + 700), mouse(SDL_EVENT_MOUSE_BUTTON_UP, x + 900, y + 700);
    const auto all = view->selectedText();
    assert(all.contains("\n\n• Long waves travel faster.\n• Short waves fade sooner.\n\nKind\tSpeed\nDeep\tfast\nShallow\tslow"));
    press(x + 300, y + 400); // An empty click lets go of it.
    draw();
    assert(!view->selected());

    // Study.
    s.page = 0;
    draw();
    click(Page + Native::AnkiPage);
    wait("collection", [&] { return study.state == Native::Study::Open; });
    assert(study.cards > 0 && study.due > 0 && !study.decks.empty());
    rest(200);
    draw("overview");
    size_t deck = 0;
    while (!study.decks[deck].review || study.decks[deck].parent) ++deck;
    click(Native::StudyDeck + int(deck));
    wait("card", [&] { return study.card && view->cardTexture; });
    rest(700);
    draw("question");
    const int today = study.today;
    const string id = study.info["id"];
    key(SDLK_3); // Not before the answer is on the screen.
    rest(100);
    assert(study.today == today && !study.flipped);
    key(SDLK_SPACE);
    assert(study.flipped);
    rest(700);
    draw("answer");
    key(SDLK_3), key(SDLK_3); // The second press must not answer the next card.
    wait("next card", [&] { return study.card && study.info["id"] != id; });
    rest(200);
    assert(study.today == today + 1 && !study.flipped && study.undo);
    key(SDLK_Z, SDL_KMOD_CTRL);
    wait("undo", [&] { return study.card && study.info["id"] == id; });
    assert(study.today == today);

    // Ask OpenClaw about it: one chat, made on first use, that hears what it may not give away.
    click(Native::StudyExplain);
    wait("assistant", [&] { return view->studyChat() && chat.messages.size() >= 2 && chat.submitted.empty(); });
    rest(500);
    assert(chat.messages[0].body.contains("Front: ") && chat.messages[0].body.contains("Do not give it away") && chat.find(study.chat)->title == "Anki study");
    assert(study.card && !chat.focused); // The keys still belong to the card.
    key(SDLK_SPACE);
    draw();
    click(Native::StudyAgain);
    wait("again", [&] { return study.again == 1; });
    wait("assistant at rest", [&] { return !view->working(); });
    click(Native::StudyPractice);
    wait("practice", [&] { return chat.messages.size() >= 4; });
    assert(chat.messages[2].body.contains("got wrong today"));
    // Typing in the assistant does not answer cards.
    click(Native::ChatEdit);
    assert(chat.focused);
    const bool was = study.flipped;
    key(SDLK_SPACE), key(SDLK_1);
    assert(study.flipped == was);
    rest(500);
    key(SDLK_ESCAPE);
    for (int look = 0; look < State::Looks; ++look) {
        s.theme = look;
        view->mx = view->my = -1;
        if (study.card && !study.flipped) study.typing = false, chat.focused = false, key(SDLK_SPACE);
        rest(900);
        draw("study-" + to_string(look));
    }
    s.w = 1120, s.h = 780; // The smallest layout: the conversation takes the place of the decks.
    rest(300);
    draw("small");
    assert(view->studySide.w > 0 && !view->deckBox.w);
    click(Native::StudySide);
    rest(300);
    assert(!view->studySide.w && view->deckBox.w > 0);
    s.w = std::lround(W / k), s.h = std::lround(H / k);
    click(Native::StudySide);

    // Leaving gives the collection back and returns to the earlier chat.
    s.page = 1;
    wait("earlier chat", [&] { return !view->studyChat() && study.state == Native::Study::Idle; });
    rest(600);
    const char *args[] = {"/usr/bin/python3", "-I", "-c", "import sys\nfrom anki.collection import Collection\nCollection(sys.argv[1]).close()", SDL_getenv("CLANKER_ANKI"), nullptr};
    auto p = SDL_CreateProcess(args, false);
    int code = 1;
    assert(p && SDL_WaitProcess(p, true, &code) && !code);
    SDL_DestroyProcess(p);
    s.theme = State::Ascii;
    s.act(Search);
    draw("terminal");
    s.act(Close);
    SDL_DestroyTexture(canvas);
    view.reset();
    SDL_DestroyRenderer(r);
    releaseModelDevice();
    SDL_DestroyWindow(w);
    SDL_Quit();
    puts("OK: Learning tree, dragging, selection, cards, answers, undo, assistant, small window, collection given back");
}
