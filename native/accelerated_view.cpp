// Gamescope's private session feeds a CPU-mapped PipeWire stream and a private libei seat.
// Only this trusted helper gets the host PipeWire socket; the guest never sees it or the EIS socket.
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <spa/param/props.h>
#include <libei.h>
#include <SDL3/SDL_scancode.h>
#include <linux/input-event-codes.h>
#include <fcntl.h>
#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <set>
#include <sstream>
#include <string>

struct Viewer {
    struct pw_main_loop *loop{};
    struct pw_stream *stream{};
    struct ei *input{};
    struct ei_device *pointer{}, *keyboard{}, *buttons{}, *scroll{};
    struct spa_video_info_raw format{};
    std::string prefix, lines;
    std::set<unsigned> heldKeys, heldButtons;
    int viewW = 1, viewH = 1, width = 0, height = 0, sequence = 0;
    bool ready = false, videoReady = false, waiting = false, paused = false;
    int exitCode = 1;

    void stop(const char *why) {
        if (why) std::fprintf(stderr, "%s\n", why);
        else exitCode = 0;
        pw_main_loop_quit(loop);
    }
    void checkReady() {
        if (!ready && videoReady && pointer && keyboard && buttons && scroll) {
            ready = true;
            puts("ready");
        }
    }
    void events() {
        ei_dispatch(input);
        while (auto *event = ei_get_event(input)) {
            auto *device = ei_event_get_device(event);
            switch (ei_event_get_type(event)) {
            case EI_EVENT_SEAT_ADDED:
                ei_seat_bind_capabilities(ei_event_get_seat(event), EI_DEVICE_CAP_POINTER_ABSOLUTE,
                    EI_DEVICE_CAP_BUTTON, EI_DEVICE_CAP_SCROLL, EI_DEVICE_CAP_KEYBOARD, nullptr);
                break;
            case EI_EVENT_DEVICE_RESUMED:
                ei_device_start_emulating(device, ++sequence);
                if (ei_device_has_capability(device, EI_DEVICE_CAP_POINTER_ABSOLUTE)) pointer = device;
                if (ei_device_has_capability(device, EI_DEVICE_CAP_KEYBOARD)) keyboard = device;
                if (ei_device_has_capability(device, EI_DEVICE_CAP_BUTTON)) buttons = device;
                if (ei_device_has_capability(device, EI_DEVICE_CAP_SCROLL)) scroll = device;
                checkReady();
                break;
            case EI_EVENT_DEVICE_PAUSED:
            case EI_EVENT_DEVICE_REMOVED:
                if (pointer == device) pointer = nullptr;
                if (keyboard == device) { keyboard = nullptr; heldKeys.clear(); }
                if (buttons == device) { buttons = nullptr; heldButtons.clear(); }
                if (scroll == device) scroll = nullptr;
                break;
            case EI_EVENT_DISCONNECT:
                stop("The private Gamescope input seat disconnected.");
                break;
            default:
                break;
            }
            ei_event_unref(event);
        }
    }
    static unsigned key(int code) {
        static constexpr unsigned letters[]{KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F,KEY_G,KEY_H,KEY_I,KEY_J,KEY_K,KEY_L,KEY_M,
            KEY_N,KEY_O,KEY_P,KEY_Q,KEY_R,KEY_S,KEY_T,KEY_U,KEY_V,KEY_W,KEY_X,KEY_Y,KEY_Z};
        if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z) return letters[code - SDL_SCANCODE_A];
        if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_0) return KEY_1 + code - SDL_SCANCODE_1;
        if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F10) return KEY_F1 + code - SDL_SCANCODE_F1;
        switch (code) {
#define MATCH(sc, ev) case SDL_SCANCODE_##sc: return KEY_##ev;
        MATCH(RETURN,ENTER) MATCH(KP_ENTER,KPENTER) MATCH(ESCAPE,ESC) MATCH(BACKSPACE,BACKSPACE)
        MATCH(TAB,TAB) MATCH(SPACE,SPACE) MATCH(MINUS,MINUS) MATCH(EQUALS,EQUAL) MATCH(LEFTBRACKET,LEFTBRACE)
        MATCH(RIGHTBRACKET,RIGHTBRACE) MATCH(BACKSLASH,BACKSLASH) MATCH(SEMICOLON,SEMICOLON)
        MATCH(APOSTROPHE,APOSTROPHE) MATCH(GRAVE,GRAVE) MATCH(COMMA,COMMA) MATCH(PERIOD,DOT) MATCH(SLASH,SLASH)
        MATCH(NONUSBACKSLASH,102ND) MATCH(CAPSLOCK,CAPSLOCK) MATCH(LEFT,LEFT) MATCH(RIGHT,RIGHT) MATCH(UP,UP)
        MATCH(DOWN,DOWN) MATCH(INSERT,INSERT) MATCH(DELETE,DELETE) MATCH(HOME,HOME) MATCH(END,END)
        MATCH(PAGEUP,PAGEUP) MATCH(PAGEDOWN,PAGEDOWN) MATCH(LSHIFT,LEFTSHIFT) MATCH(RSHIFT,RIGHTSHIFT)
        MATCH(LCTRL,LEFTCTRL) MATCH(RCTRL,RIGHTCTRL) MATCH(LALT,LEFTALT) MATCH(RALT,RIGHTALT) MATCH(F11,F11) MATCH(F12,F12)
#undef MATCH
        default: return 0;
        }
    }
    void command(const std::string &line) {
        std::istringstream in(line);
        std::string op;
        in >> op;
        auto frame = [&](auto *device) { ei_device_frame(device, ei_now(input)); };
        auto motion = [&] {
            double x, y;
            if (in >> x >> y && pointer && width > 0 && height > 0 && std::isfinite(x) && std::isfinite(y)) {
                ei_device_pointer_motion_absolute(pointer, std::clamp(x / viewW, 0.0, .99999) * width,
                    std::clamp(y / viewH, 0.0, .99999) * height);
                frame(pointer);
            }
        };
        if (op == "size") {
            int w, h;
            if (in >> w >> h) { viewW = std::max(w, 1); viewH = std::max(h, 1); }
        } else if (op == "move") {
            motion();
        } else if (op == "button") {
            int b, on;
            if (in >> b >> on && buttons && b > 0 && b <= 3) {
                motion();
                const unsigned code = b == 1 ? BTN_LEFT : b == 2 ? BTN_MIDDLE : BTN_RIGHT;
                ei_device_button_button(buttons, code, on != 0);
                if (on) heldButtons.insert(code); else heldButtons.erase(code);
                frame(buttons);
            }
        } else if (op == "wheel") {
            int x, y;
            if (in >> x >> y && scroll) {
                motion();
                ei_device_scroll_discrete(scroll, std::clamp(x,-20,20)*120, std::clamp(y,-20,20)*120);
                frame(scroll);
            }
        } else if (op == "scan") {
            int scan, on;
            if (in >> scan >> on && keyboard) if (const auto code = key(scan)) {
                if (on ? heldKeys.insert(code).second : heldKeys.erase(code) != 0) {
                    ei_device_keyboard_key(keyboard, code, on != 0);
                    frame(keyboard);
                }
            }
        } else if (op == "blur") {
            if (keyboard && !heldKeys.empty()) {
                for (auto code : heldKeys) ei_device_keyboard_key(keyboard, code, false);
                frame(keyboard);
            }
            if (buttons && !heldButtons.empty()) {
                for (auto code : heldButtons) ei_device_button_button(buttons, code, false);
                frame(buttons);
            }
            heldKeys.clear(); heldButtons.clear();
        } else if (op == "pause") in >> paused;
        else if (op == "ack") waiting = false;
    }
    void readCommands() {
        char data[4096];
        auto n = read(STDIN_FILENO, data, sizeof data);
        if (!n) return stop(nullptr);
        if (n < 0) { if (errno != EINTR && errno != EAGAIN) stop(nullptr); return; }
        lines.append(data, size_t(n));
        for (size_t at; (at = lines.find('\n')) != std::string::npos;) {
            command(lines.substr(0, at));
            lines.erase(0, at + 1);
        }
        if (lines.size() > 8192) lines.clear();
    }
    void process() {
        struct pw_buffer *latest = nullptr;
        while (auto *b = pw_stream_dequeue_buffer(stream)) {
            if (latest) pw_stream_queue_buffer(stream, latest);
            latest = b;
        }
        if (!latest) return;
        if (ready && !paused && !waiting && latest->buffer->n_datas && width && height) {
            const auto &d = latest->buffer->datas[0];
            if (d.data && d.chunk) {
                const auto start = d.chunk->offset, size = d.chunk->size;
                const int stride = d.chunk->stride ? d.chunk->stride : width * 4;
                const auto need = uint64_t(height - 1) * uint64_t(std::max(0, stride)) + width * 4u;
                if (stride >= width * 4 && start < d.maxsize && need <= std::min(d.maxsize - start, size)) {
                    const auto path = prefix + "frame", part = path + ".part";
                    if (auto *f = std::fopen(part.c_str(), "wb")) {
                        const uint32_t wh[]{uint32_t(width), uint32_t(height)};
                        bool ok = std::fwrite("CLKRAW1", 1, 8, f) == 8 && std::fwrite(wh, 4, 2, f) == 2;
                        const auto *p = static_cast<const unsigned char *>(d.data) + start;
                        for (int y = 0; ok && y < height; ++y, p += stride)
                            ok = std::fwrite(p, 4, width, f) == size_t(width);
                        const int closed = std::fclose(f);
                        if (ok && !closed && !std::rename(part.c_str(), path.c_str())) {
                            waiting = true;
                            std::printf("frame %s\n", path.c_str());
                        }
                    }
                }
            }
        }
        pw_stream_queue_buffer(stream, latest);
    }
};

