// What the agent asks with ask_user, docked above the message box as in the Control UI. Included in Native.
using Question = Conversations::Question;
bool askFocus = false, askFolded = false; // The keyboard belongs to the question; reduced to one line.
string askShown;
Block askText;
string askSource;
int askWidth = 0, askScroll = 0, askTall = 0;
bool askOwn = false; // Writing an answer of your own
Box askTextBox{};
std::vector<string> hitAsk;
Question *question() {
    for (auto &q : chat.questions)
        if (!chat.key.empty() && (q.session == chat.key || q.parent == chat.key)) return &q;
    return nullptr;
}
bool askTyping() const { return askFocus && !askFolded && askShown.size(); }
std::vector<string> askWrap(const string &value, int width, int size, int most) {
    std::vector<string> out;
    const auto lines = wrap(value, std::max(60, width), size);
    for (auto &l : lines) {
        if (int(out.size()) == most) {
            out.back() = fit(out.back() + " …", width, size);
            break;
        }
        out.push_back(value.substr(l.start, l.end - l.start));
    }
    return out;
}
bool askReady(const Question &q) const {
    const auto &item = q.items[q.step];
    return !q.sending && !item.elsewhere && (!item.picks.empty() || !Conversations::trimmed(item.own).empty() || item.empty);
}
static constexpr int AskHead = 44, AskFoot = 52;
struct AskRow {
    std::vector<string> name, detail;
    int height;
};
std::vector<AskRow> askRows;
int askBody(Question &q, int width, int tight) { // Lays the current question out and returns the height of its parts. Tighter ones say less.
    auto &item = q.items[q.step];
    const string source = (q.message.empty() ? "" : q.message + "\n\n") + item.text;
    if (askSource != q.id + to_string(q.step) + source || askWidth != width) {
        askSource = q.id + to_string(q.step) + source;
        askWidth = width;
        askText = {};
        layoutText(askText, source, false, width - 36);
        for (auto &l : askText.lines) askText.height += l.height;
    }
    askRows.clear();
    askTall = std::min(askText.height, tight ? 66 : 132);
    int h = askTall + 12;
    for (auto &o : item.options) {
        AskRow row{askWrap(o.label, width - 130, 14, tight ? 1 : 2), o.detail.empty() || tight > 1 ? std::vector<string>{} : askWrap(o.detail, width - 130, 12, tight ? 1 : 3), 0};
        row.height = (tight ? 11 : 16) + int(row.name.size()) * 19 + int(row.detail.size()) * 16;
        askRows.push_back(row);
        h += row.height + 6;
    }
    if (item.other) {
        askRows.push_back({askWrap(item.own, width - 130, 14, tight ? 2 : 5), {}, 0});
        askRows.back().height = (tight ? 12 : 18) + std::max<int>(1, askRows.back().name.size()) * 20;
        h += askRows.back().height + 6;
    }
    if (item.elsewhere) h += 24;
    return h;
}
int questionHeight(int width) {
    const int room = s.h - 173 - 171 - chipHeight() - 110; // What the conversation can spare
    auto *q = question();
    if (!q) {
        askShown.clear();
        askFocus = askFolded = false;
        return 0;
    }
    if (askShown != q->id) { // A new question takes the keyboard unless something is being written.
        askShown = q->id;
        askFolded = false;
        askFocus = chat.draft().text.empty() && chat.draft().files.empty();
        if (askFocus) chat.focused = false;
        q->shown = SDL_GetTicks();
    }
    if (askFolded) return 52;
    int h = 0;
    for (int tight = 0; tight < 3; ++tight)
        if ((h = AskHead + askBody(*q, width, tight) + AskFoot + 14) <= room) break;
    return h;
}
void askRadio(int x, int cy, bool on, bool multi) {
    const Color c = on ? (ascii() ? 0xffffff : ice) : dim;
    rect({x, cy - 8, 16, 16}, c, multi ? 4 : 8, on ? 255 : 150);
    rect({x + 1, cy - 7, 14, 14}, ascii() ? 0x0c0c0e : 0x12132a, multi ? 3 : 7);
    if (on) rect({x + 4, cy - 4, 8, 8}, c, multi ? 2 : 4);
}
void questionCard(Box b) {
    auto &q = *question();
    auto &item = q.items[q.step];
    surface(b, 18, Glass::Selected);
    hitAsk.clear();
    const Box head{b.x + 6, b.y + 4, b.w - 12, 34};
    const bool over = hit(head, AskFold);
    const int cy = b.y + 21, n = q.items.size();
    for (int k = 0; k < 5; ++k)
        askFolded ? rect({b.x + b.w - 28 + k, cy + 2 - k, 9 - 2 * k, 1}, over ? fg : ice) : rect({b.x + b.w - 28 + k, cy - 2 + k, 9 - 2 * k, 1}, over ? fg : ice);
    const auto left = std::max(0LL, q.expires - Conversations::now());
    const string side = (n > 1 ? to_string(q.step + 1) + "/" + to_string(n) + "   ·   " : "") + (q.expires ? elapsed(left) + " left" : "");
    text(side, b.x + b.w - 40, cy, 12, dim, 0, 1);
    const int room = b.w - 70 - measure(side, 12);
    if (askFolded) {
        string line = item.text;
        std::replace(line.begin(), line.end(), '\n', ' ');
        std::erase_if(line, [](char c) { return c == '*' || c == '`'; });
        text(fit(line, room, 14, true), b.x + 18, cy, 14, fg, true);
        return;
    }
    text(fit(q.sending ? "Sending your answer…" : item.id == "required_action" ? "Waiting for your help" : "Waiting for your answer", room, 14, true), b.x + 18, cy, 14, fg, true);
    int y = b.y + AskHead;
    const int tall = askTall;
    within({b.x + 10, y, b.w - 20, tall}, [&] {
        askScroll = std::clamp(askScroll, 0, std::max(0, askText.height - tall));
        int top = y - askScroll;
        for (auto &line : askText.lines) {
            if (top + line.height > y && top < y + tall) richLine(askText, line, b.x + 18, top, b.w - 36, {b.x + 10, y, b.w - 20, tall});
            top += line.height;
        }
    });
    askTextBox = {b.x + 10, y, b.w - 20, tall};
    y += tall + 12;
    const bool may = !q.sending && !item.elsewhere;
    for (int i = 0; i < int(askRows.size()); ++i) {
        const auto &row = askRows[i];
        const bool own = i >= int(item.options.size()), on = own ? !item.own.empty() || (askOwn && askFocus) : item.picks.contains(i);
        const Box t{b.x + 12, y, b.w - 24, row.height};
        const int action = AskPick + i;
        hitAsk.push_back(q.id + '\n' + to_string(q.step) + '\n' + to_string(i));
        const bool hot = may && hit(t, action);
        if (ascii()) { // Flat rows: a list to read, not a set of buttons
            rect(t, on ? 0x2b2b30 : hot ? 0x1d1d20 : 0x0d0d0f, 11);
        } else on ? surface(t, 13, Glass::Selected, hot, pressed == action) : (rect(t, 0x070816, 11, 120), glow(t, 13, hot, pressed == action));
        const int mid = t.y + t.h / 2;
        askRadio(t.x + 13, mid, on, item.multi);
        int ty = t.y + (t.h - int(row.name.size()) * 19 - int(row.detail.size()) * 16) / 2 + 10;
        if (own) {
            const bool typing = askFocus && askOwn;
            if (item.own.empty() && !typing) text("Type your own answer", t.x + 42, mid, 14, dim);
            else {
                ty = t.y + (t.h - std::max<int>(1, row.name.size()) * 20) / 2 + 10;
                for (auto &line : row.name) text(line, t.x + 42, ty, 14, fg), ty += 20;
                if (typing && tick() / 530 % 2 == 0) rect({t.x + 43 + measure(row.name.empty() ? "" : row.name.back(), 14), ty - 29, 1, 18}, ice);
            }
        } else {
            for (auto &line : row.name) text(line, t.x + 42, ty, 14, fg, true), ty += 19;
            ty -= 1;
            for (auto &line : row.detail) text(line, t.x + 42, ty, 12, dim), ty += 16;
        }
        rect({t.x + t.w - 36, mid - 10, 22, 20}, ice, 5, 34);
        text(to_string(i + 1), t.x + t.w - 25, mid, 11, dim, 3, 2);
        y += row.height + 6;
    }
    if (item.elsewhere) text("This one asks for a credential or a form. Answer it in OpenClaw's own window.", b.x + 18, y + 10, 12, accent), y += 24;
    y += 6;
    const bool last = q.step + 1 == n;
    chatButton({b.x + b.w - 112, y, 98, 34}, AskSend, last ? "Submit" : "Next", askReady(q), true);
    chatButton({b.x + b.w - 200, y, 80, 34}, AskSkip, "Skip", !q.sending);
    if (q.step) chatButton({b.x + 14, y, 80, 34}, AskBack, "Back", !q.sending);
    else if (!item.url.empty()) chatButton({b.x + 14, y, 104, 34}, AskLink, "Open link");
}
void askPick(int i) {
    auto *q = question();
    if (!q || q->sending || SDL_GetTicks() - q->shown < 450) return; // Not a click or key meant for what was here before.
    auto &item = q->items[q->step];
    if (item.elsewhere) return;
    askFocus = true;
    chat.focused = false;
    askOwn = item.other && i == int(item.options.size());
    if (i < 0 || i >= int(item.options.size())) {
        if (askOwn && !item.multi) item.picks.clear();
        return;
    }
    if (!item.multi) {
        item.own.clear();
        item.picks = {i};
    } else if (!item.picks.erase(i)) item.picks.insert(i);
}
void askNext() {
    auto *q = question();
    if (!q || !askReady(*q) || SDL_GetTicks() - q->shown < 450) return;
    if (q->step + 1 < int(q->items.size())) {
        ++q->step;
        askOwn = false;
        askScroll = 0;
        q->shown = SDL_GetTicks();
        return;
    }
    chat.answer(*q);
}
bool questionAction(int a) {
    if (a == ChatPeekMove || (a >= ChatPeekIn && a <= ChatPeekSave)) return pictureAction(a);
    if (a < AskFold || a > AskPick + 63 || (a > AskLink && a < AskPick)) return false;
    auto *q = question();
    if (!q) return true;
    if (a == AskFold) {
        askFolded = !askFolded;
        askFocus = !askFolded;
        if (askFocus) chat.focused = false;
    } else if (a == AskSend) askNext();
    else if (a == AskBack) --q->step, askOwn = false, askScroll = 0;
    else if (a == AskSkip) {
        if (SDL_GetTicks() - q->shown >= 450) chat.answer(*q, true);
    } else if (a == AskLink) {
        if (webAddress(q->items[q->step].url)) openLink(q->items[q->step].url);
    } else if (a >= AskPick) askPick(a - AskPick);
    return true;
}
bool questionInput(SDL_Event &e) {
    auto *q = chatOn() && !overlayOpen() ? question() : nullptr;
    if (!q || askFolded) return false;
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        const int a = actionAt(e.button.x, e.button.y);
        if (a < AskFold || a > AskPick + 63 || (a > AskLink && a < AskPick)) askFocus = false;
        return false;
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL && askTextBox.has(mx, my) && askText.height > askTextBox.h) {
        askScroll -= int(std::lround(e.wheel.y * 40));
        return true;
    }
    if (!askFocus || q->sending) return false;
    auto &item = q->items[q->step];
    const int own = item.options.size();
    if (e.type == SDL_EVENT_TEXT_INPUT) {
        const string add = e.text.text;
        if (askOwn) {
            if (item.own.size() + add.size() <= 4000) item.own += add;
            return true;
        }
        if (add.size() == 1 && add[0] >= '1' && add[0] < '1' + own + item.other) return true; // The key already chose it.
        if (item.other && !item.elsewhere && SDL_GetTicks() - q->shown >= 450) askPick(own), item.own += add; // Anything else starts an answer of your own.
        return true;
    }
    if (e.type != SDL_EVENT_KEY_DOWN) return false;
    const auto k = e.key.key;
    if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
        if (askOwn && (e.key.mod & SDL_KMOD_SHIFT)) item.own += '\n';
        else if (!e.key.repeat) askNext();
        return true;
    }
    if (k == SDLK_ESCAPE) return false;
    if (askOwn) {
        if (k == SDLK_BACKSPACE && !item.own.empty()) {
            size_t at = item.own.size() - 1;
            while (at && (item.own[at] & 0xc0) == 0x80) --at;
            item.own.resize(at);
        } else if ((e.key.mod & SDL_KMOD_CTRL) && k == SDLK_V) {
            if (char *p = SDL_GetClipboardText()) {
                if (item.own.size() + strlen(p) <= 4000) item.own += p;
                SDL_free(p);
            }
        } else if (k == SDLK_UP && own) askPick(own - 1);
        else if (e.key.mod & SDL_KMOD_CTRL) return false;
        return true;
    }
    if (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT)) return false;
    if (k >= SDLK_1 && k < SDLK_1 + own + item.other) {
        if (!e.key.repeat) askPick(k - SDLK_1);
        return true;
    }
    if ((k == SDLK_UP || k == SDLK_DOWN) && own && !item.multi) {
        const int at = item.picks.empty() ? (k == SDLK_DOWN ? -1 : own) : *item.picks.begin();
        askPick(std::clamp(at + (k == SDLK_DOWN ? 1 : -1), 0, own - 1 + item.other));
        return true;
    }
    return false;
}
