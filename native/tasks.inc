// Tasks: what Study and Anki ask for, day by day, with a calendar; and the row of days on the profile. Included in Native.
// Nothing is kept here. A task is a study day that is not done yet, or the reviews waiting in Anki.
static constexpr int TasksPage = 3;
struct Task {
    string topic, date, title, about; // Topic: the id of the subject, or "anki"
    int day = 0;
    bool review = false, done = false;
};
string taskTopic, taskDate; // What the list is narrowed to; empty shows everything
bool taskOpen = false;      // A study day is open on this page
int taskMonth = 0, taskScroll = 0, taskMost = 0, taskListScroll = 0, taskListMost = 0;
Box taskBox{}, taskList{};
std::vector<string> hitTaskTopics, hitTasks, hitTaskDates;
bool onTasks() const { return s.live && s.page == TasksPage; }
string dayNow() const { return courseToday.empty() ? datePlus(0) : courseToday; }
static string dateAdd(const string &date, int days) {
    std::tm t{};
    if (sscanf(date.c_str(), "%d-%d-%d", &t.tm_year, &t.tm_mon, &t.tm_mday) != 3) return date;
    t.tm_year -= 1900, --t.tm_mon, t.tm_mday += days, t.tm_hour = 12, t.tm_isdst = -1;
    std::mktime(&t);
    char out[16];
    std::strftime(out, sizeof out, "%Y-%m-%d", &t);
    return out;
}
bool ankiWaits() const { return study.due > 0; }
std::vector<Task> tasksOf(const string &topic = {}, bool done = false) const { // By date, the oldest first
    std::vector<Task> v;
    const string now = dayNow();
    for (auto &c : courses)
        if (topic.empty() || topic == c.id)
            for (auto &d : c.days)
                if (d.done == done && (!done || d.date == now)) v.push_back({c.id, d.date, d.title, c.title, d.n, d.review, d.done});
    if (topic.empty() || topic == "anki") {
        if (!done && ankiWaits()) v.push_back({"anki", now, "Review " + counted(study.due) + (study.due == 1 ? " card" : " cards"), "Anki", 0, true, false});
        if (done && !ankiWaits() && cardsToday()) v.push_back({"anki", now, "Reviewed " + counted(cardsToday()) + (cardsToday() == 1 ? " card" : " cards"), "Anki", 0, true, true});
    }
    std::stable_sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.date < b.date; });
    return v;
}
int tasksDue(const string &topic = {}) const { // For today, with what was left behind
    const auto v = tasksOf(topic);
    const string now = dayNow();
    return std::count_if(v.begin(), v.end(), [&](auto &t) { return t.date <= now; });
}
// Days done -------------------------------------------------------------------
struct Deed { int study = 0, reviews = 0, cards = 0; int tasks() const { return study + reviews + (cards > 0); } };
struct Year { std::map<string, Deed> days; int streak = 0, best = 0, total = 0, active = 0; bool known = false; } deeds;
Uint64 deedsAsked = 0;
bool deedsDue = true;
int deedsSeen = -1;
int cardsToday() const {
    const auto it = deeds.days.find(dayNow());
    return std::max(it == deeds.days.end() ? 0 : it->second.cards, study.today);
}
void activityEvent(const Json_t &e) {
    deeds.days.clear();
    for (auto &d : e.at("days")) deeds.days[d.at("date")] = {d.at("study"), d.at("reviews"), d.at("cards")};
    deeds.streak = e.at("streak"), deeds.best = e.at("best"), deeds.total = e.at("total"), deeds.active = e.at("active"), deeds.known = true;
    const int waiting = e.at("anki").at("waiting");
    if (waiting >= 0 && study.state != Study::Open && study.due != waiting) study.due = waiting, savePrefs(); // Known without opening the Anki page
}
void pollTasks() {
    chat.activity = [this](const Json_t &e) { activityEvent(e); };
    if (!chat.child) return void(deedsDue = true);
    int finished = 0;
    for (auto &c : courses) finished += c.finished();
    if (finished != deedsSeen) deedsSeen = finished, deedsDue = true;
    const auto now = SDL_GetTicks();
    if (deedsDue || now - deedsAsked > (s.page == ProfilePage ? 30000u : 600000u)) deedsDue = false, deedsAsked = now, chat.tell({{"op", "activity"}});
    if (!courseToday.empty() && courseToday != datePlus(0) && now - midnightAsked > 5000) midnightAsked = now, chat.tell({{"op", "course-list"}}), deedsDue = true; // A new day began.
    // Once a day, what it brings.
    if (!deeds.known || courseToday.empty() || !prefs.is_object() || !toast.text.empty() || prefs.value("tasksTold", string{}) == courseToday) return;
    prefs["tasksTold"] = courseToday;
    savePrefs();
    const int today = tasksDue(), next = std::ranges::count(tasksOf(), dateAdd(courseToday, 1), &Task::date);
    if (today || next) say((today ? many(today, "task") + " for today" : string("Nothing for today")) + (next ? ", " + to_string(next) + " for tomorrow" : ""), "open-tasks");
}
Uint64 midnightAsked = 0;
// Opening one --------------------------------------------------------------------
void openTask(const string &topic, int day) {
    if (topic == "anki") return void(studyAction(Page + AnkiPage));
    if (!courseBy(topic)) return;
    openCourse(topic);
    if (courseDay != day) showCourseDay(day);
    taskOpen = true;
    s.act(Page + TasksPage);
}
void showTasks(const string &topic) {
    taskOpen = false;
    taskTopic = topic;
    taskDate.clear();
    taskScroll = 0;
}
// The page -----------------------------------------------------------------------
void taskTree() { // Its topics, beside the menu, each with its own ball
    const int x = s.side() - 6, l = treeRoom + 14, all = tasksDue(), done = tasksOf({}, true).size();
    text("Tasks", x + 20, 42, 16, fg, true);
    text(all ? many(all, "task") + " to do today" : done ? "All done for today" : "Nothing for today", x + 20, 66, 12, dim);
    progress({x + 20, 82, l - 40, 6}, all + done ? float(done) / (all + done) : 0);
    taskList = {x + 14, 104, l - 24, s.h - 132};
    const Box b = taskList;
    const SDL_Rect clip{b.x, b.y, b.w, b.h};
    SDL_SetRenderClipRect(r, &clip);
    int y = b.y - taskListScroll, stem = 0, knot = 0;
    const int start = y;
    auto row = [&](const string &id, const char *art, const string &name, const string &sub, int left, int tall, int balls) {
        hitTaskTopics.push_back(id);
        const Box v{left, y, b.x + b.w - 7 - left, tall - 4};
        const int action = TaskTopic + int(hitTaskTopics.size()) - 1, cy = v.y + v.h / 2;
        const bool over = hit(overlap(v, b), action), now = taskTopic == id;
        now ? surface(v, 13, Glass::Selected, over, pressed == action) : glow(v, 13, over, pressed == action);
        icon(art, v.x + 11, cy - 9, 18, ice);
        text(fit(name, v.w - 84, 14, true), v.x + 40, sub.empty() ? cy : cy - 9, 14, fg, true);
        if (!sub.empty()) text(fit(sub, v.w - 84, 11), v.x + 40, cy + 10, 11, dim);
        if (balls) unreadBall(v.x + v.w - 22, cy, 10, balls);
        if (now) stem = cy;
        y += tall;
    };
    row("", "tasks", "All tasks", "", b.x, 44, all);
    text("TOPICS", b.x + 6, y + 14, 10, ice, true), y += 28;
    knot = y - 10;
    const bool anki = study.state != Study::Missing;
    for (size_t i = 0; i < courses.size(); ++i) {
        const auto &c = courses[i];
        const auto *next = c.next();
        const int at = y + 24;
        branch(b.x + 12, knot, at, b.x + 26, i + 1 == courses.size() && !anki);
        knot = at;
        row(c.id, "course", c.title, c.days.empty() ? "No days planned yet" : !next ? "Finished" : "Day " + to_string(next->n) + " of " + to_string(c.days.size()), b.x + 26, 52, tasksDue(c.id));
    }
    if (anki) {
        branch(b.x + 12, knot, y + 24, b.x + 26, true);
        row("anki", "cards", "Anki", study.due < 0 ? "Not read yet" : study.due ? counted(study.due) + (study.due == 1 ? " card waiting" : " cards waiting") : "Up to date", b.x + 26, 52, tasksDue("anki"));
    }
    SDL_SetRenderClipRect(r, nullptr);
    taskListMost = std::max(0, y - start - b.h);
    taskListScroll = std::clamp(taskListScroll, 0, taskListMost);
    treeStem(TasksPage, stem, b);
}
void taskRow(const Task &t, Box b, bool late) {
    hitTasks.push_back(t.topic + '\n' + to_string(t.day));
    const int action = TaskRow + int(hitTasks.size()) - 1, cy = b.y + b.h / 2, right = b.x + b.w - 12;
    const bool over = hit(overlap(b, taskBox), action);
    glow(b, 15, over, pressed == action);
    if (t.done) rect({b.x + 14, cy - 10, 20, 20}, ice, 10), icon("check", b.x + 16, cy - 8, 16, 0x101018);
    else icon(t.topic == "anki" ? "cards" : t.review ? "rotate" : "course", b.x + 14, cy - 10, 20, ice);
    const string when = t.date == dayNow() ? "" : studyDay(t.date);
    const int room = b.w - 100 - (when.empty() ? 0 : measure(when, 12) + 14);
    text(fit(t.title, room, 14, true), b.x + 48, cy - 9, 14, t.done ? dim : fg, true);
    text(fit((t.day ? "Day " + to_string(t.day) + "  ·  " : "") + t.about + (t.review && t.day ? "  ·  Review" : ""), room, 12), b.x + 48, cy + 11, 12, dim);
    text(when, right - 26, cy, 12, late ? accent : dim, 0, 1);
    icon("next", right - 14, cy - 8, 16, dim);
}
void taskAgenda(Box b) {
    surface(b, 25, Glass::Smoke);
    const auto *c = courseBy(taskTopic);
    const string now = dayNow(), name = taskTopic == "anki" ? "Anki" : c ? c->title : "All tasks";
    int end = b.x + b.w - 20;
    if (!taskDate.empty()) chatButton({end - 92, 108, 92, 34}, TaskEvery, "Every day", true), end -= 104;
    else if (c && c->next() && c->next()->date < now) chatButton({end - 170, 108, 170, 34}, TaskResume, "Continue from today", true), end -= 182;
    text(fit(name, end - b.x - 26, 18, true), b.x + 22, 113, 18, fg, true);
    text(taskDate.empty() ? "From Study and Anki" : taskDate == now ? "Today" : studyDay(taskDate, true), b.x + 22, 139, 12, ice);
    divider(b.x + 20, 161, b.w - 40);
    taskBox = {b.x + 12, 170, b.w - 24, b.y + b.h - 180};
    const SDL_Rect clip{taskBox.x, taskBox.y, taskBox.w, taskBox.h};
    SDL_SetRenderClipRect(r, &clip);
    int y = taskBox.y - taskScroll;
    const int start = y;
    auto group = [&](const string &title, const std::vector<Task> &v, bool ball, bool late = false) {
        if (v.empty()) return;
        text(title, taskBox.x + 12, y + 18, 13, late ? accent : ice, true);
        if (ball) unreadBall(taskBox.x + 30 + measure(title, 13, true), y + 18, 9, v.size());
        else text(to_string(v.size()), taskBox.x + 24 + measure(title, 13, true), y + 18, 12, dim);
        y += 36;
        for (auto &t : v) {
            if (y + 56 > taskBox.y && y < taskBox.y + taskBox.h) taskRow(t, {taskBox.x, y, taskBox.w - 10, 54}, late);
            y += 56;
        }
        y += 12;
    };
    const auto list = tasksOf(taskTopic), done = tasksOf(taskTopic, true);
    auto between = [&](const string &from, const string &to) {
        std::vector<Task> v;
        for (auto &t : list) if (t.date >= from && t.date <= to) v.push_back(t);
        return v;
    };
    if (!taskDate.empty()) {
        group(taskDate == now ? "Today" : studyDay(taskDate), between(taskDate, taskDate), taskDate <= now, taskDate < now);
        if (taskDate == now) group("Done today", done, false);
    } else {
        const string next = dateAdd(now, 1);
        group("Left behind", between("", dateAdd(now, -1)), true, true);
        group("Today", between(now, now), true);
        if (y == start && !list.empty()) text(done.empty() ? "Nothing for today." : "Today is done.", taskBox.x + 12, y + 18, 14, fg, true), y += 44;
        group("Done today", done, false);
        group("Tomorrow", between(next, next), false);
        group("Next 7 days", between(dateAdd(now, 2), dateAdd(now, 8)), false);
        group("Later", between(dateAdd(now, 9), "9999"), false);
    }
    taskMost = std::max(0, y - start - taskBox.h);
    SDL_SetRenderClipRect(r, nullptr);
    taskScroll = std::clamp(taskScroll, 0, taskMost);
    if (y == start) {
        const int mid = b.x + b.w / 2, cy = b.y + b.h / 2 - 20;
        icon("tasks", mid - 18, cy - 60, 36, ice);
        text(!taskDate.empty() ? "Nothing on this day" : "No tasks", mid, cy, 19, fg, true, 2);
        text(!taskDate.empty() ? "Choose another day in the calendar." : courses.empty() ? "Start something in Learning, Study. Its days appear here." : "Days planned in Study and reviews from Anki appear here.", mid, cy + 28, 13, dim, 0, 2);
    }
    if (taskMost) {
        const int thumb = std::max(30, taskBox.h * taskBox.h / (taskBox.h + taskMost));
        rect({b.x + b.w - 11, taskBox.y + (taskBox.h - thumb) * taskScroll / taskMost, 4, thumb}, ice, 2, 120);
    }
}
void taskCalendar(Box b) {
    surface(b, 25, Glass::Smoke);
    const string now = dayNow();
    std::tm t{};
    sscanf(now.c_str(), "%d-%d", &t.tm_year, &t.tm_mon);
    t.tm_year -= 1900, t.tm_mon += taskMonth - 1, t.tm_mday = 1, t.tm_hour = 12, t.tm_isdst = -1;
    std::mktime(&t);
    char title[40], first[16];
    std::strftime(title, sizeof title, "%B %Y", &t);
    std::strftime(first, sizeof first, "%Y-%m-%d", &t);
    const int month = t.tm_mon, lead = t.tm_wday;
    text(title, b.x + 20, b.y + 31, 16, fg, true);
    for (int i : {0, 1}) {
        const Box v{b.x + b.w - 78 + i * 34, b.y + 16, 30, 30};
        const int action = i ? TaskNextMonth : TaskPrevMonth;
        const bool over = hit(v, action);
        glow(v, 15, over, pressed == action);
        for (int k = 0; k < 5; ++k) rect({i ? v.x + 13 + k : v.x + 17 - k, v.y + 11 + k, 1, 9 - 2 * k}, over ? fg : ice);
    }
    std::map<string, int> planned;
    for (auto &v : tasksOf(taskTopic)) ++planned[v.date];
    const float cell = (b.w - 28) / 7.f;
    const char *names[] = {"S", "M", "T", "W", "T", "F", "S"};
    for (int i = 0; i < 7; ++i) text(names[i], b.x + 14 + cell * (i + .5f), b.y + 64, 11, dim, true, 2);
    const int tall = std::min(42, int(cell)), rows = 6;
    for (int i = 0; i < rows * 7; ++i) {
        const string date = dateAdd(first, i - lead);
        std::tm d{};
        sscanf(date.c_str(), "%d-%d-%d", &d.tm_year, &d.tm_mon, &d.tm_mday);
        const Box v{int(b.x + 14 + cell * (i % 7)) + 1, b.y + 78 + i / 7 * tall, int(cell) - 2, tall - 2};
        const bool mine = d.tm_mon - 1 == month, chosen = taskDate == date, today = date == now;
        const auto it = planned.find(date);
        const auto deed = deeds.days.find(date);
        const int n = it == planned.end() ? 0 : it->second;
        if (!mine) continue;
        hitTaskDates.push_back(date);
        const int action = TaskDate + int(hitTaskDates.size()) - 1;
        const bool over = hit(v, action);
        chosen ? surface(v, 11, Glass::Selected, over, pressed == action) : glow(v, 11, over, pressed == action);
        if (today) frameLine(v, fg, 190);
        const int cx = v.x + v.w / 2, cy = v.y + v.h / 2;
        text(to_string(d.tm_mday), cx, cy - (n ? 5 : 0), 13, today || n || chosen ? fg : dim, today || n > 0, 2);
        const Color dot = date < now ? accent : ice; // One dot for each task, up to three
        for (int k = 0, m = std::min(n, 3); k < m; ++k) rect({cx - m * 4 + 2 + k * 8, cy + 9, 5, 5}, date <= now ? 0xff4a55 : dot, 2);
        if (!n && date <= now && deed != deeds.days.end()) icon("check", cx - 5, cy + 7, 10, dim);
    }
    int y = b.y + 78 + rows * tall + 12;
    divider(b.x + 16, y, b.w - 32), y += 22;
    text("COMING UP", b.x + 20, y, 11, ice, true), y += 20;
    bool any = false;
    for (auto &v : tasksOf(taskTopic)) {
        if (v.date <= now) continue;
        if (y + 36 > b.y + b.h - 10) break;
        any = true;
        text(v.date == dateAdd(now, 1) ? "Tomorrow" : studyDay(v.date), b.x + 20, y + 9, 12, v.date == dateAdd(now, 1) ? fg : dim, v.date == dateAdd(now, 1));
        text(fit(v.title, b.w - 40, 13), b.x + 20, y + 27, 13, fg);
        y += 46;
    }
    if (!any) text("Nothing planned", b.x + 20, y + 9, 13, dim);
}
void tasksPage(int x, int w) {
    taskBox = {};
    if (taskOpen && inCourse()) return coursePage(x, w);
    taskOpen = false;
    courseSide = courseBody = {};
    const int h = s.h - 109, side = std::clamp(w * 32 / 100, 264, 350);
    taskAgenda({x, 83, w - side - 14, h});
    taskCalendar({x + w - side, 83, side, h});
}
void tasksCard(Box b) { // On the Overview: today, tomorrow and the week after
    surface(b, 25, Glass::Smoke);
    heading("Tasks", b.x + 24, b.y + 32, 17);
    const Box link{b.x + b.w - 100, b.y + 16, 84, 32};
    const bool hot = hit(link, Page + TasksPage);
    glow(link, 16, hot, pressed == Page + TasksPage);
    text("View all", b.x + b.w - 43, b.y + 32, 13, hot ? fg : ice, false, 1);
    icon("next", b.x + b.w - 38, b.y + 24, 16, ice);
    const auto list = tasksOf();
    const string now = dayNow(), next = dateAdd(now, 1);
    const int rh = (b.h - 66) / 3;
    for (int i = 0; i < 3; ++i) {
        const int y = b.y + 53 + i * rh, cy = y + rh / 2;
        if (i) divider(b.x + 24, y, b.w - 48);
        string titles;
        int n = 0;
        for (auto &t : list) {
            const int when = t.date <= now ? 0 : t.date == next ? 1 : t.date <= dateAdd(now, 8) ? 2 : 3;
            if (when == i) ++n, titles += (titles.empty() ? "" : "  ·  ") + t.title;
        }
        const Box v{b.x + 12, y + 1, b.w - 24, rh - 2};
        const int action = TaskGlance + i;
        const bool over = hit(v, action);
        glow(v, 15, over, pressed == action);
        text(std::array{"Today", "Tomorrow", "Next 7 days"}[i], b.x + 24, cy, 14, n ? fg : dim, true);
        const string empty = i ? "Nothing planned" : tasksOf({}, true).empty() ? "Nothing for today" : "All done";
        text(fit(n ? titles : empty, b.w - 220, 13), b.x + 132, cy, 13, n ? i ? 0xd0d0dc : fg : dim);
        if (n && !i) unreadBall(b.x + b.w - 42, cy, 10, n);
        else if (n) countPill(b.x + b.w - 42, cy, to_string(n));
    }
}
bool taskAction(int a) {
    if (a == Page + TasksPage) return showTasks(""), false; // The menu always opens the list.
    if (a >= TaskTopic && a < TaskRow) showTasks(pressedKey);
    else if (a >= TaskRow && a < TaskDate) {
        const auto cut = pressedKey.find('\n');
        openTask(pressedKey.substr(0, cut), std::atoi(pressedKey.c_str() + cut + 1));
    } else if (a >= TaskDate && a < TaskPrevMonth) taskDate = taskDate == pressedKey ? "" : pressedKey, taskScroll = 0;
    else if (a == TaskPrevMonth) taskMonth = std::max(-24, taskMonth - 1);
    else if (a == TaskNextMonth) taskMonth = std::min(24, taskMonth + 1);
    else if (a == TaskEvery) taskDate.clear(), taskScroll = 0;
    else if (a == TaskBack) taskOpen = false;
    else if (a == TaskResume) tellCourse("resume", {{"id", taskTopic}});
    else if (a >= TaskGlance && a < TaskGlance + 3) {
        showTasks("");
        if (a < TaskGlance + 2) taskDate = tasksDue() && a == TaskGlance ? "" : dateAdd(dayNow(), a - TaskGlance), taskMonth = 0;
        s.act(Page + TasksPage);
    } else return false;
    return true;
}
bool taskInput(SDL_Event &e) {
    if (!onTasks() || s.modal || overlayOpen() || e.type != SDL_EVENT_MOUSE_WHEEL) return false;
    const int by = -int(std::lround(e.wheel.y * (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1) * 66));
    if (taskList.has(mx, my)) return taskListScroll = std::clamp(taskListScroll + by, 0, taskListMost), true;
    if (!taskOpen && taskBox.has(mx, my)) return taskScroll = std::clamp(taskScroll + by, 0, taskMost), true;
    return false;
}
// The profile: a year of days, like the one on GitHub ------------------------------
// One day, in the red of the unread ball: little is dark and lets the card through, much is light and solid.
// The fullest days are alive: a gradient wanders over all of them together, under a drift of very small points.
void daySquare(float x, float y, float size, int level) {
    const float corner = s.theme == State::Pso ? 2 : std::max(3.f, size / 4);
    rect({int(x), int(y), int(size), int(size)}, ice, int(corner), 20);
    if (!level) return;
    static constexpr float light[] = {0, .16f, .38f, .60f, .88f}, solid[] = {0, .42f, .64f, .84f, 1};
    const float time = float(std::fmod(spaceTime, 3600.)), half = .5f / scale;
    auto wave = [&](float px, float py) { // 0 to 1, the same field for the whole year
        return .5f + .5f * std::sin(px * .045f + py * .06f - time * 2.1f + 1.3f * std::sin(px * .017f - py * .03f + time * .6f));
    };
    auto tone = [&](float px, float py, float alpha) {
        SDL_FColor c = red(light[level]);
        if (level == 4) {
            const float k = wave(px, py), hot = k * k;
            const auto low = red(.88f); // Never darker than the level below
            c = {low.r + (1 - low.r) * k, low.g + (.66f - low.g) * hot, low.b + (.62f - low.b) * hot, 1};
        }
        c.a = solid[level] * alpha;
        return c;
    };
    // Rings from the middle out, so the gradient bends inside the square too.
    constexpr int steps = 5, n = steps * 4;
    const float rings[] = {.5f, 1, 1}, fade[] = {1, 1, 0}, mx0 = x + size / 2, my0 = y + size / 2;
    std::array<SDL_Vertex, 1 + 3 * n> v;
    std::array<int, n * 15> ix;
    int c = 0;
    v[0] = {{mx0, my0}, tone(mx0, my0, 1), {}};
    for (int i = 0; i < n; ++i) {
        const int q = i / steps;
        const float a = (q - 1 + i % steps / float(steps - 1)) * 1.57079633f;
        const float ex = (q < 2 ? size / 2 - corner : corner - size / 2) + corner * std::cos(a), ey = (q == 1 || q == 2 ? size / 2 - corner : corner - size / 2) + corner * std::sin(a);
        for (int k = 0; k < 3; ++k) {
            const float grow = k == 1 ? -half : k == 2 ? half : 0, px = mx0 + ex * rings[k] + grow * std::cos(a), py = my0 + ey * rings[k] + grow * std::sin(a);
            v[1 + 3 * i + k] = {{px, py}, tone(px, py, fade[k]), {}};
        }
        const int u = 1 + 3 * i, w = 1 + 3 * ((i + 1) % n);
        for (int j : {0, u, w, u, w, w + 1, u, w + 1, u + 1, u + 1, w + 1, w + 2, u + 1, w + 2, u + 2}) ix[c++] = j;
    }
    SDL_RenderGeometry(r, nullptr, v.data(), int(v.size()), ix.data(), c);
    if (level < 4) return;
    // Points of one or two real pixels. Each blinks by itself, so nothing reads as a character.
    const int dots = std::clamp(int(size * scale / 4), 3, 6);
    const float dot = std::max(1.f, std::round(size * scale / 16)) / scale, gap = (size - 2) / dots;
    std::array<SDL_Vertex, 36 * 4> p;
    std::array<int, 36 * 6> pi;
    int np = 0, ni = 0;
    for (int i = 0; i < dots * dots; ++i) {
        const float px = x + 1 + gap * (i % dots + .5f), py = y + 1 + gap * (i / dots + .5f), seed = noise(int(px), int(py), 5);
        const float shine = smooth(.5f + .5f * std::sin(time * (1.6f + 2.4f * seed) + seed * 40)) * (.25f + .75f * (1 - wave(px, py)));
        const float l = std::round((px - dot / 2) * scale) / scale, t = std::round((py - dot / 2) * scale) / scale;
        const SDL_FColor col{1, .90f, .86f, .62f * shine};
        for (auto [dx, dy] : {std::pair{0.f, 0.f}, {dot, 0.f}, {dot, dot}, {0.f, dot}}) p[np++] = {{l + dx, t + dy}, col, {}};
        for (int j : {0, 1, 2, 0, 2, 3}) pi[ni++] = np - 4 + j;
    }
    SDL_RenderGeometry(r, nullptr, p.data(), np, pi.data(), ni);
}
int streakCard(int x, int y, int w) {
    const int cell = std::clamp((w - 88) / 53, 11, 23), side = cell - 3, tall = 128 + cell * 7 + 40;
    const Box b{x, y, w, tall};
    surface(b, 25, Glass::Smoke);
    const string now = dayNow(), big = to_string(deeds.streak);
    text(big, x + 26, y + 44, 40, fg, true);
    const int after = x + 38 + measure(big, 40, true);
    text(deeds.streak == 1 ? "day in a row" : "days in a row", after, y + 36, 16, fg, true);
    const bool today = deeds.days.contains(now);
    text(!deeds.known ? "Reading what you did…" : today ? "Today counts already" : deeds.streak ? "Do one task today to keep it" : "Do one task today to start again", after, y + 58, 12, today || !deeds.known ? dim : ice);
    int right = x + w - 26;
    for (auto [n, label] : {std::pair{deeds.active, "active days"}, {deeds.total, "tasks in a year"}, {deeds.best, "longest"}}) {
        const int wide = std::max(measure(counted(n), 20, true), measure(label, 12));
        text(counted(n), right, y + 34, 20, fg, true, 1);
        text(label, right, y + 58, 12, dim, 0, 1);
        right -= wide + 34;
    }
    // Weeks from left to right, Sunday on top. The last column is this week.
    std::tm t{};
    sscanf(now.c_str(), "%d-%d-%d", &t.tm_year, &t.tm_mon, &t.tm_mday);
    t.tm_year -= 1900, --t.tm_mon, t.tm_hour = 12, t.tm_isdst = -1;
    std::mktime(&t);
    const int left = x + (w - 53 * cell - 34) / 2 + 34, top = y + 110;
    const string from = dateAdd(now, -t.tm_wday - 52 * 7);
    float most = 1;
    auto weight = [](const Deed &d) { return (d.study + d.reviews) * 20.f + d.cards; };
    for (auto &[date, d] : deeds.days) most = std::max(most, weight(d));
    const char *week[] = {"Mon", "Wed", "Fri"};
    for (int i = 0; i < 3; ++i) text(week[i], left - 10, top + cell * (2 * i + 1) + side / 2, 11, dim, 0, 1);
    auto square = [&](float cx, float cy, int level) { daySquare(cx, cy, side, level); };
    string month;
    for (int i = 0; i < 53 * 7; ++i) {
        const string date = dateAdd(from, i);
        if (date > now) break;
        const int cx = left + i / 7 * cell, cy = top + i % 7 * cell;
        if (i % 7 == 0 && date.substr(0, 7) != month) {
            if (!month.empty() || date.substr(8) <= "14") {
                std::tm m{};
                m.tm_mon = std::atoi(date.c_str() + 5) - 1;
                char name[8];
                std::strftime(name, sizeof name, "%b", &m);
                if (i / 7 < 51) text(name, cx, top - 14, 11, dim);
            }
            month = date.substr(0, 7);
        }
        const auto it = deeds.days.find(date);
        const int level = it == deeds.days.end() ? 0 : std::clamp(int(std::ceil(std::sqrt(weight(it->second) / most) * 4)), 1, 4);
        square(cx, cy, level);
        const Box v{cx, cy, side, side};
        if (date == now) frameLine(v, fg, 200);
        if (!drawingBackdrop && overlap({cx - 1, cy - 1, cell, cell}, mineBox).has(mx, my)) {
            string what;
            if (it != deeds.days.end())
                for (auto [n, name] : {std::pair{it->second.study, "study day"}, {it->second.reviews, "study review"}, {it->second.cards, "Anki card"}})
                    if (n) what += (what.empty() ? "" : ", ") + many(n, name);
            usageHint = studyDay(date, true) + "\n" + (what.empty() ? "Nothing done" : what);
            usageHintX = mx, usageHintY = my;
        }
    }
    const int foot = top + 7 * cell + 16;
    text("Study days, study reviews and Anki reviews count.", left, foot, 12, dim);
    const int lx = left + 53 * cell - 5 * cell - 40;
    text("Less", lx - 8, foot, 11, dim, 0, 1);
    for (int i = 0; i < 5; ++i) square(lx + i * cell, foot - side / 2, i);
    text("More", lx + 5 * cell + 5, foot, 11, dim);
    return tall;
}
