// Pictures, attachments, approvals and the group menu. Included in Native.
struct Picture {
    SDL_Surface *surface = nullptr;
    SDL_Texture *texture = nullptr;
    int w = 0, h = 0, pw = 0, ph = 0; // Original size; size of the uploaded texture.
    Uint64 used = 0;
    bool failed = false;
};
std::map<string, Picture> pictures;
Uint64 frame = 0;
static void drop(Picture &p) {
    if (p.texture)
        SDL_DestroyTexture(p.texture);
    if (p.surface)
        SDL_DestroySurface(p.surface);
    p.texture = nullptr;
    p.surface = nullptr;
}
void releasePictures() {
    for (auto &[_, p] : pictures)
        drop(p);
    pictures.clear();
}
// Decode by content, not by the name or type a message claims.
static SDL_Surface *decode(const string &path) {
    size_t size = 0;
    auto data = static_cast<Uint8 *>(SDL_LoadFile(path.c_str(), &size));
    if (!data)
        return nullptr;
    auto sane = [](int w, int h) { return w > 0 && h > 0 && w <= 16384 && h <= 16384 && Sint64(w) * h <= 50000000; };
    SDL_Surface *out = nullptr;
    int w = 0, h = 0;
    if (size > 24 && !memcmp(data, "\x89PNG\r\n\x1a\n", 8)) {
        auto be = [&](int at) { return int(data[at] << 24 | data[at + 1] << 16 | data[at + 2] << 8 | data[at + 3]); };
        if (sane(be(16), be(20)))
            if (auto raw = SDL_LoadPNG_IO(SDL_IOFromConstMem(data, size), true)) {
                out = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
                SDL_DestroySurface(raw);
            }
    } else if (size > 3 && data[0] == 0xff && data[1] == 0xd8) {
        auto jpeg = tjInitDecompress();
        int sub, space;
        if (jpeg && !tjDecompressHeader3(jpeg, data, size, &w, &h, &sub, &space) && sane(w, h) &&
            (out = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32)) &&
            tjDecompress2(jpeg, data, size, static_cast<Uint8 *>(out->pixels), w, out->pitch, h, TJPF_RGBA, 0) &&
            tjGetErrorCode(jpeg) == TJERR_FATAL) {
            SDL_DestroySurface(out);
            out = nullptr;
        }
        if (jpeg)
            tjDestroy(jpeg);
    } else if (WebPGetInfo(data, size, &w, &h) && sane(w, h)) {
        out = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
        if (out && !WebPDecodeRGBAInto(data, size, static_cast<Uint8 *>(out->pixels), size_t(out->pitch) * h, out->pitch)) {
            SDL_DestroySurface(out);
            out = nullptr;
        }
    }
    SDL_free(data);
    return out;
}
bool showsPicture(const Conversations::Media &m) const {
    if (!m.image || m.id.empty() || m.mime == "image/gif" || m.mime == "image/svg+xml" || chat.mediaFailed.contains(m.id))
        return false;
    auto it = pictures.find(m.id);
    return it == pictures.end() || !it->second.failed;
}
std::pair<int, int> pictureSize(const Conversations::Media &m) const {
    if (!showsPicture(m))
        return {-1, -1};
    if (auto it = pictures.find(m.id); it != pictures.end() && it->second.w)
        return {it->second.w, it->second.h};
    return {m.w, m.h};
}
Picture *picture(const Conversations::Media &m, int pw, int ph) {
    auto &p = pictures[m.id];
    p.used = frame;
    if (p.failed)
        return nullptr;
    if (!p.surface) {
        auto path = chat.mediaPath.find(m.id);
        if (path == chat.mediaPath.end()) {
            chat.fetchMedia(m.id);
            if (chat.mediaFailed.contains(m.id))
                chat.revision++;
            return nullptr;
        }
        p.surface = decode(path->second);
        if (!p.surface) {
            p.failed = true;
            chat.revision++;
            return nullptr;
        }
        if (p.surface->w != m.w || p.surface->h != m.h)
            chat.revision++;
        p.w = p.surface->w;
        p.h = p.surface->h;
        // Keep a bounded copy; the full file opens in the system viewer.
        float k = std::min(1.f, 1600.f / std::max(p.w, p.h));
        if (k < 1)
            if (auto small = shrink(p.surface, std::max(1, int(p.w * k)), std::max(1, int(p.h * k)))) {
                SDL_DestroySurface(p.surface);
                p.surface = small;
            }
        while (pictures.size() > 40) {
            auto old = std::min_element(pictures.begin(), pictures.end(),
                                        [](auto &a, auto &b) { return a.second.used < b.second.used; });
            if (old->second.used + 1 >= frame)
                break;
            drop(old->second);
            pictures.erase(old);
        }
    }
    if (!p.texture || p.pw != pw || p.ph != ph) {
        if (p.texture)
            SDL_DestroyTexture(p.texture);
        auto small = pw < p.surface->w && ph < p.surface->h ? shrink(p.surface, pw, ph) : nullptr;
        p.texture = upload(small ? small : p.surface);
        if (small)
            SDL_DestroySurface(small);
        p.pw = pw;
        p.ph = ph;
    }
    return p.texture ? &p : nullptr;
}
static string bytes(long long n) {
    return n < 1024 ? to_string(n) + " B" : n < 1048576 ? to_string(n / 1024) + " KB" : to_string(n / 1048576) + "." + to_string(n % 1048576 * 10 / 1048576) + " MB";
}
void drawMedia(const Conversations::Media &m, Box b, Box clip) {
    bool over = false;
    if (!m.id.empty()) {
        hitMedia.push_back(m.id);
        over = hit(overlap(b, clip), ChatMedia + int(hitMedia.size()) - 1);
    }
    if (showsPicture(m)) {
        const int pw = pixels(b.w), ph = pixels(b.h);
        rect({b.x - 1, b.y - 1, b.w + 2, b.h + 2}, ice, 0, over ? 170 : 60);
        rect(b, 0x0b0d18);
        if (auto p = picture(m, pw, ph)) {
            auto d = snapped(b.x, b.y, pw, ph);
            SDL_RenderTexture(r, p->texture, nullptr, &d);
        } else
            text(fit("Loading  " + m.name, b.w - 20, 12), b.x + b.w / 2, b.y + b.h / 2, 12, dim, 0, 2);
        return;
    }
    surface(b, 12, Glass::Clear, over);
    icon("book", b.x + 13, b.y + 14, 18, ice);
    string size = m.size ? bytes(m.size) : "";
    text(fit(m.name, b.w - 150, 14), b.x + 42, b.y + b.h / 2, 14, fg);
    text(over ? "Save" : size, b.x + b.w - 14, b.y + b.h / 2, 12, over ? fg : dim, 0, 1);
}
const Conversations::Media *findMedia(const string &id) const {
    for (auto &m : chat.messages)
        for (auto &p : m.parts)
            if (p.isMedia && p.media.id == id)
                return &p.media;
    return nullptr;
}

