// The message box grows with its text and then scrolls; unread chats carry a red ball until they are on the screen.
// Pass a folder to keep pictures of every style.
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
int main(int argc, char **argv) {
    assert(SDL_Init(SDL_INIT_VIDEO));
    constexpr int W = 1876, H = 998;
    const float k = H / 900.f;
    auto w = SDL_CreateWindow("Composer check", W, H, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    auto canvas = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, W, H);
    State s;
    s.live = true;
    s.page = 1;
    s.w = std::lround(W / k), s.h = std::lround(H / k);
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    bool present = true;
    view->watching = [&] { return present; };
    chat.started = chat.online = chat.write = chat.talk = true;
    chat.disabled = false;
    const char *args[] = {"/usr/bin/sleep", "60", nullptr};
    chat.child = SDL_CreateProcess(args, true);
    using Json = Conversations::Json;
    auto list = [&](std::vector<int> unread, int turn) {
        Json rows = Json::array();
        const char *titles[] = {"Clanker Center", "Glass and light", "Project notes", "C++ study plan", "Vulkan", "Library"};
        for (int i = 0; i < 6; ++i)
            rows.push_back({{"key", to_string(i)}, {"title", titles[i]}, {"model", "OpenClaw"}, {"agent", "main"}, {"active", false}, {"disabled", false},
                            {"updated", Conversations::now() - i * 3700000LL}, {"section", i < 3 ? "category:Clanker" : "ungrouped"}, {"started", 0},
                            {"unread", std::ranges::contains(unread, i)}, {"mark", to_string(turn)}});
        chat.receive({{"type", "list"}, {"writable", true}, {"talker", true}, {"rows", rows},
                      {"sections", {{{"id", "category:Clanker"}, {"title", "Clanker Center"}}, {{"id", "ungrouped"}, {"title", "Other"}}}}});
    };
    list({}, 1);
    chat.key = "0", chat.sessionId = "x", chat.model = "Claude Opus 5.6";
    chat.messages = {{"q", "Hello", true}, {"a", "Hi there. **Bold** and `code`.", false}};
    Uint64 clock = 1000;
    auto draw = [&](string name = {}) {
        for (int i = 0; i < 3; ++i) {
            view->fixedTick = clock += 200;
            SDL_SetRenderTarget(r, canvas);
            SDL_SetRenderScale(r, k, k);
            SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
            SDL_RenderClear(r);
            view->draw();
        }
        if (!name.empty() && argc > 1) {
            auto out = SDL_RenderReadPixels(r, nullptr);
            assert(out && SDL_SavePNG(out, (string(argv[1]) + "/" + name + ".png").c_str()));
            SDL_DestroySurface(out);
        }
    };
    auto mouse = [&](Uint32 type, float x, float y) {
        SDL_Event e{};
        e.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) e.motion.x = x, e.motion.y = y;
        else e.button.button = SDL_BUTTON_LEFT, e.button.x = x, e.button.y = y;
        view->event(e);
    };
    auto key = [&](SDL_Keycode code) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = code;
        view->event(e);
    };
    chat.focused = true;
    draw();
    const auto small = view->editorBox;
    const int reading = view->transcriptBox.h;
    assert(small.h == 80 && !view->editorScrollMax);
    string story;
    for (int i = 1; i <= 7; ++i) story += (i > 1 ? "\n" : "") + string("Line ") + to_string(i);
    view->editDraft(story);
    draw();
    // Seven lines: the box grew upwards, everything is visible and the conversation made room.
    assert(view->editorBox.h == 80 + 4 * 21 && view->editorBox.y + view->editorBox.h == small.y + small.h && !view->editorScrollMax);
    assert(view->transcriptBox.h == reading - 4 * 21);
    for (int i = 8; i <= 40; ++i) story = "\nLine " + to_string(i) + " with a few more words, long enough to look like a real message", view->editDraft(story);
    draw();
    assert(view->editorBox.h == 80 + 9 * 21 && view->editorScrollMax == 28 * 21 && view->editorScroll == view->editorScrollMax);
    assert(view->editorThumb.h >= 20 && view->transcriptBox.h > 150);
    // Drag the bar to the very beginning. The cursor stays at the end, and typing goes back to it.
    auto &d = chat.draft();
    const auto thumb = view->editorThumb;
    mouse(SDL_EVENT_MOUSE_MOTION, thumb.x + 2, thumb.y + 5);
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, thumb.x + 2, thumb.y + 5);
    mouse(SDL_EVENT_MOUSE_MOTION, thumb.x - 60, 10);
    draw();
    assert(view->editorScroll == 0 && d.caret == d.text.size());
    mouse(SDL_EVENT_MOUSE_BUTTON_UP, thumb.x - 60, 10);
    mouse(SDL_EVENT_MOUSE_MOTION, thumb.x - 60, 300);
    assert(view->editorScroll == 0 && chat.scroll == 0);
    // A click lands on the line that is really shown there.
    const float x = view->editorBox.x + 16, y = view->editorBox.y + 9 + 21 * 2 + 10;
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
    mouse(SDL_EVENT_MOUSE_BUTTON_UP, x, y);
    assert(d.caret == d.text.find("Line 3"));
    key(SDLK_UP), key(SDLK_UP), key(SDLK_UP);
    assert(d.caret == 0);
    key(SDLK_DOWN);
    assert(d.caret == d.text.find("Line 2"));
    for (int i = 0; i < 60; ++i) key(SDLK_DOWN);
    assert(d.caret == d.text.size());
    draw();
    assert(view->editorScroll == view->editorScrollMax);
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y = 2;
    mouse(SDL_EVENT_MOUSE_MOTION, x, y);
    view->event(wheel);
    draw();
    assert(view->editorScroll < view->editorScrollMax && chat.scroll == 0);
    // One long paragraph wraps without line breaks; moving up and down walks its lines, one at a time.
    chat.draft().all();
    string word(900, 'm');
    view->editDraft(word);
    draw();
    const int lines = view->editing.size();
    assert(lines > 3);
    for (int i = 1; i < lines; ++i) key(SDLK_UP), assert(view->caretLine() == lines - 1 - i);
    chat.draft().all();
    key(SDLK_BACKSPACE), key(SDLK_UP), key(SDLK_DOWN);
    draw();
    assert(view->editorBox.h == 80 && d.text.empty());

    // Selecting with the mouse: any part, words, paragraphs, further than what is in view; keys extend it.
    const auto place = [&](size_t at) { // Where a byte of the text is on the screen
        int l = 0;
        while (l + 1 < int(view->editing.size()) && view->editing[l + 1].start <= at) ++l;
        return std::pair{view->editorBox.x + 15 + view->measure(d.text.substr(view->editing[l].start, at - view->editing[l].start), 15) + 1.f, view->editorBox.y + 9 + l * 21 - view->editorScroll + 10.f};
    };
    auto drag = [&](size_t from, size_t to) {
        const auto [x0, y0] = place(from);
        const auto [x1, y1] = place(to);
        mouse(SDL_EVENT_MOUSE_MOTION, x0, y0), mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x0, y0), mouse(SDL_EVENT_MOUSE_MOTION, x1, y1), mouse(SDL_EVENT_MOUSE_BUTTON_UP, x1, y1);
        draw();
    };
    auto part = [&] { const auto [a, b] = d.chosen(); return d.text.substr(a, b - a); };
    auto type = [&](const char *text) { SDL_Event e{}; e.type = SDL_EVENT_TEXT_INPUT, e.text.text = text, view->event(e); };
    auto press = [&](SDL_Keycode code, SDL_Keymod mod) { SDL_Event e{}; e.type = SDL_EVENT_KEY_DOWN, e.key.key = code, e.key.mod = mod, view->event(e); };
    view->editDraft("Olá mundo, quero selecionar\nsó uma parte deste texto\ne mais nada");
    draw();
    drag(d.text.find("quero"), d.text.find("quero") + 5);
    assert(part() == "quero" && chat.focused);
    draw("prompt-selection");
    drag(d.text.find("parte") + 5, d.text.find("mundo")); // Backwards, over two lines
    assert(part() == "mundo, quero selecionar\nsó uma parte");
    type("X");
    assert(d.text == "Olá X deste texto\ne mais nada" && !d.selected());
    const auto [wx, wy] = place(d.text.find("texto") + 2);
    for (int clicks : {2, 3}) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN, e.button.button = SDL_BUTTON_LEFT, e.button.clicks = clicks, e.button.x = wx, e.button.y = wy, view->event(e);
        e.type = SDL_EVENT_MOUSE_BUTTON_UP, view->event(e);
        assert(part() == (clicks == 2 ? "texto" : "Olá X deste texto"));
    }
    key(SDLK_BACKSPACE);
    assert(d.text == "\ne mais nada" && d.caret == 0);
    press(SDLK_RIGHT, SDL_KMOD_SHIFT), press(SDLK_RIGHT, SDL_KMOD_SHIFT | SDL_KMOD_CTRL);
    assert(part() == "\ne ");
    key(SDLK_LEFT);
    assert(!d.selected() && d.caret == 0);
    press(SDLK_A, SDL_KMOD_CTRL), type("é");
    assert(d.text == "é" && d.caret == 2);
    d.all(), key(SDLK_DELETE);
    for (int i = 0; i < 40; ++i) view->editDraft("line " + to_string(i) + "\n");
    draw();
    const auto [lx, ly] = place(d.text.size());
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, lx, ly), mouse(SDL_EVENT_MOUSE_MOTION, lx, view->editorBox.y - 30);
    for (int i = 0; i < 400 && view->editorScroll; ++i) draw();
    mouse(SDL_EVENT_MOUSE_MOTION, view->editorBox.x + 10, view->editorBox.y - 30);
    mouse(SDL_EVENT_MOUSE_BUTTON_UP, view->editorBox.x + 10, view->editorBox.y - 30);
    assert(!view->editorScroll && d.chosen().first == 0 && part() == d.text);
    key(SDLK_BACKSPACE), draw();
    assert(d.text.empty());

    // Unread: other chats keep the ball, the one on the screen is read at once, but only while someone looks.
    list({0, 1, 4}, 2);
    assert(view->unreadChats() == 3);
    present = false;
    view->acknowledge();
    assert(view->unreadChats() == 3 && !chat.queue.contains("\"seen\""));
    present = true;
    s.page = 0;
    view->acknowledge();
    assert(view->unreadChats() == 3);
    s.page = 1;
    view->acknowledge();
    assert(view->unreadChats() == 2 && chat.queue.contains("\"seen\"") && !chat.unread(chat.rows[0]));
    list({0, 1, 4}, 2); // An older list must not bring it back; a new reply does.
    assert(view->unreadChats() == 2);
    present = false;
    list({0, 1, 4}, 3);
    view->acknowledge();
    assert(view->unreadChats() == 3);
    chat.collapsed.insert("ungrouped");
    view->editDraft("First line of a long message\nSecond line\nThird line\nFourth line\nFifth line");
    for (int i = 6; i < 16; ++i) view->editDraft("\nLine " + to_string(i));
    view->mx = view->my = -1;
    for (int look = 0; look < State::Looks; ++look) {
        s.theme = look;
        s.page = 1;
        draw("chat-" + to_string(look));
        s.page = 0;
        draw("home-" + to_string(look));
        s.compact = true;
        draw("compact-" + to_string(look));
        s.compact = false;
    }
    SDL_DestroyTexture(canvas);
    view.reset();
    SDL_DestroyRenderer(r);
    releaseModelDevice();
    SDL_DestroyWindow(w);
    SDL_Quit();
    puts("OK: growing message box, scroll bar, arrows, wheel, clicks and unread marks");
}
