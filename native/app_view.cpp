// Shows a desktop app from an invisible X server: a tiny window manager, screen reader and input
// sender for gateway/app.mjs. Reads one command per line on stdin, reports one event per line on stdout.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/Xdamage.h>
#include <X11/extensions/Xrandr.h>
#include <X11/keysym.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <poll.h>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>
using std::string;

static Display *dpy;
static Window root;
static Atom atom(const char *name) { return XInternAtom(dpy, name, False); }
static double now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct Client {
    Window id;
    bool dialog = false;
    int w = 0, h = 0, minW = 1, minH = 1, maxW = 0, maxH = 0; // Requested size and the app's own limits.
};
static std::vector<Client> clients; // Bottom to top.
static int viewW = 800, viewH = 600, screenW = 0, screenH = 0, maxW = 0, maxH = 0;
static bool natural = false; // Give the app the size it asked for and let the panel scale the picture.
static bool dirty = true;
static RRMode mode = None;

static Client *find(Window w) {
    for (auto &c : clients)
        if (c.id == w)
            return &c;
    return nullptr;
}
static void setScreen(int w, int h) {
    w = std::clamp(w, 160, maxW);
    h = std::clamp(h, 120, maxH);
    if (w == screenW && h == screenH)
        return;
    auto res = XRRGetScreenResourcesCurrent(dpy, root);
    if (!res || !res->ncrtc || !res->noutput)
        return;
    const auto crtc = res->crtcs[0];
    auto output = res->outputs[0];
    char name[48];
    snprintf(name, sizeof name, "view-%dx%d", w, h);
    XRRModeInfo info{};
    info.width = info.hTotal = w;
    info.height = info.vTotal = h;
    info.dotClock = (unsigned long)w * h * 60;
    info.name = name;
    info.nameLength = strlen(name);
    RRMode next = None;
    for (int i = 0; i < res->nmode; ++i)
        if (int(res->modes[i].width) == w && int(res->modes[i].height) == h)
            next = res->modes[i].id;
    const bool made = next == None;
    if (made)
        next = XRRCreateMode(dpy, root, &info);
    XGrabServer(dpy);
    XRRSetCrtcConfig(dpy, res, crtc, CurrentTime, 0, 0, None, RR_Rotate_0, nullptr, 0);
    if (made)
        XRRAddOutputMode(dpy, output, next);
    XRRSetScreenSize(dpy, root, w, h, std::max(1, w * 254 / 960), std::max(1, h * 254 / 960));
    XRRSetCrtcConfig(dpy, res, crtc, CurrentTime, 0, 0, next, RR_Rotate_0, &output, 1);
    XUngrabServer(dpy);
    XSync(dpy, False);
    if (mode != None && mode != next) {
        XRRDeleteOutputMode(dpy, output, mode);
        XRRDestroyMode(dpy, mode);
    }
    mode = made ? next : None;
    XRRFreeScreenResources(res);
    screenW = w;
    screenH = h;
    long area[] = {0, 0, w, h}, size[] = {w, h};
    XChangeProperty(dpy, root, atom("_NET_WORKAREA"), XA_CARDINAL, 32, PropModeReplace, (unsigned char *)area, 4);
    XChangeProperty(dpy, root, atom("_NET_DESKTOP_GEOMETRY"), XA_CARDINAL, 32, PropModeReplace, (unsigned char *)size, 2);
    dirty = true;
}
static void place(const Client &c) {
    int x = 0, y = 0, w = screenW, h = screenH;
    if (c.dialog || natural) {
        w = std::min(c.w, screenW);
        h = std::min(c.h, screenH);
    }
    w = std::max(w, c.minW);
    h = std::max(h, c.minH);
    if (c.maxW > 0) w = std::min(w, std::max(c.maxW, c.minW));
    if (c.maxH > 0) h = std::min(h, std::max(c.maxH, c.minH));
    x = std::max(0, (screenW - w) / 2);
    y = std::max(0, (screenH - h) / 2);
    XMoveResizeWindow(dpy, c.id, x, y, w, h);
    XEvent e{};
    e.xconfigure = {ConfigureNotify, 0, True, dpy, c.id, c.id, x, y, w, h, 0, None, False};
    XSendEvent(dpy, c.id, False, StructureNotifyMask, &e);
}
static void layout() {
    // Never smaller than the app allows. The panel shrinks the picture instead, keeping its shape.
    double grow = 1;
    for (auto &c : clients) {
        const int w = natural && !c.dialog ? std::max(c.w, c.minW) : c.minW, h = natural && !c.dialog ? std::max(c.h, c.minH) : c.minH;
        grow = std::max({grow, double(w) / viewW, double(h) / viewH});
    }
    grow = std::min({grow, double(maxW) / viewW, double(maxH) / viewH});
    setScreen(int(std::ceil(viewW * grow)), int(std::ceil(viewH * grow)));
    for (auto &c : clients)
        place(c);
    dirty = true;
}
static void readHints(Client &c) {
    XSizeHints hints{};
    long given = 0;
    c.minW = c.minH = 1;
    c.maxW = c.maxH = 0;
    if (!XGetWMNormalHints(dpy, c.id, &hints, &given))
        return;
    if (hints.flags & PMinSize) {
        c.minW = std::clamp(hints.min_width, 1, maxW);
        c.minH = std::clamp(hints.min_height, 1, maxH);
    }
    if (hints.flags & PMaxSize) {
        c.maxW = std::max(0, hints.max_width);
        c.maxH = std::max(0, hints.max_height);
    }
}
static bool protocol(Window w, Atom which) {
    Atom *list = nullptr;
    int n = 0;
    bool found = false;
    if (XGetWMProtocols(dpy, w, &list, &n)) {
        found = std::find(list, list + n, which) != list + n;
        XFree(list);
    }
    return found;
}
static void tell(Window w, Atom which) {
    XEvent e{};
    e.xclient.type = ClientMessage;
    e.xclient.window = w;
    e.xclient.message_type = atom("WM_PROTOCOLS");
    e.xclient.format = 32;
    e.xclient.data.l[0] = which;
    e.xclient.data.l[1] = CurrentTime;
    XSendEvent(dpy, w, False, NoEventMask, &e);
}
static void focus(Window w) {
    auto it = std::find_if(clients.begin(), clients.end(), [&](auto &c) { return c.id == w; });
    if (it == clients.end())
        return;
    std::rotate(it, it + 1, clients.end());
    XRaiseWindow(dpy, w);
    for (size_t i = 0; i + 1 < clients.size(); ++i) // Dialogs stay above the window they belong to.
        if (clients[i].dialog && !clients.back().dialog)
            XRaiseWindow(dpy, clients[i].id);
    auto hints = XGetWMHints(dpy, w);
    if (!hints || !(hints->flags & InputHint) || hints->input)
        XSetInputFocus(dpy, w, RevertToPointerRoot, CurrentTime);
    if (hints)
        XFree(hints);
    if (protocol(w, atom("WM_TAKE_FOCUS")))
        tell(w, atom("WM_TAKE_FOCUS"));
    XChangeProperty(dpy, root, atom("_NET_ACTIVE_WINDOW"), XA_WINDOW, 32, PropModeReplace, (unsigned char *)&w, 1);
}
static void title(Window w) {
    XTextProperty text{};
    string name;
    if (XGetTextProperty(dpy, w, &text, atom("_NET_WM_NAME")) && text.value)
        name = (char *)text.value;
    else if (char *old = nullptr; XFetchName(dpy, w, &old) && old) {
        name = old;
        XFree(old);
    }
    if (text.value)
        XFree(text.value);
    std::erase_if(name, [](unsigned char c) { return c < 32; });
    printf("title %s\n", name.substr(0, 200).c_str());
}
static void manage(Window w) {
    if (find(w)) {
        XMapWindow(dpy, w);
        return focus(w);
    }
    XWindowAttributes at{};
    if (!XGetWindowAttributes(dpy, w, &at) || at.override_redirect)
        return;
    Client c{w};
    c.w = at.width;
    c.h = at.height;
    readHints(c);
    Window owner = None;
    c.dialog = XGetTransientForHint(dpy, w, &owner) && owner != None;
    Atom type;
    int format;
    unsigned long n = 0, left;
    unsigned char *data = nullptr;
    if (XGetWindowProperty(dpy, w, atom("_NET_WM_WINDOW_TYPE"), 0, 8, False, XA_ATOM, &type, &format, &n, &left, &data) == Success && data) {
        for (unsigned long i = 0; i < n; ++i)
            for (auto kind : {"DIALOG", "UTILITY", "SPLASH", "TOOLBAR", "MENU"})
                c.dialog |= ((Atom *)data)[i] == atom((string("_NET_WM_WINDOW_TYPE_") + kind).c_str());
        XFree(data);
    }
    const bool first = clients.empty();
    clients.push_back(c);
    XSelectInput(dpy, w, PropertyChangeMask);
    XSetWindowBorderWidth(dpy, w, 0);
    long state[] = {NormalState, None}, frame[] = {0, 0, 0, 0};
    XChangeProperty(dpy, w, atom("WM_STATE"), atom("WM_STATE"), 32, PropModeReplace, (unsigned char *)state, 2);
    XChangeProperty(dpy, w, atom("_NET_FRAME_EXTENTS"), XA_CARDINAL, 32, PropModeReplace, (unsigned char *)frame, 4);
    if (!c.dialog && !natural) {
        Atom full[] = {atom("_NET_WM_STATE_MAXIMIZED_VERT"), atom("_NET_WM_STATE_MAXIMIZED_HORZ")};
        XChangeProperty(dpy, w, atom("_NET_WM_STATE"), XA_ATOM, 32, PropModeReplace, (unsigned char *)full, 2);
    }
    layout();
    XMapWindow(dpy, w);
    XSync(dpy, False);
    focus(w);
    if (first)
        puts("window");
    title(w);
}
static void forget(Window w) {
    const auto before = clients.size();
    std::erase_if(clients, [&](auto &c) { return c.id == w; });
    if (clients.size() == before)
        return;
    if (clients.empty())
        puts("empty");
    else {
        layout();
        focus(clients.back().id);
    }
    dirty = true;
}