static const struct pw_stream_events videoEvents = [] {
    struct pw_stream_events ev{};
    ev.version = PW_VERSION_STREAM_EVENTS;
    ev.state_changed = [](void *data, auto, auto state, const char *error) {
        auto &v = *static_cast<Viewer *>(data);
        if (state == PW_STREAM_STATE_ERROR) v.stop(error ? error : "PipeWire capture failed.");
        else if (state == PW_STREAM_STATE_PAUSED || state == PW_STREAM_STATE_STREAMING) {
            v.videoReady = true; v.checkReady();
        }
    };
    ev.param_changed = [](void *data, uint32_t id, const struct spa_pod *param) {
        if (id != SPA_PARAM_Format || !param) return;
        auto &v = *static_cast<Viewer *>(data);
        if (spa_format_video_raw_parse(param, &v.format) < 0 ||
            (v.format.format != SPA_VIDEO_FORMAT_BGRx && v.format.format != SPA_VIDEO_FORMAT_BGRA) ||
            !v.format.size.width || v.format.size.width > 3840 || !v.format.size.height || v.format.size.height > 2160)
            return v.stop("Unsupported Gamescope capture format.");
        v.width = int(v.format.size.width); v.height = int(v.format.size.height);
        uint8_t storage[256];
        auto b = SPA_POD_BUILDER_INIT(storage, sizeof storage);
        const struct spa_pod *opts[] = {static_cast<struct spa_pod *>(spa_pod_builder_add_object(&b,
            SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
            SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr))))};
        pw_stream_update_params(v.stream, opts, 1);
    };
    ev.process = [](void *v) { static_cast<Viewer *>(v)->process(); };
    return ev;
}();

