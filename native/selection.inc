// Selecting part of the transcript with the mouse, as in a browser. Included in Native.
// A place is logical (block, line, table cell, wrapped part, byte), so scrolling or new text never moves a selection.
struct Place {
    int block = -1, line = 0, cell = 0, part = 0;
    size_t at = 0;
    auto operator<=>(const Place &) const = default;
};
struct Fragment { // One drawn piece of text
    Place from;
    int x, y;
    const RichLine *line;
};
std::vector<Fragment> fragments;
Place here{}, selectFrom{}, selectTo{};
bool selectable = false, selecting = false, selectHeld = false;
int selectX = 0, selectY = 0, copyX = 0, copyY = 0;
Uint64 copiedAt = 0;
string selectKey; // The chat it belongs to
std::vector<string> selectWords; // What those blocks said when it was made
bool overText = false;
SDL_Cursor *beam = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_TEXT);

bool selected() const { return selectFrom.block >= 0 && selectFrom != selectTo; }
void clearSelection() {
    selectFrom = selectTo = {};
    selecting = selectHeld = false;
    selectWords.clear();
}
// Distance from the start of a line, measured exactly as it is drawn.
int offsetX(const RichLine &line, size_t at) {
    int x = 0;
    for (auto &span : line.spans) {
        if (at <= span.start) break;
        x += measure(line.body.substr(span.start, std::min(at, span.end) - span.start), line.size, span.font);
    }
    return x;
}
size_t offsetAt(const RichLine &line, float x) {
    for (auto &span : line.spans) {
        const int w = measure(line.body.substr(span.start, span.end - span.start), line.size, span.font);
        if (x < w) {
            for (const char *base = line.body.c_str(), *p = base + span.start; p < base + span.end;) {
                const char *was = p;
                const float a = glyph(SDL_StepUTF8(&p, nullptr), line.size, span.font).advance;
                if (x < a / 2) return was - base;
                x -= a;
            }
            return span.end;
        }
        x -= w;
    }
    return line.body.size();
}
bool placeAt(int x, int y, Place &out) {
    const Fragment *best = nullptr;
    long score = 0;
    for (auto &f : fragments) {
        const int w = offsetX(*f.line, f.line->body.size()), dy = y < f.y ? f.y - y : std::max(0, y - f.y - f.line->height + 1), dx = x < f.x ? f.x - x : std::max(0, x - f.x - w);
        const long far = long(dy) * 10000 + dx;
        if (!best || far < score) best = &f, score = far;
    }
    if (!best) return false;
    out = best->from;
    out.at = offsetAt(*best->line, x - best->x);
    return true;
}
bool textAt(int x, int y) {
    return std::any_of(fragments.begin(), fragments.end(), [&](auto &f) { return y >= f.y && y < f.y + f.line->height && x >= f.x - 6 && x < f.x + 6 + lineWidth(*f.line); });
}
void markSelection(const RichLine &line, int x, int y) { // Called for every drawn line, before its text
    fragments.push_back({here, x, y, &line});
    if (!selected()) return;
    const auto [lo, hi] = std::minmax(selectFrom, selectTo);
    Place end = here;
    end.at = line.body.size();
    if (end < lo || hi < here) return;
    const size_t a = lo > here ? lo.at : 0, b = hi < end ? hi.at : line.body.size();
    if (b > a) {
        const int from = offsetX(line, a);
        rect({x + from, y, offsetX(line, b) - from, line.height}, ice, 0, 82);
    }
}
// Every selectable piece in reading order, drawn or not.
template <class F> void eachPiece(int first, int last, F &&f) {
    for (int b = std::max(0, first); b <= last && b < int(blocks.size()); ++b)
        for (int l = 0; l < int(blocks[b].lines.size()); ++l) {
            const auto &line = blocks[b].lines[l];
            if (line.kind == RichLine::Table)
                for (int c = 0; c < int(line.cells.size()); ++c)
                    for (int p = 0; p < int(line.cells[c].size()); ++p) f(Place{b, l, c, p, 0}, line.cells[c][p]);
            else if (line.kind == RichLine::Text || line.kind == RichLine::Code || line.kind == RichLine::Quote)
                f(Place{b, l, 0, 0, 0}, line);
        }
}
string selectedText() {
    if (!selected()) return {};
    const auto [lo, hi] = std::minmax(selectFrom, selectTo);
    string out;
    Place before{};
    eachPiece(lo.block, hi.block, [&](Place at, const RichLine &line) {
        Place end = at;
        end.at = line.body.size();
        if (end < lo || hi < at) return;
        const size_t a = lo > at ? lo.at : 0, b = hi < end ? hi.at : line.body.size();
        if (before.block >= 0) {
            if (before.block != at.block) out += "\n\n";
            else if (before.line == at.line && before.cell != at.cell) out += '\t';
            else if (!line.wrapped) out += '\n';
        }
        before = at;
        if (!a && b && !line.marker.empty()) out += line.marker + ' ';
        out += line.body.substr(a, b - a);
    });
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return out;
}
string blockWords(int i) {
    string all;
    eachPiece(i, i, [&](Place, const RichLine &line) { all += line.body; });
    return all;
}
void keepSelection() { // After a new layout: new text at the end is fine, anything else drops the selection.
    if (selectFrom.block < 0) return;
    const auto [lo, hi] = std::minmax(selectFrom, selectTo);
    bool same = selectKey == chat.key && hi.block < int(blocks.size());
    for (int i = lo.block; same && !selectHeld && i <= hi.block; ++i)
        same = i - lo.block >= int(selectWords.size()) || blockWords(i).starts_with(selectWords[i - lo.block]);
    if (!same) clearSelection();
}
void sealSelection() {
    selectWords.clear();
    const auto [lo, hi] = std::minmax(selectFrom, selectTo);
    for (int i = lo.block; i <= hi.block; ++i) selectWords.push_back(blockWords(i));
}
bool copySelection() {
    const auto text = selectedText();
    if (text.empty()) return false;
    SDL_SetClipboardText(text.c_str());
    copiedAt = SDL_GetTicks();
    return true;
}
// Two clicks take a word, three the whole paragraph.
void widenSelection(bool paragraph) {
    const RichLine *line = nullptr;
    for (auto &f : fragments) {
        Place p = selectFrom;
        p.at = 0;
        if (f.from == p) line = f.line;
    }
    if (!line) return;
    if (paragraph) {
        selectFrom.at = 0;
        selectTo = selectFrom;
        selectTo.at = line->body.size();
        if (line->kind == RichLine::Table || blocks[selectFrom.block].lines[selectFrom.line].kind == RichLine::Table) return;
        const auto &lines = blocks[selectFrom.block].lines;
        while (lines[selectFrom.line].wrapped) --selectFrom.line;
        while (selectTo.line + 1 < int(lines.size()) && lines[selectTo.line + 1].wrapped) selectTo.at = lines[++selectTo.line].body.size();
        return;
    }
    auto inside = [&](size_t i) { return i < line->body.size() && ((line->body[i] & 0x80) || isalnum((unsigned char)line->body[i]) || line->body[i] == '_'); };
    size_t a = selectFrom.at, b = a;
    if (!inside(a) && a && inside(a - 1)) --a;
    while (a && inside(a - 1)) --a;
    while (inside(b)) ++b;
    selectFrom.at = a;
    selectTo = selectFrom;
    selectTo.at = std::max(b, a);
}
bool selectionInput(SDL_Event &e) {
    if (!chatOn() || overlayOpen()) {
        selectHeld = selecting = false;
        return false;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
        const int x = e.button.x, y = e.button.y, a = actionAt(x, y);
        if (a == ChatSelectionCopy) return false;
        if (a && (a < ChatLink || a >= ChatMenu)) { // Pictures, models and buttons have their own use for the mouse.
            if (transcriptBox.has(x, y)) clearSelection();
            return false;
        }
        const bool shift = SDL_GetModState() & SDL_KMOD_SHIFT;
        Place p;
        if (!transcriptBox.has(x, y) || !placeAt(x, y, p)) {
            if (transcriptBox.has(x, y)) clearSelection();
            return false;
        }
        if (shift && selected()) selectTo = p;
        else {
            clearSelection();
            selectFrom = selectTo = p;
        }
        selectKey = chat.key;
        selectHeld = true;
        selectX = x;
        selectY = y;
        if (e.button.clicks >= 2 && !a) {
            widenSelection(e.button.clicks >= 3);
            selecting = true;
        }
        return false; // A plain click still reaches links and buttons.
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION && selectHeld) {
        mx = e.motion.x;
        my = e.motion.y;
        if (!selecting && std::abs(mx - selectX) + std::abs(my - selectY) > 4) {
            selecting = true;
            pressed = 0; // It was a drag, not a click on what lies below.
        }
        if (Place p; selecting && placeAt(mx, my, p)) selectTo = p;
        return selecting;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT && selectHeld) {
        const bool done = selecting;
        selectHeld = selecting = false;
        if (!done || !selected()) {
            clearSelection();
            return done;
        }
        sealSelection();
        copiedAt = 0;
        copyX = e.button.x;
        copyY = e.button.y;
        chat.draft().letGo();
        pressed = 0;
        return true;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && selected() && (e.key.mod & SDL_KMOD_CTRL) && e.key.key == SDLK_C && !chat.draft().selected()) return copySelection();
    return false;
}
void selectionOverlay(Box b) { // The copy button beside the pointer, and scrolling while dragging past an edge
    if (selectHeld && selecting && chat.maxScroll && (my < b.y + 14 || my > b.y + b.h - 14)) {
        chat.scroll = std::clamp(chat.scroll + (my < b.y + 14 ? 9 : -9), 0, chat.maxScroll);
        if (Place p; placeAt(mx, std::clamp(my, b.y, b.y + b.h - 1), p)) selectTo = p;
        easing = true;
    }
    overText = b.has(mx, my) && !overlayOpen() && !drawingBackdrop && (selecting || (!hand && textAt(mx, my)));
    if (selecting || !selected() || drawingBackdrop) return;
    const bool done = copiedAt && SDL_GetTicks() - copiedAt < 1600;
    const Box chip{std::clamp(copyX + 8, b.x + 4, b.x + b.w - 92), std::clamp(copyY + 10, b.y + 4, b.y + b.h - 32), 84, 28};
    const bool over = hit(chip, ChatSelectionCopy);
    rect(chip, base, 14);
    surface(chip, 14, Glass::Clear, over, pressed == ChatSelectionCopy);
    icon(done ? "check" : "copy", chip.x + 11, chip.y + 7, 14, over ? fg : ice);
    text(done ? "Copied" : "Copy", chip.x + 31, chip.y + 14, 13, over ? fg : ice, true);
}
