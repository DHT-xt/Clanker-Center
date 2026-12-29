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
// Videos and GIFs are shown as a still frame; opening them uses the system player.
static bool still(const Conversations::Media &m) { return m.mime.starts_with("video/") || m.mime == "image/gif"; }
static string previewId(const Conversations::Media &m) {
    return still(m) && !m.id.empty() ? "poster:" + m.id : m.id;
}
static Conversations::Media fileMedia(const Conversations::File &f) {
    bool gif = f.name.size() > 4 && !SDL_strcasecmp(f.name.c_str() + f.name.size() - 4, ".gif");
    return {"file:" + f.path, f.name, f.video ? "video/file" : gif ? "image/gif" : f.image ? "image/file" : "", f.image, 0, 0, f.size, false};
}
bool showsPicture(const Conversations::Media &m) const {
    auto id = previewId(m);
    if ((!m.image && !still(m)) || id.empty() || m.mime == "image/svg+xml" || chat.mediaFailed.contains(id))
        return false;
    auto it = pictures.find(id);
    return it == pictures.end() || !it->second.failed;
}
std::pair<int, int> pictureSize(const Conversations::Media &m) const {
    if (!showsPicture(m))
        return {-1, -1};
    if (auto it = pictures.find(previewId(m)); it != pictures.end() && it->second.w)
        return {it->second.w, it->second.h};
    return {m.w, m.h};
}
Picture *picture(const Conversations::Media &m, int pw, int ph) {
    const string id = previewId(m);
    if (id.starts_with("file:"))
        chat.mediaPath[id] = id.substr(5);
    auto &p = pictures[id];
    p.used = frame;
    if (p.failed)
        return nullptr;
    if (!p.surface) {
        auto path = chat.mediaPath.find(id);
        if (path == chat.mediaPath.end()) {
            chat.fetchMedia(id);
            if (chat.mediaFailed.contains(id))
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
void playBadge(int cx, int cy, bool hot) {
    rect({cx - 22, cy - 22, 44, 44}, 0x0b0d18, 22, hot ? 230 : 170);
    for (int k = 0; k < 16; ++k)
        rect({cx - 6 + k, cy - 9 + k * 9 / 16, 1, 18 - k * 18 / 16}, fg);
}
// Preview and download, side by side. Returns the space they take.
int fileButtons(const string &id, const string &view, int right, int cy, Box clip, bool labels) {
    const bool shows = view != "none";
    int x = right;
    auto button = [&](std::vector<string> &list, int base, const char *art, const char *label, const char *hint) {
        list.push_back(id);
        const int action = base + int(list.size()) - 1, w = labels ? measure(label, 12) + 40 : 28;
        x -= w;
        Box b{x, cy - 14, w, 28};
        bool over = hit(overlap(b, clip), action);
        surface(b, 14, Glass::Clear, over, pressed == action);
        icon(art, b.x + (labels ? 11 : 7), cy - 7, 14, over ? fg : ice);
        if (labels)
            text(label, b.x + 30, cy, 12, over ? fg : ice);
        if (over)
            panelHint = hint;
        x -= 5;
    };
    button(hitSave, FileSave, "download", "Download", "Download a copy");
    if (inProject()) { // Under New chat, to start from there
        const bool on = attached(id);
        button(hitAttach, PinFile, on ? "check" : "pin", on ? "Attached" : "Attach", on ? "In this project. Click to take it out" : "Attach to this project");
    }
    if (shows)
        button(hitPreview, FilePreview, view == "app" ? "play" : "eye", view == "app" ? "Run" : "Preview", view == "app" ? "Run it here, isolated from your files" : "Preview it here");
    return right - x;
}
void drawMedia(const Conversations::Media &m, Box b, Box clip) {
    if (m.model)
        return drawModel(m, b, clip);
    bool over = false;
    const bool local = m.id.starts_with("file:");
    if (!m.id.empty() && (!local || (showsPicture(m) && !still(m)))) {
        hitMedia.push_back(m.id);
        over = hit(overlap(b, clip), ChatMedia + int(hitMedia.size()) - 1);
    }
    if (showsPicture(m)) {
        const int pw = pixels(b.w), ph = pixels(b.h);
        frameFill(b, 0x0b0d18);
        if (auto p = picture(m, pw, ph)) {
            framePicture(b, p->texture);
            if (still(m))
                playBadge(b.x + b.w / 2, b.y + b.h / 2, over);
        } else
            text(fit("Loading  " + m.name, b.w - 20, 12), b.x + b.w / 2, b.y + b.h / 2, 12, dim, 0, 2);
        frameLine(b, ice, over ? 190 : 60);
        if (over && !local && b.w >= 90 && b.h >= 44) { // Clicking the picture still opens it.
            hitSave.push_back(m.id);
            if (flatTool({b.x + b.w - 42, b.y + 10, 32, 32}, "download", FileSave + int(hitSave.size()) - 1, clip)) panelHint = "Download a copy";
            if (inProject()) {
                hitAttach.push_back(m.id);
                if (flatTool({b.x + b.w - 80, b.y + 10, 32, 32}, "pin", PinFile + int(hitAttach.size()) - 1, clip, attached(m.id))) panelHint = "Attach to this project";
            }
        }
        return;
    }
    surface(b, 12, Glass::Clear, over);
    icon(m.app ? "window" : m.doc ? "file" : "book", b.x + 13, b.y + 14, 18, ice);
    const int used = m.id.empty() || m.id.starts_with("file:") ? 14 : fileButtons(m.id, m.app ? "app" : m.doc ? "md" : "none", b.x + b.w - 9, b.y + b.h / 2, clip, true);
    const string size = m.size ? bytes(m.size) : "";
    const int room = b.w - 52 - used;
    text(fit(m.name, room, 13, true), b.x + 42, b.y + (size.empty() ? b.h / 2 : 15), 13, fg, true);
    text(fit(size, room, 11), b.x + 42, b.y + 32, 11, dim);
}
const Conversations::Media *findMedia(const string &id) const {
    for (auto &m : chat.messages)
        for (auto &p : m.parts)
            if (p.isMedia && p.media.id == id)
                return &p.media;
    if (docMedia.id == id && !id.empty())
        return &docMedia;
    const auto draft = chat.drafts.find(chat.key);
    for (auto *list : {&chat.sentFiles, draft == chat.drafts.end() ? nullptr : &draft->second.files}) // Attached here, not sent or saved yet
        for (auto &f : list ? *list : std::vector<Conversations::File>{})
            if ("file:" + f.path == id) {
                static thread_local Conversations::Media found;
                found = fileMedia(f);
                return &found;
            }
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
    change |= std::erase_if(chat.questions, [&](auto &q) { return q.expires && q.expires <= now; }) > 0;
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
int chipHeight() {
    auto &files = chat.draft().files;
    if (files.empty())
        return 0;
    return std::any_of(files.begin(), files.end(), [](auto &f) { return f.image || f.video; }) ? 82 : 38;
}
void fileChips(Box b) {
    auto &files = chat.draft().files;
    const int n = files.size(), gap = 8, fair = (b.w - gap * (n - 1)) / n;
    hitFiles.clear();
    int x = b.x;
    for (int i = 0; i < n; ++i) {
        auto m = fileMedia(files[i]);
        const bool seen = files[i].image || files[i].video;
        const int w = std::min(seen ? 104 : 210, fair), h = seen ? b.h : 32;
        Box c{x, b.y + b.h - h, w, h};
        x += w + gap;
        hitFiles.push_back(files[i].path);
        if (seen) {
            bool look = false;
            if (showsPicture(m) && !still(m)) {
                hitMedia.push_back(m.id);
                look = hit(c, ChatMedia + int(hitMedia.size()) - 1);
            }
            frameFill(c, 0x0b0d18);
            if (showsPicture(m)) {
                // Fill the tile without distortion: draw the whole picture, clipped to it.
                auto [iw, ih] = pictureSize(m);
                float k = iw > 0 && ih > 0 ? std::max(float(c.w) / iw, float(c.h) / ih) : 0;
                int dw = k ? std::lround(iw * k) : c.w, dh = k ? std::lround(ih * k) : c.h;
                if (auto p = picture(m, pixels(dw), pixels(dh))) {
                    SDL_SetTextureBlendMode(p->texture, SDL_BLENDMODE_BLEND);
                    frameFill(c, p->texture, snapped(c.x + (c.w - dw) / 2, c.y + (c.h - dh) / 2, p->pw, p->ph), {1, 1, 1, 1});
                } else
                    spinner(c.x + c.w / 2, c.y + c.h / 2);
                if (files[i].video)
                    playBadge(c.x + c.w / 2, c.y + c.h / 2, false);
            } else
                text(fit(files[i].name, w - 16, 11), c.x + 8, c.y + c.h / 2, 11, fg);
            frameLine(c, ice, look ? 200 : 70);
            Box x{c.x + c.w - 24, c.y + 4, 20, 20};
            bool over = chat.editable() && hit(x, ChatDetach + i);
            rect(x, 0x0b0d18, 10, over ? 255 : 190);
            icon("close", x.x + 4, x.y + 4, 12, over ? fg : ice);
            continue;
        }
        bool over = chat.editable() && hit(c, ChatDetach + i);
        surface(c, 12, Glass::Clear, over);
        text(fit(files[i].name, std::max(10, w - 40 - (w > 150 ? 56 : 0)), 12), c.x + 12, c.y + 16, 12, fg);
        if (w > 150)
            text(bytes(files[i].size), c.x + w - 30, c.y + 16, 11, dim, 0, 1);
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
    closeOverlays();
    menuKey = key;
    menuX = x;
    menuY = y;
}
static string category(const string &section) {
    return section.starts_with("category:") ? section.substr(9) : string{};
}
bool extraAction(int a) {
    if (a == ChatMove) {
        openMenu(chat.key, mx, my + 16);
        menuPath = {"sub:group"};
    } else if (a == ChatAttach) {
        pickFiles();
    } else if (a == ChatDismiss) {
        closeOverlays();
    } else if (a == ChatMic) {
        if (chat.dictation == Conversations::Quiet)
            chat.dictate();
        else
            stopDictation();
    } else if (a == ChatAutoRead) {
        chat.autoRead = !chat.autoRead;
        if (!chat.autoRead)
            stopSpeech();
    } else if (a == ChatCancel) {
        closeOverlays();
    } else if (a == ChatConfirm) {
        if (SDL_GetTicks() - confirm.shown >= 350) {
            if (confirm.act == "project") dropProject(confirm.id);
            else if (confirm.act == "course") tellCourse("delete", {{"id", confirm.id}});
            else if (confirm.act == "archive-chat") sessionDo(confirm.id, "archive", true);
            else if (confirm.act == "archive-group") {
                std::vector<string> keys;
                for (auto &row : chat.rows) if (inSection(row, confirm.id) && listed(row)) keys.push_back(row.key);
                chat.request({{"op", "group"}, {"action", "archive"}, {"name", category(confirm.id)}, {"keys", keys}});
            } else if (confirm.chat) {
                if (chat.dictationKey == confirm.id)
                    cancelDictation();
                chat.removeChat(confirm.id);
            } else
            {
                if (const auto *p = projectOf(confirm.id)) // Inside a project its chats stay in the project.
                    for (auto &row : chat.rows) if (row.section == confirm.id) chat.move(row.key, category(p->home));
                chat.removeGroup(category(confirm.id));
            }
            closeOverlays();
        }
    } else if (a >= ChatSteps) {
        if (!openSteps.erase(pressedKey))
            openSteps.insert(pressedKey);
        chat.revision++;
    } else if (a >= ChatSpeak && a < ChatHeaderMenu) {
        bool same = chat.speechId == pressedKey;
        stopSpeech();
        if (!same)
            readAloud(pressedKey);
    } else if (a >= ChatModelTool && a < ChatSpeak) {
        modelTool(pressedKey);
    } else if (a >= ChatModel && a < ChatSpeak) {
        // The canvas itself handles dragging in modelInput.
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
            if (m->doc)
                showDoc(m->id, m->name);
            else if (!showsPicture(*m))
                chat.save(m->id);
            else if (!still(*m))
                openPicture(Conversations::Media(*m));
            else {
                chat.mediaOpen.push_back(m->id);
                chat.fetchMedia(m->id);
            }
        }
    } else if (a >= ChatSectionNew) {
        chat.newChat(category(pressedKey));
    } else if (a >= ChatMenu) {
        if (a != ChatMenu + 999) {
            runMenu(pressedKey);
        }
    } else
        return false;
    return true;
}
