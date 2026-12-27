#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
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
    };
    struct Section {
        Str id, title;
    };
    struct Message {
        Str id, body;
        bool user;
    };
    struct Draft {
        Str text;
        size_t caret = 0;
    };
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
    bool online = false, write = false, loading = false, creating = false, active = false, canStop = false;
    bool more = false, fetching = false, disabled = true, focused = false, selectAll = false;
    int scroll = 0, maxScroll = 0, listScroll = 0, revision = 0;
    SDL_Process *child = nullptr;
    Str buffer, queue;
    bool started = false, resume = false;
    const Session *find(const Str &k) const {
        for (auto &row : rows)
            if (row.key == k)
                return &row;
        return nullptr;
    }
    Draft &draft() { return drafts[key]; }
    bool editable() const { return !key.empty() && !sessionId.empty() && !disabled && pending.empty(); }
    bool sendable() const { return online && write && editable() && !active; }
    void disconnected() {
        online = write = loading = creating = fetching = canStop = false;
        if (!pending.empty())
            notice = "Delivery uncertain. Check history before resending.";
        pending.clear();
        submitted.clear();
        revision++;
        queue.clear();
    }
    void shutdown() {
        if (child) {
            if (!SDL_WaitProcess(child, false, nullptr))
                SDL_KillProcess(child, true);
            SDL_WaitProcess(child, true, nullptr);
            SDL_DestroyProcess(child);
            child = nullptr;
        }
        buffer.clear();
        queue.clear();
    }
    ~Conversations() { shutdown(); }
    void start() {
        if (started)
            return;
        started = true;
        notice.clear();
        const char *args[] = {"node", "gateway/bridge.mjs", nullptr};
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
    void open(const Str &target) {
        if (!online || !pending.empty() || creating || !find(target))
            return;
        key = reveal = target;
        collapsed.erase(find(target)->section);
        since = 0;
        submitted.clear();
        sessionId.clear();
        messages.clear();
        notice.clear();
        stream.clear();
        model.clear();
        loading = true;
        focused = false;
        selectAll = false;
        more = fetching = canStop = active = false;
        disabled = true;
        scroll = maxScroll = 0;
        revision++;
        request({{"op", "select"}, {"key", key}});
    }
    void newChat() {
        if (online && write && pending.empty() && !creating) {
            creating = true;
            notice.clear();
            request({{"op", "new"}});
        }
    }
    void older() {
        if (more && !fetching && online) {
            fetching = true;
            request({{"op", "older"}, {"key", key}});
        }
    }
    void send() {
        if (!sendable() || draft().text.find_first_not_of(" \r\t\n") == Str::npos)
            return;
        pending = key;
        submitted = draft().text;
        notice.clear();
        scroll = 0;
        revision++;
        request({{"op", "send"}, {"key", key}, {"id", sessionId}, {"text", submitted}});
    }
    void stop() {
        if (online && canStop) {
            request({{"op", "stop"}, {"key", key}, {"id", sessionId}});
            canStop = false;
        }
    }
    void receive(const Json &e) {
        auto type = e.value("type", Str{}), k = e.value("key", Str{});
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
            rows.clear();
            for (auto &v : e.at("rows"))
                rows.push_back({v.at("key"), v.at("title"), v.at("model"), v.at("agent"), v.at("active"),
                                v.at("disabled"), v.at("updated"), v.at("section"), v.at("started")});
            sections.clear();
            for (auto &v : e.at("sections"))
                sections.push_back({v.at("id"), v.at("title")});
            if (resume) {
                resume = false;
                if (find(key))
                    open(key);
            }
            if (!key.empty() && !find(key)) {
                disabled = true;
                notice = "Session unavailable. Select another conversation.";
            }
            return;
        }
        if (type == "created") {
            creating = false;
            open(k);
            return;
        }
        if (type == "error") {
            auto op = e.value("op", Str{});
            if (!k.empty() && k != key && op != "send")
                return;
            if (op == "send") {
                pending.clear();
                submitted.clear();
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
            active = true;
            since = now();
            if (draft().text == submitted)
                draft() = {};
            selectAll = false;
            scroll = 0;
            revision++;
            return;
        }
        if (type == "stream") {
            stream = e.at("text");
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
            messages.clear();
            scroll = 0;
        }
        sessionId = e.at("id");
        more = e.at("more");
        model = e.at("model");
        disabled = e.at("disabled");
        loading = false;
        if (older || e.at("reset").get<bool>())
            fetching = false;
        if (!older) {
            active = e.at("active");
            since = e.at("started");
            canStop = e.at("canStop");
            if (!active)
                stream.clear();
        }
        if (initial)
            focused = !disabled;
        std::vector<Message> batch;
        for (auto &m : e.at("messages"))
            batch.push_back({m.at("id"), m.at("text"), m.at("user")});
        if (older) {
            std::set<Str> seen;
            for (auto &m : messages)
                seen.insert(m.id);
            std::erase_if(batch, [&](auto &m) { return seen.contains(m.id); });
            messages.insert(messages.begin(), batch.begin(), batch.end());
        } else {
            if (!batch.empty()) {
                auto match = std::find_if(messages.begin(), messages.end(),
                                          [&](auto &m) { return m.id == batch.front().id; });
                messages.erase(match, messages.end());
                messages.insert(messages.end(), batch.begin(), batch.end());
            }
            if (!submitted.empty() && pending.empty() &&
                std::any_of(batch.rbegin(), batch.rend(),
                            [&](auto &m) { return m.user && m.body == submitted; }))
                submitted.clear();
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
