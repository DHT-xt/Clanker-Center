// Session-level model controls. Settings are persisted by the Gateway, not in a local shadow copy.
void openModelPicker(int tab = 0) {
    if (!chat.mayConfigureModel()) return;
    closeOverlays();
    chatModelMenu = true;
    modelTab = tab;
    modelScroll = 0;
    modelQuery.clear();
    chat.loadModelSettings();
}
static string modelSettingLabel(string value) {
    if (!value.empty() && value[0] >= 'a' && value[0] <= 'z') value[0] -= 'a' - 'A';
    if (value == "Xhigh") return "Extra high";
    return value;
}
// Model, effort and, only when the model offers one, speed: each a word that opens its own page of the picker.
// Returns where the next word starts.
int modelWord(int x, int cy, int room) {
    const auto &state = chat.modelSettings;
    const bool known = state.data.is_object(), may = chat.mayConfigureModel();
    auto saved = [&](const char *key) { return known ? state.data.value(key, string{}) : string{}; };
    string effort = saved("thinking"), speed;
    if (effort.empty()) effort = saved("thinkingDefault");
    if (known && state.data.value("speed", false)) {
        speed = saved("fast");
        if (speed.empty()) speed = saved("effectiveFast");
        if (speed.empty()) speed = "standard";
    }
    std::vector<std::tuple<string, int, int>> words{{chat.model.empty() ? "Model" : chat.model, ChatModelSettings, 0}};
    const bool speaking = chat.dictation != Conversations::Quiet; // Its own words need the room.
    if (!effort.empty() && !speaking) words.push_back({modelSettingLabel(effort), ChatEffortWord, 1});
    if (!speed.empty() && !speaking) words.push_back({modelSettingLabel(speed), ChatSpeedWord, 2});
    int rest = 0;
    for (size_t i = 1; i < words.size(); ++i) rest += measure(std::get<0>(words[i]), 12) + 21;
    std::get<0>(words[0]) = fit(std::get<0>(words[0]), std::max(50, room - rest - 20), 12);
    chatModelAnchor = {x - 6, cy - 11, 0, 22};
    for (size_t i = 0; i < words.size(); ++i) {
        const auto &[label, action, tab] = words[i];
        if (i) text("·", x + 3, cy, 12, dim, 0, 2), x += 13;
        const int w = measure(label, 12);
        const bool hot = may && hit({x - 5, cy - 11, w + 10, 22}, action), open = chatModelMenu && modelTab == tab;
        text(label, x, cy, 12, hot || open ? fg : dim);
        if (hot) rect({x, cy + 8, w, 1}, ice, 0, 150);
        x += w + 7;
    }
    chatModelAnchor.w = x - chatModelAnchor.x;
    return x + 12;
}
// The words above need the settings without opening the picker, and again when the model changes elsewhere.
string modelAskedFor;
void pollModel() {
    if (!chat.mayConfigureModel() || chat.waiting() || chat.modelSettings.loading || chat.modelSettings.saving) return;
    const string now = chat.key + '\n' + chat.sessionId + '\n' + chat.model;
    if (now == modelAskedFor) return;
    const bool answered = chat.modelSettings.data.is_object() && chat.modelSettings.data.value("sessionId", string{}) == chat.sessionId && chat.modelSettings.data.value("label", string{}) == chat.model;
    modelAskedFor = now;
    if (!answered) chat.loadModelSettings();
}
void chatSettingsMenu() {
    if (!chat.mayConfigureModel()) return closeOverlays();
    using Json = Conversations::Json;
    const auto &state = chat.modelSettings;
    const Json empty = Json::object();
    const auto &data = state.data.is_object() ? state.data : empty;
    const bool ready = !state.loading && !state.saving && state.data.is_object();
    const bool hasError = !state.hint.empty();
    const int width = std::min(470, s.w - 30), rowsVisible = std::clamp((s.h - 290) / 34, 4, 9);
    const int tall = 154 + rowsVisible * 34;
    shield();
    Box b = panel(chatModelAnchor.x, chatModelAnchor.y - tall - 7, width, tall);
    modelPickerHits.clear();
    heading("Model settings", b.x + 15, b.y + 21, 16);
    const auto label = data.value("label", chat.model);
    text(fit(label, b.w - 185, 12), b.x + b.w - 35, b.y + 21, 12, dim, 0, 1);
    auto close = Box{b.x + b.w - 30, b.y + 6, 24, 29};
    bool overClose = hit(close, ChatDismiss);
    icon("close", close.x + 6, close.y + 8, 13, overClose ? fg : dim);
    for (int i = 0; i < 3; ++i) {
        const Box tab{b.x + 12 + 99 * i, b.y + 41, 93, 29};
        const auto action = ChatModelsTab + i;
        const bool over = hit(tab, action);
        if (modelTab == i) surface(tab, 12, Glass::Selected, over, pressed == action);
        else glow(tab, 12, over, pressed == action);
        text(std::array{"Models", "Effort", "Speed"}[i], tab.x + tab.w / 2, tab.y + 14, 13, modelTab == i ? fg : dim, true, 2);
    }
    if (modelTab == 0) {
        Box search{b.x + 12, b.y + 77, b.w - 24, 32};
        surface(search, 11, Glass::Well);
        text(fit(modelQuery.empty() ? "Type to find a model or provider…" : modelQuery, search.w - 24, 13), search.x + 12, search.y + 16, 13, modelQuery.empty() ? dim : fg);
    } else if (modelTab == 1) {
        const auto effort = data.value("thinking", string{});
        text(fit(effort.empty() ? "Reasoning effort for this conversation" : "Current effort: " + modelSettingLabel(effort), b.w - 28, 12), b.x + 15, b.y + 93, 12, dim);
    } else {
        const auto effective = data.value("effectiveFast", string{});
        const bool supported = data.value("speed", false);
        text(fit(!supported ? "No extra speed modes advertised for this model." : effective.empty() ? "Speed for this conversation" : "Current speed: " + modelSettingLabel(effective), b.w - 28, 12), b.x + 15, b.y + 93, 12, dim);
    }
    struct Choice { string id, name, detail; bool selected, enabled; };
    std::vector<Choice> choices;
    const auto arr = [&](const char *key) -> const Json & { return data.contains(key) && data[key].is_array() ? data[key] : empty; };
    if (modelTab == 0) {
        if (modelQuery.empty()) choices.push_back({{}, "Use configured default", {}, false, true});
        const auto currentModel = data.value("selected", string{}), q = folded(modelQuery);
        for (const auto &m : arr("models")) {
            const auto id = m.value("id", string{}), name = m.value("name", id), provider = m.value("provider", string{});
            if (q.empty() || folded(name + " " + provider + " " + id).find(q) != string::npos) {
                const bool enabled = m.value("manual", false) && m.value("available", false);
                choices.push_back({id, name, !enabled ? "Unavailable" : provider, id == currentModel, enabled});
            }
        }
    } else if (modelTab == 1) {
        const auto selected = data.value("thinking", string{}), preferred = data.value("thinkingDefault", string{});
        choices.push_back({{}, "Use default effort", modelSettingLabel(preferred), selected.empty(), true});
        for (const auto &m : arr("effort")) {
            const auto id = m.value("id", string{});
            choices.push_back({id, modelSettingLabel(m.value("label", id)), {}, selected == id, true});
        }
    } else {
        const auto selected = data.value("fast", string{});
        choices.push_back({{}, "Use default speed", {}, selected.empty(), true});
        if (data.value("speed", false)) {
            choices.push_back({"standard", "Standard", {}, selected == "standard", true});
            choices.push_back({"fast", "Fast", "May cost more", selected == "fast", true});
            choices.push_back({"auto", "Auto", "Fast at the start", selected == "auto", true});
        } else if (!selected.empty()) choices.push_back({selected, modelSettingLabel(selected), "Saved · unavailable", true, false});
        if (data.value("ultrafast", false)) choices.push_back({"ultrafast", "Ultrafast", "May cost more", selected == "ultrafast", true});
        else if (data.value("speed", false) && selected == "ultrafast") choices.push_back({"ultrafast", "Ultrafast", "Saved · unavailable", true, false});
    }
    modelScrollMax = std::max(0, int(choices.size()) - rowsVisible);
    modelScroll = std::clamp(modelScroll, 0, modelScrollMax);
    if (state.data.is_object()) {
        for (int i = modelScroll; i < std::min(int(choices.size()), modelScroll + rowsVisible); ++i) {
            const auto &choice = choices[i];
            const Box item{b.x + 11, b.y + 113 + int(modelPickerHits.size()) * 34, b.w - 22, 32};
            const int action = ChatModelChoice + int(modelPickerHits.size());
            const auto field = std::array{"model", "effort", "speed"}[modelTab];
            modelPickerHits.push_back(string(field) + '\n' + choice.id);
            const bool over = choice.enabled && ready && hit(item, action);
            if (choice.selected) surface(item, 10, Glass::Selected, over, pressed == action);
            else glow(item, 10, over, pressed == action);
            text(fit(choice.name, item.w - (choice.detail.empty() ? 38 : 195), 13, choice.selected), item.x + 10, item.y + 16, 13,
                 choice.enabled ? fg : dim, choice.selected);
            text(fit(choice.detail, 140, 12), item.x + item.w - 29, item.y + 16, 12, dim, 0, 1);
            if (choice.selected) icon("check", item.x + item.w - 20, item.y + 8, 15, ice);
        }
        if (choices.empty()) text("No matching models.", b.x + 18, b.y + 133, 13, dim);
    } else {
        text(state.loading ? "Loading models from OpenClaw…" : "No model catalog loaded.", b.x + 18, b.y + 133, 13, dim);
    }
    const int bottom = b.y + b.h - 21;
    const string status = state.saving ? "Saving to OpenClaw…" : state.loading ? "Reading model settings…" :
        hasError ? state.hint : modelScrollMax ? "Scroll for more · Applies to this conversation" : "Applies to this conversation";
    text(fit(status, b.w - (hasError ? 104 : 25), 12), b.x + 15, bottom, 12, hasError ? accent : dim);
    if (hasError && !state.saving && !state.loading)
        chatButton({b.x + b.w - 80, bottom - 13, 65, 26}, ChatModelRetry, "Retry");
}
bool chatSettingsInput(SDL_Event &e) {
    if (!chatModelMenu) return false;
    if (e.type == SDL_EVENT_MOUSE_WHEEL) {
        modelScroll = std::clamp(modelScroll - int(std::round(e.wheel.y * 3)), 0, modelScrollMax);
        return true;
    }
    if (e.type == SDL_EVENT_TEXT_INPUT && modelTab == 0) {
        if (modelQuery.size() < 160) modelQuery += e.text.text;
        modelScroll = 0;
        return true;
    }
    if (e.type != SDL_EVENT_KEY_DOWN) return false;
    const auto key = e.key.key;
    if (key == SDLK_BACKSPACE && modelTab == 0 && !modelQuery.empty()) {
        size_t at = modelQuery.size() - 1;
        while (at && (modelQuery[at] & 0xc0) == 0x80) --at;
        modelQuery.resize(at);
        modelScroll = 0;
    } else if (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_PAGEUP || key == SDLK_PAGEDOWN) {
        const int delta = key == SDLK_UP ? -1 : key == SDLK_DOWN ? 1 : key == SDLK_PAGEUP ? -6 : 6;
        modelScroll = std::clamp(modelScroll + delta, 0, modelScrollMax);
    } else if (key == SDLK_TAB) {
        modelTab = (modelTab + ((e.key.mod & SDL_KMOD_SHIFT) ? 2 : 1)) % 3;
        modelScroll = 0;
    }
    return true;
}
bool chatSettingsAction(int action) {
    if (action == ChatModelSettings || action == ChatEffortWord || action == ChatSpeedWord) {
        openModelPicker(action == ChatEffortWord ? 1 : action == ChatSpeedWord ? 2 : 0);
        return true;
    }
    if (!chatModelMenu) return false;
    if (action >= ChatModelsTab && action < ChatModelsTab + 3) {
        modelTab = action - ChatModelsTab; modelScroll = 0; return true;
    }
    if (action == ChatModelRetry) { chat.loadModelSettings(); return true; }
    if (action >= ChatModelChoice && action < ChatModelChoice + 40) {
        if (action - ChatModelChoice < int(modelPickerHits.size()) && target(action) == pressedKey && !pressedKey.empty()) {
            const auto separator = pressedKey.find('\n');
            if (separator != string::npos) chat.saveModelSetting(pressedKey.substr(0, separator), pressedKey.substr(separator + 1));
        }
        return true;
    }
    return false;
}
