// Interactive 3D models inside the transcript. Included in Native.
struct Viewer {
    std::shared_ptr<Model> model;
    ModelGpu::Mesh mesh;
    std::jthread loader;
    struct Result {
        std::atomic<bool> ready = false;
        std::unique_ptr<Model> model;
        string error;
    };
    std::shared_ptr<Result> result;
    SDL_Texture *texture = nullptr;
    int w = 0, h = 0;
    Camera camera;
    string error;
    bool wire = false, turning = false, playing = true, dirty = true, wanted = false, converted = false;
    float time = 0;
    Uint64 last = 0, used = 0;
};
std::map<string, Viewer> viewers;
std::unique_ptr<ModelGpu> &gpu = modelDevice;
std::vector<std::pair<string, Box>> viewBoxes;
string modelFull, dragModel, activeModel;
int dragButton = 0;
float dragFar = 0;
bool modelsMoving = false;
void releaseViewer(Viewer &v) {
    if (gpu)
        gpu->release(v.mesh);
    if (v.texture)
        SDL_DestroyTexture(v.texture);
    v.texture = nullptr;
    v.model.reset();
}
void releaseModels() {
    for (auto &[_, v] : viewers)
        releaseViewer(v);
    viewers.clear();
}
static string thousands(size_t n) {
    char out[32];
    if (n >= 1000000)
        SDL_snprintf(out, sizeof out, "%.1fM", n / 1e6);
    else if (n >= 1000)
        SDL_snprintf(out, sizeof out, "%.1fk", n / 1e3);
    else
        SDL_snprintf(out, sizeof out, "%zu", n);
    return out;
}
void updateViewer(const string &id, Viewer &v) {
    if (v.model || !v.error.empty() || !v.wanted)
        return;
    modelsMoving = true;
    if (!v.result) {
        if (auto it = chat.modelError.find(id); it != chat.modelError.end()) {
            v.error = it->second;
            return;
        }
        auto path = chat.modelPath.find(id);
        if (path == chat.modelPath.end()) {
            chat.fetchModel(id);
            return;
        }
        v.result = std::make_shared<Viewer::Result>();
        v.loader = std::jthread([result = v.result, file = path->second] {
            try {
                result->model = Model::load(file);
            } catch (const std::exception &e) {
                result->error = e.what();
            }
            result->ready = true;
        });
        return;
    }
    if (!v.result->ready)
        return;
    v.loader.join();
    auto result = std::move(v.result);
    v.result.reset();
    if (result->model && result->model->compressed) {
        if (v.converted) {
            v.error = "This model uses a compression that is not supported.";
            return;
        }
        v.converted = true;
        chat.modelPath.erase(id);
        chat.fetchModel(id, true);
        return;
    }
    if (!result->model) {
        v.error = result->error;
        return;
    }
    try {
        if (!gpu)
            gpu = std::make_unique<ModelGpu>();
        gpu->prepare(*result->model, v.mesh);
        v.model = std::move(result->model);
        v.dirty = true;
        v.last = tick();
    } catch (const std::exception &e) {
        v.error = e.what();
        if (gpu)
            gpu->release(v.mesh);
    }
}
void drawModel(const Conversations::Media &m, Box b, Box clip) {
    auto &v = viewers[m.id];
    v.used = frame;
    const bool full = modelFull == m.id && !drawingBackdrop;
    // GLB opens by itself. Other formats start Blender, so they wait for a click.
    auto dot = m.name.rfind('.');
    string ext = dot == string::npos ? "" : m.name.substr(dot + 1);
    for (auto &c : ext)
        c = std::toupper((unsigned char)c);
    if (ext == "GLB" && m.size <= 64 * 1048576)
        v.wanted = true;
    updateViewer(m.id, v);
    frameFill(b, 0x0b0d16);
    if (drawingBackdrop && modelFull == m.id)
        return; // The large view owns this frame.
    Box seen = overlap(b, clip);
    string toolHint;
    auto tool = [&](Box t, const char *name, const char *art, bool on, bool enabled = true) {
        hitTools.push_back(string(name) + '\n' + m.id);
        int action = ChatModelTool + int(hitTools.size()) - 1;
        if (flatTool(t, art, action, clip, on, enabled)) toolHint = name;
    };
    if (v.model) {
        auto now = tick();
        float dt = std::min<Uint64>(now - v.last, 100) / 1000.f;
        v.last = now;
        const bool moving = !drawingBackdrop && (v.turning || (v.playing && v.model->duration > 0));
        if (moving) {
            modelsMoving = true;
            v.dirty = true;
            if (v.turning && dragModel != m.id)
                v.camera.yaw += dt * .6f;
        }
        const int pw = pixels(b.w), ph = pixels(b.h);
        try {
            if (moving && v.playing && v.model->duration > 0) {
                v.time = std::fmod(v.time + dt, v.model->duration);
                v.model->pose(v.time);
                gpu->repose(*v.model, v.mesh);
            }
            if (!v.texture || v.w != pw || v.h != ph) {
                if (v.texture)
                    SDL_DestroyTexture(v.texture);
                v.texture = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, pw, ph);
                if (!v.texture)
                    throw std::runtime_error(SDL_GetError());
                SDL_SetTextureBlendMode(v.texture, SDL_BLENDMODE_NONE);
                v.w = pw;
                v.h = ph;
                v.dirty = true;
            }
            if (v.dirty) {
                auto image = gpu->render(*v.model, v.mesh, v.camera, pw, ph, v.wire, {.043f, .051f, .086f, 1});
                SDL_UpdateTexture(v.texture, nullptr, image.data(), pw * 4);
                v.dirty = false;
            }
            framePicture(b, v.texture);
        } catch (const std::exception &e) {
            releaseViewer(v);
            v.error = e.what();
            return;
        }
        if (!drawingBackdrop) {
            viewBoxes.push_back({m.id, seen});
            hitModels.push_back(m.id);
            bool before = hand;
            hit(seen, ChatModel + int(hitModels.size()) - 1);
            hand = before;
        }
        int x = b.x + b.w - 44, y = b.y + 12;
        tool({x, y, 32, 32}, "full", full ? "close" : "expand", false);
        tool({x -= 38, y, 32, 32}, "turn", "rotate", v.turning);
        tool({x -= 38, y, 32, 32}, "wire", "cube", v.wire);
        tool({x -= 38, y, 32, 32}, "home", "home", false);
        if (inProject() && !full && !m.id.starts_with("file:")) {
            hitAttach.push_back(m.id);
            if (flatTool({x -= 38, y, 32, 32}, "pin", PinFile + int(hitAttach.size()) - 1, clip, attached(m.id))) toolHint = "pin";
        }
        if (v.model->duration > 0)
            tool({x -= 38, y, 32, 32}, "play", v.playing ? "stop" : "play", v.playing);
        string stats = thousands(v.model->indices.size() / 3) + " triangles   ·   " +
                       to_string(v.model->materials.size() - 1) +
                       (v.model->materials.size() == 2 ? " material" : " materials");
        within({b.x - 1, b.y + b.h - 30, b.w + 2, 32}, [&] { frameFill(b, 0x070912, 190); });
        frameLine(b, ice, activeModel == m.id && !full ? 150 : 60);
        const std::map<string, string> hints{{"full", full ? "Close" : "Open large"}, {"turn", "Turn by itself"}, {"wire", "Show the wireframe"}, {"home", "Back to the first view"}, {"play", "Play the animation"}, {"pin", "Attach to this project"}};
        text(fit(m.name, b.w - 250, 13, true), b.x + 12, b.y + b.h - 15, 13, fg, true);
        text(!toolHint.empty() ? hints.at(toolHint) : full ? "Drag to orbit   ·   Wheel to zoom   ·   Right-drag to pan" : activeModel == m.id ? "Click to open large   ·   Drag to orbit" : stats,
             b.x + b.w - 14, b.y + b.h - 15, 11, toolHint.empty() ? dim : fg, 0, 1);
        return;
    }
    frameLine(b, ice, 60);
    int cx = b.x + b.w / 2, cy = b.y + b.h / 2;
    text(fit(m.name, b.w - 40, 15, true), cx, cy + 34, 15, fg, true, 2);
    if (!v.error.empty()) {
        icon("cube", cx - 16, cy - 26, 32, dim);
        text(fit(v.error, b.w - 40, 12), cx, cy + 58, 12, accent, 0, 2);
    } else if (v.wanted) {
        spinner(cx, cy - 8);
        text(ext == "GLB" || ext == "GLTF" ? "Loading model…" : "Preparing with Blender…", cx, cy + 58, 12, dim, 0, 2);
    } else {
        hitTools.push_back("load\n" + m.id);
        int action = ChatModelTool + int(hitTools.size()) - 1;
        Box play{cx - 28, cy - 44, 56, 56};
        bool hot = hit(overlap(play, clip), action);
        rect(play, hot ? 0xffffff : 0xdcdce6, 28);
        icon("play", cx - 11, cy - 27, 22, 0x101018);
        text(ext + "   ·   " + bytes(m.size) + (ext == "GLB" || ext == "GLTF" ? "" : "   ·   opens a copy through Blender"), cx,
             cy + 58, 12, dim, 0, 2);
    }
}
void settleModels() {
    // Keep a few models on the GPU; the rest reload when they scroll back.
    size_t live = std::count_if(viewers.begin(), viewers.end(), [](auto &v) { return v.second.model != nullptr; });
    while (live > 4) {
        auto old = viewers.end();
        for (auto it = viewers.begin(); it != viewers.end(); ++it)
            if (it->second.model && (old == viewers.end() || it->second.used < old->second.used))
                old = it;
        if (old->second.used == frame)
            break;
        releaseViewer(old->second);
        --live;
    }
}
void modelTool(const string &what) {
    auto cut = what.find('\n');
    string name = what.substr(0, cut), id = what.substr(cut + 1);
    auto it = viewers.find(id);
    if (it == viewers.end())
        return;
    auto &v = it->second;
    v.dirty = true;
    v.last = tick();
    if (name == "load") v.wanted = true;
    if (name == "turn") v.turning = !v.turning;
    if (name == "wire") v.wire = !v.wire;
    if (name == "play") v.playing = !v.playing;
    if (name == "home") v.camera = {};
    if (name == "full") {
        bool open = modelFull == id;
        closeOverlays();
        if (!open)
            modelFull = id;
    }
}
bool modelInput(SDL_Event &e) {
    if (!chatOn()) {
        dragModel.clear();
        return false;
    }
    auto under = [&](float x, float y) -> string {
        int a = actionAt(x, y);
        return a >= ChatModel && a < ChatModelTool ? target(a) : string{};
    };
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        auto id = under(e.button.x, e.button.y);
        activeModel = id;
        if (id.empty() || !viewers.contains(id))
            return false;
        dragModel = id;
        dragFar = 0;
        dragButton = e.button.button;
        mx = e.button.x;
        my = e.button.y;
        if (e.button.clicks == 2) {
            viewers[id].camera = {};
            viewers[id].dirty = true;
        }
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && !dragModel.empty()) {
        const string id = dragModel;
        dragModel.clear();
        if (dragFar < 5 && dragButton == SDL_BUTTON_LEFT && modelFull.empty()) { // A click, not a turn: open it large.
            closeOverlays();
            modelFull = id;
        }
        return true;
    }
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
        dragModel.clear();
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
        auto it = viewers.find(dragModel);
        if (it == viewers.end() || !it->second.model) {
            if (!activeModel.empty() && modelFull.empty() && under(e.motion.x, e.motion.y) != activeModel)
                activeModel.clear(); // The wheel scrolls the chat again.
            return false;
        }
        auto &v = it->second;
        auto &c = v.camera;
        float dx = e.motion.xrel, dy = e.motion.yrel;
        dragFar += std::abs(dx) + std::abs(dy);
        mx = e.motion.x;
        my = e.motion.y;
        if (dragButton == SDL_BUTTON_LEFT && !(SDL_GetModState() & SDL_KMOD_SHIFT)) {
            c.yaw -= dx * .009f;
            c.pitch = std::clamp(c.pitch + dy * .009f, -1.55f, 1.55f);
        } else {
            float k = v.model->radius * c.zoom * .0055f;
            c.pan = c.pan - c.right() * (dx * k) + c.up() * (dy * k);
            float far = v.model->radius * 3;
            if (float l = c.pan.length(); l > far)
                c.pan = c.pan * (far / l);
        }
        v.dirty = true;
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL) {
        auto id = under(mx, my);
        if (id.empty() || (id != activeModel && id != modelFull) || !viewers.contains(id))
            return false;
        auto &v = viewers[id];
        v.camera.zoom = std::clamp(v.camera.zoom * std::pow(.88f, e.wheel.y), .04f, 6.f);
        v.dirty = true;
        return true;
    }
    return false;
}
