#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstring>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <utility>
#include <vector>

// The renderer owns this state. The SDK subprocess handles the network, never the SDL thread.
struct Conversations {
    using Json = nlohmann::json;
    using Str = std::string;
    struct Session {
        Str key, title, model, agent;
        bool active, disabled;
        long long updated;
        Str section = "ungrouped";
        long long started = 0;
        bool unread = false;
        Str mark{}; // Changes with every reply, so only the one that was seen counts as read.
        Str state = "active", id{}, icon{}, color{}, owner{}, send = "always", receive = "always"; // State: active, snoozed or archived
        long long wake = 0;
        bool child = false;
        Str parent{}, category{}; // The chat it came from; its group, also while pinned
        bool pinned = false;
    };
    struct Section {
        Str id, title;
    };
    struct Media {
        Str id, name, mime;
        bool image = false;
        int w = 0, h = 0;
        long long size = 0;
        bool model = false, doc = false, app = false;
    };
    struct Step {
        Str id, label, detail, state;
    };
    struct Part {
        Str text;
        Media media;
        bool isMedia = false;
        Step step{};
        bool isStep = false;
    };
    struct Message {
        Str id, body;
        bool user;
        std::vector<Part> parts{}; // Empty means body only.
        bool queued = false;       // Sent while a reply is being written; the agent has not read it yet.
    };
    struct File {
        Str path, name;
        long long size = 0;
        bool image = false, temporary = false, video = false;
    };
    struct Draft {
        Str text;
        size_t caret = 0;
        std::vector<File> files{};
        size_t anchor = Str::npos; // Where a selection began; it ends at the caret.
        std::pair<size_t, size_t> chosen() const {
            const size_t a = std::min(anchor == Str::npos ? caret : anchor, text.size()), b = std::min(caret, text.size());
            return {std::min(a, b), std::max(a, b)};
        }
        bool selected() const { return chosen().first != chosen().second; }
        void letGo() { anchor = Str::npos; }
        void all() { anchor = 0, caret = text.size(); }
        bool cut() { // Removes what is selected.
            const auto [a, b] = chosen();
            letGo();
            if (a == b) return false;
            text.erase(a, b - a);
            caret = a;
            return true;
        }
    };
    struct Approval {
        Str id, kind, title, body, warning, where, session;
        std::vector<Str> decisions;
        long long expires = 0;
        Uint64 shown = 0;
    };
    struct Question {
        struct Option {
            Str label, detail, value;
        };
        struct Item {
            Str id, header, text, url;
            bool multi = false, other = false, empty = false, elsewhere = false;
            std::vector<Option> options;
            std::set<int> picks{};
            Str own{};
        };
        Str id, session, parent, message;
        long long expires = 0;
        std::vector<Item> items;
        int step = 0;
        bool sending = false;
        Uint64 shown = 0;
    };
    std::vector<Question> questions; // One at most per conversation
    void answer(Question &q, bool skip = false) {
        if (!online || q.sending) return;
        Json answers = Json::object();
        for (auto &item : q.items) {
            Json list = Json::array();
            for (int i : item.picks) list.push_back(item.options[i].value);
            if (auto own = trimmed(item.own); !own.empty()) list.push_back(own);
            answers[item.id] = list;
        }
        q.sending = true;
        Json m{{"op", "reply"}, {"key", key}, {"id", q.id}};
        skip ? m["cancel"] = true : m["answers"] = answers;
        request(m);
    }
    std::vector<Part> live; // The reply being written, text and tool calls in order.
    static std::vector<Part> readParts(const Json &list) {
        std::vector<Part> out;
        for (auto &p : list) {
            Part part;
            if (p.contains("media")) {
                auto &v = p["media"];
                part.isMedia = true;
                part.media = {v.at("id"), v.at("name"), v.at("mime"), v.at("image"),
                              v.at("w"),  v.at("h"),    v.at("size"), v.value("model", false), v.value("doc", false), v.value("app", false)};
            } else if (p.contains("tool")) {
                auto &v = p["tool"];
                part.isStep = true;
                part.step = {v.at("id"), v.at("label"), v.at("detail"), v.at("state")};
            } else
                part.text = p.at("text");
            out.push_back(std::move(part));
        }
        return out;
    }
    std::vector<Approval> approvals;
    // Side panel: the agent's plan, files this conversation touched and one open document.
    struct Plan {
        Str text, state;
        bool operator==(const Plan &) const = default;
    };
    struct Touched {
        Str id, name, path, view, kind, from;
        long long size = 0;
        bool operator==(const Touched &) const = default;
    };
    struct Details {
        std::vector<Plan> steps;
        std::vector<Touched> files;
        Str note;
        bool ready = false;
        int revision = 0;
    } details;
    // What each conversation last looked like, so going back to one shows it at once.
    struct View {
        std::vector<Message> messages;
        std::vector<Part> live;
        Details details;
        Str model, stream;
        long long since = 0;
        bool more = false, active = false, expanded = false;
        Uint64 used = 0;
    };
    std::map<Str, View> views;
    bool syncing = false, expanded = false; // Showing a remembered view; earlier pages were loaded.
    Uint64 opened = 0, viewCount = 0;
    bool waiting() const { return loading || syncing; }
    void remember() {
        if (key.empty() || loading || (sessionId.empty() && !syncing))
            return;
        views[key] = {messages, live, details, model, stream, since, more, active, expanded, ++viewCount};
        while (views.size() > 12)
            views.erase(std::min_element(views.begin(), views.end(), [](auto &a, auto &b) { return a.second.used < b.second.used; }));
    }
    struct Doc {
        bool open = false, loading = false, cut = false, net = false, source = false, html = false, md = false, app = false;
        bool natural = false, reads = false, slow = false, preparing = false; // Keep a program's own size; no window yet.
        bool offline = false; // The page asked for something from the internet.
        Str id, name, path, view, text, error, link, frame, log, title;
        Str backend = "xvfb", acceleratedIssue;
        bool accelerated() const { return app && backend != "xvfb"; }
        bool live() const { return view == "html" || view == "app"; }
        std::vector<Part> parts;
        int turn = -1, revision = 0;
    } doc;
    int docW = 600, docH = 600;
    float docScale = 1;
    void openDoc(const Str &id, const Str &name, bool source = false, bool net = false, bool natural = false, bool reads = false, const Str &backend = "xvfb") {
        if (!child)
            return;
        const bool again = doc.open && doc.id == id;
        if (!doc.frame.empty())
            SDL_RemovePath(doc.frame.c_str());
        Doc next;
        next.open = next.loading = true;
        next.id = id;
        next.name = name;
        next.source = source;
        next.net = net;
        next.html = again && doc.html;
        next.md = again && doc.md;
        next.app = again && doc.app;
        next.backend = backend;
        next.acceleratedIssue = again ? doc.acceleratedIssue : "";
        next.natural = natural;
        next.reads = reads;
        next.path = again ? doc.path : "";
        next.revision = doc.revision + 1;
        doc = std::move(next);
        tell({{"op", "doc"}, {"id", id}, {"source", source}, {"net", net}, {"natural", natural}, {"reads", reads}, {"mode", backend == "xvfb" ? "safe" : "accelerated"}, {"backend", backend}, {"w", docW}, {"h", docH}, {"scale", docScale}});
    }
    void closeDoc() {
        if (doc.open)
            tell({{"op", "doc-close"}});
        if (!doc.frame.empty())
            SDL_RemovePath(doc.frame.c_str());
        int revision = doc.revision + 1;
        doc = {};
        doc.revision = revision;
    }
    void tell(const Json &j) { // Works without the Gateway: documents are local.
        if (child)
            queue += j.dump(-1, ' ', false, Json::error_handler_t::replace) + "\n";
    }
    // 3D: file ready for the viewer, and why a model cannot be shown.
    std::map<Str, Str> modelPath, modelError;
    std::set<Str> modelAsked;
    void fetchModel(const Str &id, bool convert = false) {
        if (online && modelAsked.insert(id).second) {
            modelError.erase(id);
            request({{"op", "model"}, {"id", id}, {"convert", convert}});
        }
    }
    // Voice. The renderer owns the microphone and speaker; this only tracks the conversation with OpenClaw.
    enum Dictation { Quiet, Starting, Recording, Writing } dictation = Quiet;
    Str dictationKey, speechId;
    int dictationRate = 0;
    bool talk = false, speechDone = false, autoRead = false, awaitRead = false;
    std::vector<Str> speechFiles;
    void speak(const Str &id, const Str &text) {
        if (!online || !write || text.empty())
            return;
        speechId = id;
        speechDone = false;
        speechFiles.clear();
        request({{"op", "speak"}, {"id", id}, {"text", text}});
    }
    void hush() {
        if (!speechId.empty())
            request({{"op", "speak-stop"}});
        speechId.clear();
        speechFiles.clear();
        awaitRead = false;
    }
    void dictate() {
        if (dictation != Quiet || !sendableDraft() || !talk)
            return;
        hush();
        dictation = Starting;
        dictationKey = key;
        dictationRate = 0;
        notice.clear();
        request({{"op", "dictate"}, {"key", key}});
    }
    bool sendableDraft() const { return online && write && editable(); }
    void insert(const Str &target, const Str &text) {
        auto &d = drafts[target];
        if (d.text.size() + text.size() + 2 > 32768)
            return;
        d.caret = std::min(d.caret, d.text.size());
        d.letGo();
        Str add = d.caret && !strchr(" \n", d.text[d.caret - 1]) ? " " + text : text;
        d.text.insert(d.caret, add);
        d.caret += add.size();
    }
    void removeChat(const Str &target) {
        if (online && write && find(target))
            request({{"op", "delete"}, {"key", target}});
    }
    void removeGroup(const Str &name) {
        if (online && write)
            request({{"op", "delete-group"}, {"name", name}});
    }
    std::vector<File> sentFiles;
    std::map<Str, Str> mediaPath;
    std::set<Str> mediaAsked, mediaFailed;
    std::vector<Str> mediaOpen; // Open these in the system viewer once downloaded.
    long long imageLimit = 6291456, fileLimit = 18874368, totalLimit = 18874368;
    static Str trimmed(const Str &s) {
        auto a = s.find_first_not_of(" \r\t\n"), b = s.find_last_not_of(" \r\t\n");
        return a == Str::npos ? Str{} : s.substr(a, b - a + 1);
    }
    static void discard(const File &f) {
        if (f.temporary)
            SDL_RemovePath(f.path.c_str());
    }
    bool attach(const Str &target, const Str &path, bool temporary = false) {
        auto fail = [&](const char *why) {
            notice = why;
            if (temporary)
                SDL_RemovePath(path.c_str());
            return false;
        };
        if (target != key || !editable())
            return fail("Open a writable conversation before attaching files.");
        SDL_PathInfo info{};
        if (!SDL_GetPathInfo(path.c_str(), &info) || info.type != SDL_PATHTYPE_FILE || !info.size)
            return fail("Only non-empty files can be attached.");
        File f{path, path.substr(path.rfind('/') + 1), (long long)info.size, false, temporary};
        auto ext = f.name.substr(std::min(f.name.size(), f.name.rfind('.')));
        for (auto &c : ext)
            c = SDL_tolower(c);
        f.image = ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".webp" || ext == ".gif";
        for (auto kind : {".mp4", ".webm", ".mov", ".mkv", ".m4v", ".avi"})
            f.video |= ext == kind;
        auto &files = draft().files;
        long long total = f.size;
        for (auto &v : files) {
            if (v.path == path)
                return false;
            total += v.size;
        }
        if (files.size() >= 10)
            return fail("Up to 10 files per message.");
        if (f.size > (f.image ? imageLimit : fileLimit) || total > totalLimit)
            return fail(f.image ? "Image is over the Gateway size limit." : "File is over the Gateway size limit.");
        files.push_back(std::move(f));
        notice.clear();
        return true;
    }
    void save(const Str &id) {
        if (!id.empty())
            tell({{"op", "save"}, {"key", key}, {"id", id}});
    }
    void fetchMedia(const Str &id) {
        if (!id.empty() && online && !mediaPath.contains(id) && !mediaFailed.contains(id) &&
            mediaAsked.insert(id).second)
{
            if (id.starts_with("poster:file:"))
                request({{"op", "poster"}, {"id", id.substr(7)}, {"path", id.substr(12)}});
            else if (id.starts_with("poster:"))
                request({{"op", "poster"}, {"id", id.substr(7)}});
            else
                request({{"op", "media"}, {"key", key}, {"id", id}});
        }
    }
    void move(const Str &target, const Str &category) {
        if (online && write && find(target))
            request({{"op", "move"}, {"key", target}, {"category", category}});
    }
    void decide(const Str &id, const Str &decision) {
        auto it = std::find_if(approvals.begin(), approvals.end(), [&](auto &a) { return a.id == id; });
        if (!online || it == approvals.end() ||
            std::find(it->decisions.begin(), it->decisions.end(), decision) == it->decisions.end())
            return;
        request({{"op", "decide"}, {"id", id}, {"kind", it->kind}, {"decision", decision}});
        it->decisions.clear(); // One answer per request; the Gateway confirms it.
    }
    std::vector<Session> rows;
    std::vector<Section> sections;
    std::set<Str> collapsed;
    Str reveal; // Scroll this session into view on the next frame.
    long long since = 0;
    static long long now() {
        SDL_Time t = 0;
        SDL_GetCurrentTime(&t);
        return t / 1000000;
    }
    std::vector<Message> messages;
    std::map<Str, Draft> drafts;
    Str key, sessionId, model, stream, notice, pending, submitted;
    bool joined = false; // What was submitted goes into the reply being written, so it is shown below it.
    bool online = false, write = false, loading = false, creating = false, active = false, canStop = false;
    bool more = false, fetching = false, disabled = true, focused = false;
    int scroll = 0, maxScroll = 0, listScroll = 0, revision = 0;
    SDL_Process *child = nullptr;
    const char *helper = "gateway/bridge.mjs";
    Str buffer, queue;
    bool started = false, resume = false;
    const Session *find(const Str &k) const {
        for (auto &row : rows)
            if (row.key == k)
                return &row;
        return nullptr;
    }
    Draft &draft() { return drafts[key]; }
    struct Agent {
        Str id, name, emoji;
    };
    std::vector<Agent> agents;
    std::map<Str, Str> faces; // Portrait files: "me" and "agent:<id>"
    Str me, origin, agent = "main", view = "active"; // My profile, the Gateway's address, whose chats and which of them are listed
    Str held; // Marked unread by hand while open
    std::function<void(const Json &)> profile; // The person's own page
    std::function<void(const Json &)> cast; // People, agents and menus
    std::map<Str, Str> seen; // Read here; the Gateway's list may still say otherwise for a moment.
    bool unread(const Session &row) const {
        auto it = seen.find(row.key);
        return row.unread && (it == seen.end() || it->second != row.mark);
    }
    void acknowledge() { // The open conversation is on the screen.
        auto *row = online && !waiting() ? find(key) : nullptr;
        if (!row || !unread(*row) || held == key) return;
        seen[key] = row->mark;
        revision++;
        if (write) request({{"op", "seen"}, {"key", key}});
    }
    bool editable() const { return !key.empty() && (!sessionId.empty() || syncing) && !disabled && pending.empty(); }
    struct ModelSettings {
        Json data;
        Str hint;
        bool loading = false, saving = false;
    } modelSettings;
    bool mayConfigureModel() const { return online && write && !key.empty() && !sessionId.empty() && !disabled && child; }
    void loadModelSettings() {
        if (!mayConfigureModel() || modelSettings.saving) return;
        modelSettings.loading = true;
        modelSettings.hint.clear();
        request({{"op", "chat-model-options"}, {"key", key}, {"id", sessionId}});
    }
    void saveModelSetting(const Str &field, const Str &value) {
        if (!mayConfigureModel() || modelSettings.loading || modelSettings.saving || !modelSettings.data.is_object()) return;
        modelSettings.saving = true;
        modelSettings.hint.clear();
        request({{"op", "chat-model-update"}, {"key", key}, {"id", sessionId}, {"field", field},
                 {"value", value.empty() ? Json(nullptr) : Json(value)}, {"revision", modelSettings.data.value("revision", Str{})}});
    }
    // Also while a reply is being written: the message joins it.
    bool sendable() const { return online && write && editable() && !modelSettings.saving && !sessionId.empty(); }
    void disconnected() {
        online = write = loading = creating = fetching = canStop = false;
        modelSettings = {};
        if (!pending.empty())
            notice = "Delivery uncertain. Check history before resending.";
        pending.clear();
        submitted.clear();
        sentFiles.clear();
        approvals.clear();
        questions.clear();
        modelAsked.clear();
        dictation = Quiet;
        speechId.clear();
        speechFiles.clear();
        awaitRead = false;
        mediaAsked.clear();
        mediaOpen.clear();
        revision++;
        queue.clear();
    }
    void shutdown() {
        if (child) {
            if (!SDL_WaitProcess(child, false, nullptr))
                SDL_KillProcess(child, false); // SIGTERM lets the helper remove its downloads.
            SDL_WaitProcess(child, true, nullptr);
            SDL_DestroyProcess(child);
            child = nullptr;
        }
        buffer.clear();
        queue.clear();
        mediaPath.clear();
        mediaFailed.clear();
        modelPath.clear();
        doc = {};
    }
    ~Conversations() {
        shutdown();
        for (auto &[_, d] : drafts)
            for (auto &f : d.files)
                discard(f);
    }
    void start() {
        if (started)
            return;
        started = true;
        notice.clear();
        const char *args[] = {"node", helper, nullptr};
        auto props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args);
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
        child = SDL_CreateProcessWithProperties(props);
        SDL_DestroyProperties(props);
        if (!child)
            notice = "OpenClaw unavailable. Check Node and the local installation.";
    }
    void request(Json j) {
        if (child && online)
            queue += j.dump() + "\n";
    }
    void refresh() {
        if (!online) {
            shutdown();
            started = false;
            resume = !key.empty();
            start();
            return;
        }
        notice.clear();
        request({{"op", "refresh"}});
    }
    void open(const Str &target, bool reconnect = false) {
        if (!online || !pending.empty() || creating || !find(target) ||
            (!reconnect && target == key && (loading || syncing || !sessionId.empty())))
            return;
        remember();
        held.clear();
        agent = find(target)->agent;
        view = find(target)->state;
        key = reveal = target;
        modelSettings = {};
        awaitRead = false;
        since = 0;
        mediaFailed.clear();
        details = {{}, {}, {}, false, details.revision + 1};
        closeDoc();
        sentFiles.clear();
        submitted.clear();
        sessionId.clear();
        messages.clear();
        notice.clear();
        stream.clear();
        live.clear();
        model.clear();
        loading = true;
        focused = false;
        more = fetching = canStop = active = syncing = expanded = false;
        disabled = true;
        scroll = maxScroll = 0;
        opened = SDL_GetTicks();
        if (auto it = views.find(key); it != views.end()) {
            auto &v = it->second;
            messages = v.messages;
            live = v.live;
            stream = v.stream;
            v.details.revision = details.revision + 1;
            details = v.details;
            model = v.model;
            more = v.more;
            expanded = v.expanded;
            active = v.active && find(key)->active;
            since = v.since;
            loading = false;
            syncing = true;
            disabled = find(key)->disabled;
            focused = !disabled;
        }
        revision++;
        request({{"op", "select"}, {"key", key}});
    }
    std::function<void(const Json &)> usage; // Reports for the Usage page
    std::function<void(const Json &)> activity, course, pins; // Subjects being studied; what is attached to projects
    std::function<void(const Json &)> study; // Everything about Anki goes to its page.
    Json catalog; // The models a new conversation can start with
    void leave() { // No conversation is open.
        remember();
        key.clear(), sessionId.clear(), messages.clear(), live.clear(), stream.clear(), model.clear(), notice.clear();
        modelSettings = {};
        details = {{}, {}, {}, false, details.revision + 1};
        closeDoc();
        loading = syncing = active = canStop = more = focused = false;
        disabled = true;
        revision++;
    }
    void newChat(const Str &category = {}, const Str &title = {}, const Str &model = {}) {
        if (online && write && pending.empty() && !creating) {
            creating = true;
            notice.clear();
            request({{"op", "new"}, {"agent", agent}, {"category", category}, {"title", title}, {"model", model}});
        }
    }
    void older() {
        if (more && !fetching && online) {
            fetching = true;
            request({{"op", "older"}, {"key", key}});
        }
    }
    void send() {
        if (!sendable() || (trimmed(draft().text).empty() && draft().files.empty()))
            return;
        Json files = Json::array();
        for (auto &f : draft().files)
            files.push_back(f.path);
        sentFiles = draft().files;
        pending = key;
        submitted = draft().text;
        joined = active;
        notice.clear();
        scroll = 0;
        revision++;
        request({{"op", "send"}, {"key", key}, {"id", sessionId}, {"text", submitted}, {"files", files}});
    }
    void stop() {
        if (online && canStop) {
            request({{"op", "stop"}, {"key", key}, {"id", sessionId}});
            canStop = false;
            // What the agent did not get to read comes back to the message box.
            Str back;
            for (auto &m : messages)
                if (m.queued) back += (back.empty() ? "" : "\n") + m.body;
            if (auto &d = draft(); !back.empty() && d.text.empty()) d.text = back, d.caret = back.size();
            std::erase_if(messages, [](auto &m) { return m.queued; });
            revision++;
        }
    }
    void receive(const Json &e) {
        auto type = e.value("type", Str{}), k = e.value("key", Str{});
        if (type == "profile" || type == "connections") {
            if (profile) profile(e);
            return;
        }
        if (type == "people" || type == "clip" || type == "group-defaults" || type == "agent-created" || type.starts_with("menu-")) {
            if (cast) cast(e);
            return;
        }
        if (type.starts_with("anki-")) {
            if (study) study(e);
            return;
        }
        if (type == "activity") {
            if (activity) activity(e);
            return;
        }
        if (type == "models") {
            catalog = e;
            return;
        }
        if (type.starts_with("course")) {
            if (course) course(e);
            return;
        }
        if (type == "pins" || type.starts_with("attach") || type.starts_with("absorb")) {
            if (pins) pins(e);
            return;
        }
        if (type.starts_with("usage")) {
            if (usage) usage(e);
            return;
        }
        if (type.starts_with("chat-model-")) {
            if (k != key) return;
            if (type == "chat-model-options" && e.value("sessionId", Str{}) == sessionId) {
                modelSettings.data = e;
                modelSettings.loading = modelSettings.saving = false;
                model = e.value("label", model);
            } else if (type == "chat-model-saved") {
                modelSettings.loading = true;
            } else if (type == "chat-model-error" || type == "chat-model-save-error") {
                modelSettings.loading = e.value("refreshing", false);
                modelSettings.saving = false;
                modelSettings.hint = e.value("message", Str{"Could not update model settings."});
            }
            return;
        }
        if (type == "offline") {
            disconnected();
            notice = notice.empty() ? "Gateway offline. Retrying…" : notice;
            return;
        }
        if (type == "list") {
            if (!online && notice.starts_with("Gateway"))
                notice.clear();
            online = true;
            write = e.at("writable");
            talk = e.value("talker", false);
            rows.clear();
            for (auto &v : e.at("rows"))
                rows.push_back({v.at("key"), v.at("title"), v.at("model"), v.at("agent"), v.at("active"),
                                v.at("disabled"), v.at("updated"), v.at("section"), v.at("started"), v.value("unread", false), v.value("mark", Str{}),
                                v.value("state", Str{"active"}), v.value("id", Str{}), v.value("icon", Str{}), v.value("color", Str{}), v.value("owner", Str{}), v.value("send", Str{"always"}), v.value("receive", Str{"always"}), v.value("wake", 0LL), v.value("child", false), v.value("parent", Str{}), v.value("category", Str{}), v.at("section") == "pinned"});
            for (auto &row : rows) // Older helpers and pinned chats aside, the section says the group.
                if (row.category.empty() && row.section.starts_with("category:")) row.category = row.section.substr(9);
            if (e.contains("limits")) {
                imageLimit = e["limits"].at("image");
                fileLimit = e["limits"].at("file");
                totalLimit = e["limits"].at("total");
            }
            sections.clear();
            for (auto &v : e.at("sections"))
                sections.push_back({v.at("id"), v.at("title")});
            if (resume) {
                resume = false;
                if (find(key))
                    open(key, true);
            }
            if (!key.empty() && !find(key)) {
                disabled = true;
                notice = "Session unavailable. Select another conversation.";
            }
            return;
        }
        if (type == "details") {
            if (k != key)
                return;
            Details next;
            next.note = e.at("note");
            for (auto &v : e.at("steps"))
                next.steps.push_back({v.at("text"), v.at("state")});
            for (auto &v : e.at("files"))
                next.files.push_back({v.at("id"), v.at("name"), v.at("path"), v.at("view"), v.at("kind"), v.at("from"), v.at("size")});
            if (details.ready && details.note == next.note && details.steps == next.steps && details.files == next.files)
                return;
            next.ready = true;
            next.revision = details.revision + 1;
            details = std::move(next);
            return;
        }
        if (type == "doc") {
            if (!doc.open || e.at("id") != doc.id)
                return;
            doc.loading = e.at("view") == "html" || e.at("view") == "app";
            doc.slow = doc.preparing = false;
            doc.log.clear();
            doc.title.clear();
            doc.error.clear();
            doc.view = e.at("view");
            doc.name = e.at("name");
            doc.path = e.at("path");
            doc.turn = e.at("turn");
            doc.text = e.value("text", Str{});
            doc.cut = e.value("cut", false);
            doc.html = doc.view == "html" || e.value("html", false);
            doc.md = e.value("md", false);
            doc.app = doc.view == "app" || e.value("app", false);
            if (doc.view == "app") {
                doc.backend = e.value("backend", Str{"xvfb"});
                doc.acceleratedIssue = e.value("acceleratedIssue", Str{});
            }
            doc.parts = e.contains("parts") ? readParts(e["parts"]) : std::vector<Part>{};
            doc.revision++;
            return;
        }
        if (type == "doc-error") {
            if (doc.open && e.at("id") == doc.id) {
                auto why = e.at("reason").get<Str>();
                doc.loading = false;
                doc.error = why == "missing" ? "This file no longer exists." : why == "binary" ? "This file is not text." : "This file could not be opened.";
            }
            return;
        }
        if (type.starts_with("page-")) {
            const bool mine = doc.open && doc.live() && e.at("job") == doc.turn;
            if (type == "page-frame") {
                auto path = e.at("path").get<Str>();
                if (!mine) {
                    SDL_RemovePath(path.c_str());
                    return;
                }
                if (!doc.frame.empty())
                    SDL_RemovePath(doc.frame.c_str());
                doc.frame = path;
                doc.loading = false;
            } else if (mine && type == "page-link")
                doc.link = e.at("url");
            else if (mine && type == "page-title") {
                doc.title = e.at("title");
                doc.slow = e.value("waiting", false);
                doc.preparing = e.value("preparing", false);
            } else if (mine && type == "page-offline")
                doc.offline = true;
            else if (mine && type == "page-error") {
                doc.loading = false;
                auto why = e.at("reason").get<Str>();
                doc.log = e.value("detail", Str{});
                doc.error = why == "closed"       ? "The program closed."
                            : why == "crashed"    ? "The program stopped with an error."
                            : why == "no-screen"  ? "Desktop previews need Xvfb. Run tools/get-xvfb.sh once."
                            : why == "no-sandbox" ? "Install bubblewrap to preview desktop programs."
                            : why == "no-wine"    ? "Install Wine to run Windows programs."
                            : why == "no-viewer"  ? "The desktop viewer is missing. Build the app_view target."
                            : why == "accelerated-unavailable" ? "Accelerated preview is unavailable."
                            : why == "accelerated-failed" ? "The accelerated preview could not start. Try Safe or the other backend."
                            : why == "missing" && doc.view == "html" ? "Install Chromium to preview HTML."
                                                  : "The preview stopped. Reload to try again.";
            }
            return;
        }
        if (type == "model") {
            modelPath[e.at("id")] = e.at("path");
            modelAsked.erase(e.at("id").get<Str>());
            return;
        }
        if (type == "model-error") {
            auto id = e.at("id").get<Str>();
            modelAsked.erase(id);
            modelError[id] = e.at("missing").get<bool>() ? "Install Blender to open this format." : "This model could not be opened.";
            return;
        }
        if (type == "speech") {
            if (e.at("id") == speechId) {
                speechFiles.push_back(e.at("path"));
                speechDone = e.at("last");
            }
            return;
        }
        if (type == "speech-error") {
            if (e.at("id") == speechId) {
                speechDone = true;
                if (speechFiles.empty())
                    speechId.clear();
                notice = "OpenClaw could not read this aloud.";
            }
            return;
        }
        if (type == "dictation") {
            auto state = e.at("state").get<Str>();
            if (state == "ready") {
                dictationRate = e.at("rate");
                if (dictation == Starting)
                    dictation = Recording;
            } else if (state == "text")
                insert(k, e.at("text"));
            else {
                dictation = Quiet;
                if (state == "error")
                    notice = "Dictation stopped early. Check the text before sending.";
            }
            return;
        }
        if (type == "deleted") {
            if (auto it = drafts.find(k); it != drafts.end()) {
                for (auto &f : it->second.files)
                    discard(f);
                drafts.erase(it);
            }
            views.erase(k);
            if (k == key) {
                key.clear();
                syncing = false;
                sessionId.clear();
                messages.clear();
                stream.clear();
                live.clear();
                active = canStop = false;
                disabled = true;
                revision++;
            }
            std::erase_if(rows, [&](auto &row) { return row.key == k; });
            return;
        }
        if (type == "media") {
            mediaPath[e.at("id")] = e.at("path");
            mediaAsked.erase(e.at("id").get<Str>());
            return;
        }
        if (type == "saved") {
            notice = "Saved to " + e.at("path").get<Str>();
            return;
        }
        if (type == "media-error") {
            auto id = e.at("id").get<Str>();
            mediaAsked.erase(id);
            std::erase(mediaOpen, id);
            if (e.value("op", Str{}) == "save")
                notice = "Could not save this file.";
            else
                mediaFailed.insert(id);
            return;
        }
        if (type == "approval") {
            Approval a{e.at("id"),    e.at("kind"),    e.at("title"),     e.at("body"),    e.at("warning"),
                       e.at("where"), e.at("session"), e.at("decisions"), e.at("expires"), 0};
            if (std::none_of(approvals.begin(), approvals.end(), [&](auto &v) { return v.id == a.id; }))
                approvals.push_back(std::move(a));
            return;
        }
        if (type == "question") {
            Question q{e.at("id"), e.at("session"), e.at("parent"), e.at("message"), e.at("expires"), {}};
            for (auto &v : e.at("items")) {
                Question::Item item{v.at("id"), v.at("header"), v.at("text"), v.at("url"), v.at("multi"), v.at("other"), v.at("empty"), v.at("elsewhere"), {}};
                for (auto &o : v.at("options")) item.options.push_back({o.at("label"), o.at("detail"), o.at("value")});
                q.items.push_back(std::move(item));
            }
            if (!q.items.empty() && std::none_of(questions.begin(), questions.end(), [&](auto &v) { return v.id == q.id; }))
                questions.push_back(std::move(q));
            return;
        }
        if (type == "questions") {
            std::erase_if(questions, [&](auto &q) { return std::none_of(e.at("ids").begin(), e.at("ids").end(), [&](auto &id) { return id == q.id; }); });
            return;
        }
        if (type == "question-end") {
            std::erase_if(questions, [&](auto &q) { return q.id == e.at("id").template get<Str>(); });
            return;
        }
        if (type == "question-failed") {
            for (auto &q : questions)
                if (q.id == e.at("id").get<Str>()) q.sending = false;
            notice = "Your answer was not confirmed. Try again.";
            return;
        }
        if (type == "approval-end") {
            std::erase_if(approvals, [&](auto &a) { return a.id == e.at("id").template get<Str>(); });
            if (!e.at("applied").get<bool>())
                notice = "This request was already answered elsewhere.";
            return;
        }
        if (type == "created") {
            creating = false;
            if (auto *row = find(k)) collapsed.erase(row->section); // Show where it is
            open(k);
            return;
        }
        if (type == "error") {
            auto op = e.value("op", Str{});
            if (op == "attach") {
                pending.clear();
                submitted.clear();
                sentFiles.clear();
                revision++;
                notice = "An attachment could not be read. Nothing was sent.";
                return;
            }
            if (op == "reply") {
                for (auto &q : questions) q.sending = false;
                notice = "Your answer was not confirmed. Try again.";
                return;
            }
            if (op == "decide") {
                // Never guess an outcome; the official UI still has the request.
                std::erase_if(approvals, [](auto &a) { return a.decisions.empty(); });
                notice = "Decision not confirmed. Check approvals in OpenClaw.";
                return;
            }
            if (op == "speak") {
                speechId.clear();
                return;
            }
            if (op == "dictate") {
                dictation = Quiet;
                notice = "Dictation is unavailable. Check the audio model in OpenClaw.";
                return;
            }
            if (op == "delete" || op == "delete-group") {
                notice = op == "delete" ? "Chat not deleted. Stop it if it is working, then refresh." : "Group not deleted. Refresh and try again.";
                return;
            }
            if (op == "move") {
                request({{"op", "refresh"}}); // The list shows it where it was again.
                notice = "Could not move the conversation.";
                return;
            }
            if (!k.empty() && k != key && op != "send")
                return;
            if (op == "send") {
                pending.clear();
                submitted.clear();
                sentFiles.clear();
                revision++;
                notice = "Send not confirmed. Check history before trying again.";
            } else if (op == "new") {
                creating = false;
                notice = "Could not create a chat. Refresh the list.";
            } else if (op == "stop")
                notice = "Stop not confirmed. Check OpenClaw.";
            else {
                loading = fetching = false;
                notice = "OpenClaw could not load this view. Try Refresh.";
            }
            return;
        }
        if (k.empty() || k != key)
            return;
        if (type == "accepted") {
            pending.clear();
            canStop = e.at("canStop");
            joined = e.value("steered", false);
            if (!joined || !active) { // The reply being written stays on screen when a message joins it.
                live.clear();
                stream.clear();
                since = now();
            }
            active = true;
            awaitRead = autoRead;
            if (draft().text == submitted) {
                for (auto &f : draft().files)
                    discard(f);
                draft() = {};
            }
            scroll = 0;
            revision++;
            return;
        }
        if (type == "stream") {
            stream = e.at("text");
            live = e.contains("parts") ? readParts(e["parts"]) : std::vector<Part>{};
            if (!active)
                since = now();
            active = true;
            revision++;
            return;
        }
        if (type == "end") {
            active = canStop = false;
            if (e.at("failed").get<bool>())
                notice = "Run failed. Check OpenClaw.";
            return;
        }
        if (type != "history")
            return;
        const bool initial = loading, older = e.at("older").get<bool>();
        if (e.at("reset").get<bool>()) {
            // The remembered view is replaced in this same step. Its place in the page is kept.
            if (!syncing)
                scroll = 0;
            if (!syncing || !expanded)
                messages.clear();
        }
        sessionId = e.at("id");
        more = e.at("more");
        model = e.at("model");
        disabled = e.at("disabled");
        loading = syncing = false;
        if (older || e.at("reset").get<bool>())
            fetching = false;
        if (!older) {
            active = e.at("active");
            since = e.at("started");
            canStop = e.at("canStop");
            // Saved messages and the reply being written always change together.
            const bool writing = e.contains("live") && e["live"].is_object();
            stream = writing ? e["live"].at("text").get<Str>() : Str{};
            live = writing ? readParts(e["live"].at("parts")) : std::vector<Part>{};
        }
        if (initial)
            focused = !disabled;
        std::vector<Message> batch;
        for (auto &m : e.at("messages")) {
            Message msg{m.at("id"), m.at("text"), m.at("user")};
            msg.queued = m.value("queued", false);
            if (m.contains("parts"))
                msg.parts = readParts(m["parts"]);
            batch.push_back(std::move(msg));
        }
        if (older) {
            std::set<Str> seen;
            for (auto &m : messages)
                seen.insert(m.id);
            std::erase_if(batch, [&](auto &m) { return seen.contains(m.id); });
            messages.insert(messages.begin(), batch.begin(), batch.end());
            expanded = true;
        } else {
            if (!batch.empty()) {
                auto match = std::find_if(messages.begin(), messages.end(),
                                          [&](auto &m) { return m.id == batch.front().id; });
                if (match == messages.end()) // Nothing in common any more: this is the whole conversation now.
                    match = messages.begin();
                messages.erase(match, messages.end());
                messages.insert(messages.end(), batch.begin(), batch.end());
            }
            if ((!submitted.empty() || !sentFiles.empty()) && pending.empty() &&
                std::any_of(batch.rbegin(), batch.rend(),
                            [&](auto &m) {
                                auto media = std::count_if(m.parts.begin(), m.parts.end(),
                                                           [](auto &p) { return p.isMedia; });
                                return m.user && m.body == trimmed(submitted) && (m.queued || media >= int(sentFiles.size()));
                            })) {
                submitted.clear();
                sentFiles.clear();
            }
        }
        revision++;
    }
    bool pump() {
        if (!child)
            return false;
        auto in = SDL_GetProcessInput(child), out = SDL_GetProcessOutput(child);
        if (!queue.empty())
            queue.erase(0, SDL_WriteIO(in, queue.data(), queue.size()));
        bool change = false;
        for (int i = 0; i < 32; ++i) {
            char chunk[16384];
            size_t n = SDL_ReadIO(out, chunk, sizeof chunk);
            if (!n)
                break;
            buffer.append(chunk, n);
            for (size_t p; (p = buffer.find('\n')) != Str::npos;) {
                auto j = Json::parse(buffer.begin(), buffer.begin() + p, nullptr, false);
                buffer.erase(0, p + 1);
                if (!j.is_object())
                    continue;
                try {
                    receive(j);
                    change = true;
                } catch (const Json::exception &) {
                    notice = "Unexpected OpenClaw response.";
                    change = true;
                }
            }
            if (buffer.size() > 8 * 1024 * 1024) {
                shutdown();
                disconnected();
                notice = "OpenClaw response too large.";
                return true;
            }
        }
        if (SDL_WaitProcess(child, false, nullptr)) {
            shutdown();
            disconnected();
            notice = "Gateway disconnected. Retry to reconnect.";
            return true;
        }
        return change;
    }
};
