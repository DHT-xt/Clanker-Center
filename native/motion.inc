// Hover never switches on or off in one frame: every control warms up and cools down. Included in Native.
struct Heat {
    float v = 0;
    Uint64 seen = 0;
};
std::map<std::array<int, 4>, Heat> heats;
float frameTime = 0; // Seconds since the previous frame
Uint64 lastFrame = 0;
bool easing = false; // Something is still on its way, so another frame is needed.
float lightX = -1, lightY = -1, lightOn = 0; // The pointer's glow glides after the pointer.
void beginMotion() {
    const auto now = tick();
    frameTime = lastFrame && now > lastFrame ? std::min<Uint64>(now - lastFrame, 60) / 1000.f : 0;
    lastFrame = now;
    easing = false;
    std::erase_if(heats, [&](auto &h) { return h.second.seen + 2 < frame; });
    const bool present = mx >= 0 && my >= 0;
    if (present && lightOn < .02f)
        lightX = mx, lightY = my;
    if (present) {
        const float k = 1 - std::exp(-frameTime / .07f), dx = mx - lightX, dy = my - lightY;
        lightX += dx * k;
        lightY += dy * k;
        easing |= std::abs(dx) + std::abs(dy) > 1.5f;
    }
    lightOn += ((present ? 1.f : 0.f) - lightOn) * (1 - std::exp(-frameTime / .12f));
    if (std::abs(lightOn - present) < .02f)
        lightOn = present;
    else
        easing = true;
}
float warmth(Box b, bool on) {
    if (drawingBackdrop)
        return 0; // Whatever lies behind a menu or dialog is still at once.
    auto &h = heats[{b.x, b.y, b.w, b.h}];
    if (h.seen == frame)
        return h.v;
    if (h.seen + 1 != frame)
        h.v = 0;
    h.seen = frame;
    const float target = on ? 1.f : 0.f;
    h.v += (target - h.v) * (1 - std::exp(-frameTime / (on ? .055f : .1f)));
    if (std::abs(target - h.v) < .02f)
        h.v = target;
    else
        easing = true;
    return h.v;
}
static Color blend(Color a, Color b, float k) {
    auto mix = [&](int shift) { return Color(std::lround(((a >> shift) & 255) * (1 - k) + ((b >> shift) & 255) * k)) << shift; };
    return mix(16) | mix(8) | mix(0);
}
// Highlight of a list row or a bare icon: nothing at rest, no shadow over its neighbours.
void glow(Box b, int k, bool over, bool down = false) {
    const float h = warmth(b, over);
    if (h <= .01f)
        return;
    if (ascii())
        softGlow(b, k, h, down);
    else
        glass.draw(r, b, float(k), Glass::Clear, nullptr, s.w, s.h, lightX, lightY, lightOn, 1, down, h);
}
// "Add" buttons fill up solid, so they never look see-through over a list.
void addButton(Box b, int action, bool enabled, Box clip, bool bare) {
    const bool over = enabled && hit(overlap(b, clip), action), down = pressed == action;
    const float h = warmth(b, over);
    if (!bare)
        surface(b, b.h / 2, Glass::Clear, false);
    if (h > .01f) {
        if (ascii())
            softShape(b, b.h * .5f, down ? 0xb8b8bc : 0xf4f4f6, down ? 0x9a9aa0 : 0xc6c6cb, h);
        else
            glass.draw(r, b, b.h * .5f, Glass::Ice, nullptr, s.w, s.h, lightX, lightY, lightOn, 0, down, h);
    }
    const int size = bare ? 14 : 18;
    icon("plus", b.x + (b.w - size) / 2, b.y + (b.h - size) / 2, size, blend(!enabled ? dim : bare ? dim : ice, 0x14142a, h));
}
