// A picture opened over the whole window: wheel or buttons zoom, dragging moves it. Included in Native.
struct PictureView {
    Conversations::Media media;
    bool open = false, held = false, moved = false;
    float zoom = 1, x = 0, y = 0; // Zoom 1 fits the window; x and y move the middle, in layout units.
    SDL_Texture *full = nullptr, *fit = nullptr; // The original, and one resampled for the fitted size.
    int fitW = 0, fitH = 0, w = 0, h = 0;
    struct Result {
        std::atomic<bool> ready = false;
        SDL_Surface *full = nullptr, *fit = nullptr;
        ~Result() { SDL_DestroySurface(full), SDL_DestroySurface(fit); }
    };
    std::shared_ptr<Result> result;
} peek;
void closePicture() {
    for (auto t : {&peek.full, &peek.fit})
        if (*t) SDL_DestroyTexture(*t), *t = nullptr;
    peek = {};
}
void openPicture(const Conversations::Media &m) {
    closeOverlays();
    peek.media = m;
    peek.open = true;
    chat.fetchMedia(previewId(m));
}
Box peekBox() const { return {28, 62, s.w - 56, s.h - 90}; }
std::pair<float, float> peekSize() const { // Fitted size, never larger than the picture's own pixels
    auto [w, h] = pictureSize(peek.media);
    if (peek.w) w = peek.w, h = peek.h;
    if (w <= 0 || h <= 0) w = 960, h = 640;
    const Box b = peekBox();
    // Small pictures grow too, up to three times, so opening one is always worth it.
    const float k = std::min({b.w / float(w), b.h / float(h), 3.f / scale});
    return {w * k, h * k};
}
float peekMost() const { return std::max(4.f, peek.w ? 4 * peek.w / (peekSize().first * scale) : 4.f); }
void peekZoom(float to, float px, float py) { // Keeps the point under the pointer still.
    to = std::clamp(to, 1.f, peekMost());
    const Box b = peekBox();
    const float cx = b.x + b.w * .5f, cy = b.y + b.h * .5f, k = to / peek.zoom;
    peek.x = (px - cx) - (px - cx - peek.x) * k;
    peek.y = (py - cy) - (py - cy - peek.y) * k;
    peek.zoom = to;
    keepPeek();
}
void keepPeek() { // The picture cannot be pushed out of sight.
    const auto [w, h] = peekSize();
    const Box b = peekBox();
    const float rx = std::max(0.f, (w * peek.zoom - b.w) * .5f), ry = std::max(0.f, (h * peek.zoom - b.h) * .5f);
    peek.x = std::clamp(peek.x, -rx, rx);
    peek.y = std::clamp(peek.y, -ry, ry);
}
void loadPeek() {
    const string id = previewId(peek.media);
    if (id.starts_with("file:")) chat.mediaPath[id] = id.substr(5);
    const auto path = chat.mediaPath.find(id);
    if (!peek.full && !peek.result && path != chat.mediaPath.end()) {
        peek.result = std::make_shared<PictureView::Result>();
        const Box b = peekBox();
        std::thread([out = peek.result, file = path->second, bw = b.w * scale, bh = b.h * scale] {
            out->full = decode(file);
            if (out->full) {
                const float k = std::min(bw / out->full->w, bh / out->full->h);
                if (k < 1) out->fit = shrink(out->full, std::max(1, int(std::lround(out->full->w * k))), std::max(1, int(std::lround(out->full->h * k))));
            }
            out->ready = true;
        }).detach();
    }
    if (peek.result && peek.result->ready) {
        if (peek.result->full) {
            peek.w = peek.result->full->w, peek.h = peek.result->full->h;
            peek.full = upload(peek.result->full);
            if (peek.result->fit) peek.fit = upload(peek.result->fit);
            for (auto t : {peek.full, peek.fit})
                if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
        }
        peek.result.reset();
        if (!peek.full) { // Not a picture this window can show.
            chat.notice = "This picture could not be opened.";
            closePicture();
        }
    } else if (!peek.full) {
        easing = true;
        if (chat.mediaFailed.contains(id)) {
            chat.notice = "This picture could not be loaded.";
            closePicture();
        }
    }
}
void largePicture() {
    loadPeek();
    if (!peek.open) return;
    shield();
    rect({0, 0, s.w, s.h}, ascii() ? 0x000000 : 0x010614, 0, 225);
    const auto [w, h] = peekSize();
    const Box b = peekBox();
    const float cx = b.x + b.w * .5f + peek.x, cy = b.y + b.h * .5f + peek.y, dw = w * peek.zoom, dh = h * peek.zoom;
    const SDL_FRect at{cx - dw * .5f, cy - dh * .5f, dw, dh};
    const Box shape{int(std::lround(at.x)), int(std::lround(at.y)), int(std::lround(dw)), int(std::lround(dh))};
    hit(shape, ChatPeekMove);
    hand = false;
    within({0, 52, s.w, s.h - 52}, [&] {
        auto *t = peek.fit && dw * scale <= peek.fit->w * 1.02f ? peek.fit : peek.full;
        if (!t)
            if (auto it = pictures.find(previewId(peek.media)); it != pictures.end()) t = it->second.texture; // The small one until the full one is ready
        if (t) {
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
            frameFill(shape, t, at, {1, 1, 1, 1});
        } else {
            frameFill(shape, 0x0b0d18);
            spinner(int(cx), int(cy));
        }
        frameLine(shape, ice, 70);
    });
    rect({0, 0, s.w, 52}, ascii() ? 0x000000 : 0x05060f, 0, 200);
    text(fit(peek.media.name, s.w - 420, 14, true), 28, 20, 14, fg, true);
    const string size = peek.w ? to_string(peek.w) + " x " + to_string(peek.h) + (peek.media.size ? "   ·   " + bytes(peek.media.size) : "") : "Opening…";
    text(size, 28, 38, 11, dim);
    const Box all{0, 0, s.w, s.h};
    int x = s.w - 60;
    flatTool({x, 10, 32, 32}, "close", ChatDismiss, all);
    flatTool({x -= 38, 10, 32, 32}, "window", ChatPeekOpen, all);
    if (!peek.media.id.starts_with("file:")) flatTool({x -= 38, 10, 32, 32}, "download", ChatPeekSave, all);
    flatTool({x -= 50, 10, 32, 32}, "plus", ChatPeekIn, all, false, peek.zoom < peekMost() - .01f);
    text(peek.w ? to_string(std::lround(dw * scale / peek.w * 100)) + "%" : "", x -= 26, 26, 12, fg, 0, 2);
    flatTool({x -= 56, 10, 32, 32}, "minus", ChatPeekOut, all, false, peek.zoom > 1.01f);
    flatTool({x -= 38, 10, 32, 32}, "fit", ChatPeekFit, all, false, peek.zoom > 1.01f);
}
bool pictureInput(SDL_Event &e) {
    if (!peek.open) return false;
    const Box b = peekBox();
    const float mid = b.x + b.w * .5f, half = b.y + b.h * .5f;
    if (e.type == SDL_EVENT_MOUSE_WHEEL) {
        peekZoom(peek.zoom * std::pow(1.18f, e.wheel.y * (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1)), mx, my);
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT && actionAt(e.button.x, e.button.y) == ChatPeekMove) {
        mx = e.button.x, my = e.button.y;
        peek.held = true;
        peek.moved = false;
        if (e.button.clicks == 2) { // Between fitted and real pixels
            const float real = peek.w ? peek.w / (peekSize().first * scale) : 2;
            peekZoom(peek.zoom > 1.01f ? 1 : std::max(2.f, real), mx, my);
        }
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION && peek.held) {
        mx = e.motion.x, my = e.motion.y;
        peek.x += e.motion.xrel, peek.y += e.motion.yrel;
        keepPeek();
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && peek.held) {
        peek.held = false;
        return true;
    }
    if (e.type == SDL_EVENT_KEY_DOWN) {
        const auto k = e.key.key;
        if (k == SDLK_PLUS || k == SDLK_EQUALS || k == SDLK_KP_PLUS) peekZoom(peek.zoom * 1.3f, mid, half);
        else if (k == SDLK_MINUS || k == SDLK_KP_MINUS) peekZoom(peek.zoom / 1.3f, mid, half);
        else if (k == SDLK_0 || k == SDLK_KP_0) peekZoom(1, mid, half);
        else if (k == SDLK_LEFT || k == SDLK_RIGHT) peek.x += k == SDLK_LEFT ? 60 : -60, keepPeek();
        else if (k == SDLK_UP || k == SDLK_DOWN) peek.y += k == SDLK_UP ? 60 : -60, keepPeek();
        return true;
    }
    return false;
}
bool pictureAction(int a) {
    const Box b = peekBox();
    const float mid = b.x + b.w * .5f, half = b.y + b.h * .5f;
    if (a == ChatPeekIn) peekZoom(peek.zoom * 1.3f, mid, half);
    else if (a == ChatPeekOut) peekZoom(peek.zoom / 1.3f, mid, half);
    else if (a == ChatPeekFit) peekZoom(1, mid, half);
    else if (a == ChatPeekSave) chat.save(peek.media.id), chat.notice = "Saving…";
    else if (a == ChatPeekOpen) {
        const auto it = chat.mediaPath.find(peek.media.id);
        if (it != chat.mediaPath.end() && !openFile(it->second)) chat.notice = "Could not open the image viewer.";
    } else
        return a == ChatPeekMove;
    return true;
}
