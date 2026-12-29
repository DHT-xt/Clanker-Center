// Test-only access to the native widget tree. Never issue a live send or create.
#include "ui.cpp"
#include <cassert>
#include <cstdio>
int main(int argc, char **argv) {
    assert(SDL_Init(SDL_INIT_VIDEO));
    auto w = SDL_CreateWindow("Chat UI check", 1320, 840, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    auto r = SDL_CreateRenderer(w, "vulkan");
    assert(r);
    State s;
    s.live = true;
    auto view = std::make_unique<Native>(r, s);
    auto &chat = view->chat;
    auto draw = [&](const char *preview = nullptr) {
        SDL_SetRenderDrawColor(r, 13, 16, 23, 255);
        SDL_RenderClear(r);
        view->draw();
        if (preview) {
            auto shot = SDL_RenderReadPixels(r, nullptr);
            assert(shot && SDL_SavePNG(shot, preview));
            SDL_DestroySurface(shot);
        }
        SDL_RenderPresent(r);
    };
    auto wait = [&](auto ready) {
        auto t = SDL_GetTicks();
        while (!ready() && SDL_GetTicks() - t < 18000) {
            view->poll();
            SDL_Delay(20);
        }
        if (!ready()) {
            fprintf(stderr, "Status: %s\n", chat.notice.c_str());
            abort();
        }
        draw();
    };
    auto click = [&](int x, int y) {
        SDL_Event e{};
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = x;
        e.button.y = y;
        for (auto t : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
            e.type = t;
            view->event(e);
        }
        e.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
        view->event(e);
        draw();
    };
    auto clickAction = [&](int action) {
        for (auto &[box, a] : view->hits)
            if (a == action && box.w > 0 && box.h > 0)
                return click(box.x + box.w / 2, box.y + box.h / 2);
        fprintf(stderr, "No visible target %d\n", action);
        abort();
    };
    if (argc == 2) {
        draw();
        wait([&] { return chat.online && !chat.rows.empty(); });
        printf("OK: live list, %zu web sessions\n", chat.rows.size());
        size_t placed = 0;
        for (auto &section : chat.sections) {
            auto n = std::count_if(chat.rows.begin(), chat.rows.end(), [&](auto &v) { return v.section == section.id; });
            printf("  %s: %zd\n", section.title.c_str(), n);
            placed += n;
        }
        assert(placed == chat.rows.size());
        click(94, 167);
        assert(s.page == 1);
        auto row =
            std::find_if(chat.rows.begin(), chat.rows.end(), [&](auto &v) { return v.key == argv[1]; });
        assert(row != chat.rows.end());
        chat.reveal = argv[1];
        draw();
        clickAction(Native::ChatRow + int(row - chat.rows.begin()));
        wait([&] { return chat.key == argv[1] && !chat.loading && !chat.messages.empty(); });
        assert(view->wantsText());
        auto n = chat.messages.size();
        printf("OK: live messages=%zu, scrollPx=%d, history=%d\n", n, chat.maxScroll, chat.more);
        if (chat.active) {
            assert(view->busyView() && chat.since > 0);
            printf("OK: live run, elapsed %s\n", Native::elapsed(chat.now() - chat.since).c_str());
        }
        if (chat.more) {
            clickAction(Native::ChatOlder);
            wait([&] { return !chat.fetching && chat.messages.size() > n; });
            printf("OK: backfill=%zu\n", chat.messages.size() - n);
        }
        SDL_Event e{};
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.text = "Olá, ação 123";
        view->event(e);
        draw();
        assert(chat.draft().text == "Olá, ação 123");
        e = {};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = SDLK_RETURN;
        e.key.mod = SDL_KMOD_SHIFT;
        view->event(e);
        assert(chat.draft().text.ends_with("\n"));
        s.act(Search);
        draw();
        assert(!view->wantsText());
        clickAction(Close); // A click outside only closes the search.
        assert(s.theme == State::Pso && !view->cornerMenu && !s.modal);
        s.act(Close);
        draw();
        clickAction(Native::ProfileOpen);
        assert(view->cornerMenu && !view->wantsText());
        view->cornerSince -= 1000;
        draw();
        clickAction(Native::CornerPick + 1);
        clickAction(Theme + State::Jupiter);
        assert(s.theme == State::Jupiter && s.page == Native::SettingsPage && !view->cornerMenu && chat.draft().text == "Olá, ação 123\n");
        s.act(Page);
        draw();
        assert(!view->wantsText());
        s.act(Page + 1);
        draw();
        assert(view->wantsText());
        assert(chat.queue.empty() && chat.pending.empty());
        puts("OK: input, modal isolation, draft and theme");
    } else {
        chat.started = chat.online = chat.write = true;
        chat.disabled = false;
        s.page = 1;
        for (auto title : {"Clanker Center", "Glass and light", "Project notes", "C++ study plan",
                           "Vulkan playground", "Material library"}) {
            int i = chat.rows.size();
            chat.rows.push_back({to_string(i), title, "OpenClaw", "main", false, false,
                                 (long long)std::time(nullptr) * 1000 - i * 3760000LL,
                                 i == 0 || i == 2 ? "category:Clanker Center" : i == 4 ? "category:Harbor" : "ungrouped"});
        }
        chat.sections = {{"category:Harbor", "Harbor"}, {"category:Clanker Center", "Clanker Center"},
                         {"category:Ideas", "Ideas"}, {"ungrouped", "Other"}};
        chat.rows[4].active = true;
        chat.key = "0";
        chat.sessionId = "demo";
        chat.focused = true;
        chat.model = "OpenClaw";
        chat.messages = {
            {"1", "Compare the two visual directions for Clanker Center.", true},
            {"2",
             "PSO uses cut corners and a silver-violet palette. Jupiter pairs soft glass with a green aurora "
             "and a serif headline.\n\nSwitch themes beside Search to compare them without leaving this "
             "conversation.\n\n## References\n- Guide: [SDL3 documentation](https://wiki.libsdl.org/SDL3/FrontPage)\n"
             "- Artwork: https://www.jpl.nasa.gov/galleries/visions-of-the-future/.\n"
             "1. **Bold**, `inline code` and [a local file](file:///etc/passwd)\n```cpp\nauto claw = wave();\n```",
             false},
            {"3", "Can I keep my draft while I switch?", true},
            {"4", "Yes. Each conversation keeps its own draft while this window is open.", false}};
        chat.messages.push_back({"5", "Great, now tidy up the sidebar.", true});
        chat.active = true;
        chat.since = chat.now() - 73000;
        view->fixedTick = 24000 + 240;
        draw("build/gateway-check/chat-pso.png");
        assert(view->busyView());
        std::vector<string> opened;
        view->openLink = [&](const string &url) { opened.push_back(url); return true; };
        auto links = view->hitLinks;
        assert(std::count(links.begin(), links.end(), "https://wiki.libsdl.org/SDL3/FrontPage") == 1);
        assert(std::count(links.begin(), links.end(), "https://www.jpl.nasa.gov/galleries/visions-of-the-future/") == 1);
        assert(std::none_of(links.begin(), links.end(), [](auto &u) { return u.starts_with("file"); }));
        clickAction(Native::ChatLink);
        assert(opened == std::vector<string>{links[0]});
        // A target that changes between press and release must not fire.
        view->pressedKey = "https://other.example/";
        view->activate(Native::ChatLink);
        assert(opened.size() == 1);
        auto has = [&](int a) { return std::any_of(view->hits.begin(), view->hits.end(), [&](auto &h) { return h.second == a; }); };
        assert(has(Native::ChatRow) && has(Native::ChatRow + 2));
        clickAction(Native::ChatSection + 1);
        assert(!has(Native::ChatRow) && !has(Native::ChatRow + 2) && has(Native::ChatRow + 1));
        clickAction(Native::ChatSection + 1);
        assert(has(Native::ChatRow));
        for (auto [ms, name] : {std::pair{0, "0s"}, {73000, "1m 13s"}, {3720000, "1h 02m"}})
            assert(Native::elapsed(ms) == name);
        for (int i = 0; i < 24; ++i) {
            view->fixedTick = 24000 + i * 50;
            draw(("build/gateway-check/claw-" + to_string(100 + i) + ".png").c_str());
        }
        view->fixedTick = 24000 + 240;
        s.theme = State::Jupiter;
        draw("build/gateway-check/chat-jupiter.png");
        // A maximized 1080p window: fractional scale, so lettering must match physical pixels.
        const string dir = "build/gateway-check/", root = std::filesystem::current_path().string() + "/";
        SDL_SetWindowSize(w, 1876, 998);
        SDL_SyncWindow(w);
        int pw = 0, ph = 0;
        SDL_GetRenderOutputSize(r, &pw, &ph);
        assert(pw == 1876 && ph == 998);
        const float k = 998 / 900.f;
        SDL_SetRenderScale(r, k, k);
        s.w = std::lround(pw / k);
        s.h = std::lround(ph / k);
        draw();
        assert(view->scale == k);
        for (auto &[key, g] : view->glyphs)
            if (g.t) assert(g.t->w == g.w && g.t->h == g.h);
        auto saved = chat.messages;
        auto pic = [&](const char *id, const char *name, const char *mime, const char *file) {
            chat.mediaPath[id] = file ? root + dir + file : root + "README.md";
            return Conversations::Part{"", {id, name, mime, true, 0, 0, 0}, true};
        };
        chat.messages = {
            {"a", "", true, {{"Here is the reference and the data.", {}, false}, pic("jpg", "ref.jpg", "image/jpeg", "sample.jpg")}},
            {"b", "", false,
             {{"## Results 🟢\nBoth versions, side by side ✅\n\n| Card | VRAM | Notes |\n|:--|--:|---|\n"
               "| Card A | 8 GB | The smaller card, fine for the interface and **small** models |\n"
               "| Card B | 24 GB | See [the specs](https://www.nvidia.com/) or `nvidia-smi` |\n\nPreview:", {}, false},
              pic("webp", "render.webp", "image/webp", "sample.webp"),
              pic("bad", "broken.png", "image/png", nullptr),
              {"", {"zip", "assets.zip", "application/zip", false, 0, 0, 3342256}, true}}}};
        chat.revision++;
        chat.active = false;
        for (int i = 0; i < 8; ++i) { // Only visible pictures load, and sizes settle after decoding.
            chat.scroll = i < 4 ? 99999 : 0;
            draw(i == 3 ? (dir + "media-top.png").c_str() : nullptr);
        }
        assert(view->pictures.at("jpg").texture && view->pictures.at("webp").texture && view->pictures.at("bad").failed);
        assert(chat.attach("0", root + dir + "sample.jpg") && chat.attach("0", root + "README.md"));
        assert(!chat.attach("0", root + dir + "sample.jpg") && !chat.attach("0", root + "native") && !chat.attach("other", root + "README.md"));
        chat.notice.clear();
        draw((dir + "media.png").c_str());
        assert(view->chipHeight() == 82 && view->pictures.at("file:" + root + dir + "sample.jpg").texture);
        assert(chat.attach("0", root + dir + "clip.mp4"));
        chat.mediaPath["poster:file:" + root + dir + "clip.mp4"] = root + dir + "home.png"; // Stands in for ffmpeg.
        draw();
        draw((dir + "chips.png").c_str());
        assert(view->pictures.at("poster:file:" + root + dir + "clip.mp4").texture);
        chat.draft().files.pop_back();
        draw();
        // An inert child lets requests queue up for inspection. Nothing reaches OpenClaw.
        const char *idle[] = {"sleep", "60", nullptr};
        chat.child = SDL_CreateProcess(idle, true);
        std::vector<string> files;
        view->openFile = [&](const string &path) { files.push_back(path); return true; };
        auto media = [&](const string &id) {
            for (size_t i = 0; i < view->hitMedia.size(); ++i)
                if (view->hitMedia[i] == id) return clickAction(Native::ChatMedia + int(i));
            abort();
        };
        media("webp"); // Opens here, and from there in the system's viewer
        draw();
        assert(view->peek.open && files.empty());
        clickAction(Native::ChatPeekOpen);
        assert(files.size() == 1 && files[0].ends_with("sample.webp"));
        view->dismiss();
        draw();
        media("zip");
        assert(chat.queue.find("\"op\":\"save\"") != string::npos);
        chat.queue.clear();
        clickAction(Native::ChatDetach);
        assert(chat.draft().files.size() == 1);
        // Editing text must not lose attachments.
        chat.draft().text = "abc";
        chat.draft().caret = 3;
        chat.draft().all();
        SDL_Event key{};
        key.type = SDL_EVENT_KEY_DOWN;
        key.key.key = SDLK_BACKSPACE;
        view->event(key);
        assert(chat.draft().text.empty() && chat.draft().files.size() == 1);
        draw();
        clickAction(Native::ChatSend);
        assert(chat.pending == "0" && chat.queue.find("README.md") != string::npos);
        chat.receive({{"type", "error"}, {"op", "attach"}, {"key", "0"}, {"code", "attachment"}});
        assert(chat.pending.empty() && chat.draft().files.size() == 1);
        chat.queue.clear();
        chat.notice.clear();
        draw();
        clickAction(Native::ChatDetach);
        // Group menu: blocks what is behind it, Escape closes it, choosing a group sends one move.
        for (auto &[box, a] : view->hits)
            if (a == Native::ChatRow + 1) {
                SDL_Event e{};
                e.type = SDL_EVENT_MOUSE_BUTTON_UP;
                e.button.button = SDL_BUTTON_RIGHT;
                e.button.x = box.x + 80;
                e.button.y = box.y + 20;
                view->event(e);
                break;
            }
        assert(view->menuKey == "1");
        draw();
        assert(!has(Native::ChatRow) && !has(Native::ChatSend) && !view->wantsText());
        assert(view->dismiss() && !view->dismiss());
        view->openMenu("1", 400, 300);
        draw();
        auto choose = [&](const string &id) {
            for (size_t i = 0; i < view->menuGroups.size(); ++i)
                if (view->menuGroups[i] == id) return clickAction(Native::ChatMenu + int(i));
            abort();
        };
        choose("sub:group"), choose("group:category:Ideas");
        assert(chat.queue.find("\"category\":\"Ideas\"") != string::npos && chat.queue.find("\"key\":\"1\"") != string::npos);
        chat.queue.clear();
        // Deleting always asks first, and a fresh dialog ignores a double click.
        auto rightClick = [&](int action) {
            for (auto &[box, a] : view->hits)
                if (a == action) {
                    SDL_Event e{};
                    e.type = SDL_EVENT_MOUSE_BUTTON_UP;
                    e.button.button = SDL_BUTTON_RIGHT;
                    e.button.x = box.x + 40;
                    e.button.y = box.y + 12;
                    view->event(e);
                    return draw();
                }
            abort();
        };
        rightClick(Native::ChatRow + 1);
        draw((dir + "menu.png").c_str());
        choose("sub:advanced"), choose("delete");
        assert(view->confirm.open && chat.queue.empty() && !has(Native::ChatRow) && !view->wantsText());
        clickAction(Native::ChatConfirm);
        assert(view->confirm.open && chat.queue.empty());
        clickAction(Native::ChatCancel);
        assert(!view->overlayOpen() && chat.queue.empty());
        rightClick(Native::ChatRow + 1);
        choose("sub:advanced"), choose("delete");
        SDL_Delay(400);
        draw((dir + "delete.png").c_str());
        clickAction(Native::ChatConfirm);
        assert(chat.queue == "{\"key\":\"1\",\"op\":\"delete\"}\n");
        chat.queue.clear();
        rightClick(Native::ChatRow + 4);
        choose("sub:advanced");
        for (size_t i = 0; i < view->menuGroups.size(); ++i) assert(view->menuGroups[i] != "delete" || !has(Native::ChatMenu + int(i))); // It is working.
        view->dismiss();
        draw();
        rightClick(Native::ChatSection + 1);
        choose("group-delete");
        assert(!view->confirm.chat && view->confirm.count == 2);
        SDL_Delay(400);
        clickAction(Native::ChatConfirm);
        assert(chat.queue == "{\"name\":\"Clanker Center\",\"op\":\"delete-group\"}\n");
        chat.queue.clear();
        // Voice, with a generated tone instead of the real microphone and no sound output.
        chat.talk = true;
        draw();
        clickAction(Native::ChatMic);
        assert(chat.dictation == Conversations::Starting);
        chat.queue.clear();
        view->openMicrophone = [](const SDL_AudioSpec &spec) {
            auto tone = SDL_CreateAudioStream(&spec, &spec);
            std::vector<Sint16> wave(spec.freq);
            for (size_t i = 0; i < wave.size(); ++i) wave[i] = Sint16(9000 * std::sin(i * .3));
            SDL_PutAudioStreamData(tone, wave.data(), int(wave.size() * 2));
            return tone;
        };
        chat.receive({{"type", "dictation"}, {"state", "ready"}, {"key", "0"}, {"rate", 8000}});
        chat.dictation = Conversations::Recording;
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
        SDL_InitSubSystem(SDL_INIT_AUDIO);
        view->readMicrophone();
        view->microphone = view->openMicrophone({SDL_AUDIO_S16LE, 1, 8000});
        view->micStart = SDL_GetTicks();
        view->readMicrophone();
        view->sendAudio(false);
        assert(std::count(chat.queue.begin(), chat.queue.end(), '\n') == 5 && view->micLevel > .3f);
        draw((dir + "dictation.png").c_str());
        clickAction(Native::ChatMic);
        assert(chat.dictation == Conversations::Writing && chat.queue.find("dictate-stop") != string::npos && !view->microphone);
        chat.queue.clear();
        chat.draft().text = "Antes";
        chat.draft().caret = 5;
        chat.receive({{"type", "dictation"}, {"state", "text"}, {"key", "0"}, {"text", "do ditado."}});
        chat.receive({{"type", "dictation"}, {"state", "done"}, {"key", "0"}});
        assert(chat.draft().text == "Antes do ditado." && chat.dictation == Conversations::Quiet);
        chat.draft() = {};
        chat.messages = {{"say", "Ready to be read.", false}};
        chat.revision++;
        draw();
        clickAction(Native::ChatSpeak);
        assert(chat.queue.find("\"op\":\"speak\"") != string::npos && !chat.speechId.empty());
        draw();
        clickAction(Native::ChatSpeak);
        assert(chat.speechId.empty() && chat.queue.find("speak-stop") != string::npos);
        chat.queue.clear();
        // One reply: sentences with quiet steps between them, and a bubble for the person on the right.
        chat.messages = {{"q", "Show me the chair that was made in Blender", true}};
        chat.active = true;
        chat.since = chat.now() - 7000;
        Conversations::Json list = Conversations::Json::array();
        list.push_back({{"text", "I will look for the chair among the Blender files."}});
        auto step = [&](int i, const char *state) {
            list.push_back({{"tool", {{"id", "s" + to_string(i)}, {"label", i % 2 ? "List the models in the folder" : "Read file"},
                                      {"detail", i % 2 ? "find /work/models -iname '*chair*.blend' -printf '%TF %p\\n' | sort -r | head -20 && du -sh /work/models/SampleChair" : "/work/models/SampleChair/README.md"},
                                      {"state", state}}}});
        };
        step(1, "done");
        step(2, "failed");
        list.push_back({{"text", "I found the **Sample Chair**. Opening the file."}});
        for (int i = 3; i < 10; ++i) step(i, i == 9 ? "running" : "done");
        chat.receive({{"type", "stream"}, {"key", "0"}, {"text", "x"}, {"parts", list}});
        draw((dir + "steps.png").c_str());
        assert(view->blocks.size() == 2 && view->blocks[0].user && view->blocks[0].width < 420 && view->hitSpeech.empty());
        assert(view->hitSteps.size() == 1);
        int folded = view->blocks[1].height;
        clickAction(Native::ChatSteps);
        assert(view->blocks[1].height > folded + 60);
        clickAction(Native::ChatSteps);
        assert(view->blocks[1].height == folded);
        chat.active = false;
        chat.stream.clear();
        chat.live.clear();
        chat.messages = {{"q", "Oi", true}, {"r1", "Primeiro.", false}, {"r2", "Pronto.", false}, {"q2", string(400, 'a') + " fim", true}};
        chat.revision++;
        draw((dir + "bubbles.png").c_str());
        assert(view->blocks.size() == 3 && view->hitSpeech.size() == 1 && view->hitSpeech[0] == "r2");
        for (auto &[box, a] : view->hits) // Reading sits under the reply.
            if (a == Native::ChatSpeak) assert(box.y > view->transcriptBox.y + view->blocks[0].height + 34);
        // 3D models.
        auto shape = [&](const char *name, long long size = 1000) {
            string id = string("local:") + name;
            if (string(name).ends_with(".glb")) chat.modelPath[id] = root + dir + name;
            return Conversations::Part{"", {id, name, "model/gltf-binary", false, 0, 0, size, true}, true};
        };
        auto settle = [&](const string &id) {
            for (int i = 0; i < 300 && !view->viewers[id].model && view->viewers[id].error.empty(); ++i) {
                draw();
                SDL_Delay(10);
            }
            draw();
        };
        auto before3d = chat.messages;
        chat.messages = {{"m1", "", false, {{"The rig is ready.", {}, false}, shape("rig.glb")}}};
        chat.revision++;
        settle("local:rig.glb");
        auto &rig = view->viewers["local:rig.glb"];
        assert(rig.model && rig.model->skinned() && rig.model->duration > .5f && view->busyView());
        auto still = rig.model->posed[rig.model->posed.size() - 1].position;
        view->fixedTick += 90;
        draw();
        view->fixedTick += 90;
        draw((dir + "model.png").c_str());
        auto moved = rig.model->posed[rig.model->posed.size() - 1].position;
        assert((still - moved).length() > 1e-4f);
        auto mouse = [&](Uint32 type, float x, float y, float dx = 0, float dy = 0) {
            SDL_Event e{};
            e.type = type;
            if (type == SDL_EVENT_MOUSE_MOTION) e.motion.x = x, e.motion.y = y, e.motion.xrel = dx, e.motion.yrel = dy;
            else if (type == SDL_EVENT_MOUSE_WHEEL) e.wheel.y = 1;
            else e.button.button = SDL_BUTTON_LEFT, e.button.x = x, e.button.y = y, e.button.clicks = 1;
            view->event(e);
        };
        assert(view->viewBoxes.size() == 1);
        auto box = view->viewBoxes[0].second;
        float cx = box.x + box.w / 2, cy = box.y + box.h / 2;
        mouse(SDL_EVENT_MOUSE_MOTION, cx, cy);
        mouse(SDL_EVENT_MOUSE_WHEEL, cx, cy);
        assert(rig.camera.zoom == 1); // The wheel scrolls the chat until the model is clicked.
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, cx, cy);
        mouse(SDL_EVENT_MOUSE_MOTION, cx + 60, cy + 10, 60, 10);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, cx + 60, cy + 10);
        mouse(SDL_EVENT_MOUSE_WHEEL, cx, cy);
        assert(rig.camera.yaw < .2f && rig.camera.zoom < 1);
        auto tool = [&](const char *name) {
            for (size_t i = 0; i < view->hitTools.size(); ++i)
                if (view->hitTools[i].starts_with(string(name) + "\n")) return clickAction(Native::ChatModelTool + int(i));
            abort();
        };
        tool("play");
        assert(!rig.playing);
        tool("full");
        assert(!view->modelFull.empty() && !has(Native::ChatSend));
        draw((dir + "model-full.png").c_str());
        assert(rig.w > 1200 && view->dismiss() && view->modelFull.empty());
        chat.messages = {{"m2", "", false, {shape("draco.glb"), shape("bad.glb"), shape("chair.blend")}}};
        chat.revision++;
        for (int i = 0; i < 40; ++i) {
            chat.scroll = i % 3 * 400;
            draw();
            SDL_Delay(10);
        }
        assert(chat.queue.find("\"convert\":true") != string::npos && !view->viewers["local:bad.glb"].error.empty());
        assert(chat.queue.find("chair.blend") == string::npos); // Blender only starts after a click.
        chat.scroll = 0;
        draw();
        tool("load");
        draw();
        assert(chat.queue.find("chair.blend") != string::npos);
        chat.queue.clear();
        view->releaseModels();
        chat.messages = before3d;
        chat.revision++;
        view->fixedTick = 24000;
        draw();
        clickAction(Native::ChatSectionNew + 1);
        assert(chat.creating && chat.queue.find("\"category\":\"Clanker Center\"") != string::npos);
        chat.creating = false;
        chat.queue.clear();
        // Approvals: a fresh card ignores clicks and a long command must be read first.
        auto ask = [&](const char *id, string body) {
            chat.receive({{"type", "approval"}, {"id", id}, {"kind", "exec"}, {"title", "Run this command?"}, {"body", body},
                          {"warning", ""}, {"where", "main  /  gateway"}, {"session", "0"},
                          {"decisions", {"allow-once", "allow-always", "deny"}}, {"expires", chat.now() + 1500000}});
        };
        ask("short", "cmake --build build --target native_ui -j4");
        draw();
        clickAction(Native::ChatDecide + 1);
        assert(chat.queue.empty());
        SDL_Delay(520);
        draw((dir + "approval.png").c_str());
        clickAction(Native::ChatDecide + 1);
        assert(chat.queue.find("\"decision\":\"allow-once\"") != string::npos && chat.queue.find("\"id\":\"short\"") != string::npos);
        chat.queue.clear();
        chat.receive({{"type", "approval-end"}, {"id", "short"}, {"applied", true}});
        assert(chat.approvals.empty());
        string script;
        for (int i = 0; i < 30; ++i) script += "echo line " + to_string(i) + "\n";
        ask("long", script + "rm -rf /tmp/example");
        draw();
        assert(has(Native::ChatDecide) && !has(Native::ChatDecide + 1));
        view->approvalScroll = 999;
        draw();
        draw();
        assert(has(Native::ChatDecide + 1));
        chat.approvals.clear();
        chat.messages = saved;
        chat.revision++;
        s.page = 0;
        draw((dir + "home.png").c_str());
        s.theme = State::Pso;
        draw((dir + "home-pso.png").c_str());
        s.page = 1;
        draw();
        chat.active = false;
        chat.rows[4].active = false;
        draw();
        for (int k = 0; k < 25; ++k) view->fixedTick += 40, draw(); // Let highlights finish.
        assert(!view->busyView());
        chat.draft().text = "Olá!";
        chat.draft().caret = 5;
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = SDLK_RETURN;
        view->event(e);
        assert(chat.pending == "0");
        chat.receive({{"type", "accepted"}, {"key", "0"}, {"canStop", true}});
        assert(chat.draft().text.empty());
        chat.receive({{"type", "stream"}, {"key", "0"}, {"text", "Resposta parcial"}});
        draw();
        assert(chat.stream == "Resposta parcial");
        // While the reply is being written: both buttons, and a message joins without disturbing it.
        assert(has(Native::ChatStop) && !has(Native::ChatSend));
        chat.draft().text = "E mais isto";
        chat.draft().caret = 11;
        draw();
        assert(has(Native::ChatStop) && has(Native::ChatSend));
        clickAction(Native::ChatSend);
        assert(chat.pending == "0" && chat.submitted == "E mais isto");
        chat.receive({{"type", "accepted"}, {"key", "0"}, {"canStop", true}, {"steered", true}});
        draw();
        assert(chat.active && chat.stream == "Resposta parcial" && chat.draft().text.empty());
        assert(view->blocks.back().user && !view->blocks[view->blocks.size() - 2].user); // Below the reply in progress
        chat.receive({{"type", "history"}, {"key", "0"}, {"id", chat.sessionId}, {"older", false}, {"reset", false}, {"more", false}, {"model", "m"}, {"disabled", false}, {"active", true}, {"started", 1}, {"canStop", true}, {"live", {{"text", "Resposta parcial"}, {"parts", {{{"text", "Resposta parcial"}}}}}}, {"messages", {{{"id", "q1"}, {"text", "E mais isto"}, {"user", true}, {"queued", true}}}}});
        draw();
        assert(chat.submitted.empty() && view->blocks.back().user && view->blocks.back().source.contains("E mais isto"));
        chat.receive({{"type", "offline"}});
        assert(!chat.sendable());
        draw();
        puts("OK: simulated send/stream/offline and safe fixture previews");
    }
    view.reset();
    SDL_DestroyRenderer(r);
    releaseModelDevice();
    SDL_DestroyWindow(w);
    SDL_Quit();
}