// Attachments -----------------------------------------------------------------
inline static std::mutex pickedLock; // The dialog may answer on another thread, even after exit.
inline static std::deque<std::pair<string, string>> picked;
void pickFiles() {
    auto *owner = new string(chat.key);
    SDL_ShowOpenFileDialog(
        [](void *data, const char *const *files, int) {
            std::unique_ptr<string> key(static_cast<string *>(data));
            std::lock_guard lock(pickedLock);
            if (!files)
                picked.emplace_back(*key, "");
            else
                for (; *files; ++files)
                    picked.emplace_back(*key, *files);
        },
        owner, SDL_GetRenderWindow(r), nullptr, 0, nullptr, true);
}
bool pollFiles() {
    bool change = false;
    {
        std::lock_guard lock(pickedLock);
        for (auto &[key, path] : picked) {
            if (path.empty())
                chat.notice = "The file picker is unavailable. Drop files here instead.";
            else
                chat.attach(key, path);
            change = true;
        }
        picked.clear();
    }
    for (size_t i = 0; i < chat.mediaOpen.size();) {
        auto it = chat.mediaPath.find(chat.mediaOpen[i]);
        if (it == chat.mediaPath.end()) {
            ++i;
            continue;
        }
        if (!openFile(it->second))
            chat.notice = "Could not open the image viewer.";
        chat.mediaOpen.erase(chat.mediaOpen.begin() + i);
        change = true;
    }
    auto now = Conversations::now();
    change |= std::erase_if(chat.approvals, [&](auto &a) { return a.expires && a.expires <= now; }) > 0;
    return change;
}
std::function<bool(const string &)> openFile = [](const string &path) {
    string url = "file://";
    for (unsigned char c : path) {
        char hex[4];
        SDL_snprintf(hex, sizeof hex, "%%%02X", c);
        url += isalnum(c) || strchr("/._-~", c) ? string(1, c) : hex;
    }
    return SDL_OpenURL(url.c_str());
};
bool pasteImage() {
    const char *kinds[][2] = {{"image/png", ".png"}, {"image/jpeg", ".jpg"}, {"image/webp", ".webp"}};
    for (auto &[mime, ext] : kinds) {
        if (!SDL_HasClipboardData(mime))
            continue;
        size_t size = 0;
        auto data = SDL_GetClipboardData(mime, &size);
        if (!data)
            continue;
        const char *runtime = SDL_getenv("XDG_RUNTIME_DIR");
        static int count = 0;
        string path = string(runtime ? runtime : "/tmp") + "/clanker-paste-" + to_string(getpid()) + "-" + to_string(++count) + ext;
        bool ok = SDL_SaveFile(path.c_str(), data, size);
        SDL_free(data);
        if (ok)
            chat.attach(chat.key, path, true);
        else
            chat.notice = "Could not read the image on the clipboard.";
        return true;
    }
    return false;
}
void fileChips(Box b) {
    auto &files = chat.draft().files;
    const int n = files.size(), gap = 8, w = std::min(210, (b.w - gap * (n - 1)) / n);
    hitFiles.clear();
    for (int i = 0; i < n; ++i) {
        Box c{b.x + i * (w + gap), b.y, w, b.h};
        hitFiles.push_back(files[i].path);
        bool over = chat.editable() && hit(c, ChatDetach + i);
        surface(c, 12, Glass::Clear, over);
        int room = w - 40 - (w > 150 ? 56 : 0);
        text(fit(files[i].name, std::max(10, room), 12), c.x + 12, c.y + c.h / 2, 12, fg);
        if (w > 150)
            text(bytes(files[i].size), c.x + w - 30, c.y + c.h / 2, 11, dim, 0, 1);
        icon("close", c.x + w - 24, c.y + 9, 14, over ? fg : dim);
    }
}