// Screen ----------------------------------------------------------------------
static bool capture(const string &path) {
    // Plain requests: shared memory cannot cross the sandboxes, and the server has it turned off.
    auto image = XGetImage(dpy, root, 0, 0, screenW, screenH, AllPlanes, ZPixmap);
    if (!image)
        return false;
    // "CLKRAW1", width, height, then tightly packed BGRX rows. The reader is on the same computer.
    const int fd = open((path + ".part").c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        XDestroyImage(image);
        return false;
    }
    struct {
        char magic[8];
        uint32_t w, h;
    } head{{'C', 'L', 'K', 'R', 'A', 'W', '1', 0}, uint32_t(screenW), uint32_t(screenH)};
    bool ok = write(fd, &head, sizeof head) == sizeof head;
    const size_t size = size_t(screenW) * screenH * 4;
    for (size_t at = 0; ok && at < size;) {
        auto n = write(fd, image->data + at, size - at);
        ok = n > 0;
        at += ok ? n : 0;
    }
    close(fd);
    XDestroyImage(image);
    return ok && !rename((path + ".part").c_str(), path.c_str());
}

// Keyboard --------------------------------------------------------------------
static std::map<KeySym, KeyCode> spare; // Characters missing from the layout borrow unused keys.
static std::vector<KeyCode> unused;
static size_t borrowed = 0;
static std::map<string, KeyCode> held;
static KeyCode codeFor(KeySym sym, bool plain) {
    if (plain)
        if (auto code = XKeysymToKeycode(dpy, sym))
            return code;
    if (auto it = spare.find(sym); it != spare.end())
        return it->second;
    if (unused.empty())
        return 0;
    auto code = unused[borrowed++ % unused.size()];
    std::erase_if(spare, [&](auto &v) { return v.second == code; });
    KeySym both[] = {sym, sym};
    XChangeKeyboardMapping(dpy, code, 2, both, 1);
    XSync(dpy, False);
    usleep(30000); // Toolkits reread the layout before the key arrives.
    return spare[sym] = code;
}
static void release(const string &id) {
    if (auto it = held.find(id); it != held.end()) {
        XTestFakeKeyEvent(dpy, it->second, False, CurrentTime);
        held.erase(it);
    }
}
static void press(const string &id, KeyCode code) {
    if (!code)
        return;
    release(id);
    XTestFakeKeyEvent(dpy, code, True, CurrentTime);
    held[id] = code;
}
static void character(const string &id, unsigned long ch) {
    const bool shift = held.contains("Shift");
    KeySym sym = ch == '\n' || ch == '\r' ? XK_Return : ch == '\t' ? XK_Tab : ch < 256 ? ch : 0x1000000 | ch;
    const bool lower = ch >= 'a' && ch <= 'z', upper = ch >= 'A' && ch <= 'Z', digit = ch >= '0' && ch <= '9';
    const bool plain = ch <= 32 || ((lower || digit) && !shift) || (upper && shift);
    auto code = codeFor(upper && plain ? sym + 32 : sym, plain);
    press(id, code);
}
static void clicked(int x, int y) {
    Window r, child = None;
    int rx, ry, wx, wy;
    unsigned mask;
    XTestFakeMotionEvent(dpy, -1, x, y, CurrentTime);
    XSync(dpy, False);
    if (XQueryPointer(dpy, root, &r, &child, &rx, &ry, &wx, &wy, &mask) && find(child) && clients.back().id != child)
        focus(child); // Menus are not clients, so they keep the focus where it is.
}

