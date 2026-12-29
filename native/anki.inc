// Study with Anki: decks on the left, the card in the middle, an OpenClaw conversation about it on the right.
// The helper (gateway/anki.mjs) owns the collection and draws the card; this shows it and sends the answers. Included in Native.
struct Study {
    enum State { Idle, Opening, Open, Busy, Failed, Missing } state = Idle;
    struct Deck {
        string id, name;
        int depth, fresh, learn, review;
        bool parent;
    };
    std::vector<Deck> decks;
    std::set<string> folded;
    string detail, deck, copied;
    int due = -1, fresh = 0, cards = 0, today = 0, seconds = 0, again = 0;
    bool undo = false, card = false, flipped = false, done = false, sent = false;
    long long later = 0;
    Json_t info;
    // The assistant is an ordinary OpenClaw chat, kept from one session to the next.
    string chat, prompt, before;
    bool assistant = true, forced = false, making = false, typing = false, light = false;
} study;
Box deckBox{}, cardBox{}, studySide{};
SDL_Texture *cardTexture = nullptr;
std::deque<string> cardFrames, cardSounds;
SDL_AudioStream *cardSpeaker = nullptr;
int deckScroll = 0, cardW = 0, cardH = 0, cardHeld = 0;
float cardScale = 0, cardX = -1, cardY = -1;
Uint64 cardMoved = 0, cardSized = 0, studyAsked = 0;
bool studyOn = false;
string studyLook;