// Approvals -------------------------------------------------------------------
int approvalScroll = 0;
string approvalShown;
Box approvalText{};
const Conversations::Approval *approval() const {
    // The open conversation comes first; otherwise the oldest request.
    for (auto &a : chat.approvals)
        if (a.session == chat.key)
            return &a;
    return chat.approvals.empty() ? nullptr : &chat.approvals.front();
}
std::vector<string> approvalLines(const Conversations::Approval &a, int width) {
    std::vector<string> out;
    int size = 13;
    float w = 0, limit = width - 48;
    out.emplace_back();
    const char *p = a.body.c_str();
    while (*p) {
        auto prev = p;
        Uint32 ch = SDL_StepUTF8(&p, nullptr);
        float step = ch == '\n' ? 0 : glyph(ch, size, 3).advance;
        if (ch == '\n' || w + step > limit) {
            out.emplace_back();
            w = 0;
            if (ch == '\n')
                continue;
        }
        out.back().append(prev, p);
        w += step;
    }
    return out;
}
int approvalHeight(int width) {
    approvalText = {};
    auto a = approval();
    if (!a) {
        approvalShown.clear();
        return 0;
    }
    int lines = std::clamp<int>(approvalLines(*a, width).size(), 1, 7);
    return 126 + lines * 19 + (a->warning.empty() ? 0 : 22);
}
void approvalCard(Box b) {
    auto current = approval();
    const auto &a = *current;
    if (approvalShown != a.id) {
        approvalShown = a.id;
        approvalScroll = 0;
        for (auto &v : chat.approvals)
            if (v.id == a.id)
                v.shown = SDL_GetTicks();
    }
    surface(b, 16, Glass::Selected);
    rect({b.x, b.y + 12, 3, b.h - 24}, accent, 1);
    text(fit(a.title, b.w - 190, 15, true), b.x + 18, b.y + 21, 15, fg, true);
    auto left = std::max(0LL, a.expires - Conversations::now());
    string count = chat.approvals.size() > 1 ? "1 of " + to_string(chat.approvals.size()) + "   ·   " : "";
    text(count + "expires in " + elapsed(left), b.x + b.w - 16, b.y + 21, 12, dim, 0, 1);
    auto row = chat.find(a.session);
    string where = (a.session == chat.key ? "This conversation" : row ? row->title : "Another session") +
                   (a.where.empty() ? "" : "   /   " + a.where);
    text(fit(where, b.w - 34, 12), b.x + 18, b.y + 42, 12, ice);
    int y = b.y + 56;
    if (!a.warning.empty()) {
        text(fit(a.warning, b.w - 34, 12), b.x + 18, y + 9, 12, accent, true);
        y += 22;
    }
    auto lines = approvalLines(a, b.w);
    const int shown = std::clamp<int>(lines.size(), 1, 7), last = int(lines.size()) - shown;
    approvalScroll = std::clamp(approvalScroll, 0, last);
    approvalText = {b.x + 14, y, b.w - 28, shown * 19 + 8};
    rect(approvalText, 0x05060f, 6, 150);
    for (int i = 0; i < shown; ++i)
        text(lines[approvalScroll + i], b.x + 24, y + 14 + i * 19, 13, fg, 3);
    if (last) {
        int h = approvalText.h - 6, thumb = std::max(14, h * shown / int(lines.size()));
        rect({approvalText.x + approvalText.w - 6, y + 3 + (h - thumb) * approvalScroll / last, 3, thumb}, ice, 1, 170);
        approvalSeen = approvalSeenFor == a.id ? std::max(approvalSeen, approvalScroll) : approvalScroll;
        approvalSeenFor = a.id;
    }
    y += approvalText.h + 9;
    hitDecisions.clear();
    if (a.decisions.empty()) {
        text("Sending your answer…", b.x + 18, y + 16, 13, dim);
        return;
    }
    // A long command must be read to the end before it can be allowed.
    const bool read = !last || approvalSeen >= last;
    int x = b.x + 14;
    for (string d : {"deny", "allow-once", "allow-always"}) {
        if (std::find(a.decisions.begin(), a.decisions.end(), d) == a.decisions.end())
            continue;
        hitDecisions.push_back(d + '\n' + a.id);
        int w = d == "deny" ? 82 : d == "allow-once" ? 112 : 122;
        chatButton({x, y, w, 34}, ChatDecide + int(hitDecisions.size()) - 1,
                   d == "deny" ? "Deny" : d == "allow-once" ? "Allow once" : "Always allow", d == "deny" || read,
                   d == "allow-once");
        x += w + 9;
    }
    if (!read)
        text("Scroll to the end to allow", x + 6, y + 17, 12, dim);
}
int approvalSeen = 0;
string approvalSeenFor;