int main(int argc, char **argv) {
    if (argc < 2 || !(dpy = XOpenDisplay(nullptr)))
        return 1;
    setvbuf(stdout, nullptr, _IOLBF, 0);
    const string prefix = argv[1];
    root = DefaultRootWindow(dpy);
    XSetErrorHandler([](Display *, XErrorEvent *) { return 0; }); // Windows may vanish at any time.
    maxW = DisplayWidth(dpy, DefaultScreen(dpy));
    maxH = DisplayHeight(dpy, DefaultScreen(dpy));
    screenW = maxW;
    screenH = maxH;
    int event, error, major, minor;
    if (!XDamageQueryExtension(dpy, &event, &error) || !XTestQueryExtension(dpy, &major, &minor, &major, &minor))
        return 1;
    XSetWindowBackground(dpy, root, 0x11131f);
    XClearWindow(dpy, root);
    XSelectInput(dpy, root, SubstructureRedirectMask | SubstructureNotifyMask);
    const auto damage = XDamageCreate(dpy, root, XDamageReportNonEmpty);
    auto check = XCreateSimpleWindow(dpy, root, -10, -10, 1, 1, 0, 0, 0);
    for (auto w : {root, check})
        XChangeProperty(dpy, w, atom("_NET_SUPPORTING_WM_CHECK"), XA_WINDOW, 32, PropModeReplace, (unsigned char *)&check, 1);
    XChangeProperty(dpy, check, atom("_NET_WM_NAME"), atom("UTF8_STRING"), 8, PropModeReplace, (const unsigned char *)"Clanker preview", 15);
    std::vector<Atom> supported;
    for (auto name : {"_NET_SUPPORTING_WM_CHECK", "_NET_ACTIVE_WINDOW", "_NET_WM_NAME", "_NET_WM_STATE", "_NET_WM_STATE_MAXIMIZED_VERT",
                      "_NET_WM_STATE_MAXIMIZED_HORZ", "_NET_WM_STATE_FULLSCREEN", "_NET_WORKAREA", "_NET_FRAME_EXTENTS",
                      "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DIALOG", "_NET_WM_WINDOW_TYPE_NORMAL"})
        supported.push_back(atom(name));
    XChangeProperty(dpy, root, atom("_NET_SUPPORTED"), XA_ATOM, 32, PropModeReplace, (unsigned char *)supported.data(), int(supported.size()));
    int low, high, per;
    XDisplayKeycodes(dpy, &low, &high);
    if (auto map = XGetKeyboardMapping(dpy, low, high - low + 1, &per)) {
        for (int k = low; k <= high; ++k)
            if (std::all_of(map + (k - low) * per, map + (k - low + 1) * per, [](KeySym v) { return v == NoSymbol; }))
                unused.push_back(k);
        XFree(map);
    }
    XSync(dpy, False);
    puts("ready");

    string input;
    bool paused = false, waiting = false, sized = false;
    double last = 0;
    unsigned long count = 0;
    auto run = [&](const string &line) {
        std::istringstream in(line);
        string op, id;
        in >> op;
        auto at = [&](int &x, int &y) {
            double u = 0, v = 0;
            in >> u >> v;
            x = std::clamp(int(u * screenW / viewW), 0, screenW - 1);
            y = std::clamp(int(v * screenH / viewH), 0, screenH - 1);
        };
        int x, y;
        if (op == "size") {
            int w = 0, h = 0, keep = 0;
            in >> w >> h >> keep;
            viewW = std::clamp(w, 160, maxW);
            viewH = std::clamp(h, 120, maxH);
            natural = keep;
            sized = true;
            layout();
        } else if (op == "move") {
            at(x, y);
            XTestFakeMotionEvent(dpy, -1, x, y, CurrentTime);
        } else if (op == "button") {
            int button = 0, down = 0;
            in >> button >> down;
            at(x, y);
            if (button < 1 || button > 3)
                return;
            if (down)
                clicked(x, y);
            XTestFakeButtonEvent(dpy, button, down, CurrentTime);
        } else if (op == "wheel") {
            int dx = 0, dy = 0;
            in >> dx >> dy;
            at(x, y);
            XTestFakeMotionEvent(dpy, -1, x, y, CurrentTime);
            for (auto [n, less, more] : {std::array{dy, 4, 5}, std::array{dx, 6, 7}})
                for (int i = 0; i < std::min(std::abs(n), 20); ++i) {
                    XTestFakeButtonEvent(dpy, n < 0 ? less : more, True, CurrentTime);
                    XTestFakeButtonEvent(dpy, n < 0 ? less : more, False, CurrentTime);
                }
        } else if (op == "key") {
            string name;
            in >> id >> name;
            if (auto sym = XStringToKeysym(name.c_str()); sym != NoSymbol)
                press(id, codeFor(sym, true));
        } else if (op == "char") {
            unsigned long ch = 0;
            in >> id >> ch;
            if (ch)
                character(id, ch);
        } else if (op == "up") {
            in >> id;
            release(id);
        } else if (op == "blur") {
            while (!held.empty())
                release(held.begin()->first);
        } else if (op == "pause") {
            in >> paused;
            dirty = true;
        } else if (op == "ack") {
            waiting = false;
        } else if (op == "close" && !clients.empty()) {
            auto w = clients.back().id;
            if (protocol(w, atom("WM_DELETE_WINDOW")))
                tell(w, atom("WM_DELETE_WINDOW"));
        }
    };
    for (;;) {
        while (XPending(dpy)) {
            XEvent e;
            XNextEvent(dpy, &e);
            if (e.type == event + XDamageNotify) {
                XDamageSubtract(dpy, damage, None, None);
                dirty = true;
            } else if (e.type == MapRequest)
                manage(e.xmaprequest.window);
            else if (e.type == ConfigureRequest) {
                auto &q = e.xconfigurerequest;
                if (auto c = find(q.window)) {
                    if (q.value_mask & CWWidth) c->w = q.width;
                    if (q.value_mask & CWHeight) c->h = q.height;
                    if (c->dialog || natural) layout();
                    else place(*c);
                } else {
                    XWindowChanges v{q.x, q.y, q.width, q.height, q.border_width, q.above, q.detail};
                    XConfigureWindow(dpy, q.window, q.value_mask, &v);
                }
            } else if (e.type == UnmapNotify)
                forget(e.xunmap.window);
            else if (e.type == DestroyNotify)
                forget(e.xdestroywindow.window);
            else if (e.type == PropertyNotify) {
                if (auto c = find(e.xproperty.window)) {
                    if (e.xproperty.atom == XA_WM_NORMAL_HINTS) {
                        auto old = *c;
                        readHints(*c);
                        if (old.minW != c->minW || old.minH != c->minH || old.maxW != c->maxW || old.maxH != c->maxH)
                            layout();
                    } else if (e.xproperty.atom == atom("_NET_WM_NAME"))
                        title(c->id);
                }
            } else if (e.type == ClientMessage && e.xclient.message_type == atom("_NET_ACTIVE_WINDOW"))
                focus(e.xclient.window);
        }
        const double wait = last + 1. / 30 - now();
        if (dirty && sized && !paused && !waiting && wait <= 0) {
            dirty = false;
            last = now();
            const string path = prefix + std::to_string(++count) + ".raw";
            if (capture(path)) {
                waiting = true;
                printf("frame %s\n", path.c_str());
            }
        }
        XFlush(dpy);
        pollfd fds[] = {{0, POLLIN, 0}, {ConnectionNumber(dpy), POLLIN, 0}};
        if (XPending(dpy))
            continue;
        poll(fds, 2, dirty && sized && !paused && !waiting ? std::max(1, int(wait * 1000)) : 1000);
        if (fds[1].revents & (POLLHUP | POLLERR))
            return 0;
        if (fds[0].revents) {
            char data[4096];
            auto n = read(0, data, sizeof data);
            if (n <= 0)
                return 0;
            input.append(data, n);
            for (size_t p; (p = input.find('\n')) != string::npos;) {
                run(input.substr(0, p));
                input.erase(0, p + 1);
            }
        }
    }
}
