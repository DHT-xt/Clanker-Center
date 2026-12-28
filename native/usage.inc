// The Usage page: what the Control UI's own Usage page reports, from the same Gateway numbers (gateway/usage.mjs). Included in Native.
static constexpr int UsagePage = 8;
struct UsageState {
    Json_t data, detail; // The last complete report; it stays while a newer one loads.
    string range = "30d", query, creator, creatorName, sort = "cost", open, error, saved;
    std::set<string> days;
    bool cost = true, loading = false, ascending = false, utc = false, family = false, cumulative = false, everyTool = false, exporting = false;
    int split = 1, offset = 0, scroll = 0, most = 0; // Split: total, by type, by provider
    Uint64 asked = 0, savedAt = 0;
} use;
std::vector<string> hitUsage; // What each numbered target stands for
Box usageBox{};
string usageHint;
int usageHintX = 0, usageHintY = 0;
using Row = Json_t;

static string shortCount(double n) {
    char out[32];
    const double a = std::abs(n);
    if (a >= 1e9) snprintf(out, sizeof out, "%.2fB", n / 1e9);
    else if (a >= 1e6) snprintf(out, sizeof out, a >= 1e8 ? "%.0fM" : "%.1fM", n / 1e6);
    else if (a >= 1e3) snprintf(out, sizeof out, a >= 1e5 ? "%.0fk" : "%.1fk", n / 1e3);
    else snprintf(out, sizeof out, "%.0f", n);
    return out;
}
static string money(double n) {
    char out[32];
    snprintf(out, sizeof out, n > 0 && n < .01 ? "<$0.01" : n < 1000 ? "$%.2f" : "$%.0f", n);
    return out;
}
static string plural(long long n, const string &one) { return counted(n) + ' ' + one + (n == 1 ? "" : "s"); }
static string percent(double n, int digits = 1) {
    char out[32];
    snprintf(out, sizeof out, "%.*f%%", digits, n * 100);
    return out;
}
static string span(double ms) {
    const long long m = std::llround(ms / 60000);
    return m < 1 ? to_string(std::llround(ms / 1000)) + "s" : m < 60 ? to_string(m) + "m" : m < 2880 ? to_string(m / 60) + "h " + to_string(m % 60) + "m" : to_string(m / 1440) + "d " + to_string(m / 60 % 24) + "h";
}
static string dayName(const string &date, bool week = false) { // "Dec 28", or "Mon, Dec 28"
    static const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"}, *names[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    if (date.size() < 10) return date;
    const int y = atoi(date.c_str()), m = std::clamp(atoi(date.c_str() + 5), 1, 12), d = atoi(date.c_str() + 8);
    return (week ? string(names[SDL_GetDayOfWeek(y, m, d)]) + ", " : "") + months[m - 1] + " " + to_string(d);
}
static string clockTime(long long ms) {
    const std::time_t t = ms / 1000;
    char out[64];
    std::strftime(out, sizeof out, "%b %e, %H:%M", std::localtime(&t));
    return out;
}
double amount(const Json_t &v) const { return v.value(use.cost ? "cost" : "tokens", 0.); }
string amountText(double n) const { return use.cost ? money(n) : shortCount(n) + " tokens"; }