bool studying() const { return s.live && s.page == AnkiPage && !s.modal; }
bool studyChat() const { return !study.chat.empty() && chat.key == study.chat; }
bool chatOn() const { return s.live && !s.modal && (chatsPage() || (s.page == AnkiPage && studySide.w > 0 && studyChat()) || (courseSide.w > 0 && courseChat())); }
bool ownsKeys() const override { return studying(); }
static string hex(Color c) {
    char out[8];
    snprintf(out, sizeof out, "#%06x", c & 0xffffff);
    return out;
}
static string counted(long long n) {
    string out = to_string(n);
    for (int i = int(out.size()) - 3; i > 0; i -= 3) out.insert(i, ",");
    return out;
}
void askStudy(Json_t j) { chat.tell(j); }
void dropCard() {
    for (auto &f : cardFrames) SDL_RemovePath(f.c_str());
    cardFrames.clear();
    if (cardTexture) SDL_DestroyTexture(cardTexture);
    cardTexture = nullptr;
}
void hushCard() {
    for (auto &f : cardSounds) SDL_RemovePath(f.c_str());
    cardSounds.clear();
    if (cardSpeaker) SDL_DestroyAudioStream(cardSpeaker);
    cardSpeaker = nullptr;
}
void studyEvent(const Json_t &e) {
    const auto type = e.at("type").get<string>();
    if (type == "anki-frame") {
        cardFrames.push_back(e.at("path"));
        return;
    }
    if (type == "anki-hush") return hushCard();
    if (type == "anki-sound") {
        cardSounds.push_back(e.at("path"));
        return;
    }
    if (type == "anki-page") {
        study.detail = e.at("reason") == "missing" ? "Install Chromium to show the cards." : "The card could not be drawn. Choose the deck again.";
        return;
    }
    if (type == "anki-link") {
        const string url = e.at("url");
        if (webAddress(url)) openLink(url);
        return;
    }
    if (type == "anki-copied") {
        SDL_SetClipboardText(e.at("text").get<string>().c_str());
        study.detail = "Copied from the card.";
        return;
    }
    if (type == "anki-practice") {
        string list;
        for (auto &v : e.at("items")) list += "\n- " + v.at("front").get<string>() + "  =>  " + v.at("back").get<string>();
        for (size_t i = 0; (i = list.find('\n', i + 1)) != string::npos;)
            if (list.compare(i + 1, 2, "- ")) list[i] = ' ';
        const string why = e.at("why");
        if (list.empty()) study.detail = "Nothing to practise yet.";
        else
            askAssistant("Prepare a short practice activity with these Anki cards, " + string(why == "missed" ? "the ones I got wrong today" : why == "studied" ? "which I studied today" : "which are due") +
                         ". Ask one question at a time, wait for my answer, correct it, and finish with a short summary." + list);
        return;
    }
    if (e.contains("decks")) {
        study.decks.clear();
        for (auto &d : e["decks"]) study.decks.push_back({d.at("id"), d.at("name"), d.at("depth"), d.at("new"), d.at("learn"), d.at("review"), d.at("parent")});
        const int due = study.due;
        study.due = e.at("due"), study.fresh = e.at("fresh"), study.cards = e.at("cards"), study.today = e.at("today");
        study.seconds = e.at("seconds"), study.again = e.at("again"), study.undo = e.at("undo"), study.deck = e.at("deck");
        s.reviews = study.due;
        if (due != study.due) savePrefs();
    }
    study.sent = false;
    if (type == "anki-state") {
        const string state = e.at("state");
        study.state = state == "open" ? Study::Open : state == "busy" ? Study::Busy : state == "none" ? Study::Missing : state == "closed" ? Study::Idle : Study::Failed;
        study.detail = e.value("detail", string{});
        study.card = study.done = false;
        if (study.state != Study::Open) study.deck.clear();
        studyAsked = SDL_GetTicks();
    } else if (type == "anki-card") {
        study.info = e;
        study.card = true;
        study.flipped = study.done = false;
        study.detail.clear();
    } else if (type == "anki-done") {
        study.card = false;
        study.done = true;
        study.later = e.at("later");
        studyAsked = SDL_GetTicks();
    }
    if (!study.card) dropCard();
}
// Leaving the page gives the collection back, so Anki itself can open.
void pollStudy() {
    chat.study = [this](const Json_t &e) { studyEvent(e); };
    const bool want = s.live && s.page == AnkiPage && chat.child;
    if (want != studyOn) {
        studyOn = want;
        if (want) {
            study.state = Study::Opening;
            study.before = chat.key;
            study.typing = false;
            cardW = 0;
            studyLook.clear();
            askStudy({{"op", "anki-open"}});
        } else {
            askStudy({{"op", "anki-close"}});
            deedsAsked = SDL_GetTicks() - 597000; // Its reviews count from a moment later, when the file is free.
            study.state = Study::Idle;
            study.card = study.done = false;
            study.deck.clear();
            dropCard();
            hushCard();
            if (s.page == 1 && studyChat() && chat.find(study.before)) chat.open(study.before);
        }
    }
    if (!want) return;
    const auto now = SDL_GetTicks();
    if ((study.state == Study::Busy && now - studyAsked > 3000)) {
        studyAsked = now;
        askStudy({{"op", "anki-open"}});
    }
    if (study.done && study.later && (long long)(now - studyAsked) > std::max(5000LL, study.later * 1000)) { // A learning card came back.
        studyAsked = now;
        askStudy({{"op", "anki-next"}});
    }
    const string look = hex(ascii() ? 0x0b0b0d : jupiter() ? 0x1d1428 : 0x15163a) + hex(fg) + hex(ice) + (study.light ? "l" : "");
    if (look != studyLook) {
        studyLook = look;
        askStudy({{"op", "anki-look"}, {"bg", look.substr(0, 7)}, {"fg", look.substr(7, 7)}, {"link", look.substr(14, 7)}, {"light", study.light}});
    }
    if (cardBox.w && (cardW != cardBox.w || cardH != cardBox.h || cardScale != scale)) {
        if (!cardSized) cardSized = now;
        if (!cardW || now - cardSized > 70) {
            cardW = cardBox.w, cardH = cardBox.h, cardScale = scale, cardSized = 0;
            askStudy({{"op", "anki-size"}, {"w", cardW}, {"h", cardH}, {"scale", cardScale}});
        }
    } else
        cardSized = 0;
    if (cardX >= 0) {
        askStudy({{"op", "anki-input"}, {"kind", "move"}, {"x", cardX}, {"y", cardY}, {"held", cardHeld ? 1 : 0}, {"button", cardHeld ? 1 : 0}});
        cardX = -1;
    }
    if (!study.typing) chat.focused = false;
    // The conversation opens once OpenClaw is there, and is created the first time something is asked.
    if (study.making && !chat.creating) {
        study.making = false;
        if (chat.key != study.before && !chat.key.empty()) study.chat = chat.key, savePrefs();
        else study.prompt.clear();
    }
    if (chat.online && !chat.rows.empty() && !study.chat.empty() && !chat.find(study.chat) && !study.making) study.chat.clear(); // Deleted elsewhere
    if (!study.chat.empty() && !studyChat()) chat.open(study.chat);
    if (!study.prompt.empty() && !study.making) {
        if (study.chat.empty()) {
            if (chat.online && chat.write && chat.pending.empty() && !chat.creating) {
                study.before = chat.key;
                study.making = true;
                chat.newChat("Anki", "Anki study");
            }
        } else if (studyChat() && chat.sendable() && !chat.active) {
            auto &d = chat.draft();
            const auto kept = d;
            d = {study.prompt, study.prompt.size(), {}};
            study.prompt.clear();
            chat.send();
            chat.drafts[chat.key] = kept; // What was being typed stays.
        }
    }
}
bool pollCard() {
    bool change = false;
    while (!cardFrames.empty()) { // Every picture is acknowledged; only the newest is worth showing.
        const string path = cardFrames.front();
        cardFrames.pop_front();
        askStudy({{"op", "anki-ack"}});
        if (cardFrames.empty() && study.card)
            if (auto image = decode(path)) {
                if (cardTexture && cardTexture->w == image->w && cardTexture->h == image->h) SDL_UpdateTexture(cardTexture, nullptr, image->pixels, image->pitch);
                else {
                    if (cardTexture) SDL_DestroyTexture(cardTexture);
                    cardTexture = upload(image);
                    if (cardTexture) SDL_SetTextureBlendMode(cardTexture, SDL_BLENDMODE_NONE);
                }
                SDL_DestroySurface(image);
                cardMoved = SDL_GetTicks();
            }
        SDL_RemovePath(path.c_str());
        change = true;
    }
    while (!cardSounds.empty()) {
        const string path = cardSounds.front();
        cardSounds.pop_front();
        SDL_AudioSpec spec{};
        Uint8 *data = nullptr;
        Uint32 size = 0;
        if (audioReady() && SDL_LoadWAV(path.c_str(), &spec, &data, &size)) {
            if (!cardSpeaker && (cardSpeaker = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr))) SDL_ResumeAudioStreamDevice(cardSpeaker);
            if (cardSpeaker) {
                SDL_PutAudioStreamData(cardSpeaker, data, size);
                SDL_FlushAudioStream(cardSpeaker);
            }
            SDL_free(data);
        }
        SDL_RemovePath(path.c_str());
    }
    return change;
}
void askAssistant(const string &prompt) {
    study.prompt = prompt;
    study.assistant = study.forced = true;
    savePrefs();
}
string cardWords() const {
    const auto &i = study.info;
    // Before the answer is shown, the assistant is told to keep it to itself.
    return "\n\nAnki card, deck " + i.value("deckName", string{}) + "\nFront: " + i.value("front", string{}) + "\nBack: " + i.value("back", string{}) +
           (study.flipped ? "" : "\n(I have not seen the back yet. Do not give it away.)");
}
void answerCard(int rating) {
    if (!study.card || !study.flipped || study.sent) return;
    study.sent = true; // One answer per card.
    askStudy({{"op", "anki-answer"}, {"card", study.info.at("id")}, {"rating", rating}});
}
void flipCard() {
    if (!study.card || study.flipped) return;
    study.flipped = true;
    askStudy({{"op", "anki-flip"}});
}
bool studyAction(int a) {
    if (a == NavLearning) {
        learningOpen = !learningOpen;
        savePrefs();
    } else if (a == Page + AnkiPage || (a == Review && s.live)) {
        if (ankiSpot < 0) learningOpen = true;
        s.act(Page + AnkiPage);
    } else if (a == ChatSelectionCopy) copySelection();
    else if (a == StudyFlip) flipCard();
    else if (a >= StudyAgain && a < StudyAgain + 4) answerCard(a - StudyAgain + 1);
    else if (a == StudyUndo) askStudy({{"op", "anki-undo"}});
    else if (a == StudyReplay) askStudy({{"op", "anki-replay"}});
    else if (a == StudyDecks) askStudy({{"op", "anki-decks"}});
    else if (a == StudyRetry) {
        study.state = Study::Opening;
        askStudy({{"op", "anki-open"}});
    } else if (a == StudyLight) {
        study.light = !study.light;
        savePrefs();
    } else if (a == StudySide) {
        const bool shown = studySide.w > 0;
        study.assistant = study.forced = !shown;
        savePrefs();
    } else if (a >= StudyExplain && a <= StudyPractice) {
        if (a == StudyPractice) askStudy({{"op", "anki-practice"}});
        else if (study.card)
            askAssistant((a == StudyExplain    ? "Explain this card simply: what it means, how it is used and what is easy to confuse it with."
                          : a == StudyExamples ? "Give me five short example sentences for this card, from easy to harder, each with its reading and a translation."
                                               : "Give me one vivid memory trick for this card, and say in a line why it works.") + cardWords());
    } else if (a >= StudyFold && a < StudyDeck) {
        if (!study.folded.erase(pressedKey)) study.folded.insert(pressedKey);
    } else if (a >= StudyDeck && a < ChatSection) {
        if (study.state == Study::Open && !(study.card && study.deck == pressedKey)) askStudy({{"op", "anki-study"}, {"deck", pressedKey}});
    } else
        return false;
    return true;
}
std::vector<string> hitDecks;
void deckList(Box b) {
    surface(b, 24, Glass::Smoke);
    heading("Anki", b.x + 18, 116, 18);
    const bool open = study.state == Study::Open;
    if (open && !study.deck.empty()) chatButton({b.x + b.w - 95, 99, 80, 34}, StudyDecks, "All decks");
    rect({b.x + 20, 147, 7, 7}, open ? ice : accent, 3);
    text(fit(open ? counted(study.cards) + " cards  /  " + to_string(study.due) + " due" : study.state == Study::Opening ? "Opening your collection…" : study.state == Study::Busy ? "Anki is open" : "Not open", b.w - 55, 12), b.x + 35, 150, 12, dim);
    const int tools = 4 * 34 + 44;
    deckBox = {b.x + 10, 172, b.w - 17, b.y + b.h - tools - 180};
    SDL_Rect clip{deckBox.x, deckBox.y, deckBox.w, deckBox.h};
    SDL_SetRenderClipRect(r, &clip);
    hitDecks.clear();
    int y = deckBox.y - deckScroll, hidden = 99, total = 0;
    for (auto &d : study.decks) {
        if (d.depth > hidden) continue;
        hidden = study.folded.contains(d.id) ? d.depth : 99;
        const int i = hitDecks.size();
        if (i >= StudyDeck - StudyFold) break;
        hitDecks.push_back(d.id);
        const Box row{deckBox.x, y, deckBox.w - 7, 38};
        y += 40;
        total += 40;
        if (row.y > deckBox.y + deckBox.h || row.y + row.h < deckBox.y) continue;
        const int cy = row.y + 19, left = row.x + 26 + d.depth * 15;
        const Box arrow{left - 24, row.y + 6, 24, 26};
        const bool foldHot = d.parent && arrow.has(mx, my), over = hit(overlap(row, deckBox), StudyDeck + i) && !foldHot, here = study.deck == d.id;
        here ? surface(row, 13, Glass::Selected, over, pressed == StudyDeck + i) : glow(row, 13, over, pressed == StudyDeck + i);
        if (d.parent) {
            hit(overlap(arrow, deckBox), StudyFold + i);
            const Color c = foldHot ? fg : ice;
            for (int k = 0; k < 5; ++k) hidden != 99 ? rect({left - 14 + k, cy - 4 + k, 1, 9 - 2 * k}, c) : rect({left - 16 + k, cy - 2 + k, 9 - 2 * k, 1}, c);
        }
        int right = row.x + row.w - 9;
        for (auto [n, c] : {std::pair{d.review, 0x8fe0a8}, {d.learn, 0xff8f7f}, {d.fresh, 0x8fb4ff}})
            if (n) {
                text(to_string(n), right, cy, 12, Color(c), true, 1);
                right -= measure(to_string(n), 12, 1) + 9;
            }
        text(fit(d.name, right - left - 4, 13, here), left, cy, 13, d.review + d.learn + d.fresh ? fg : dim, here);
    }
    SDL_SetRenderClipRect(r, nullptr);
    deckScroll = std::clamp(deckScroll, 0, std::max(0, total - deckBox.h));
    if (total > deckBox.h) {
        const int thumb = std::max(28, deckBox.h * deckBox.h / total);
        rect({b.x + b.w - 10, deckBox.y + (deckBox.h - thumb) * deckScroll / (total - deckBox.h), 3, thumb}, ice, 1, 100);
    }
    int ty = b.y + b.h - tools;
    divider(b.x + 16, ty, b.w - 32);
    text("WITH OPENCLAW", b.x + 20, ty + 20, 10, ice, true);
    ty += 33;
    const char *names[] = {"Explain this card", "Example sentences", "Memory trick", "Practice activity"}, *art[] = {"chat", "book", "spark", "study"};
    for (int i = 0; i < 4; ++i, ty += 34) {
        const Box row{b.x + 10, ty, b.w - 20, 32};
        const bool can = open && chat.online && chat.write && study.prompt.empty() && !working() && (i == 3 || study.card), over = can && hit(row, StudyExplain + i);
        glow(row, 12, over, pressed == StudyExplain + i);
        icon(art[i], row.x + 11, row.y + 8, 16, over ? fg : can ? ice : dim);
        text(names[i], row.x + 38, row.y + 16, 13, can ? fg : dim);
    }
}
void studyCounts(int right, int cy) {
    const auto &c = study.info.at("counts");
    for (auto [name, key, color] : {std::tuple{"review", "review", 0x8fe0a8}, {"learning", "learn", 0xff8f7f}, {"new", "new", 0x8fb4ff}}) {
        const string label = to_string(c.at(key).get<int>()) + " " + name;
        text(label, right, cy, 12, Color(color), false, 1);
        right -= measure(label, 12) + 14;
    }
}
void studyBoard(Box b) {
    surface(b, 25, Glass::Smoke);
    const int mid = b.x + b.w / 2, end = b.x + b.w;
    int hx = end - 53;
    auto tool = [&](int action, const char *art, bool on = false, bool can = true) {
        const Box t{hx, 108, 34, 34};
        const bool over = can && hit(t, action);
        surface(t, 17, on ? Glass::Selected : Glass::Clear, over, pressed == action);
        icon(art, hx + 8, 116, 18, !can ? dim : on || over ? fg : ice);
        hx -= 42;
    };
    tool(StudySide, "panel-right", studySide.w > 0);
    if (study.card) tool(StudyLight, "sun", study.light);
    if (study.card) tool(StudyReplay, "speaker", false, study.info.value("sounds", 0) > 0);
    if (study.state == Study::Open) tool(StudyUndo, "undo", false, study.undo);
    string name = "Anki";
    if (study.card) name = study.info.value("deckName", string{});
    if (auto cut = name.rfind("::"); cut != string::npos) name = name.substr(cut + 2);
    text(fit(name, hx - b.x + 20, 18, true), b.x + 22, 113, 18, fg, true);
    const int minutes = (study.seconds + 30) / 60;
    text(fit(study.state != Study::Open ? "Your own collection" : !study.today ? "Nothing studied yet today" : to_string(study.today) + (study.today == 1 ? " answer" : " answers") + " today  /  " + to_string(minutes) + " min", hx - b.x + 20, 12), b.x + 22, 139, 12, ice);
    divider(b.x + 20, 161, b.w - 40);
    cardBox = {b.x + 14, 172, b.w - 28, b.y + b.h - 172 - 92};
    if (study.card) {
        rect({cardBox.x - 1, cardBox.y - 1, cardBox.w + 2, cardBox.h + 2}, ice, 0, 38);
        rect(cardBox, study.light ? 0xfbfaf7 : ascii() ? 0x0b0b0d : jupiter() ? 0x1d1428 : 0x15163a);
        if (cardTexture) {
            const bool exact = std::abs(cardTexture->w - pixels(cardBox.w)) <= 2 && std::abs(cardTexture->h - pixels(cardBox.h)) <= 2;
            auto dst = exact ? snapped(cardBox.x, cardBox.y, cardTexture->w, cardTexture->h) : snapped(cardBox.x, cardBox.y, pixels(cardBox.w), pixels(cardBox.h));
            SDL_RenderTexture(r, cardTexture, nullptr, &dst);
        } else if (study.detail.empty()) spinner(mid, cardBox.y + cardBox.h / 2);
        const int by = b.y + b.h - 76;
        if (!study.flipped) {
            chatButton({mid - 100, by, 200, 40}, StudyFlip, "Show answer", !study.sent, true);
            text("Space", mid, by + 54, 11, dim, 0, 2);
        } else {
            const int gap = 10, w = std::min(150, (b.w - 40 - 3 * gap) / 4), x = mid - (4 * w + 3 * gap) / 2;
            const char *label[] = {"Again", "Hard", "Good", "Easy"};
            const Color tint[] = {0xff9a8f, 0xf2d08a, 0x9fe6b4, 0x9fc2ff};
            for (int i = 0; i < 4; ++i) {
                const Box t{x + i * (w + gap), by - 4, w, 46};
                const bool over = !study.sent && hit(t, StudyAgain + i);
                surface(t, 16, Glass::Clear, over, pressed == StudyAgain + i);
                text(label[i], t.x + t.w / 2, t.y + 16, 14, over ? fg : tint[i], true, 2);
                text(study.info.at("next").at(i).get<string>(), t.x + t.w / 2, t.y + 34, 11, dim, 0, 2);
            }
            text("1   2   3   4      Space: Good", mid, by + 54, 11, dim, 0, 2);
        }
        if (b.w > 640) studyCounts(end - 20, by + 54);
        if (!study.detail.empty()) text(fit(study.detail, 200, 11), b.x + 20, by + 54, 11, accent);
        return;
    }
    const int cy = b.y + b.h / 2;
    auto message = [&](const string &title, const string &sub) {
        icon("cards", mid - 24, cy - 108, 48, ice);
        text(title, mid, cy - 32, 22, fg, true, 2);
        text(fit(sub, b.w - 42, 14), mid, cy, 14, dim, false, 2);
    };
    if (study.state == Study::Busy) {
        message("Anki is open in another window", "Close it to study here. Only one program can use the collection at a time.");
        spinner(mid, cy + 34);
    } else if (study.state == Study::Missing) message("No Anki collection found", "Open Anki once to create your profile, then come back.");
    else if (study.state == Study::Failed) {
        message("Your collection could not be opened", study.detail);
        chatButton({mid - 60, cy + 26, 120, 38}, StudyRetry, "Try again", true, true);
    } else if (study.state != Study::Open) {
        message("Opening Anki…", "A backup is made first.");
        spinner(mid, cy + 34);
    } else if (study.done) {
        message("Done with this deck for now", study.later ? "A card you are learning comes back in " + elapsed(study.later * 1000) + "." : "Choose another deck, or practise what you missed.");
    } else {
        const Study::Deck *most = nullptr;
        for (auto &d : study.decks)
            if (!d.depth && (!most || d.review + d.learn > most->review + most->learn)) most = &d;
        message(study.due ? to_string(study.due) + (study.due == 1 ? " card to review" : " cards to review") : "No reviews left today",
                study.today ? to_string(study.today) + " answers today, " + to_string(study.again) + " to see again" : to_string(study.fresh) + " new cards are waiting too");
        for (size_t i = 0; most && i < hitDecks.size(); ++i)
            if (hitDecks[i] == most->id) {
                const string label = "Study " + fit(most->name, 230, 13, true);
                const int w = measure(label, 13, 1) + 44;
                chatButton({mid - w / 2, cy + 28, w, 40}, StudyDeck + int(i), label, true, true);
            }
    }
}
void studyAssistant(Box b) {
    sideChat(b, "Study assistant", studyChat() && chat.find(study.chat), study.making || !study.prompt.empty() ? "Asking OpenClaw…" : "Ask about what you study",
             "Choose Explain, Example sentences, Memory trick or Practice activity on the left. The card goes with the question, and you can go on talking here.");
}
// A conversation beside something else: the same transcript, cards and message box as on the chat pages.
void sideChat(Box b, const string &title, bool ready, const string &empty, const string &words) {
    surface(b, 25, Glass::Smoke);
    heading(title, b.x + 18, 116, 17);
    text(fit(!chat.online ? "OpenClaw is offline" : ready ? agentName(chat.agent) + "  /  " + chat.model : "OpenClaw", b.w - 40, 12), b.x + 18, 139, 12, ice);
    divider(b.x + 16, 161, b.w - 32);
    const bool blank = !ready || (chat.messages.empty() && chat.submitted.empty() && !working() && !chat.waiting());
    if (blank) {
        const int mid = b.x + b.w / 2, cy = b.y + b.h / 2 - 50;
        icon("spark", mid - 15, cy - 60, 30, accent);
        text(empty, mid, cy, 16, fg, true, 2);
        int y = cy + 28;
        for (auto &line : wrap(words, b.w - 64, 13)) {
            text(words.substr(line.start, line.end - line.start), mid, y, 13, dim, 0, 2);
            y += 20;
        }
    }
    if (!ready) return;
    const int asked = questionHeight(b.w - 24), card = approvalHeight(b.w - 36) + asked, grown = growEditor(editorWidth(b.w - 28), s.h - 173 - chipHeight() - card - 171 - 150);
    const int bottom = s.h - 173 - chipHeight() - card - grown;
    if (!blank) transcript({b.x + 3, 171, b.w - 9, bottom - 171});
    else transcriptBox = {};
    if (asked) questionCard({b.x + 12, bottom + 6 + card - asked, b.w - 24, asked - 14});
    if (card > asked) approvalCard({b.x + 18, bottom + 6, b.w - 36, card - asked - 14});
    if (chat.scroll > 0) chatButton({b.x + b.w - 105, bottom - 34, 89, 30}, ChatBottom, "Latest");
    compose({b.x + 14, s.h - 145 - grown, b.w - 28, 115 + grown}, grown);
}
void studyPage(int x, int w) {
    const int h = s.h - 109, gap = 14;
    int l = std::clamp(w * 22 / 100, 218, 280);
    const int side = std::clamp(w * 29 / 100, 330, 440);
    const bool room = w - l - side - 2 * gap >= 400;
    const bool shown = study.assistant && (room || study.forced);
    rosterBox = panelBox = panelBody = gripBox = {};
    transcriptBox = editorBox = {};
    studySide = {};
    int from = x, wide = w;
    if (shown && !room) l = 0; // The deck list makes way first.
    if (l) {
        deckList({x, 83, l, h});
        from += l + gap;
        wide -= l + gap;
    } else
        deckBox = {}, hitDecks.clear();
    if (shown) {
        const int width = std::min(side, wide - gap - 300);
        studySide = {from + wide - width, 83, width, h};
        wide -= width + gap;
    }
    studyBoard({from, 83, wide, h});
    if (shown) studyAssistant(studySide);
}
bool studyInput(SDL_Event &e) {
    if (!studying() || overlayOpen()) {
        cardHeld = 0;
        return false;
    }
    const bool live = study.card && cardTexture;
    auto send = [&](const char *kind, float x, float y, Json_t more = Json_t::object()) {
        more["op"] = "anki-input", more["kind"] = kind, more["x"] = x - cardBox.x, more["y"] = y - cardBox.y;
        askStudy(more);
        cardMoved = SDL_GetTicks();
    };
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        study.typing = studySide.has(e.button.x, e.button.y) && studyChat();
        if (!live || !cardBox.has(e.button.x, e.button.y) || e.button.button != SDL_BUTTON_LEFT) return false;
        clearSelection();
        cardHeld = 1;
        pressed = 0;
        send("move", e.button.x, e.button.y);
        send("down", e.button.x, e.button.y, {{"button", 1}, {"clicks", e.button.clicks}});
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && cardHeld) {
        send("up", e.button.x, e.button.y, {{"button", 1}, {"clicks", e.button.clicks}});
        cardHeld = 0;
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION && live && (cardHeld || cardBox.has(e.motion.x, e.motion.y))) {
        cardX = std::max(0.f, e.motion.x - cardBox.x);
        cardY = std::max(0.f, e.motion.y - cardBox.y);
        cardMoved = SDL_GetTicks();
        return false;
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL) {
        const float turn = e.wheel.y * (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
        if (deckBox.has(mx, my)) {
            deckScroll = std::max(0, deckScroll - int(std::lround(turn * 60)));
            return true;
        }
        if (live && cardBox.has(mx, my)) {
            send("wheel", mx, my, {{"dy", -turn * 100}});
            return true;
        }
        return false;
    }
    if (e.type != SDL_EVENT_KEY_DOWN || chat.focused || askTyping()) return false;
    const auto k = e.key.key;
    if (e.key.mod & SDL_KMOD_CTRL) {
        if (k == SDLK_Z && study.undo && !e.key.repeat) askStudy({{"op", "anki-undo"}});
        else if (k == SDLK_C && !selected() && live) askStudy({{"op", "anki-copy"}});
        else return false;
        return true;
    }
    if (e.key.repeat) return false;
    if (k == SDLK_SPACE || k == SDLK_RETURN || k == SDLK_KP_ENTER) study.flipped ? answerCard(3) : flipCard();
    else if (k >= SDLK_1 && k <= SDLK_4) answerCard(k - SDLK_1 + 1);
    else if (k == SDLK_R) askStudy({{"op", "anki-replay"}});
    else return false;
    return true;
}
