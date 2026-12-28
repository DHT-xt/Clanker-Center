// Side panel, end to end: native view, real helper, real Chromium, simulated Gateway.
#include "ui.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <fstream>
int main() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::absolute("build/panel-check/My files");
    fs::remove_all(dir);
    fs::create_directories(dir / "archive");
    auto put = [&](const char *name, const string &text) { std::ofstream(dir / name) << text; };
    put("archive/notes.txt", "old notes\n");
    put("wave.cpp", "#include <cmath>\n\n// A long comment that has to wrap because the panel is much narrower than this very long line of text.\nfloat wave(float x) {\n\treturn std::sin(x);\n}\n");
    string guide = "# Wave guide\n\nThe demo draws **two waves**. See the [SDL docs](https://wiki.libsdl.org/).\n\n![Preview](pic.png)\n\n## Parameters\n\n| Name | Default | Meaning |\n|---|---|---|\n| speed | 1.0 | How fast the wave moves |\n| height | 40 | Peak in pixels |\n\n```cpp\nauto y = std::sin(x * speed);\n```\n\n> Keep `height` below half the canvas.\n\n";
    for (int i = 1; i < 40; ++i) guide += "- Item " + to_string(i) + "\n";
    put("guide.md", guide);
    fs::copy_file("previews/A-compact.png", dir / "pic.png");
    put("card.json", R"({"markdown":"Writing the **final check**.","steps":[{"step":"Write the guide","status":"completed"},{"step":"Move the old notes to the archive","status":"completed"},{"step":"Render the wave demo and confirm that it opens in the preview","status":"in_progress"},{"step":"Share the result","status":"pending"}]})");
    put("demo.html", R"(<!doctype html><meta charset=utf-8><title>Wave</title><style>html{background:#0d1024;color:#e8ecff;font:16px sans-serif}body{margin:0;padding:24px;height:1500px}button{font:inherit;padding:12px 20px;border:0;border-radius:10px;background:#7df;position:absolute;left:24px;top:90px;width:160px;height:48px}input{position:absolute;left:24px;top:160px;width:200px;height:36px;font:inherit}canvas{position:absolute;left:24px;top:220px}</style>
<h1 style="margin:0">Wave demo</h1><button onclick="document.documentElement.style.background='#0a0';this.textContent='Clicked'">Click me</button><input oninput="if(this.value=='Olá 1')document.documentElement.style.background='#00a'"><canvas id=c width=420 height=200></canvas><script>const x=c.getContext('2d');x.strokeStyle='#7df';x.lineWidth=3;x.beginPath();for(let i=0;i<420;i++)x.lineTo(i,100+60*Math.sin(i/30));x.stroke()</script>)");
    put("wave_app.py", R"(import sys
from PySide6.QtCore import Qt, QPointF
from PySide6.QtGui import QPainter, QPen, QColor, QPolygonF
from PySide6.QtWidgets import *
from math import sin
class Wave(QWidget):
    k = 1.0
    def paintEvent(self, _):
        p = QPainter(self); p.setRenderHint(QPainter.Antialiasing); p.fillRect(self.rect(), QColor('#0d1024')); p.setPen(QPen(QColor('#7df'), 3))
        p.drawPolyline(QPolygonF([QPointF(x, self.height() / 2 + 60 * sin(x / 40 * self.k)) for x in range(self.width())]))
app = QApplication(sys.argv); app.setStyle('Fusion')
w = QMainWindow(); w.setWindowTitle('Wave studio'); c = QWidget(); w.setCentralWidget(c); l = QVBoxLayout(c)
m = w.menuBar().addMenu('File'); m.addAction('Quit', lambda: (print('Traceback: example of a long message that explains what went wrong here', file=sys.stderr), sys.exit(2)))
wave = Wave(); l.addWidget(wave, 1); row = QHBoxLayout(); l.addLayout(row)
s = QSlider(Qt.Horizontal); s.setRange(5, 40); s.setValue(10); row.addWidget(QLabel('Frequency')); row.addWidget(s)
def change(v): wave.k = v / 10; wave.update()
s.valueChanged.connect(change)
e = QLineEdit(); e.setPlaceholderText('Title'); l.addWidget(e)
b = QPushButton('Paint it green'); l.addWidget(b); b.setMinimumHeight(40)
b.clicked.connect(lambda: b.setStyleSheet('background:#00a000'))
e.textChanged.connect(lambda t: t == 'Olá' and b.setStyleSheet('background:#0000b0'))
w.resize(640, 480); w.show(); app.exec()
)");
    fs::create_directories(dir / "config");
    fs::create_directories(dir / "saved");
    put("config/user-dirs.dirs", "XDG_DOWNLOAD_DIR=\"" + (dir / "saved").string() + "\"\n");
    SDL_setenv_unsafe("XDG_CONFIG_HOME", (dir / "config").c_str(), 1);
    SDL_setenv_unsafe("CLANKER_TEST_DIR", dir.c_str(), 1);
    assert(SDL_Init(SDL_INIT_VIDEO));
    auto w = SDL_CreateWindow("Panel check", 1876, 998, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    State s;
    s.live = true;
    s.page = 1;
    s.theme = State::Jupiter;
    auto fit = [&](int pw, int ph) {
        SDL_SetWindowSize(w, pw, ph);
        SDL_SyncWindow(w);
        float k = std::min({pw / 1120.f, ph / 780.f, std::max(1.f, std::min(pw / 1420.f, ph / 900.f))});
        SDL_SetRenderScale(r, k, k);
        s.w = std::lround(pw / k);
        s.h = std::lround(ph / k);
    };
    fit(1876, 998);
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    chat.helper = "tests/panel_gateway.mjs";
    auto draw = [&](const char *name = nullptr) {
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
        SDL_RenderClear(r);
        view->draw();
        if (name) {
            auto shot = SDL_RenderReadPixels(r, nullptr);
            assert(shot && SDL_SavePNG(shot, ("build/panel-check/" + string(name) + ".png").c_str()));
            SDL_DestroySurface(shot);
        }
        SDL_RenderPresent(r);
    };
    auto wait = [&](const char *what, auto ready) {
        auto t = SDL_GetTicks();
        while (!ready() && SDL_GetTicks() - t < 15000) {
            view->poll();
            draw();
            SDL_Delay(15);
        }
        if (!ready()) {
            fprintf(stderr, "Timed out: %s  (%s / %s)\n", what, chat.notice.c_str(), chat.doc.error.c_str());
            abort();
        }
        draw();
    };
    auto settle = [&](int ms) {
        for (auto t = SDL_GetTicks(); SDL_GetTicks() - t < Uint64(ms);) {
            view->poll();
            draw();
            SDL_Delay(15);
        }
    };
    auto mouse = [&](Uint32 type, float x, float y) {
        SDL_Event e{};
        e.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) e.motion.x = x, e.motion.y = y;
        else if (type == SDL_EVENT_MOUSE_WHEEL) e.wheel.y = -2;
        else e.button.button = SDL_BUTTON_LEFT, e.button.clicks = 1, e.button.x = x, e.button.y = y;
        view->event(e);
    };
    auto press = [&](float x, float y) {
        mouse(SDL_EVENT_MOUSE_MOTION, x, y);
        draw();
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, x, y);
        draw();
    };
    auto has = [&](int a) { return std::any_of(view->hits.begin(), view->hits.end(), [&](auto &h) { return h.second == a && h.first.w > 0; }); };
    auto click = [&](int action) {
        for (auto &[box, a] : view->hits)
            if (a == action && box.w > 0 && box.h > 0) return press(box.x + box.w / 2, box.y + box.h / 2);
        fprintf(stderr, "No target %d\n", action);
        abort();
    };
    auto file = [&](const string &name) {
        for (size_t i = 0; i < view->hitFilesTouched.size(); ++i)
            if (view->hitFilesTouched[i].ends_with("/" + name)) return click(Native::PanelFile + int(i));
        fprintf(stderr, "No file %s\n", name.c_str());
        abort();
    };
    // Average colour of a small patch of the page.
    auto pixel = [&](int x, int y) {
        SDL_Rect area{view->pixels(view->pageBox.x + x), view->pixels(view->pageBox.y + y), 4, 4};
        draw();
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
        SDL_RenderClear(r);
        view->draw();
        auto shot = SDL_RenderReadPixels(r, &area);
        Uint8 c[4]{};
        SDL_ReadSurfacePixel(shot, 1, 1, c, c + 1, c + 2, c + 3);
        SDL_DestroySurface(shot);
        SDL_RenderPresent(r);
        return std::array<int, 3>{c[0], c[1], c[2]};
    };
    draw();
    wait("list", [&] { return chat.online && !chat.rows.empty(); });
    chat.open(chat.rows[0].key);
    wait("details", [&] { return chat.details.ready && chat.details.files.size() == 5; });
    assert(chat.details.steps.size() == 4 && chat.details.files[0].kind == "moved" && chat.details.files[0].from.ends_with("notes.txt"));
    assert(view->panelBox.w == 320 && view->rosterBox.w > 0 && view->recentSteps().size() == 3);
    draw("details");
    click(Native::PanelStep);
    assert(view->openActivity.size() == 1);
    draw("activity");
    // Two document cards in the reply, one each.
    assert(std::count_if(view->blocks.back().lines.begin(), view->blocks.back().lines.end(), [](auto &l) { return l.kind == Native::RichLine::Media; }) == 3);
    // Every file offers a download, and a preview when there is something to show.
    assert(view->hitSave.size() == 8 && view->hitPreview.size() == 8);
    auto by = [&](std::vector<string> &list, int base, const string &name) {
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i].ends_with("/" + name)) return click(base + int(i));
        fprintf(stderr, "No button for %s\n", name.c_str());
        abort();
    };
    for (auto name : {"guide.md", "guide (1).md"}) {
        by(view->hitSave, Native::FileSave, "guide.md");
        wait("download", [&] { return chat.notice.ends_with(string("/saved/") + name); });
        assert(fs::file_size(dir / "saved" / name) == fs::file_size(dir / "guide.md"));
    }
    assert(!chat.doc.open);
    // Markdown opens from its card in the chat.
    for (size_t i = 0; i < view->hitMedia.size(); ++i)
        if (view->hitMedia[i].ends_with("guide.md")) {
            click(Native::ChatMedia + int(i));
            break;
        }
    wait("markdown", [&] { return chat.doc.view == "md" && !chat.doc.loading; });
    assert(view->panelBox.w > 340 && chat.doc.parts.size() == 3 && view->panelMax > 0);
    settle(200);
    draw("markdown");
    mouse(SDL_EVENT_MOUSE_WHEEL, 0, 0);
    int before = view->docScroll;
    mouse(SDL_EVENT_MOUSE_MOTION, view->panelBody.x + 50, view->panelBody.y + 80);
    mouse(SDL_EVENT_MOUSE_WHEEL, 0, 0);
    assert(view->docScroll > before);
    put("guide.md", "# Changed\n");
    wait("live update", [&] { return chat.doc.text == "# Changed\n"; });
    click(Native::DocSource);
    wait("source", [&] { return chat.doc.view == "text"; });
    click(Native::DocClose);
    assert(!chat.doc.open && view->panelBox.w == 320);
    file("wave.cpp");
    wait("code", [&] { return chat.doc.view == "text" && !chat.doc.loading; });
    assert(view->codeLines.size() > 7 && view->codeLines.back().number == 7);
    draw("code");
    click(Native::PanelDetails);
    // HTML runs for real.
    file("demo.html");
    wait("page", [&] { return view->pageTexture != nullptr; });
    wait("page size", [&] { return std::abs(view->pageTexture->w - view->pixels(view->pageBox.w)) <= 1; });
    settle(500);
    assert((pixel(400, 20) == std::array<int, 3>{13, 16, 36}));
    draw("page");
    press(view->pageBox.x + 60, view->pageBox.y + 110);
    assert(view->pageFocus && view->wantsText());
    wait("click in page", [&] { return pixel(400, 20)[1] > 150; });
    press(view->pageBox.x + 60, view->pageBox.y + 175);
    for (auto part : {"O", "l", "á", " 1"}) {
        SDL_Event e{};
        if (string(part) == " 1") {
            e.type = SDL_EVENT_KEY_DOWN;
            e.key.key = SDLK_SPACE;
            view->event(e);
            part = "1";
        }
        e = {};
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.text = part;
        view->event(e);
    }
    wait("typing in page", [&] { return pixel(400, 20)[2] > 150; });
    assert(chat.draft().text.empty());
    assert(view->dismiss() && !view->pageFocus);
    // Dragging the divider resizes the page after release.
    const int wide = view->pageBox.w, gx = view->gripBox.x + 6, gy = view->gripBox.y + 300;
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, gx, gy);
    mouse(SDL_EVENT_MOUSE_MOTION, gx + 120, gy);
    draw();
    mouse(SDL_EVENT_MOUSE_BUTTON_UP, gx + 120, gy);
    wait("resize", [&] { return view->pageBox.w < wide - 80 && std::abs(view->pageTexture->w - view->pixels(view->pageBox.w)) <= 1; });
    // A page at rest stops costing anything.
    settle(1200);
    assert(!view->busyView());
    // Covered by a dialog, the page neither sees input nor keeps running.
    s.act(Search);
    settle(200);
    assert(view->pagePaused && !view->wantsText());
    s.act(Close);
    settle(300);
    assert(!view->pagePaused);
    // A Qt program, isolated, in the same panel.
    click(Native::DocClose);
    settle(100);
    by(view->hitPreview, Native::FilePreview, "wave_app.py");
    wait("program", [&] { return chat.doc.view == "app" && view->pageTexture && chat.doc.title == "Wave studio"; });
    wait("program size", [&] { return std::abs(view->pageTexture->w - view->pixels(view->pageBox.w)) <= 1; });
    settle(500);
    draw("program");
    const int bw = view->pageBox.w, bh = view->pageBox.h;
    press(view->pageBox.x + bw / 2, view->pageBox.y + bh - 28);
    wait("button in program", [&] { auto c = pixel(30, bh - 20); return c[1] > c[0] + 80 && c[1] > c[2] + 80; });
    press(view->pageBox.x + bw / 2, view->pageBox.y + bh - 62);
    for (auto part : {"O", "l", "á"}) {
        SDL_Event e{};
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.text = part;
        view->event(e);
    }
    wait("typing in program", [&] { auto c = pixel(30, bh - 20); return c[2] > c[0] + 80 && c[2] > c[1] + 80; });
    draw("program-used");
    assert(view->dismiss() && !view->pageFocus);
    click(Native::DocNatural);
    wait("own size", [&] { return chat.doc.natural && view->pageTexture && view->pageTexture->w >= 640; });
    click(Native::DocSource);
    wait("program source", [&] { return chat.doc.view == "text" && chat.doc.app; });
    click(Native::DocSource);
    wait("program again", [&] { return chat.doc.view == "app" && view->pageTexture && !chat.doc.title.empty(); });
    settle(500);
    // The program's own menu opens and closes it. Its message stays readable.
    press(view->pageBox.x + 14, view->pageBox.y + 10);
    settle(400);
    draw("program-menu");
    press(view->pageBox.x + 24, view->pageBox.y + 34);
    wait("program ended", [&] { return !chat.doc.error.empty(); });
    assert(chat.doc.log.find("explains what went wrong") != string::npos);
    draw("program-error");
    click(Native::DocClose);
    settle(100);
    file("demo.html");
    wait("page again", [&] { return view->pageTexture != nullptr; });
    // Smaller windows: the list gives way first.
    fit(1120, 780);
    settle(300);
    draw("narrow");
    assert(view->panelBox.w && !view->rosterBox.w && view->transcriptBox.w > 350);
    click(Native::PanelToggle);
    assert(!view->panelBox.w && view->rosterBox.w);
    settle(100);
    click(Native::PanelToggle);
    click(Native::DocClose);
    assert(view->panelBox.w);
    draw("narrow-details");
    fit(1876, 998);
    s.theme = State::Pso;
    draw("details-pso");
    assert(!has(Native::DocClose));
    view.reset();
    SDL_DestroyRenderer(r);
    releaseModelDevice();
    SDL_DestroyWindow(w);
    SDL_Quit();
    puts("OK: plan, files, moves, activity, downloads, Markdown, code, live Qt program and HTML with mouse and keyboard, resize, narrow windows");
}