void askUsage(bool force = false) {
    use.loading = true;
    use.asked = SDL_GetTicks();
    chat.request({{"op", "usage"}, {"range", use.range}, {"days", use.days}, {"query", use.query}, {"creator", use.creator}, {"sort", use.sort}, {"ascending", use.ascending}, {"offset", use.offset}, {"utc", use.utc}, {"family", use.family}, {"force", force}});
}
void askUsageDetail() {
    use.detail = nullptr;
    chat.request({{"op", "usage-session"}, {"key", use.open}, {"range", use.range}, {"days", use.days}, {"utc", use.utc}, {"family", use.family}});
}
void usageEvent(const Json_t &e) {
    const string type = e.at("type");
    if (type == "usage") {
        use.data = e;
        use.loading = false;
        use.error.clear();
        if (!use.open.empty() && use.detail.is_null()) askUsageDetail();
    } else if (type == "usage-error") {
        use.loading = false;
        use.error = e.value("text", string{"Usage could not be loaded."});
    } else if (type == "usage-session") {
        if (e.value("key", string{}) == use.open) use.detail = e;
    } else if (type == "usage-saved") {
        use.exporting = false;
        const string path = e.at("path");
        use.saved = path.empty() ? "Not exported. " + e.value("text", string{}) : "Saved " + path;
        use.savedAt = SDL_GetTicks();
    }
}
void pollUsage() {
    chat.usage = [this](const Json_t &e) { usageEvent(e); };
    if (!s.live || s.page != UsagePage || !chat.online) return;
    const auto now = SDL_GetTicks();
    const bool partial = use.data.is_object() && use.data.value("partial", false);
    if (use.loading ? now - use.asked > 70000 : !use.asked || now - use.asked > (partial ? 4000u : 60000u)) askUsage();
}
// Colours --------------------------------------------------------------------
Color usageTone(int i) const { // Output, input, cache write, cache read; then further providers
    static constexpr Color pso[] = {0xe9e7ff, 0x9a93f0, 0x6660c4, 0x3f3b86, 0xf0c9e4, 0x8fd3e8}, jup[] = {0xffb6d7, 0x7fe9dc, 0xb794f6, 0x4f7f9c, 0xf7d08a, 0x8fb4ff}, void_[] = {0xf6f6f8, 0xb4b4ba, 0x7c7c83, 0x4a4a50, 0xd4d4d8, 0x94949a};
    return (ascii() ? void_ : jupiter() ? jup : pso)[i % 6];
}
// A filled stretch of a chart. ASCII Void prints it with a character of its own per series.
void ink4(Box b, int tone, float light = 1) {
    if (b.w < 1 || b.h < 1) return;
    if (!ascii()) return rect(b, usageTone(tone), 0, int(255 * std::min(1.f, light)));
    static constexpr char marks[] = "#=+:%-";
    const auto &g = sheet(8);
    rect(b, usageTone(tone), 0, int(46 * light));
    const int cols = std::max(1, int(b.w * scale / g.w)), rows = std::max(1, int(std::lround(b.h * scale / g.h)));
    if (b.h * scale < g.h * .6f) return rect(b, usageTone(tone), 0, int(190 * light));
    const float left = b.x * scale + (b.w * scale - cols * g.w) * .5f, step = b.h * scale / rows;
    for (int row = 0; row < rows; ++row)
        for (int col = 0; col < cols; ++col) put(g, marks[tone % 6], left + col * g.w, b.y * scale + row * step + (step - g.h) * .5f, (.95f - .13f * (tone % 4)) * light);
    flush(g);
}
void usageBar(Box b, float part, int tone = 1) { // One thin horizontal share
    rect(b, ice, ascii() ? 0 : b.h / 2, 26);
    const int w = std::max(part > 0 ? 3 : 0, int(b.w * std::clamp(part, 0.f, 1.f)));
    if (!w) return;
    if (ascii()) {
        const auto &g = sheet(8);
        for (float x = b.x * scale; x < (b.x + w) * scale - g.w * .4f; x += g.w) put(g, '=', x, (b.y + b.h * .5f) * scale - g.h * .5f, .85f);
        return flush(g);
    }
    rect({b.x, b.y, w, b.h}, usageTone(tone), b.h / 2);
}
// Pieces ---------------------------------------------------------------------
bool usageHit(Box b, const string &what) {
    hitUsage.push_back(what);
    const Box seen = overlap(b, usageBox);
    return seen.w > 0 && seen.h > 0 && hit(seen, UsageItem + int(hitUsage.size()) - 1);
}
int usageDown() const { return UsageItem + int(hitUsage.size()) - 1; }
void usageTip(Box b, const string &what) {
    if (overlap(b, usageBox).has(mx, my) && !drawingBackdrop) usageHint = what, usageHintX = mx, usageHintY = my;
}
bool shows(Box b) const { return b.y < usageBox.y + usageBox.h && b.y + b.h > usageBox.y; }
void usageCard(Box b, const string &title, const string &side = {}) {
    surface(b, 20, Glass::Smoke);
    text(title, b.x + 18, b.y + 23, 14, fg, true);
    if (!side.empty()) text(fit(side, b.w - measure(title, 14, 1) - 54, 12), b.x + b.w - 18, b.y + 23, 12, dim, 0, 1);
}
int usageChip(int x, int y, const string &label, const string &what, bool on) { // Returns the next x.
    const int w = measure(label, 12, on) + 24;
    const Box b{x, y, w, 30};
    hitUsage.push_back(what);
    const bool over = hit(b, UsageItem + int(hitUsage.size()) - 1);
    on ? surface(b, 14, Glass::Selected, over, pressed == usageDown()) : glow(b, 14, over, pressed == usageDown());
    text(label, x + w / 2, y + 15, 12, on || over ? fg : dim, on, 2);
    return x + w + 4;
}
void usageTop(int x, int w) { // Always in view: range, measure, split, refresh and export
    int at = x;
    for (auto [label, id] : {std::pair{"Today", "today"}, {"7d", "7d"}, {"30d", "30d"}, {"90d", "90d"}, {"1y", "1y"}, {"All", "all"}}) at = usageChip(at, 86, label, string("range\n") + id, use.range == id);
    at += 14;
    at = usageChip(at, 86, "Cost", "cost", use.cost);
    at = usageChip(at, 86, "Tokens", "tokens", !use.cost);
    at += 14;
    const char *splits[] = {"Total", "By type", "By provider"};
    if (w > 860)
        for (int i = 0; i < 3; ++i) at = usageChip(at, 86, splits[i], "split\n" + to_string(i), use.split == i);
    int right = x + w;
    for (auto [label, id, on] : {std::tuple{use.loading ? "Loading…" : "Refresh", "refresh", false}, {use.exporting ? "Exporting…" : "JSON", "export\njson", false}, {"Daily CSV", "export\ndaily", false}, {"Sessions CSV", "export\nsessions", false}}) {
        const int width = measure(label, 12) + 24;
        if (right - width < at + 10) break;
        right -= width + 4;
        usageChip(right, 86, label, id, on);
    }
    // What narrows the report, each with a way out
    at = x;
    if (use.days.empty() && use.query.empty() && use.creator.empty()) {
        string line = use.data.is_object() ? dayName(use.data.value("daily", Json_t::array()).empty() ? use.data.value("start", string{}) : use.data["daily"][0].value("date", string{})) + "  -  " + dayName(use.data.value("end", string{})) : "";
        if (!use.saved.empty() && SDL_GetTicks() - use.savedAt < 9000) line = use.saved;
        else if (!use.error.empty()) line = use.error;
        else if (use.data.is_object() && use.data.value("partial", false)) line += "   ·   Some usage is still being summarized. Totals update by themselves.";
        else line += "   ·   Click a day, model, provider or tool to look at it alone.";
        text(fit(line, w, 12), x + 4, 132, 12, use.error.empty() ? dim : accent);
        return;
    }
    text("Showing", at + 4, 132, 12, dim);
    at += measure("Showing", 12) + 14;
    if (!use.days.empty()) at = usageChip(at, 117, use.days.size() == 1 ? dayName(*use.days.begin(), true) + "  x" : to_string(use.days.size()) + " days  x", "days\n", true);
    if (!use.creator.empty()) at = usageChip(at, 117, "Started by " + use.creatorName + "  x", "creator\n", true);
    for (size_t from = 0; from < use.query.size();) {
        const size_t end = std::min(use.query.find(' ', from), use.query.size());
        const string term = use.query.substr(from, end - from);
        if (!term.empty()) at = usageChip(at, 117, term + "  x", "query\n" + term, true);
        from = end + 1;
    }
    usageChip(at, 117, "Clear all", "clear", false);
    if (use.data.is_object()) text(to_string(use.data.value("matching", 0)) + " sessions match", x + w - 6, 132, 12, dim, 0, 1);
}
int plansCard(int x, int y, int w) {
    const auto &plans = use.data["plans"];
    if (plans.empty()) return 0;
    const int n = plans.size(), cols = std::clamp(w / 330, 1, std::max(1, n)), each = (w - 14 * (cols - 1)) / cols;
    int tall = 0;
    for (auto &p : plans) tall = std::max(tall, 56 + int(p["windows"].size()) * 44 + int(p["billing"].size()) * 24 + (p["error"].get<string>().empty() ? 0 : 24));
    for (int i = 0; i < n; ++i) {
        const auto &p = plans[i];
        const Box b{x + i % cols * (each + 14), y + i / cols * (tall + 14), each, tall};
        if (!shows(b)) continue;
        usageCard(b, p["name"], {});
        if (string plan = p["plan"]; !plan.empty()) {
            plan[0] = std::toupper((unsigned char)plan[0]);
            const int pw = measure(plan, 11, 1) + 18;
            rect({b.x + b.w - 18 - pw, b.y + 13, pw, 20}, ice, 10, 40);
            text(plan, b.x + b.w - 18 - pw / 2, b.y + 23, 11, ice, true, 2);
        }
        int cy = b.y + 54;
        for (auto &v : p["windows"]) {
            const int left = v["left"];
            const Color c = left <= 10 ? 0xff8f86 : left <= 25 ? 0xffc48a : fg; // Same limits as OpenClaw
            const string label = v["label"];
            text(label == "5h" ? "5 hours" : label, b.x + 18, cy, 12, dim);
            text(to_string(left) + "% left", b.x + 92, cy, 13, c, true);
            if (const long long at = v["reset"]; at > Conversations::now()) text(fit("Resets " + clockTime(at) + "  (" + span(at - Conversations::now()) + ")", b.w - 190, 11), b.x + b.w - 18, cy, 11, dim, 0, 1);
            const Box bar{b.x + 18, cy + 14, b.w - 36, 7};
            usageBar(bar, left / 100.f, 1);
            if (left <= 25 && !ascii()) rect({bar.x, bar.y, std::max(3, bar.w * left / 100), bar.h}, c, 3);
            cy += 44;
        }
        for (auto &v : p["billing"]) {
            const string kind = v["kind"], unit = v["unit"];
            text(kind == "budget" ? "Budget" : kind == "spend" ? "Usage" : "Balance", b.x + 18, cy, 12, dim);
            const double sum = v["amount"], limit = v["limit"];
            const auto show = [&](double n) { return unit == "USD" ? money(n) : shortCount(n) + " " + unit; };
            text(show(sum) + (limit > 0 ? " / " + show(limit) : ""), b.x + b.w - 18, cy, 12, fg, true, 1);
            cy += 24;
        }
        if (string error = p["error"]; !error.empty()) text(fit(error, b.w - 36, 12), b.x + 18, cy, 12, accent);
    }
    return ((n + cols - 1) / cols) * (tall + 14);
}
// Who used the most: the people and agents that started the work, and the agents that did it.
int whoCards(int x, int y, int w) {
    const auto &l = use.data["lists"];
    const bool two = w > 860;
    const int each = two ? (w - 14) / 2 : w;
    auto card = [&](Box b, const string &title, const string &note, const Json_t &rows, bool people) {
        const int tall = 58 + std::max<int>(1, rows.size()) * 66;
        b.h = std::max(b.h, tall);
        if (!shows(b)) return b.h;
        surface(b, 22, Glass::Smoke);
        text(title, b.x + 20, b.y + 25, 17, fg, true);
        text(fit(note, b.w - measure(title, 17, 1) - 60, 12), b.x + b.w - 20, b.y + 26, 12, dim, 0, 1);
        if (rows.empty()) return text("No usage in this date range.", b.x + 20, b.y + 76, 13, dim), b.h;
        double sum = 0, top = 0;
        for (auto &v : rows) sum += amount(v), top = std::max(top, amount(v));
        int cy = b.y + 82;
        for (auto &v : rows) {
            const Box row{b.x + 8, cy - 31, b.w - 16, 62};
            const string name = v["name"], face = v["face"], id = v.value("id", string{});
            const bool on = people ? use.creator == id : use.query.contains(v["query"].get<string>()), over = usageHit(row, people ? "creator\n" + id + '\n' + name : "query\n" + v["query"].get<string>());
            on ? surface(row, 18, Glass::Selected, over) : glow(row, 18, over, pressed == usageDown());
            portrait(face, row.x + 10, cy - 23, 46, name);
            const int left = row.x + 70, right = row.x + row.w - 14;
            text(amountText(amount(v)), right, cy - 14, 17, fg, true, 1);
            text(fit(name, right - left - 130, 15, true), left, cy - 14, 15, fg, true);
            usageBar({left, cy + 2, right - left, 8}, top ? amount(v) / top : 0, 1);
            const string more = use.cost ? shortCount(v["tokens"].get<double>()) + " tokens" : money(v["cost"]);
            text(sum ? percent(amount(v) / sum) : "0%", right, cy + 21, 12, ice, 0, 1);
            text(fit(people ? (v["kind"].get<string>().empty() ? "" : v["kind"].get<string>() + "  ·  ") + plural(v["count"].get<long long>(), "session") + "  ·  " + more : more, right - left - 70, 12), left, cy + 21, 12, dim);
            cy += 66;
        }
        return b.h;
    };
    const auto rowsOf = [&](const char *key) { return std::max<int>(1, l[key].size()); };
    const int tall = two ? 58 + std::max(rowsOf("creators"), rowsOf("agents")) * 66 : 0;
    int used = card({x, y, each, tall}, "Who used the most", "By who started the session", l["creators"], true) + 14;
    if (two) card({x + each + 14, y, w - each - 14, tall}, "By agent", "By who did the work", l["agents"], false);
    else used += card({x, y + used, each, 0}, "By agent", "By who did the work", l["agents"], false) + 14;
    return used;
}
int modelsCard(int x, int y, int w) {
    const auto &models = use.data["models"], &idle = use.data["idle"];
    std::vector<string> rest;
    if (!idle.empty()) {
        string all = "Not used in this period: ";
        for (size_t i = 0; i < idle.size(); ++i) all += (i ? ", " : "") + idle[i].get<string>();
        for (auto &l : wrap(all, w - 40, 12)) rest.push_back(all.substr(l.start, l.end - l.start));
    }
    const int tall = 50 + std::max<int>(1, models.size()) * 38 + int(rest.size()) * 18 + (rest.empty() ? 6 : 16);
    const Box b{x, y, w, tall};
    if (!shows(b)) return tall + 14;
    usageCard(b, "Your models", to_string(models.size()) + " used of " + to_string(models.size() + idle.size()));
    double top = 0, sum = 0;
    for (auto &m : models) top = std::max(top, amount(m)), sum += amount(m);
    const int name = std::clamp(w * 26 / 100, 150, 280), numbers = w > 760 ? 330 : 190;
    int cy = b.y + 60;
    for (auto &m : models) {
        const Box row{b.x + 8, cy - 17, w - 16, 35};
        const string query = m["query"];
        const bool over = usageHit(row, "query\n" + query), on = use.query.contains(query);
        on ? surface(row, 11, Glass::Selected, over) : glow(row, 11, over, pressed == usageDown());
        text(fit(m["name"].get<string>(), name - 20, 13, true), b.x + 20, cy - 7, 13, fg, true);
        text(fit(m["provider"].get<string>(), name - 20, 11), b.x + 20, cy + 9, 11, dim);
        const int left = b.x + name + 8, right = b.x + w - 20;
        usageBar({left, cy - 3, right - numbers - left, 7}, top ? amount(m) / top : 0, 1);
        text(sum ? percent(amount(m) / sum) : "0%", right - numbers + 52, cy, 12, ice, 0, 1);
        if (numbers > 200) text(shortCount(m["count"].get<double>()) + " replies", right - 170, cy, 12, dim, 0, 1);
        text(shortCount(m["tokens"].get<double>()) + " tok", right - 72, cy, 12, use.cost ? dim : fg, !use.cost, 1);
        text(money(m["cost"]), right, cy, 13, use.cost ? fg : dim, use.cost, 1);
        cy += 38;
    }
    if (models.empty()) text("No model data yet.", b.x + 20, cy, 13, dim), cy += 38;
    cy -= 4;
    for (auto &line : rest) text(line, b.x + 20, cy + 6, 12, dim), cy += 18;
    return tall + 14;
}
int totalsStrip(int x, int y, int w) {
    const auto &d = use.data, &t = d["total"];
    const int each = (w - 28) / 3;
    struct Cell { string name, value, sub; };
    const double cost = t["cost"], tokens = t["tokens"];
    const Cell cells[] = {{"Estimated cost", money(cost), t["unpriced"].get<double>() > 0 ? "Some usage has no cost data" : "At API prices, not what your plans charge"},
                          {"Tokens", shortCount(tokens), counted(std::llround(tokens))},
                          {"Sessions", counted(d["sessions"].get<long long>()), "avg session " + span(d["average"])}};
    for (int i = 0; i < 3; ++i) {
        const Box b{x + i * (each + 14), y, each, 88};
        surface(b, 18, Glass::Smoke);
        text(cells[i].name, b.x + 18, b.y + 20, 12, dim);
        text(cells[i].value, b.x + 18, b.y + 46, 25, fg, true);
        text(fit(cells[i].sub, each - 36, 11), b.x + 18, b.y + 71, 11, dim);
    }
    return 102;
}
std::vector<std::pair<string, double>> parts4(const Json_t &v) const {
    if (use.cost) return {{"Output", v["outputCost"]}, {"Input", v["inputCost"]}, {"Cache write", v["writeCost"]}, {"Cache read", v["readCost"]}};
    return {{"Output", v["output"]}, {"Input", v["input"]}, {"Cache write", v["write"]}, {"Cache read", v["read"]}};
}
void dailyCard(Box b) {
    const auto &days = use.data["daily"];
    usageCard(b, use.cost ? "Daily cost" : "Daily token usage", use.days.empty() ? "Click days to select them" : to_string(use.days.size()) + " selected");
    double top = 0;
    for (auto &d : days) top = std::max(top, amount(d));
    std::vector<string> makers;
    for (auto &p : use.data["lists"]["providers"]) makers.push_back(p["name"]);
    // Legend
    int lx = b.x + 18;
    if (use.split) {
        std::vector<string> names = use.split == 1 ? std::vector<string>{"Output", "Input", "Cache write", "Cache read"} : makers;
        for (size_t i = 0; i < names.size() && i < 6; ++i) {
            ink4({lx, b.y + 44, 11, 11}, int(i));
            text(names[i], lx + 17, b.y + 50, 11, dim);
            lx += 34 + measure(names[i], 11);
        }
    }
    const Box plot{b.x + 62, b.y + 68, b.w - 82, b.h - 102};
    const int n = days.size();
    for (int i = 0; i <= 3; ++i) {
        const int gy = plot.y + plot.h - plot.h * i / 3;
        rect({plot.x, gy, plot.w, 1}, ice, 0, i ? 20 : 60);
        text(use.cost ? money(top * i / 3) : shortCount(top * i / 3), plot.x - 9, gy, 10, dim, 0, 1);
    }
    if (!n || top <= 0) return text("No usage in this date range.", plot.x + plot.w / 2, plot.y + plot.h / 2, 13, dim, 0, 2);
    const float step = plot.w / float(n);
    const int bar = std::clamp(int(step * .74f), 1, 46), every = std::max(1, int(std::ceil(n / std::max(1.f, plot.w / 62.f))));
    for (int i = 0; i < n; ++i) {
        const auto &d = days[i];
        const string date = d["date"];
        const int cx = plot.x + int(step * (i + .5f));
        const Box column{plot.x + int(step * i), plot.y - 6, std::max(1, int(step * (i + 1)) - int(step * i)), plot.h + 26};
        const bool over = usageHit(column, "day\n" + date), dimmed = !use.days.empty() && !use.days.contains(date);
        if (over) rect(column, ice, 0, 16);
        const float light = dimmed ? .28f : over ? 1.f : .9f;
        std::vector<std::pair<string, double>> parts;
        if (use.split == 1) parts = parts4(d);
        else if (use.split == 2)
            for (auto &m : makers) parts.push_back({m, d["by"].contains(m) ? amount(d["by"][m]) : 0});
        else parts = {{"Total", amount(d)}};
        double under = 0;
        for (int k = int(parts.size()) - 1; k >= 0; --k) { // Cache reads at the bottom
            const int y0 = plot.y + plot.h - int(std::lround(under / top * plot.h));
            under += parts[k].second;
            const int y1 = plot.y + plot.h - int(std::lround(under / top * plot.h));
            ink4({cx - bar / 2, y1, bar, y0 - y1}, use.split ? k : 1, light);
        }
        if (i % every == 0) text(dayName(date), cx, plot.y + plot.h + 15, 10, dim, 0, 2);
        if (over) {
            string tip = dayName(date, true) + "   " + money(d["cost"]) + "   " + shortCount(d["tokens"].get<double>()) + " tokens   " + to_string(d["messages"].get<int>()) + " messages";
            for (auto &[name, value] : parts)
                if (use.split && value > 0) tip += "\n" + name + "   " + amountText(value);
            usageTip(column, tip);
        }
    }
}
void typeCard(Box b) {
    const auto parts = parts4(use.data["total"]);
    double sum = 0;
    for (auto &[_, v] : parts) sum += v;
    usageCard(b, use.cost ? "Cost by type" : "Tokens by type", amountText(sum));
    int x = b.x + 18;
    const int wide = b.w - 36;
    for (int i = 0; i < 4; ++i) {
        const int w = sum ? int(parts[i].second / sum * wide) : 0;
        ink4({x, b.y + 48, w, 22}, i);
        x += w;
    }
    int y = b.y + 98;
    for (int i = 0; i < 4; ++i, y += (b.h - 104) / 4) {
        ink4({b.x + 18, y - 6, 12, 12}, i);
        text(parts[i].first, b.x + 40, y, 13, fg);
        text(amountText(parts[i].second), b.x + b.w - 80, y, 13, fg, true, 1);
        text(sum ? percent(parts[i].second / sum) : "0%", b.x + b.w - 18, y, 12, dim, 0, 1);
    }
}
int heatCard(int x, int y, int w) { // A year at a glance, for long ranges
    const auto &days = use.data["daily"];
    if (days.size() <= 62) return 0;
    const Box b{x, y, w, 184};
    if (!shows(b)) return b.h + 14;
    usageCard(b, "Activity", "Tokens per day");
    std::vector<double> some;
    for (auto &d : days) if (d["tokens"].get<double>() > 0) some.push_back(d["tokens"]);
    std::sort(some.begin(), some.end());
    auto at = [&](double q) { return some.empty() ? 0 : some[std::min(some.size() - 1, size_t(some.size() * q))]; };
    const double marks[] = {at(.25), at(.5), at(.75)};
    const string first = days[0]["date"];
    const int lead = SDL_GetDayOfWeek(atoi(first.c_str()), atoi(first.c_str() + 5), atoi(first.c_str() + 8)), weeks = (lead + int(days.size()) + 6) / 7;
    const int from = std::max(0, weeks - (w - 80) / 15), pitch = std::min(18, (w - 80) / std::max(1, weeks - from));
    string month;
    for (size_t i = 0; i < days.size(); ++i) {
        const int at = lead + int(i), column = at / 7 - from, row = at % 7;
        if (column < 0) continue;
        const string date = days[i]["date"];
        const double n = days[i]["tokens"];
        const int level = n <= 0 ? 0 : n < marks[0] ? 1 : n < marks[1] ? 2 : n < marks[2] ? 3 : 4;
        const Box cell{b.x + 56 + column * pitch, b.y + 58 + row * 15, std::min(12, pitch - 2), 12};
        if (ascii()) {
            const auto &g = sheet(9);
            put(g, " .+*#"[level], cell.x * scale, cell.y * scale, .4f + .15f * level);
            if (!level) put(g, '.', cell.x * scale, cell.y * scale, .14f);
        } else rect(cell, level ? usageTone(1) : ice, 3, level ? 60 + level * 48 : 16);
        if (cell.has(mx, my)) usageTip(cell, dayName(date, true) + "   " + shortCount(n) + " tokens   " + money(days[i]["cost"]));
        if (const string m = dayName(date).substr(0, 3); m != month && row == 0) text(month = m, cell.x, b.y + 46, 10, dim);
    }
    if (ascii()) flush(sheet(9));
    for (auto [row, name] : {std::pair{1, "Mon"}, {3, "Wed"}, {5, "Fri"}}) text(name, b.x + 18, b.y + 64 + row * 15, 10, dim);
    return b.h + 14;
}
void timeCard(Box b) {
    usageCard(b, "Activity by time");
    const string zone = use.utc ? "UTC" : "Local time";
    const Box swap{b.x + b.w - 30 - measure(zone, 12), b.y + 9, measure(zone, 12) + 22, 28};
    const bool turn = usageHit(swap, "zone");
    glow(swap, 12, turn, pressed == usageDown());
    text(zone, swap.x + swap.w / 2, b.y + 23, 12, turn ? fg : ice, 0, 2);
    if (turn) usageTip(swap, use.utc ? "Switch to local time" : "Switch to UTC");
    const auto &hours = use.data["hours"], &week = use.data["weekdays"];
    double top = 1, most = 1;
    for (auto &v : hours) top = std::max(top, v.get<double>());
    for (auto &v : week) most = std::max(most, v.get<double>());
    const int split = b.x + b.w * 72 / 100;
    const Box plot{b.x + 18, b.y + 48, split - b.x - 36, b.h - 78};
    for (int h = 0; h < 24; ++h) {
        const int w = plot.w / 24, x = plot.x + plot.w * h / 24, t = int(hours[h].get<double>() / top * plot.h);
        const Box column{x, plot.y, w, plot.h};
        rect({x + 1, plot.y + plot.h - 1, w - 2, 1}, ice, 0, 40);
        ink4({x + 2, plot.y + plot.h - t, w - 4, t}, 1, column.has(mx, my) ? 1.f : .85f);
        if (h % 3 == 0) text((h < 10 ? "0" : "") + to_string(h), x + w / 2, plot.y + plot.h + 13, 10, dim, 0, 2);
        usageTip(column, (h < 10 ? "0" : "") + to_string(h) + ":00   " + shortCount(hours[h].get<double>()) + " tokens");
    }
    static const char *names[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    const int each = (b.h - 62) / 7;
    for (int d = 0; d < 7; ++d) {
        const int cy = b.y + 54 + d * each;
        text(names[d], split + 6, cy, 11, dim);
        usageBar({split + 40, cy - 3, b.x + b.w - 116 - split, 7}, week[d].get<double>() / most, 1);
        text(shortCount(week[d].get<double>()), b.x + b.w - 18, cy, 11, dim, 0, 1);
    }
}
int figures(int x, int y, int w) {
    const auto &d = use.data;
    const double hit = d["hit"], wrong = d["errorRate"];
    struct Cell { string name, value, sub, tip; Color tone; };
    const Color good = 0xa9f0bf, warn = 0xffd08a, bad = 0xff9a90;
    const Cell cells[] = {
        {"Messages", counted(d["messages"].get<long long>()), counted(d["user"].get<long long>()) + " user  ·  " + counted(d["assistant"].get<long long>()) + " assistant", "", fg},
        {"Throughput", shortCount(d["perMinute"].get<double>()) + " tok/min", money(d["costPerMinute"]) + " / min", "Tokens per minute of recorded turn time.", fg},
        {"Tool calls", counted(d["calls"].get<long long>()), to_string(d["tools"].get<int>()) + " tools used", "", fg},
        {"Avg tokens / msg", shortCount(d["perMessage"].get<double>()), "Across " + counted(d["messages"].get<long long>()) + " messages", "", fg},
        {"Cache hit rate", percent(hit), shortCount(d["total"]["read"].get<double>()) + " cached  ·  " + shortCount(d["prompt"].get<double>()) + " prompt", "Cache reads ÷ (input + cache reads + cache writes).", d["prompt"].get<double>() <= 0 ? fg : hit > .6 ? good : hit > .3 ? warn : bad},
        {"Error rate", percent(wrong, 2), counted(d["errors"].get<long long>()) + " errors  ·  " + counted(d["results"].get<long long>()) + " tool results", "Errors ÷ total messages.", wrong > .05 ? bad : wrong > .01 ? warn : good}};
    const int cols = w > 1050 ? 6 : 3, each = (w - 12 * (cols - 1)) / cols;
    for (int i = 0; i < 6; ++i) {
        const Box b{x + i % cols * (each + 12), y + i / cols * 98, each, 86};
        if (!shows(b)) continue;
        surface(b, 16, Glass::Smoke);
        text(cells[i].name, b.x + 15, b.y + 19, 12, dim);
        text(fit(cells[i].value, each - 24, 20, true), b.x + 15, b.y + 44, 20, cells[i].tone, true);
        text(fit(cells[i].sub, each - 26, 11), b.x + 15, b.y + 68, 11, dim);
        if (!cells[i].tip.empty()) usageTip(b, cells[i].tip);
    }
    return 98 * (6 / cols) + 2;
}
int rankCard(Box b, const string &title, const Json_t &rows, const string &none, int kind, bool draw) { // 0 usage, 1 calls, 2 errors, 3 people. Returns its height.
    const int tall = 48 + std::max<int>(1, rows.size()) * 32 + 8;
    if (!draw || !shows({b.x, b.y, b.w, tall})) return tall;
    b.h = tall;
    usageCard(b, title);
    if (rows.empty()) return text(none, b.x + 18, b.y + 58, 12, dim), tall;
    double top = 0;
    for (auto &v : rows) top = std::max(top, kind == 1 ? v["count"].get<double>() : kind == 2 ? v["rate"].get<double>() : amount(v));
    int cy = b.y + 56;
    for (auto &v : rows) {
        const string query = v.value("query", string{});
        const Box row{b.x + 8, cy - 14, b.w - 16, 30};
        if (!query.empty()) {
            const bool over = usageHit(row, "query\n" + query);
            glow(row, 10, over, pressed == usageDown());
        }
        const string name = v["name"], value = kind == 1 ? counted(v["count"].get<long long>()) + " calls" : kind == 2 ? percent(v["rate"]) + "  ·  " + plural(v["count"].get<int>(), "error") : amountText(amount(v));
        text(value, b.x + b.w - 18, cy - 2, 12, fg, 0, 1);
        text(fit(kind == 2 ? dayName(name) : name, b.w - 56 - measure(value, 12), 13), b.x + 18, cy - 2, 13, fg);
        usageBar({b.x + 18, cy + 10, b.w - 36, 3}, top ? float((kind == 1 ? v["count"].get<double>() : kind == 2 ? v["rate"].get<double>() : amount(v)) / top) : 0, kind == 2 ? 0 : 1);
        cy += 32;
    }
    return tall;
}
int rankings(int x, int y, int w) { // Short cards packed into columns, as on the official page
    const auto &l = use.data["lists"];
    struct One { const char *title, *key, *none; int kind; };
    const One all[] = {{"Top providers", "providers", "No provider data yet.", 0}, {"Top tools", "tools", "No tool calls yet.", 1}, 
                       {"Peak error days", "errorDays", "No error data yet.", 2}, {"Peak error hours", "errorHours", "No error data yet.", 2}, {"Top channels", "channels", "No channel data yet.", 0}};
    const int cols = w > 980 ? 3 : w > 620 ? 2 : 1, each = (w - 14 * (cols - 1)) / cols;
    std::vector<int> foot(cols, y);
    for (auto &c : all) {
        const int k = std::min_element(foot.begin(), foot.end()) - foot.begin();
        foot[k] += 14 + rankCard({x + k * (each + 14), foot[k], each, 0}, c.title, l[c.key], c.none, c.kind, true);
    }
    return *std::max_element(foot.begin(), foot.end()) - y;
}
int detailHeight() const {
    if (use.detail.is_null() || use.detail.contains("missing")) return 58;
    const int lists = std::max<int>({1, int(use.detail["tools"].size()), int(use.detail["models"].size())}), context = use.detail["context"].is_object() ? int(use.detail["context"]["top"].size()) : 0;
    return 64 + 78 + 206 + std::max(44 + lists * 26, 84 + context * 22) + 14;
}
void sessionDetail(Box b) {
    rect(b, 0x000000, 14, 70);
    if (use.detail.is_null()) return spinner(b.x + b.w / 2, b.y + b.h / 2);
    const auto &d = use.detail;
    if (d.contains("missing")) return text("No usage data for this session.", b.x + b.w / 2, b.y + b.h / 2, 13, dim, 0, 2);
    const Box go{b.x + b.w - 158, b.y + 14, 142, 32};
    const bool over = usageHit(go, "chat\n" + use.open);
    surface(go, 16, Glass::Clear, over, pressed == usageDown());
    text("Open conversation", go.x + 71, go.y + 16, 12, over ? fg : ice, true, 2);
    if (d["first"].get<long long>()) text(clockTime(d["first"]) + "  -  " + clockTime(d["last"]), b.x + 18, b.y + 30, 12, dim);
    const auto &m = d["messages"];
    const auto count = [&](const char *k) { return m.contains(k) ? counted(m[k].get<long long>()) : string("0"); };
    const std::array<std::array<string, 3>, 5> cells{{{use.cost ? "Cost" : "Tokens", amountText(amount(d["total"])), use.cost ? shortCount(d["total"]["tokens"].get<double>()) + " tokens" : money(d["total"]["cost"])},
        {"Messages", count("total"), count("user") + " user  ·  " + count("assistant") + " assistant"}, {"Tool calls", counted(d["calls"].get<long long>()), to_string(d["kinds"].get<int>()) + " tools used"},
        {"Errors", count("errors"), count("toolResults") + " tool results"}, {"Duration", span(d["duration"]), "first to last message"}}};
    const int each = (b.w - 36) / 5;
    for (int i = 0; i < 5; ++i) {
        const int x = b.x + 18 + i * each;
        text(cells[i][0], x, b.y + 66, 11, dim);
        text(fit(cells[i][1], each - 10, 17, true), x, b.y + 87, 17, fg, true);
        text(fit(cells[i][2], each - 10, 11), x, b.y + 108, 11, dim);
    }
    // Usage over time
    int y = b.y + 142;
    text("Usage over time", b.x + 18, y + 4, 13, fg, true);
    for (auto [label, on, at] : {std::tuple{"Per reply", false, 190}, {"Cumulative", true, 100}}) {
        const Box t{b.x + b.w - at, y - 9, 84, 26};
        const bool hot = usageHit(t, on ? "grow\n1" : "grow\n0"), here = use.cumulative == on;
        here ? surface(t, 12, Glass::Selected, hot) : glow(t, 12, hot);
        text(label, t.x + 42, t.y + 13, 11, here || hot ? fg : dim, 0, 2);
    }
    const auto &points = d["points"];
    const Box plot{b.x + 70, y + 32, b.w - 90, 126};
    const int n = points.size();
    std::vector<double> values;
    double sum = 0, top = 0;
    for (auto &p : points) {
        sum += amount(p);
        values.push_back(use.cumulative ? sum : amount(p));
        top = std::max(top, values.back());
    }
    rect({plot.x, plot.y + plot.h, plot.w, 1}, ice, 0, 60);
    if (n < 2 || top <= 0) text("No timeline data yet.", plot.x + plot.w / 2, plot.y + plot.h / 2, 12, dim, 0, 2);
    else {
        for (int i = 1; i <= 2; ++i) text(use.cost ? money(top * i / 2) : shortCount(top * i / 2), plot.x - 9, plot.y + plot.h - plot.h * i / 2, 10, dim, 0, 1), rect({plot.x, plot.y + plot.h - plot.h * i / 2, plot.w, 1}, ice, 0, 18);
        for (int i = 0; i < n; ++i) {
            const int x0 = plot.x + plot.w * i / n, x1 = std::max(x0 + 1, plot.x + plot.w * (i + 1) / n - (plot.w / n > 4 ? 2 : 0)), t = int(values[i] / top * plot.h);
            const Box column{x0, plot.y, std::max(1, plot.w * (i + 1) / n - plot.w * i / n), plot.h};
            const bool hot = column.has(mx, my);
            if (ascii() && x1 - x0 < 5) rect({x0, plot.y + plot.h - t, x1 - x0, t}, usageTone(1), 0, hot ? 255 : 190);
            else ink4({x0, plot.y + plot.h - t, x1 - x0, t}, 1, hot ? 1.f : .85f);
            if (hot) usageTip(column, clockTime(points[i]["at"]) + "   " + amountText(values[i]) + "\nOutput " + shortCount(points[i]["output"].get<double>()) + "   Input " + shortCount(points[i]["input"].get<double>()) + "   Cache write " + shortCount(points[i]["write"].get<double>()) + "   Cache read " + shortCount(points[i]["read"].get<double>()));
        }
        text(counted(d["replies"].get<long long>()) + " replies", plot.x, plot.y + plot.h + 14, 10, dim);
    }
    // Top tools, model mix and what every message carries
    y += 206;
    const int third = (b.w - 36) / 3;
    auto listed = [&](int x, const char *title, const Json_t &rows, bool calls) {
        text(title, x, y, 13, fg, true);
        int cy = y + 28;
        if (rows.empty()) text(calls ? "No tool calls yet." : "No model data yet.", x, cy, 12, dim);
        for (auto &v : rows) {
            const string value = calls ? counted(v["count"].get<long long>()) + " calls" : amountText(amount(v));
            text(value, x + third - 26, cy, 12, dim, 0, 1);
            text(fit(v["name"].get<string>(), third - 40 - measure(value, 12), 12), x, cy, 12, fg);
            cy += 26;
        }
    };
    listed(b.x + 18, "Top tools", d["tools"], true);
    listed(b.x + 18 + third, "Model mix", d["models"], false);
    const int cx = b.x + 18 + 2 * third;
    text("System prompt breakdown", cx, y, 13, fg, true);
    if (!d["context"].is_object()) return text("No context data yet.", cx, y + 28, 12, dim);
    const auto &c = d["context"];
    const std::pair<const char *, double> parts[] = {{"System", c["system"]}, {"Skills", c["skills"]}, {"Tools", c["tools"]}, {"Files", c["files"]}};
    double all = 0;
    for (auto &p : parts) all += p.second;
    int x = cx, lx = cx;
    for (int i = 0; i < 4; ++i) {
        const int pw = all ? int(parts[i].second / all * (third - 10)) : 0;
        ink4({x, y + 18, pw, 14}, i);
        x += pw;
        ink4({lx, y + 42, 9, 9}, i);
        const string label = string(parts[i].first) + " ~" + shortCount(parts[i].second / 4);
        text(label, lx + 13, y + 47, 10, dim);
        lx += measure(label, 10) + 24;
    }
    int cy = y + 72;
    for (auto &v : c["top"]) {
        const string value = "~" + shortCount(v["chars"].get<double>() / 4);
        text(value, cx + third - 10, cy, 12, dim, 0, 1);
        text(fit(v["name"].get<string>() + "  (" + v["kind"].get<string>() + ")", third - 60, 12), cx, cy, 12, fg);
        cy += 22;
    }
}
int sessionsCard(int x, int y, int w) {
    const auto &rows = use.data["rows"];
    const int matching = use.data["matching"], offset = use.data["offset"], limit = use.data["limit"];
    int tall = 92 + std::max<int>(1, rows.size()) * 46 + (matching > limit ? 48 : 10);
    if (!use.open.empty()) tall += detailHeight() + 8;
    const Box b{x, y, w, tall};
    if (!shows(b)) return tall + 14;
    usageCard(b, "Sessions", {});
    text(counted(matching) + " total", b.x + 18 + measure("Sessions", 14, 1) + 12, b.y + 23, 12, dim);
    if (w > 760) {
        const string scope = use.family ? "Historical lineage" : "Current instance";
        const Box t{b.x + 18 + measure("Sessions", 14, 1) + 24 + measure(counted(matching) + " total", 12), b.y + 9, measure(scope, 12) + 22, 28};
        const bool over = usageHit(t, "family");
        glow(t, 12, over, pressed == usageDown());
        text(scope, t.x + t.w / 2, b.y + 23, 12, over ? fg : ice, 0, 2);
        if (over) usageTip(t, use.family ? "Earlier chats of each session are included" : "Click to include earlier chats saved for each session");
    }
    int at = b.x + b.w - 18;
    for (auto [label, id] : {std::pair{"Errors", "errors"}, {"Messages", "messages"}, {"Tokens", "tokens"}, {"Cost", "cost"}, {"Recent", "recent"}}) {
        const bool on = use.sort == id;
        const string shown = string(label) + (on ? use.ascending ? "  ^" : "  v" : "");
        const Box t{at -= measure(shown, 12, on) + 22, b.y + 10, measure(shown, 12, on) + 20, 28};
        const bool over = usageHit(t, string("sort\n") + id);
        on ? surface(t, 13, Glass::Selected, over) : glow(t, 13, over);
        text(shown, t.x + t.w / 2, t.y + 14, 12, on || over ? fg : dim, on, 2);
    }
    double top = 0;
    for (auto &v : rows) top = std::max(top, use.sort == "messages" || use.sort == "errors" ? v[use.sort].get<double>() : amount(v));
    int cy = b.y + 74;
    if (rows.empty()) text("No sessions in this range.", b.x + 18, cy, 13, dim);
    for (auto &v : rows) {
        const string key = v["key"];
        const bool open = use.open == key;
        const Box row{b.x + 8, cy - 21, w - 16, 43};
        if (shows(row)) {
            const bool over = usageHit(row, "session\n" + key);
            open ? surface(row, 13, Glass::Selected, over) : glow(row, 13, over, pressed == usageDown());
            const double n = use.sort == "messages" || use.sort == "errors" ? v[use.sort].get<double>() : amount(v);
            const string value = !v["known"].get<bool>() ? "computing…" : use.sort == "messages" || use.sort == "errors" ? counted(std::llround(n)) + " " + use.sort : amountText(n);
            text(value, b.x + w - 22, cy - 7, 13, fg, true, 1);
            portrait("agent:" + v["agent"].get<string>(), b.x + 18, cy - 15, 30, v["agentName"]);
            text(fit(v["title"].get<string>(), w - 120 - measure(value, 13, 1), 13, true), b.x + 60, cy - 7, 13, fg, true);
            string meta;
            for (string piece : {v["agentName"].get<string>(), v["channel"].get<string>(), v["provider"].get<string>(), v["model"].get<string>(), counted(v["messages"].get<long long>()) + " msgs", v["calls"].get<int>() ? plural(v["calls"].get<long long>(), "call") : "", v["errors"].get<int>() ? plural(v["errors"].get<long long>(), "error") : "", v["duration"].get<double>() > 0 ? span(v["duration"]) : ""})
                if (!piece.empty()) meta += (meta.empty() ? "" : "  ·  ") + piece;
            text(fit(meta, w - 300, 11), b.x + 60, cy + 9, 11, dim);
            usageBar({b.x + w - 202, cy + 7, 180, 5}, top ? n / top : 0, 1);
        }
        cy += 46;
        if (open) {
            const int h = detailHeight();
            sessionDetail({b.x + 12, cy - 18, w - 24, h});
            cy += h + 8;
        }
    }
    if (matching > limit) {
        const int foot = b.y + tall - 26;
        text(to_string(offset + 1) + " - " + to_string(std::min(offset + limit, matching)) + " of " + to_string(matching), b.x + w / 2, foot, 12, dim, 0, 2);
        for (auto [label, to, side] : {std::tuple{"Previous", offset - limit, -1}, {"Next", offset + limit, 1}}) {
            if (to < 0 || to >= matching) continue;
            const Box t{b.x + w / 2 + (side < 0 ? -176 : 86), foot - 15, 90, 30};
            const bool over = usageHit(t, "page\n" + to_string(to));
            surface(t, 14, Glass::Clear, over);
            text(label, t.x + 45, foot, 12, over ? fg : ice, true, 2);
        }
    }
    return tall + 14;
}
void usageTooltip() {
    if (usageHint.empty() || overlayOpen()) return;
    std::vector<string> lines;
    for (size_t at = 0; at <= usageHint.size();) {
        const size_t end = std::min(usageHint.find('\n', at), usageHint.size());
        lines.push_back(usageHint.substr(at, end - at));
        at = end + 1;
    }
    int w = 0;
    for (auto &l : lines) w = std::max(w, measure(l, 12));
    const Box b{std::clamp(usageHintX + 14, 8, s.w - w - 34), std::clamp(usageHintY - 12 - int(lines.size()) * 18, 8, s.h - 60), w + 24, int(lines.size()) * 18 + 14};
    rect({b.x - 1, b.y - 1, b.w + 2, b.h + 2}, ice, 9, 90);
    rect(b, ascii() ? 0x050506 : 0x0d0e1f, 8);
    for (size_t i = 0; i < lines.size(); ++i) text(lines[i], b.x + 12, b.y + 16 + int(i) * 18, 12, i ? dim : fg);
}
void usagePage(int x, int w) {
    hitUsage.clear();
    usageHint.clear();
    usageBox = {x - 14, 150, w + 28, s.h - 160};
    usageTop(x, w);
    if (!use.data.is_object()) {
        const int mid = x + w / 2, cy = s.h / 2;
        icon("usage", mid - 24, cy - 84, 48, ice);
        text(!use.error.empty() ? "Usage could not be loaded" : chat.online ? "Loading usage…" : "OpenClaw is offline", mid, cy - 6, 21, fg, true, 2);
        text(fit(use.error.empty() ? "Reading what your sessions recorded" : use.error, w - 40, 13), mid, cy + 24, 13, dim, 0, 2);
        if (use.error.empty()) spinner(mid, cy + 56);
        return;
    }
    const SDL_Rect clip{0 + x - 14, usageBox.y, usageBox.w, usageBox.h};
    SDL_SetRenderClipRect(r, &clip);
    int y = usageBox.y + 6 - use.scroll;
    const int start = y;
    y += plansCard(x, y, w);
    y += whoCards(x, y, w);
    y += modelsCard(x, y, w);
    if (use.data["total"]["tokens"].get<double>() <= 0 && use.data["messages"].get<int>() == 0) {
        const Box b{x, y, w, 120};
        surface(b, 20, Glass::Smoke);
        text("No usage in this date range.", x + w / 2, y + 50, 17, fg, true, 2);
        text("Try a wider date range to see more history.", x + w / 2, y + 76, 13, dim, 0, 2);
        y += 134;
    } else {
        y += totalsStrip(x, y, w);
        const bool wide = w > 900;
        const Box daily{x, y, wide ? w * 64 / 100 - 7 : w, 318}, type = wide ? Box{x + daily.w + 14, y, w - daily.w - 14, 318} : Box{x, y + 332, w, 240};
        if (shows(daily)) dailyCard(daily);
        if (shows(type)) typeCard(type);
        y = type.y + type.h + 14;
        y += heatCard(x, y, w);
        y += figures(x, y, w);
        if (const Box b{x, y, w, 214}; shows(b)) timeCard(b);
        y += 228;
        y += rankings(x, y, w);
        y += sessionsCard(x, y, w);
    }
    SDL_SetRenderClipRect(r, nullptr);
    use.most = std::max(0, y - start - usageBox.h + 6);
    use.scroll = std::clamp(use.scroll, 0, use.most);
    if (use.most) {
        const int thumb = std::max(36, usageBox.h * usageBox.h / (usageBox.h + use.most));
        rect({x + w + 9, usageBox.y + (usageBox.h - thumb) * use.scroll / use.most, 4, thumb}, ice, 2, 120);
    }
    usageTooltip();
}
bool usageAction(int a) {
    if (a < UsageItem || a >= UsageItem + 900) return false;
    const auto cut = pressedKey.find('\n');
    const string name = pressedKey.substr(0, cut), value = cut == string::npos ? "" : pressedKey.substr(cut + 1);
    auto reload = [&] {
        use.offset = 0;
        use.detail = nullptr;
        askUsage();
        if (!use.open.empty()) askUsageDetail();
    };
    if (name == "range") use.range = value, use.days.clear(), use.scroll = 0, reload();
    else if (name == "cost" || name == "tokens") use.cost = name == "cost";
    else if (name == "split") use.split = value[0] - '0';
    else if (name == "refresh") askUsage(true);
    else if (name == "export") {
        if (!use.exporting) use.exporting = true, chat.request({{"op", "usage-export"}, {"kind", value}});
    } else if (name == "day") {
        if (!use.days.erase(value)) use.days.insert(value);
        reload();
    } else if (name == "days") use.days.clear(), reload();
    else if (name == "zone") use.utc = !use.utc, use.days.clear(), reload();
    else if (name == "family") use.family = !use.family, reload();
    else if (name == "creator") {
        const auto end = value.rfind('\n');
        const string id = end == string::npos ? "" : value.substr(0, end);
        use.creator = use.creator == id ? "" : id;
        use.creatorName = use.creator.empty() ? "" : value.substr(end + 1);
        reload();
    } else if (name == "clear") use.days.clear(), use.query.clear(), use.creator.clear(), reload();
    else if (name == "query") { // Each term is on or off.
        std::vector<string> terms;
        for (size_t from = 0; from < use.query.size();) {
            const size_t end = std::min(use.query.find(' ', from), use.query.size());
            if (end > from) terms.push_back(use.query.substr(from, end - from));
            from = end + 1;
        }
        if (!std::erase(terms, value)) terms.push_back(value);
        use.query.clear();
        for (auto &t : terms) use.query += (use.query.empty() ? "" : " ") + t;
        reload();
    } else if (name == "sort") {
        use.ascending = use.sort == value && !use.ascending;
        use.sort = value, use.offset = 0;
        askUsage();
    } else if (name == "page") use.offset = atoi(value.c_str()), use.open.clear(), askUsage();
    else if (name == "session") {
        use.open = use.open == value ? "" : value;
        if (!use.open.empty()) askUsageDetail();
    } else if (name == "grow") use.cumulative = value == "1";
    else if (name == "chat") {
        if (chat.find(value)) s.act(Page + 1), chat.open(value);
        else use.saved = "This conversation is not in the chat list.", use.savedAt = SDL_GetTicks();
    }
    return true;
}
bool usageInput(SDL_Event &e) {
    if (!s.live || s.page != UsagePage || s.modal || overlayOpen()) return false;
    if (e.type == SDL_EVENT_MOUSE_WHEEL) {
        use.scroll = std::clamp(use.scroll - int(std::lround(e.wheel.y * (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1) * 70)), 0, use.most);
        return true;
    }
    if (e.type != SDL_EVENT_KEY_DOWN) return false;
    const auto k = e.key.key;
    const int page = usageBox.h - 60;
    const int by = k == SDLK_DOWN ? 60 : k == SDLK_UP ? -60 : k == SDLK_PAGEDOWN ? page : k == SDLK_PAGEUP ? -page : k == SDLK_HOME ? -use.most : k == SDLK_END ? use.most : 0;
    if (!by) return false;
    use.scroll = std::clamp(use.scroll + by, 0, use.most);
    return true;
}