// Group menu ------------------------------------------------------------------
int menuX = 0, menuY = 0;
void openMenu(const string &key, int x, int y) {
    if (!chat.find(key))
        return;
    menuKey = key;
    menuX = x;
    menuY = y;
}
void groupMenu() {
    auto row = chat.find(menuKey);
    if (!row) {
        menuKey.clear();
        return;
    }
    menuGroups.clear();
    std::vector<string> titles;
    for (auto &section : chat.sections)
        if (section.id.starts_with("category:")) {
            menuGroups.push_back(section.id);
            titles.push_back(section.title);
        }
    menuGroups.push_back("ungrouped");
    titles.push_back("No group");
    const int n = titles.size(), room = std::max(1, (s.h - 90) / 34), cols = (n + room - 1) / room;
    const int w = 230 * cols + 16, h = 46 + std::min(n, room) * 34;
    hit({0, 0, s.w, s.h}, ChatDismiss);
    hand = false;
    Box b{std::clamp(menuX, 10, std::max(10, s.w - w - 10)), std::clamp(menuY, 10, std::max(10, s.h - h - 10)), w, h};
    rect(b, 0x0b0c1c, 14, 245);
    surface(b, 16, Glass::Smoke);
    hit(b, ChatMenu + 999); // Swallow clicks on the frame.
    hand = false;
    text("Move to group", b.x + 18, b.y + 21, 12, dim, true);
    for (int i = 0; i < n; ++i) {
        Box item{b.x + 8 + i / room * 230, b.y + 38 + i % room * 34, 226, 32};
        bool here = row->section == menuGroups[i], over = hit(item, ChatMenu + i);
        if (over || here)
            surface(item, 12, here ? Glass::Selected : Glass::Clear, over, pressed == ChatMenu + i);
        text(fit(titles[i], 170, 14), item.x + 12, item.y + 16, 14, fg);
        if (here)
            icon("check", item.x + 200, item.y + 8, 16, ice);
    }
}
static string category(const string &section) {
    return section.starts_with("category:") ? section.substr(9) : string{};
}
bool extraAction(int a) {
    if (a == ChatMove) {
        openMenu(chat.key, mx, my + 16);
    } else if (a == ChatAttach) {
        pickFiles();
    } else if (a == ChatDismiss) {
        menuKey.clear();
    } else if (a >= ChatDecide) {
        auto cut = pressedKey.find('\n');
        auto id = pressedKey.substr(cut + 1);
        for (auto &v : chat.approvals)
            if (v.id == id && SDL_GetTicks() - v.shown >= 500) { // Ignore a click meant for what was here before.
                chat.decide(id, pressedKey.substr(0, cut));
                break;
            }
    } else if (a >= ChatDetach) {
        if (chat.editable())
            std::erase_if(chat.draft().files, [&](auto &f) {
                if (f.path != pressedKey)
                    return false;
                Conversations::discard(f);
                return true;
            });
    } else if (a >= ChatMedia) {
        if (auto m = findMedia(pressedKey)) {
            if (!showsPicture(*m))
                chat.request({{"op", "save"}, {"key", chat.key}, {"id", m->id}});
            else {
                chat.mediaOpen.push_back(m->id);
                chat.fetchMedia(m->id);
            }
        }
    } else if (a >= ChatSectionNew) {
        chat.newChat(category(pressedKey));
    } else if (a >= ChatMenu) {
        if (a != ChatMenu + 999) {
            auto row = chat.find(menuKey);
            if (row && row->section != pressedKey)
                chat.move(menuKey, category(pressedKey));
            menuKey.clear();
        }
    } else
        return false;
    return true;
}
