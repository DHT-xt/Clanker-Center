// The panel to the right of the chat: plan, files, activity and document previews. Included in Native.
Box panelBox{}, panelBody{}, pageBox{}, gripBox{};
int panelMode = 0; // 0 follows the window size, 1 open, 2 closed
bool panelDoc = false, detailsAsked = false, moreFiles = false, dragging = false;
float docShare = .5f;
int detailScroll = 0, docScroll = 0, panelMax = 0;
string panelHint;
Conversations::Media docMedia;
std::set<string> openActivity;
SDL_Texture *pageTexture = nullptr;
bool pageFocus = false, pageFocusSent = false, pagePaused = false;
int pageHeld = 0, sentW = 0, sentH = 0;
float sentScale = 0, moveX = -1, moveY = -1;
Uint64 pageMoved = 0, sizeChanged = 0, savedAt = 0;

int panelWidth(int room) const {
    if ((chat.key.empty() && !(inProject() && chat.doc.open)) || panelMode == 2)
        return 0;
    const bool doc = panelDoc && chat.doc.open;
    if (!panelMode && !doc && room < 960)
        return 0; // Only docks by itself when the chat keeps a comfortable width.
    return doc ? std::clamp(int(room * docShare), 340, std::max(340, room - 414)) : 320;
}
bool pageShown() const {
    return chatsPage() && !s.modal && panelMode != 2 && panelDoc && chat.doc.open && chat.doc.live() && (!chat.key.empty() || inProject());
}
void showDoc(const string &id, const string &name, bool source = false, bool net = false, bool natural = false, bool reads = false, const string &backend = "xvfb") {
    if (pageTexture)
        SDL_DestroyTexture(pageTexture);
    pageTexture = nullptr;
    pageFocus = pageFocusSent = pagePaused = false;
    if (chat.doc.id != id)
        docScroll = 0;
    panelDoc = true;
    if (panelMode == 2)
        panelMode = 0;
    sentW = sentH = 0;
    docMedia = {};
    chat.openDoc(id, name, source, net, natural, reads, backend);
}
bool roundTool(int x, int y, int action, const char *art, const char *hint, bool on = false, bool enabled = true) {
    Box b{x, y, 30, 30};
    bool over = enabled && hit(b, action);
    on ? surface(b, 15, Glass::Selected, over, pressed == action) : glow(b, 15, over, pressed == action);
    icon(art, x + 7, y + 7, 16, !enabled ? dim : over || on ? fg : ice);
    if (over)
        panelHint = hint;
    return over;
}
static string folderOf(const string &path) {
    auto cut = path.rfind('/');
    string dir = cut == string::npos ? "" : path.substr(0, std::max<size_t>(cut, 1));
    const char *home = SDL_getenv("HOME");
    if (home && *home && dir.starts_with(home))
        dir = "~" + dir.substr(strlen(home));
    return dir;
}
// Keep the end of a path, which is the part that identifies it.
string fitEnd(const string &value, int width, int size) {
    if (measure(value, size) <= width)
        return value;
    const char *p = value.c_str();
    while (*p && measure("…" + string(p), size) > width)
        SDL_StepUTF8(&p, nullptr);
    return "…" + string(p);
}
std::vector<const Conversations::Step *> recentSteps() const {
    std::vector<const Conversations::Step *> list;
    std::map<string, size_t> seen;
    size_t from = 0;
    for (size_t i = 0; i < chat.messages.size(); ++i)
        if (chat.messages[i].user && !chat.messages[i].queued)
            from = i + 1;
    auto add = [&](auto &parts) {
        for (auto &p : parts) if (p.isStep) {
            auto [it, fresh] = seen.try_emplace(p.step.id, list.size());
            if (fresh) list.push_back(&p.step);
            else if (p.step.state != "running" || list[it->second]->state == "running") list[it->second] = &p.step;
        }
    };
    for (size_t i = from; i < chat.messages.size(); ++i)
        add(chat.messages[i].parts);
    add(chat.live);
    return list;
}
Block noteBlock;
int noteRevision = -1, noteWidth = 0;
void detailsView(Box b) {
    const auto &d = chat.details;
    const int x = b.x + 18, w = b.w - 36;
    auto steps = recentSteps();
    if (noteRevision != d.revision || noteWidth != w) {
        noteRevision = d.revision;
        noteWidth = w;
        std::vector<Part> parts;
        if (!d.note.empty())
            parts.push_back({d.note, {}, false});
        noteBlock = layoutBlock(d.note, parts, false, w);
    }
    auto content = [&](bool paint) {
        int y = b.y + 6 - (paint ? detailScroll : 0);
        const int start = y;
        auto shown = [&](int h) { return paint && y + h > b.y && y < b.y + b.h; };
        auto title = [&](const char *label, const string &count) {
            if (shown(30)) {
                text(label, x, y + 14, 12, ice, true);
                text(count, x + w, y + 14, 12, dim, 0, 1);
            }
            y += 30;
        };
        if (!d.steps.empty() || !d.note.empty()) {
            int done = std::count_if(d.steps.begin(), d.steps.end(), [](auto &v) { return v.state == "completed"; });
            const int total = d.steps.size();
            title("PROGRESS", total ? to_string(done) + " / " + to_string(total) : "");
            if (total) {
                if (shown(12)) {
                    progress({x, y, w, 5}, float(done) / total);
                }
                y += 17;
            }
            for (auto &step : d.steps) {
                auto lines = wrap(step.text, w - 28, 13);
                const int h = int(lines.size()) * 19 + 7;
                if (shown(h)) {
                    const bool complete = step.state == "completed", now = step.state == "in_progress";
                    if (complete)
                        icon("check", x, y + 1, 16, ice);
                    else if (now && working())
                        spinner(x + 8, y + 9);
                    else {
                        rect({x + 2, y + 3, 12, 12}, now ? accent : dim, 6);
                        rect({x + 4, y + 5, 8, 8}, 0x1c1c34, 4);
                    }
                    for (size_t i = 0; i < lines.size(); ++i)
                        text(step.text.substr(lines[i].start, lines[i].end - lines[i].start), x + 28, y + 9 + int(i) * 19, 13,
                             complete ? dim : fg, now);
                }
                y += h;
            }
            if (!d.note.empty())
                for (auto &line : noteBlock.lines) {
                    if (shown(line.height))
                        richLine(noteBlock, line, x, y, w, b);
                    y += line.height;
                }
            y += 18;
        }
        if (!d.files.empty()) {
            const int all = d.files.size(), n = moreFiles ? all : std::min(all, 7);
            title("FILES", to_string(all));
            for (int i = 0; i < n; ++i) {
                auto &f = d.files[i];
                if (shown(44)) {
                    hitFilesTouched.push_back(f.id);
                    const int action = PanelFile + int(hitFilesTouched.size()) - 1;
                    Box row{b.x + 8, y, b.w - 16, 42};
                    bool over = hit(overlap(row, b), action), here = chat.doc.open && chat.doc.id == f.id;
                    here ? surface(row, 12, Glass::Selected, over, pressed == action) : glow(row, 12, over, pressed == action);
                    if (over)
                        panelHint = f.path;
                    const int tools = fileButtons(f.id, f.view, x + w + 6, y + 21, b, false) - 2;
                    icon(f.view == "app" ? "window" : f.view == "model" ? "cube" : f.view == "html" ? "globe" : f.view == "text" ? "code" : "file", x, y + 12, 18, ice);
                    text(fit(f.name, w - 28 - tools, 13, true), x + 28, y + 13, 13, fg, true);
                    string what = f.kind == "moved" ? "Moved from " : f.kind == "modified" ? "Edited  ·  " : f.kind == "read" ? "Read  ·  " : "";
                    text(what, x + 28, y + 31, 11, f.kind == "moved" ? accent : dim);
                    int left = x + 28 + measure(what, 11);
                    text(fitEnd(f.kind == "moved" ? folderOf(f.from) == folderOf(f.path) ? f.from.substr(f.from.rfind('/') + 1) : folderOf(f.from) + f.from.substr(f.from.rfind('/')) : folderOf(f.path), std::max(20, x + w - tools - left), 11), left, y + 31, 11, dim);
                }
                y += 44;
            }
            if (all > 7) {
                if (shown(28)) {
                    Box more{x - 6, y + 2, 130, 24};
                    bool over = hit(overlap(more, b), PanelMore);
                    text(moreFiles ? "Show fewer" : "Show all " + to_string(all), x, y + 14, 12, over ? fg : ice);
                }
                y += 28;
            }
            y += 18;
        }
        if (!steps.empty()) {
            title("ACTIVITY", to_string(steps.size()));
            const size_t first = steps.size() > 200 ? steps.size() - 200 : 0;
            for (size_t i = steps.size(); i-- > first;) { // Latest first.
                auto &step = *steps[i];
                const bool open = openActivity.contains(step.id) && !step.detail.empty();
                std::vector<string> lines;
                if (open) {
                    const float cell = glyph('0', 11, 3).advance;
                    const size_t columns = std::max(10, int((w - 34) / cell));
                    for (const char *p = step.detail.c_str(); *p;) {
                        const char *from = p;
                        for (size_t c = 0; c < columns && *p; ++c)
                            SDL_StepUTF8(&p, nullptr);
                        lines.emplace_back(from, p);
                    }
                }
                const int h = 26 + (open ? int(lines.size()) * 16 + 12 : 0);
                if (shown(h)) {
                    hitActivity.push_back(step.id);
                    const int action = PanelStep + int(hitActivity.size()) - 1;
                    bool over = !step.detail.empty() && hit(overlap({b.x + 8, y, b.w - 16, 26}, b), action);
                    const bool running = step.state == "running" && working(), failed = step.state == "failed";
                    if (running)
                        spinner(x + 8, y + 13);
                    else
                        icon(failed ? "close" : "check", x + 1, y + 6, 14, failed ? 0xff9aa8 : dim);
                    text(fit(step.label, w - 28, 13), x + 28, y + 13, 13, over || running ? fg : failed ? 0xff9aa8 : dim);
                    if (open) {
                        rect({x + 22, y + 26, w - 22, h - 32}, 0x05060f, 6, 140);
                        for (size_t k = 0; k < lines.size(); ++k)
                            text(lines[k], x + 30, y + 38 + int(k) * 16, 11, dim, 3);
                    }
                }
                y += h;
            }
            y += 10;
        }
        if (y == start && paint) {
            if (!d.ready && SDL_GetTicks() - chat.opened < 700)
                return y - start;
            text(d.ready ? "Nothing here yet" : "Loading…", b.x + b.w / 2, b.y + b.h / 2 - 12, 15, fg, 0, 2);
            text("Steps and files show up as OpenClaw works.", b.x + b.w / 2, b.y + b.h / 2 + 14, 12, dim, 0, 2);
        }
        return y - start;
    };
    panelMax = std::max(0, content(false) - b.h);
    detailScroll = std::clamp(detailScroll, 0, panelMax);
    content(true);
}
Block docBlock;
struct CodeLine {
    size_t start, end;
    int number; // 0 continues the previous line.
};
std::vector<CodeLine> codeLines;
int docLaid = -1, docLaidWidth = 0, docHeight = 0;
void layoutDoc(int width) {
    const auto &d = chat.doc;
    if (docLaid == d.revision && docLaidWidth == width)
        return;
    docLaid = d.revision;
    docLaidWidth = width;
    codeLines.clear();
    docBlock = {};
    if (d.view == "md") {
        docBlock = layoutBlock("", d.parts, false, width);
        docHeight = 24;
        for (auto &line : docBlock.lines)
            docHeight += line.height;
    } else if (d.view == "text") {
        const float cell = glyph('0', 12, 3).advance;
        const size_t columns = std::max(12, int((width - 46) / cell));
        int number = 0;
        const char *base = d.text.c_str();
        for (size_t at = 0; at <= d.text.size();) {
            size_t end = std::min(d.text.find('\n', at), d.text.size());
            ++number;
            bool first = true;
            do {
                const char *p = base + at;
                for (size_t c = 0; c < columns && p < base + end;)
                    c += SDL_StepUTF8(&p, nullptr) == '\t' ? 4 : 1;
                size_t stop = std::min<size_t>(p - base, end);
                codeLines.push_back({at, stop, first ? number : 0});
                first = false;
                at = stop;
            } while (at < end);
            at = end + 1;
        }
        docHeight = int(codeLines.size()) * 18 + 20;
    } else
        docHeight = 0;
}
void docView(Box b) {
    auto &d = chat.doc;
    const int cx = b.x + b.w / 2, cy = b.y + b.h / 2;
    panelMax = 0;
    auto message = [&](const string &a, const string &c) {
        text(fit(a, b.w - 30, 15), cx, cy - 10, 15, fg, 0, 2);
        text(fit(c, b.w - 30, 12), cx, cy + 14, 12, dim, 0, 2);
    };
    if (!d.error.empty()) {
        if (d.log.empty())
            return message(d.error, d.name);
        // What the program printed usually explains why it stopped.
        text(fit(d.error, b.w - 30, 15), b.x + 18, b.y + 22, 15, fg);
        const float cell = glyph('0', 11, 3).advance;
        const size_t columns = std::max(12, int((b.w - 52) / cell));
        std::vector<string> lines;
        for (size_t at = 0; at < d.log.size();) {
            size_t end = std::min(d.log.find('\n', at), d.log.size());
            const char *p = d.log.c_str() + at, *stop = d.log.c_str() + end;
            do {
                const char *from = p;
                for (size_t c = 0; c < columns && p < stop; ++c)
                    SDL_StepUTF8(&p, nullptr);
                lines.emplace_back(from, std::min(p, stop));
            } while (p < stop);
            at = end + 1;
        }
        const int shown = std::max(1, (b.h - 64) / 16), last = lines.size();
        rect({b.x + 12, b.y + 42, b.w - 24, std::min(last, shown) * 16 + 14}, 0x05060f, 6, 160);
        for (int i = std::max(0, last - shown), y = b.y + 57; i < last; ++i, y += 16)
            text(lines[i], b.x + 22, y, 11, dim, 3);
        return;
    }
    if (d.live()) {
        chat.docW = b.w;
        chat.docH = b.h;
        chat.docScale = scale;
        pageBox = b;
        rect(b, d.view == "app" ? 0x11131f : 0xffffff, 0, pageTexture ? 255 : 14);
        if (pageTexture) {
            const bool exact = std::abs(pageTexture->w - pixels(b.w)) <= 2 && std::abs(pageTexture->h - pixels(b.h)) <= 2;
            auto dst = exact ? snapped(b.x, b.y, pageTexture->w, pageTexture->h) : snapped(b.x, b.y, pixels(b.w), pixels(b.h));
            SDL_RenderTexture(r, pageTexture, nullptr, &dst);
        } else {
            spinner(cx, cy - 12);
            text(d.view == "html" ? "Opening page…" : d.preparing ? "Preparing Windows support. Only the first time…" : d.slow ? "Running, but it has not opened a window yet." : "Starting the program…", cx, cy + 14, 12, dim, 0, 2);
        }
        if (pageFocus)
            for (Box edge : {Box{b.x, b.y, b.w, 1}, Box{b.x, b.y + b.h - 1, b.w, 1}, Box{b.x, b.y, 1, b.h}, Box{b.x + b.w - 1, b.y, 1, b.h}})
                rect(edge, ice);
        return;
    }
    if (d.loading) {
        spinner(cx, cy);
        return;
    }
    if (d.view == "image" || d.view == "model") {
        docMedia = {d.path.empty() || d.view == "model" ? d.id : "file:" + d.path, d.name, d.view == "model" ? "" : "image/file", d.view == "image", 0, 0, 0, d.view == "model"};
        if (d.view == "model") {
            viewers[docMedia.id].wanted = true;
            return drawModel(docMedia, {b.x + 8, b.y + 4, b.w - 16, b.h - 8}, b);
        }
        if (!showsPicture(docMedia))
            return message("This picture could not be shown.", d.name);
        auto [w, h] = pictureSize(docMedia);
        float k = w > 0 && h > 0 ? std::min({1.f, (b.w - 20) / float(w), (b.h - 20) / float(h)}) : 0;
        int dw = k ? std::max(1, int(w * k)) : b.w - 20, dh = k ? std::max(1, int(h * k)) : b.h - 20;
        if (auto p = picture(docMedia, pixels(dw), pixels(dh))) {
            auto dst = snapped(cx - dw / 2, cy - dh / 2, pixels(dw), pixels(dh));
            SDL_RenderTexture(r, p->texture, nullptr, &dst);
        }
        return;
    }
    if (d.view == "none")
        return message("There is no preview for this type of file.", d.path.empty() ? d.name : fitEnd(d.path, b.w - 30, 12));
    const int x = b.x + 18, w = b.w - 38;
    layoutDoc(w);
    const int total = docHeight + (d.cut ? 34 : 0);
    panelMax = std::max(0, total - b.h);
    docScroll = std::clamp(docScroll, 0, panelMax);
    int y = b.y + 10 - docScroll;
    if (d.view == "md") {
        for (auto &line : docBlock.lines) {
            if (y >= b.y + b.h)
                break;
            if (y + line.height > b.y)
                richLine(docBlock, line, x, y, w, b);
            y += line.height;
        }
    } else {
        size_t first = std::max(0, (docScroll - 10) / 18);
        y += int(first) * 18;
        for (size_t i = first; i < codeLines.size() && y < b.y + b.h; ++i, y += 18) {
            auto &line = codeLines[i];
            if (line.number)
                text(to_string(line.number), x + 30, y + 9, 11, dim, 3, 1);
            string part = d.text.substr(line.start, line.end - line.start);
            for (size_t t; (t = part.find('\t')) != string::npos;)
                part.replace(t, 1, "    ");
            text(part, x + 46, y + 9, 12, fg, 3);
        }
    }
    if (d.cut && docScroll > panelMax - 40)
        text("Only the first 1 MB is shown.", cx, b.y + b.h - 16, 12, accent, 0, 2);
}
void sidePanel(Box b) {
    panelBox = b;
    pageBox = {};
    surface(b, 24, Glass::Smoke);
    auto &d = chat.doc;
    const bool doc = panelDoc && d.open;
    int x = b.x + 12, right = b.x + b.w - 44;
    roundTool(right, b.y + 13, PanelToggle, "close", "Close the panel");
    auto tab = [&](const string &label, int w, int action, bool on, int inset) {
        Box t{x, b.y + 12, w, 32};
        bool over = hit(t, action);
        on ? surface(t, 14, Glass::Selected, over, pressed == action) : glow(t, 14, over, pressed == action);
        text(fit(label, w - 22 - inset, 13, on), x + 12, t.y + 16, 13, on ? fg : dim, on);
        x += w + 6;
    };
    tab("Details", 78, PanelDetails, !doc, 0);
    if (d.open) {
        const int w = std::min(right - x - 8, measure(d.name, 13, true) + 52);
        const int left = x;
        tab(d.name, w, PanelDoc, doc, 22);
        Box close{left + w - 27, b.y + 18, 20, 20};
        bool over = hit(close, DocClose);
        icon("close", close.x + 4, close.y + 4, 12, over ? fg : dim);
        if (over)
            panelHint = "Close this document";
    }
    divider(b.x + 14, b.y + 53, b.w - 28);
    int top = b.y + 58, bottom = b.y + b.h - (doc ? 36 : 12);
    if (doc) {
        int tx = b.x + b.w - 42;
        const int ty = b.y + 59;
        const bool preview = d.live() || d.view == "md", readable = d.view == "md" || d.view == "text";
        roundTool(tx, ty, DocSave, "download", "Download a copy");
        tx -= 34;
        if (inProject()) {
            hitAttach.push_back(d.id);
            const bool on = attached(d.id);
            roundTool(tx, ty, PinFile + int(hitAttach.size()) - 1, "pin", on ? "In this project. Click to take it out" : "Attach to this project", on);
            tx -= 34;
        }
        if (!d.path.empty() && (d.html || d.md || d.view == "image")) {
            roundTool(tx, ty, DocOpen, "expand", "Open in the default app");
            tx -= 34;
        }
        if (readable) {
            roundTool(tx, ty, DocCopy, "copy", "Copy the text");
            tx -= 34;
        }
        if (d.view == "html") {
            roundTool(tx, ty, DocNet, "globe", d.net ? "Internet allowed for this page. Click to block" : "Allow internet for this page", d.net);
            tx -= 34;
        }
        if (d.view == "app" && !d.accelerated() && !d.path.empty()) {
            roundTool(tx, ty, DocReads, "folder", d.reads ? "It can read your files. Click to hide them" : "Let it read your files (never change them)", d.reads);
            tx -= 34;
        }
        if (d.view == "app" && !d.accelerated()) {
            roundTool(tx, ty, DocNatural, "window", d.natural ? "Its own size. Click to fill the panel" : "Fills the panel. Click for its own size", d.natural);
            tx -= 34;
        }
        if (d.live()) {
            roundTool(tx, ty, DocReload, "rotate", d.view == "app" ? "Start again" : "Reload");
            tx -= 34;
        }
        const bool binary = d.app && (d.name.find('.') == string::npos || std::ranges::any_of(std::array{".exe", ".x86_64", ".x86", ".bin", ".AppImage"}, [&](string end) { return d.name.ends_with(end); }));
        if (d.html || d.md || (d.app && !binary)) {
            roundTool(tx, ty, DocSource, preview ? "code" : "eye", preview ? "Show the source" : "Show the preview");
            tx -= 34;
        }
        string where = d.path.empty() ? "Attachment" : folderOf(d.path);
        text(fitEnd(where, tx - b.x + 10, 12), b.x + 18, ty + 15, 12, dim);
        top += 38;
        if (d.view == "app" && !d.path.empty()) {
            int left = b.x + 14;
            auto choice = [&](const char *label, int width, int action, bool on, const string &hint, bool enabled = true) {
                Box t{left, top, width, 27};
                const bool over = enabled && hit(t, action);
                on ? surface(t, 12, Glass::Selected, over, pressed == action) : glow(t, 12, over, pressed == action);
                text(label, t.x + t.w / 2, t.y + t.h / 2, 12, on || over ? fg : dim, 0, 2);
                if (t.has(mx, my)) panelHint = hint;
                left += width + 5;
            };
            const bool available = d.acceleratedIssue.empty();
            choice("Safe", 48, DocModeSafe, !d.accelerated(), "Xvfb: no GPU or sound; switching restarts the app");
            choice("Accelerated", 83, DocModeAccelerated, d.accelerated(), available ? "GPU and audio for trusted apps; switching restarts the app" : d.acceleratedIssue, available);
            if (d.accelerated()) {
                choice("Xwayland", 68, DocBackendX11, d.backend == "gamescope-x11", "Gamescope: X11 compatibility");
                choice("Wayland", 63, DocBackendWayland, d.backend == "gamescope-wayland", "Gamescope: native Wayland");
            } else {
                text(available ? "Xvfb" : "GPU unavailable", left + 5, top + 13, 11, dim);
            }
            top += 33;
        }
    }
    panelBody = {b.x + 6, top, b.w - 12, bottom - top};
    SDL_Rect clip{panelBody.x, panelBody.y, panelBody.w, panelBody.h};
    SDL_SetRenderClipRect(r, &clip);
    doc ? docView(panelBody) : detailsView(panelBody);
    SDL_SetRenderClipRect(r, nullptr);
    if (panelMax > 0) {
        const int at = doc ? docScroll : detailScroll, h = panelBody.h, thumb = std::max(28, int(double(h) * h / (h + panelMax)));
        rect({panelBody.x + panelBody.w - 4, panelBody.y + int(double(h - thumb) * at / panelMax), 3, thumb}, ice, 1, 100);
    }
    if (doc) {
        const int cy = b.y + b.h - 18;
        if (!panelHint.empty())
            text(fitEnd(panelHint, b.w - 36, 12), b.x + 18, cy, 12, ice);
        else if (!d.link.empty()) {
            Box link{b.x + 12, cy - 12, b.w - 24, 24};
            bool over = hit(link, DocLink);
            text(fit("Open link:  " + d.link, b.w - 36, 12), b.x + 18, cy, 12, over ? fg : accent);
        } else if (SDL_GetTicks() - savedAt < 6000 && savedAt)
            text(fitEnd(chat.notice, b.w - 36, 12), b.x + 18, cy, 12, ice);
        else if (d.view == "app")
            text(fit(pageFocus ? "Keyboard goes to the program. Esc returns to the app." : d.reads ? "Can read your files. No internet, changes are not saved" : "Isolated: no internet, changes are not saved", b.w - 36, 12), b.x + 18, cy, 12, dim);
        else if (d.view == "html")
            text(fit(d.offline && !d.net ? "This page wants the internet. Use the globe to allow it."
                     : pageFocus         ? "Keyboard goes to the page. Esc returns to the app."
                     : d.net             ? "Internet allowed"
                                         : "Offline preview",
                     b.w - 36, 12),
                 b.x + 18, cy, 12, d.offline && !d.net ? accent : dim);
        else
            text(d.path.empty() ? "" : "Updates when the file changes", b.x + 18, cy, 12, dim);
        gripBox = {b.x - 14, b.y, 14, b.h};
        if (gripBox.has(mx, my) || dragging)
            rect({b.x - 8, b.y + b.h / 2 - 24, 3, 48}, ice, 1, 190);
    } else
        gripBox = {};
}
void saveFile(const string &id) {
    chat.save(id);
    savedAt = SDL_GetTicks();
    chat.notice = "Saving…";
}
bool panelAction(int a) {
    auto &d = chat.doc;
    if (a == PanelToggle) {
        pageFocus = false;
        panelMode = panelBox.w ? 2 : 1;
    } else if (a == PanelDetails) {
        panelDoc = pageFocus = false;
        if (!panelMode)
            panelMode = 1;
    } else if (a == PanelDoc) {
        panelDoc = true;
    } else if (a == PanelMore) {
        moreFiles = !moreFiles;
    } else if (a == DocClose) {
        const bool was = panelDoc;
        chat.closeDoc();
        panelDoc = pageFocus = false;
        if (was && !panelMode)
            panelMode = 1;
    } else if (a == DocCopy) {
        SDL_SetClipboardText(d.text.c_str());
        chat.notice = "Copied " + d.name;
    } else if (a == DocSource) {
        docScroll = 0;
        showDoc(d.id, d.name, d.view != "text", false);
    } else if (a == DocNet) {
        showDoc(d.id, d.name, false, !d.net);
    } else if (a == DocReload) {
        showDoc(d.id, d.name, false, d.net, d.natural, d.reads, d.backend);
    } else if (a >= DocModeSafe && a <= DocBackendWayland) {
        if (d.view != "app" || d.path.empty()) return true;
        const string next = a == DocModeSafe ? "xvfb" : a == DocBackendWayland ? "gamescope-wayland"
            : a == DocModeAccelerated && d.accelerated() ? d.backend : "gamescope-x11";
        if (next != d.backend && (next == "xvfb" || d.acceleratedIssue.empty()))
            showDoc(d.id, d.name, false, false, false, false, next);
    } else if (a == DocNatural) {
        showDoc(d.id, d.name, false, false, !d.natural, d.reads);
    } else if (a == DocReads) {
        showDoc(d.id, d.name, false, false, d.natural, !d.reads);
    } else if (a == DocSave) {
        saveFile(d.id);
    } else if (a >= FileSave) {
        saveFile(pressedKey);
    } else if (a >= FilePreview) {
        string name;
        for (auto &f : chat.details.files)
            if (f.id == pressedKey)
                name = f.name;
        if (auto m = findMedia(pressedKey); m && name.empty())
            name = m->name;
        if (chatsPage()) showDoc(pressedKey, name);
        else if (!pressedKey.starts_with("local:") || !openFile(pressedKey.substr(6))) saveFile(pressedKey); // No panel beside a study chat
    } else if (a == DocOpen) {
        if (!d.path.empty() && !openFile(d.path))
            chat.notice = "Could not open the default app.";
    } else if (a == DocLink) {
        if (webAddress(d.link) && !openLink(d.link))
            chat.notice = "Could not open the link in your browser.";
        d.link.clear();
    } else if (a >= PanelStep) {
        if (!openActivity.erase(pressedKey))
            openActivity.insert(pressedKey);
    } else if (a >= PanelFile) {
        for (auto &f : chat.details.files)
            if (f.id == pressedKey) {
                if (f.view == "none") // Nothing to show: offer the file instead of an empty panel.
                    saveFile(f.id);
                else
                    showDoc(f.id, f.name);
                break;
            }
    } else
        return false;
    return true;
}
void sendPage(Conversations::Json j) {
    j["op"] = "page-input";
    int mods = 0;
    auto m = SDL_GetModState();
    mods |= m & SDL_KMOD_ALT ? 1 : 0;
    mods |= m & SDL_KMOD_CTRL ? 2 : 0;
    mods |= m & SDL_KMOD_SHIFT ? 8 : 0;
    j["mods"] = mods;
    chat.tell(j);
    pageMoved = SDL_GetTicks();
}
bool pageKey(const SDL_KeyboardEvent &k, bool down) {
    if (chat.doc.accelerated()) {
        if (!k.repeat) sendPage({{"kind", down ? "key" : "keyup"}, {"scan", int(k.scancode)}});
        return true;
    }
    struct Named {
        SDL_Keycode key;
        const char *name;
        int vk;
    };
    static constexpr Named named[] = {
        {SDLK_LALT, "Alt", 18}, {SDLK_INSERT, "Insert", 45},
        {SDLK_RETURN, "Enter", 13}, {SDLK_KP_ENTER, "Enter", 13}, {SDLK_BACKSPACE, "Backspace", 8}, {SDLK_TAB, "Tab", 9},
        {SDLK_DELETE, "Delete", 46}, {SDLK_LEFT, "ArrowLeft", 37}, {SDLK_UP, "ArrowUp", 38}, {SDLK_RIGHT, "ArrowRight", 39},
        {SDLK_DOWN, "ArrowDown", 40}, {SDLK_HOME, "Home", 36}, {SDLK_END, "End", 35}, {SDLK_PAGEUP, "PageUp", 33},
        {SDLK_PAGEDOWN, "PageDown", 34}, {SDLK_LSHIFT, "Shift", 16}, {SDLK_RSHIFT, "Shift", 16}, {SDLK_LCTRL, "Control", 17}};
    if (down && (k.mod & SDL_KMOD_CTRL) && k.key == SDLK_V) {
        if (char *text = SDL_GetClipboardText()) {
            sendPage({{"kind", "text"}, {"text", text}});
            SDL_free(text);
        }
        return true;
    }
    Conversations::Json j{{"kind", down ? "key" : "keyup"}, {"repeat", k.repeat}};
    for (auto &n : named)
        if (n.key == k.key) {
            j["key"] = j["code"] = n.name;
            j["vk"] = n.vk;
            if (down && n.vk == 13)
                j["text"] = "\r";
            sendPage(j);
            return true;
        }
    if (k.key == SDLK_SPACE) {
        j["key"] = " ";
        j["code"] = "Space";
        j["vk"] = 32;
        if (down)
            j["text"] = " ";
    } else if (k.key > 32 && k.key < 127) {
        const char c = char(k.key), upper = char(SDL_toupper(c));
        const bool letter = c >= 'a' && c <= 'z', digit = c >= '0' && c <= '9';
        j["key"] = string(1, letter && (k.mod & SDL_KMOD_SHIFT) ? upper : c);
        j["code"] = letter ? string("Key") + upper : digit ? string("Digit") + c : string();
        j["vk"] = letter || digit ? int(upper) : 0;
    } else
        return false;
    sendPage(j);
    return true;
}
bool panelInput(SDL_Event &e) {
    if (!s.live || s.modal || !chatsPage() || overlayOpen()) {
        dragging = false;
        pageHeld = 0;
        return false;
    }
    const bool page = pageShown() && pageBox.w > 0 && pageTexture;
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        const float x = e.button.x, y = e.button.y;
        if (gripBox.has(x, y) && e.button.button == SDL_BUTTON_LEFT) {
            dragging = true;
            return true;
        }
        pageFocus = page && pageBox.has(x, y);
        if (!pageFocus)
            return false;
        chat.focused = false;
        pressed = 0;
        mx = x;
        my = y;
        pageHeld = e.button.button;
        sendPage({{"kind", "move"}, {"x", x - pageBox.x}, {"y", y - pageBox.y}});
        sendPage({{"kind", "down"}, {"x", x - pageBox.x}, {"y", y - pageBox.y}, {"button", pageHeld}, {"clicks", e.button.clicks}});
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        if (dragging) {
            dragging = false;
            return true;
        }
        if (!pageHeld)
            return false;
        sendPage({{"kind", "up"}, {"x", e.button.x - pageBox.x}, {"y", e.button.y - pageBox.y}, {"button", pageHeld}, {"clicks", e.button.clicks}});
        pageHeld = 0;
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
        if (dragging && panelBox.w) {
            const int right = panelBox.x + panelBox.w, room = right - (rosterBox.w ? rosterBox.x + rosterBox.w + 16 : s.side() + 28);
            docShare = std::clamp((right - e.motion.x) / float(std::max(1, room)), .25f, .75f);
            mx = e.motion.x;
            my = e.motion.y;
            return true;
        }
        if (page && (pageHeld || pageBox.has(e.motion.x, e.motion.y))) {
            moveX = e.motion.x - pageBox.x;
            moveY = e.motion.y - pageBox.y;
        }
        return false;
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL && panelBox.has(mx, my)) {
        const float flip = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;
        if (page && pageBox.has(mx, my)) {
            sendPage({{"kind", "wheel"}, {"x", mx - pageBox.x}, {"y", my - pageBox.y}, {"dx", e.wheel.x * 100 * flip}, {"dy", -e.wheel.y * 100 * flip}});
            return true;
        }
        if (panelDoc && chat.doc.open && chat.doc.view == "model" && modelInput(e))
            return true;
        int &at = panelDoc && chat.doc.open ? docScroll : detailScroll;
        at = std::clamp(at - int(std::lround(e.wheel.y * flip * 66)), 0, panelMax);
        return true;
    }
    if (pageFocus && !page)
        pageFocus = false;
    if (!pageFocus)
        return false;
    if (e.type == SDL_EVENT_TEXT_INPUT) {
        if (string(e.text.text) != " ") // Space already went out as a key.
            sendPage({{"kind", "text"}, {"text", e.text.text}});
        return true;
    }
    if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) {
        pageKey(e.key, e.type == SDL_EVENT_KEY_DOWN);
        return true;
    }
    return false;
}
bool pollPanel() {
    const bool want = chatsPage() && panelBox.w > 0 && chat.online;
    if (want != detailsAsked && chat.child) {
        detailsAsked = want;
        chat.tell({{"op", "details"}, {"on", want}});
    }
    if (!chat.child)
        detailsAsked = false;
    if (!chat.doc.open || !chat.doc.live()) {
        if (pageTexture && !chat.doc.open) {
            SDL_DestroyTexture(pageTexture);
            pageTexture = nullptr;
        }
        pageFocus = pagePaused = false;
        return false;
    }
    if (pageTexture && pagePaused == pageShown()) {
        pagePaused = !pagePaused;
        chat.tell({{"op", "page-pause"}, {"on", pagePaused}});
    }
    if (pageFocusSent != pageFocus) { // A blinking caret would keep the page busy.
        pageFocusSent = pageFocus;
        if (!pageFocus)
            chat.tell({{"op", "page-blur"}});
    }
    if (moveX >= 0) { // At most one move per turn of the loop.
        sendPage({{"kind", "move"}, {"x", moveX}, {"y", moveY}, {"held", pageHeld == SDL_BUTTON_LEFT ? 1 : 0}, {"button", pageHeld == SDL_BUTTON_LEFT ? 1 : 0}});
        moveX = -1;
    }
    const auto now = SDL_GetTicks();
    // Size and pause only reach a page that has already shown itself.
    if (pageTexture && pageBox.w && (sentW != pageBox.w || sentH != pageBox.h || sentScale != scale)) {
        if (!sizeChanged)
            sizeChanged = now;
        if (!dragging && now - sizeChanged > 60) {
            sentW = pageBox.w;
            sentH = pageBox.h;
            sentScale = scale;
            sizeChanged = 0;
            chat.tell({{"op", "page-size"}, {"w", sentW}, {"h", sentH}, {"scale", sentScale}});
        }
    } else
        sizeChanged = 0;
    if (chat.doc.frame.empty())
        return false;
    auto image = decode(chat.doc.frame);
    SDL_RemovePath(chat.doc.frame.c_str());
    chat.doc.frame.clear();
    chat.tell({{"op", "page-ack"}});
    if (!image)
        return false;
    if (pageTexture && pageTexture->w == image->w && pageTexture->h == image->h)
        SDL_UpdateTexture(pageTexture, nullptr, image->pixels, image->pitch);
    else {
        if (pageTexture)
            SDL_DestroyTexture(pageTexture);
        pageTexture = upload(image);
        if (pageTexture)
            SDL_SetTextureBlendMode(pageTexture, SDL_BLENDMODE_NONE);
    }
    SDL_DestroySurface(image);
    pageMoved = now;
    return true;
}