int main(int argc, char **argv) {
    if (argc != 4) return 2;
    char *end;
    const auto node = std::strtoul(argv[1], &end, 10);
    if (*end || node == 0 || node >= std::numeric_limits<uint32_t>::max()) return 2;
    setvbuf(stdout, nullptr, _IOLBF, 0);
    Viewer v;
    v.prefix = argv[3];
    v.input = ei_new_sender(nullptr);
    if (!v.input) return 1;
    ei_configure_name(v.input, "Clanker Center private preview");
    if (ei_setup_backend_socket(v.input, argv[2]) < 0) {
        std::fputs("Could not connect to Gamescope's private input socket.\n", stderr);
        ei_unref(v.input);
        return 1;
    }
    pw_init(nullptr, nullptr);
    v.loop = pw_main_loop_new(nullptr);
    if (!v.loop) { ei_unref(v.input); return 1; }
    auto *loop = pw_main_loop_get_loop(v.loop);
    pw_loop_add_io(loop, ei_get_fd(v.input), SPA_IO_IN | SPA_IO_HUP | SPA_IO_ERR, false,
        [](void *d, int, uint32_t) { static_cast<Viewer *>(d)->events(); }, &v);
    pw_loop_add_io(loop, STDIN_FILENO, SPA_IO_IN | SPA_IO_HUP | SPA_IO_ERR, false,
        [](void *d, int, uint32_t) { static_cast<Viewer *>(d)->readCommands(); }, &v);
    v.stream = pw_stream_new_simple(loop, "Clanker Center app preview", pw_properties_new(
        PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Screen", nullptr), &videoEvents, &v);
    uint8_t storage[1024];
    auto b = SPA_POD_BUILDER_INIT(storage, sizeof storage);
    const struct spa_pod *params[] = {static_cast<struct spa_pod *>(spa_pod_builder_add_object(&b,
        SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
        SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
        SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(3, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA)))};
    if (v.stream && pw_stream_connect(v.stream, PW_DIRECTION_INPUT, uint32_t(node),
        pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_DONT_RECONNECT), params, 1) >= 0)
        pw_main_loop_run(v.loop);
    if (v.stream) pw_stream_destroy(v.stream);
    pw_main_loop_destroy(v.loop);
    ei_unref(v.input);
    pw_deinit();
    return v.exitCode;
}
