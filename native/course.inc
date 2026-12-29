// Study: say what you want to learn and OpenClaw separates the topics, plans the days and writes lessons and tests.
// The helper (gateway/course.mjs) reads what the agent wrote and keeps the progress. The talk is an ordinary OpenClaw
// chat that belongs to the subject. Included in Native.
static constexpr int CoursePage = 11;
struct Course {
    struct Topic { string id, title, why; double hours; };
    struct Day { int n; string date, title; std::vector<string> topics, goals; bool review, ready, done; int score, total; };
    string id, subject, chat, title, summary, error, recommend, why, span, model;
    int week = 5, minutes = 40;
    std::set<string> off{};
    std::vector<Topic> topics{};
    std::vector<Day> days{};
    const Day *day(int n) const { for (auto &d : days) if (d.n == n) return &d; return nullptr; }
    const Day *next() const { for (auto &d : days) if (!d.done) return &d; return nullptr; }
    int finished() const { return std::count_if(days.begin(), days.end(), [](auto &d) { return d.done; }); }
};
std::vector<Course> courses;
string courseId, courseToday;
int courseDay = 0; // 0 shows the topics
struct Lesson { // The day on the screen
    struct Question { string q, why; std::vector<string> options; int answer; };
    int day = 0;
    bool known = false, ready = false;
    string text{}, error{};
    std::vector<Question> test{};
    std::vector<int> picks{};
    bool checked = false;
} lesson;
std::map<string, string> courseAsks; // What still has to be said to OpenClaw, by subject
string courseMaking, courseBefore;
bool coursesAsked = false, courseWatched = false, planning = false, courseTalk = false;
int planSpan = 1, planStart = 0, planWeek = 5, planMinutes = 40;
Box courseSide{}, courseBody{}, courseList{};
int courseScroll = 0, courseMost = 0, courseListScroll = 0, courseListMost = 0;
std::vector<string> hitCourses, hitTopics;
std::vector<int> hitDays;
Course *courseBy(const string &id) {
    for (auto &c : courses) if (c.id == id) return &c;
    return nullptr;
}
const Course *courseNow() const { return const_cast<Native *>(this)->courseBy(courseId); }
const Course *courseOf(const string &key) const {
    for (auto &c : courses) if (!key.empty() && c.chat == key) return &c;
    return nullptr;
}
bool inCourse() const { return s.live && (s.page == CoursePage || (onTasks() && taskOpen)) && courseNow(); }
bool courseChat() const { return inCourse() && !courseNow()->chat.empty() && chat.key == courseNow()->chat; }
bool courseBusy() const { return inCourse() && (courseAsks.contains(courseId) || !courseMaking.empty() || (courseChat() && working())); }
int coursesDue() const {
    return std::count_if(courses.begin(), courses.end(), [&](auto &c) { const auto *d = c.next(); return d && d->date <= courseToday; });
}
void tellCourse(const char *op, Json_t more = Json_t::object()) {
    more["op"] = string("course-") + op;
    if (!more.contains("id")) more["id"] = courseId;
    chat.tell(more);
}
void showCourseDay(int n) {
    courseDay = n;
    courseScroll = 0;
    planning = false;
    lesson = {n};
    if (n) tellCourse("day", {{"day", n}});
    else tellCourse("shut");
}
void openCourse(const string &id) {
    if (id != courseId) courseTalk = false;
    courseId = id;
    courseListScroll = 0;
    const auto *c = courseNow();
    const auto *d = c ? c->next() : nullptr;
    planSpan = 3;
    showCourseDay(d ? d->n : 0);
    s.act(Page + CoursePage);
}
void askCourse(const char *step, Json_t more = Json_t::object()) {
    more["step"] = step;
    tellCourse("ask", more);
}
void courseEvent(const Json_t &e) {
    const string type = e.at("type");
    if (type == "course-prompt") return void(courseAsks[e.at("id")] = e.at("text"));
    if (type == "course-failed") return say("That did not work. Try again.");
    if (type == "course-day") {
        if (e.at("id") != courseId || e.at("day") != courseDay) return;
        Lesson now{courseDay, true, e.at("ready"), e.at("lesson"), e.at("error")};
        for (auto &q : e.at("test")) now.test.push_back({q.at("q"), q.at("why"), q.at("options").get<std::vector<string>>(), q.at("answer")});
        now.picks = e.at("answers").get<std::vector<int>>();
        now.checked = !now.picks.empty();
        if (now.picks.empty()) now.picks.assign(now.test.size(), -1);
        // What was already chosen stays when the same test arrives again.
        if (!now.checked && !lesson.checked && lesson.day == now.day && lesson.test.size() == now.test.size() && std::equal(now.test.begin(), now.test.end(), lesson.test.begin(), [](auto &a, auto &b) { return a.q == b.q && a.options == b.options; })) now.picks = lesson.picks;
        lesson = std::move(now);
        courseLaid.clear();
        return;
    }
    if (type != "courses") return;
    const auto *old = courseNow();
    const bool hadDays = old && !old->days.empty(), hadPlan = old && !old->recommend.empty();
    courses.clear();
    courseToday = e.at("today");
    for (auto &v : e.at("items")) {
        Course c{v.at("id"), v.at("subject"), v.at("chat"), v.at("title"), v.at("summary"), v.at("error"), v.at("recommend").at("span"), v.at("recommend").at("why"), v.at("span"), v.value("model", string{}), v.at("week"), v.at("minutes")};
        for (auto &x : v.at("off")) c.off.insert(x.get<string>());
        for (auto &t : v.at("topics")) c.topics.push_back({t.at("id"), t.at("title"), t.at("why"), t.at("hours")});
        for (auto &d : v.at("days")) c.days.push_back({d.at("n"), d.at("date"), d.at("title"), d.at("topics").get<std::vector<string>>(), d.at("goals").get<std::vector<string>>(), d.at("review"), d.at("ready"), d.at("done"), d.at("score"), d.at("total")});
        courses.push_back(std::move(c));
    }
    const auto *c = courseNow();
    if (!c) return;
    if (!hadPlan && !c->recommend.empty()) planSpan = 3;
    if (!hadDays && !c->days.empty() && !courseDay && c->next() && old) showCourseDay(c->next()->n); // The plan has just arrived.
    if (courseDay && !c->day(courseDay)) showCourseDay(0);
}
void pollCourse() {
    chat.course = [this](const Json_t &e) { courseEvent(e); };
    if (!chat.child) return void(coursesAsked = courseWatched = false);
    if (!coursesAsked) coursesAsked = true, chat.tell({{"op", "course-list"}});
    const bool want = s.live && (s.page == CoursePage || onTasks());
    if (want != courseWatched) courseWatched = want, chat.tell({{"op", "course-watch"}, {"on", want}});
    if (!courseMaking.empty() && !chat.creating) { // The conversation of this subject exists now.
        if (auto *c = courseBy(courseMaking); c && chat.key != courseBefore && !chat.key.empty()) {
            c->chat = chat.key;
            chat.tell({{"op", "course-chat"}, {"id", c->id}, {"chat", c->chat}});
        } else courseAsks.erase(courseMaking);
        courseMaking.clear();
    }
    if (!inCourse() || !courseMaking.empty()) return;
    const auto it = courseAsks.find(courseId);
    if (it == courseAsks.end()) return;
    if (!chat.find(courseNow()->chat)) {
        if (chat.online && chat.write && chat.pending.empty() && !chat.creating) {
            courseBefore = chat.key;
            courseMaking = courseId;
            chat.newChat("Study", "Study: " + courseNow()->subject, courseNow()->model);
        }
    } else if (courseChat() && chat.sendable() && !chat.active) {
        const string prompt = it->second;
        courseAsks.erase(it);
        auto &d = chat.draft();
        const auto kept = d;
        d = {prompt, prompt.size(), {}};
        chat.send();
        chat.drafts[chat.key] = kept; // What was being typed stays.
    }
}
// Writing ----------------------------------------------------------------------
static string studyDay(const string &date, bool full = false) {
    int y, m, d;
    if (sscanf(date.c_str(), "%d-%d-%d", &y, &m, &d) != 3) return date;
    std::tm t{};
    t.tm_year = y - 1900, t.tm_mon = m - 1, t.tm_mday = d, t.tm_hour = 12;
    std::mktime(&t);
    char out[48];
    std::strftime(out, sizeof out, full ? "%A, %B %e" : "%a, %b %e", &t);
    string v = out;
    if (const auto two = v.find("  "); two != string::npos) v.erase(two, 1);
    return v;
}
static string datePlus(int days) {
    const std::time_t t = std::time(nullptr) + days * 86400LL;
    char out[16];
    std::strftime(out, sizeof out, "%Y-%m-%d", std::localtime(&t));
    return out;
}
static int toMonday() {
    const std::time_t t = std::time(nullptr);
    const int day = std::localtime(&t)->tm_wday;
    return (8 - day) % 7 ? (8 - day) % 7 : 7;
}
int paragraph(const string &value, int x, int y, int w, int size, Color c, bool paint = true) { // Returns its height
    const int step = size + 7;
    int h = 0;
    for (auto &l : wrap(value, w, size)) {
        if (paint) text(value.substr(l.start, l.end - l.start), x, y + h + step / 2, size, c);
        h += step;
    }
    return h;
}
// Markdown of the lesson and the test, laid out once for each width.
std::map<string, Block> courseLaid;
Block &courseText(const string &name, const string &source, int width) {
    const string key = name + ':' + to_string(width) + ':' + to_string(int(scale * 1000)) + ':' + to_string(fontPick);
    if (auto it = courseLaid.find(key); it != courseLaid.end()) return it->second;
    return courseLaid[key] = layoutBlock(source, {{source, {}, false}}, false, width);
}
static int tallOf(const Block &b) {
    int h = 0;
    for (auto &l : b.lines) h += l.height;
    return h;
}
int courseMark(const string &name, const string &source, int x, int y, int w, Box clip) {
    auto &b = courseText(name, source, w);
    int at = y;
    for (auto &l : b.lines) {
        if (at + l.height > clip.y && at < clip.y + clip.h) richLine(b, l, x, at, w, clip);
        at += l.height;
    }
    return at - y;
}
void courseMessage(Box b, const string &title, const string &sub, bool busy) {
    const int mid = b.x + b.w / 2, cy = b.y + b.h / 2 - 30;
    if (busy) claw(mid - 15, cy - 72, 30);
    else icon("course", mid - 18, cy - 74, 36, ice);
    text(fit(title, b.w - 40, 19, true), mid, cy, 19, fg, true, 2);
    int y = cy + 28;
    for (auto &l : wrap(sub, std::min(460, b.w - 50), 13)) text(sub.substr(l.start, l.end - l.start), mid, y, 13, dim, 0, 2), y += 20;
}
bool chip(Box b, int action, const string &label, bool on, bool can = true) {
    const bool over = can && hit(b, action);
    if (on && ascii()) rect(b, over ? 0xffffff : 0xdcdce2, 14); // The one chosen has to stand out on black.
    else surface(b, b.h / 2, on ? Glass::Ice : Glass::Clear, over, pressed == action);
    text(label, b.x + b.w / 2, b.y + b.h / 2, 13, on ? ascii() ? 0x0c0c0e : ink : !can ? dim : over ? fg : ice, true, 2);
    return over;
}
// The topics, and the time to study them -----------------------------------------
// How long it takes with the time chosen: the hours of the topics that stay, less what is done, and room for reviews.
struct Need { double hours = 0; int days = 0; string label; };
Need needOf(const Course &c) const {
    Need n;
    for (auto &t : c.topics) {
        if (c.off.contains(t.id)) continue;
        const auto on = [&](auto &d) { return std::ranges::contains(d.topics, t.id); };
        const int all = std::count_if(c.days.begin(), c.days.end(), on), done = std::count_if(c.days.begin(), c.days.end(), [&](auto &d) { return d.done && on(d); });
        n.hours += t.hours * (all ? 1. - double(done) / all : 1.);
    }
    if (n.hours <= 0) return n;
    const int sessions = std::max(1, int(std::ceil(n.hours * 60 * Review15 / planMinutes)));
    n.days = std::clamp(int(std::ceil(sessions * 7. / planWeek)), 3, 364);
    if (n.days > 13) n.days = std::min(364, (n.days + 6) / 7 * 7);
    n.label = n.days > 13 ? to_string(n.days / 7) + " weeks" : to_string(n.days) + " days";
    return n;
}
static constexpr double Review15 = 1.15; // Reviews and the final test
static string hoursText(double h) {
    const int tenths = int(std::lround(h * 10));
    return to_string(tenths / 10) + (tenths % 10 ? "." + to_string(tenths % 10) : "") + " h";
}
// What to say about the time chosen, and whether it is a warning.
std::pair<string, bool> planWords(const Course &c, const Need &n) const {
    static constexpr int length[] = {7, 30, 91};
    static constexpr const char *name[] = {"1 week", "1 month", "3 months"};
    if (n.hours <= 0) return {c.why.empty() ? "" : "Recommended: " + c.why, false};
    const string pace = to_string(planWeek) + " days a week, " + (planMinutes == 60 ? "1 hour" : to_string(planMinutes) + " min") + " a day";
    const string base = "Recommended: " + n.label + ". " + hoursText(n.hours) + " of topics and their reviews, " + pace + ".";
    const double fits = planSpan < 3 ? length[planSpan] / 7. * planWeek * planMinutes / 60 / Review15 : 0;
    if (planSpan < 3 && fits < n.hours * .93) return {string(name[planSpan]) + " has room for about " + hoursText(fits) + " of the " + hoursText(n.hours) + ". " + base, true};
    if (planSpan == 3 && n.days == 364) return {"Longer than a year at " + pace + ". Study more each week, or untick topics.", true};
    return {base, false};
}
int plannerHeight(const Course &c, int w) const { const auto words = planWords(c, needOf(c)).first; return 214 + (words.empty() ? 0 : 6 + int(const_cast<Native *>(this)->wrap(words, w - 36, 12).size()) * 19); }
void planner(const Course &c, Box b) {
    divider(b.x + 6, b.y, b.w - 12);
    const bool busy = courseBusy(), can = !busy && chat.online && chat.write;
    int y = b.y + 14;
    const int left = b.x + 18, from = left + 98, gap = 8;
    auto row = [&](const char *label, std::vector<std::pair<int, string>> names, int now, int width) { // Action and name
        text(label, left, y + 16, 13, dim);
        const int w = std::min(width, (b.x + b.w - 18 - from - gap * (int(names.size()) - 1)) / int(names.size()));
        for (int i = 0; i < int(names.size()); ++i) chip({from + i * (w + gap), y, w, 32}, names[i].first, names[i].second, now == names[i].first, !busy);
        y += 42;
    };
    const auto need = needOf(c);
    const bool small = b.w < 520;
    std::vector<std::pair<int, string>> lengths{{CourseSpan, small ? "1 wk" : "1 week"}, {CourseSpan + 1, small ? "1 mo" : "1 month"}, {CourseSpan + 2, small ? "3 mo" : "3 months"}};
    if (need.days) lengths.insert(lengths.begin(), {CourseSpan + 3, need.label});
    else if (planSpan == 3) planSpan = c.recommend == "week" ? 0 : c.recommend == "quarter" ? 2 : 1;
    row("Study for", lengths, CourseSpan + planSpan, 118);
    if (const auto [words, warn] = planWords(c, need); !words.empty()) y += paragraph(words, left, y - 4, b.w - 36, 12, warn ? 0xff9aa3 : ice) + 6;
    row("Starting", {{CourseStart, "Today"}, {CourseStart + 1, "Tomorrow"}, {CourseStart + 2, "Monday"}}, CourseStart + planStart, 118);
    row("Days a week", {{CourseWeek, "3"}, {CourseWeek + 1, "5"}, {CourseWeek + 2, "7"}}, CourseWeek + (planWeek - 3) / 2, 60);
    row("A day", {{CourseMinutes, "20 min"}, {CourseMinutes + 1, "40 min"}, {CourseMinutes + 2, "1 hour"}}, CourseMinutes + planMinutes / 20 - 1, 86);
    const int left2 = std::count_if(c.topics.begin(), c.topics.end(), [&](auto &t) { return !c.off.contains(t.id); });
    const Box go{b.x + b.w - 206, y - 40, 190, 38};
    chatButton(b.w > 560 ? go : Box{b.x + b.w - 178, y - 40, 162, 38}, CourseMake, busy ? "Making the plan…" : c.days.empty() ? "Make my study plan" : "Make a new plan", can && left2 > 0, true);
}
void courseTopics(const Course &c, Box b) {
    const bool busy = courseBusy();
    if (c.topics.empty()) {
        if (busy) return courseMessage(b, "Separating the topics…", "OpenClaw is working out what this subject needs. If it asks you something, the question opens in the chat.", true);
        if (!c.error.empty()) courseMessage(b, c.error, "OpenClaw can check what it wrote and correct it.", false);
        else courseMessage(b, "No topics yet", "OpenClaw separates the subject into topics. Then you choose what stays and how long you want to study.", false);
        return chatButton({b.x + b.w / 2 - 95, b.y + b.h / 2 + 50, 190, 40}, c.error.empty() ? CourseTopics : CourseFix, c.error.empty() ? "Separate the topics" : "Ask it to correct it", chat.online && chat.write, true);
    }
    const bool plan = c.days.empty() || planning;
    const int foot = plan ? plannerHeight(c, b.w) : 54;
    courseBody = {b.x, b.y, b.w, b.h - foot};
    const SDL_Rect clip{courseBody.x, courseBody.y, courseBody.w, courseBody.h};
    SDL_SetRenderClipRect(r, &clip);
    int y = b.y + 6 - courseScroll;
    const int start = y;
    if (!c.summary.empty()) y += paragraph(c.summary, b.x + 8, y, b.w - 24, 14, 0xdcdce8) + 10;
    if (plan) text("Untick what you do not want to study.", b.x + 8, y + 10, 12, dim), y += 26;
    for (auto &t : c.topics) {
        const int tall = 30 + (t.why.empty() ? 0 : paragraph(t.why, 0, 0, b.w - 120, 12, dim, false)) + 8;
        const Box row{b.x, y, b.w - 10, tall};
        if (y + tall > b.y && y < b.y + courseBody.h) {
            hitTopics.push_back(t.id);
            const int action = CourseTopic + int(hitTopics.size()) - 1;
            const bool on = !c.off.contains(t.id), over = plan && !busy && hit(overlap(row, courseBody), action);
            if (plan) glow(row, 14, over, pressed == action), askRadio(b.x + 10, y + 17, on, true);
            else {
                const int all = std::count_if(c.days.begin(), c.days.end(), [&](auto &d) { return std::ranges::contains(d.topics, t.id); }), done = std::count_if(c.days.begin(), c.days.end(), [&](auto &d) { return d.done && std::ranges::contains(d.topics, t.id); });
                if (all && all == done) icon("check", b.x + 9, y + 8, 17, ice);
                else rect({b.x + 14, y + 13, 8, 8}, on ? ice : dim, 4, on ? 255 : 110);
                if (all) text(to_string(done) + " / " + to_string(all) + " days", row.x + row.w - 12, y + 17, 12, dim, 0, 1);
            }
            text(fit(t.title, b.w - 140, 15, true), b.x + 38, y + 17, 15, on ? fg : dim, true);
            if (plan && t.hours > 0) text((t.hours == int(t.hours) ? to_string(int(t.hours)) : to_string(int(t.hours)) + ".5") + " h", row.x + row.w - 12, y + 17, 12, dim, 0, 1);
            paragraph(t.why, b.x + 38, y + 30, b.w - 120, 12, dim);
        }
        y += tall + 2;
    }
    courseMost = std::max(0, y - start + 10 - courseBody.h);
    SDL_SetRenderClipRect(r, nullptr);
    if (plan) return planner(c, {b.x, b.y + b.h - foot, b.w, foot});
    divider(b.x + 6, b.y + b.h - foot, b.w - 12);
    if (busy) spinner(b.x + 22, b.y + b.h - 23), text("OpenClaw is working…", b.x + 40, b.y + b.h - 23, 13, dim);
    chatButton({b.x + b.w - 170, b.y + b.h - 42, 154, 36}, CoursePlan, "Change the plan", !busy);
}
// One day: goals, lesson and test ------------------------------------------------
void courseDayView(const Course &c, const Course::Day &d, Box b) {
    const bool busy = courseBusy(), can = chat.online && chat.write && !busy;
    if (!lesson.known) return;
    if (!lesson.ready || !lesson.error.empty()) {
        if (busy) return courseMessage(b, "Preparing…", "The lesson and the test appear here as soon as they are written.", true);
        string goals;
        for (auto &g : d.goals) goals += (goals.empty() ? "" : "  ·  ") + g;
        courseMessage(b, lesson.error.empty() ? "This day is not prepared yet" : lesson.error, goals.empty() ? "OpenClaw writes it from what you did and missed so far." : goals, false);
        return chatButton({b.x + b.w / 2 - 95, b.y + b.h / 2 + 56, 190, 40}, lesson.error.empty() ? CoursePrepare : CourseFix, lesson.error.empty() ? "Prepare this day" : "Ask it to correct it", can, true);
    }
    constexpr int foot = 58;
    courseBody = {b.x, b.y, b.w, b.h - foot};
    const SDL_Rect clip{courseBody.x, courseBody.y, courseBody.w, courseBody.h};
    SDL_SetRenderClipRect(r, &clip);
    const int left = b.x + 10, w = b.w - 34;
    int y = b.y + 6 - courseScroll;
    const int start = y;
    if (!d.goals.empty()) {
        text("GOALS", left, y + 8, 11, ice, true), y += 22;
        for (auto &g : d.goals) rect({left + 3, y + 8, 5, 5}, ice, 2), y += paragraph(g, left + 18, y, w - 18, 13, fg) + 2;
        y += 12;
    }
    if (!lesson.text.empty()) y += courseMark("lesson", lesson.text, left, y, w, courseBody) + 22;
    if (!lesson.test.empty()) {
        divider(left, y, w), y += 18;
        text("TEST", left, y + 8, 11, ice, true), y += 26;
    }
    for (int i = 0; i < int(lesson.test.size()); ++i) {
        const auto &q = lesson.test[i];
        const string name = "q" + to_string(i);
        text(to_string(i + 1), left + 2, y + 12, 15, ice, true);
        y += courseMark(name, q.q, left + 28, y, w - 28, courseBody) + 8;
        for (int k = 0; k < int(q.options.size()); ++k) {
            const string part = name + "o" + to_string(k);
            const int tall = std::max(38, tallOf(courseText(part, q.options[k], w - 84)) + 14);
            const Box row{left + 24, y, w - 24, tall};
            const int action = CourseOption + i * 8 + k;
            const bool picked = lesson.picks[i] == k, right = q.answer == k, over = !lesson.checked && hit(overlap(row, courseBody), action);
            if (row.y + row.h > b.y && row.y < b.y + courseBody.h) {
                if (lesson.checked && (right || picked)) {
                    frameFill(row, right ? 0x7fe0a0 : 0xff5e6b, right ? 34 : 38);
                    keepColor = true;
                    frameLine(row, right ? 0x7fe0a0 : 0xff7580, 170);
                    keepColor = false;
                } else picked ? surface(row, 13, Glass::Selected, over, pressed == action) : glow(row, 13, over, pressed == action);
                if (lesson.checked && right) icon("check", row.x + 12, row.y + tall / 2 - 8, 16, 0x9ff0b8);
                else if (lesson.checked && picked) icon("close", row.x + 12, row.y + tall / 2 - 8, 16, 0xff9aa3);
                else askRadio(row.x + 12, row.y + tall / 2, picked, false);
                courseMark(part, q.options[k], row.x + 42, row.y + (tall - tallOf(courseText(part, q.options[k], w - 84))) / 2, w - 84, courseBody);
            }
            y += tall + 4;
        }
        if (lesson.checked && !q.why.empty()) y += 4 + courseMark(name + "w", q.why, left + 34, y + 4, w - 40, courseBody);
        y += 20;
    }
    courseMost = std::max(0, y - start + 6 - courseBody.h);
    SDL_SetRenderClipRect(r, nullptr);
    // What comes next
    const int line = b.y + b.h - foot, cy = line + 31;
    divider(b.x + 6, line, b.w - 12);
    int right = b.x + b.w - 14;
    auto button = [&](int action, const string &label, bool on, bool primary) {
        const int bw = measure(label, 13, true) + 36;
        right -= bw;
        chatButton({right, cy - 18, bw, 36}, action, label, on, primary);
        right -= 10;
    };
    const int answered = std::count_if(lesson.picks.begin(), lesson.picks.end(), [](int v) { return v >= 0; }), all = lesson.test.size();
    string status;
    if (d.done) {
        if (onTasks()) button(TaskBack, "Back to tasks", true, true);
        else if (c.day(d.n + 1)) button(CourseNext, "Next day", true, true);
        if (d.total > d.score) button(CourseMistakes, "Explain what I missed", can, d.n == int(c.days.size()));
        button(CourseAgain, all ? "Try again" : "Not done yet", true, false);
        status = d.total ? to_string(d.score) + " of " + to_string(d.total) + " right" : "Done";
    } else if (all) {
        button(CourseCheck, "Check answers", answered == all, true);
        status = to_string(answered) + " of " + to_string(all) + " answered";
    } else button(CourseCheck, "Mark as done", true, true);
    if (busy) spinner(b.x + 22, cy), status = "OpenClaw is working…";
    if (right - b.x > 90) text(fit(status, right - b.x - 50, 13, true), b.x + (busy ? 40 : 14), cy, 13, d.done ? fg : dim, d.done);
}
// The page ---------------------------------------------------------------------
void courseTree() { // The plan, beside the menu
    const auto &c = *courseNow();
    const int x = s.side() - 6, l = treeRoom + 14, done = c.finished(), all = c.days.size();
    text(fit(c.title, l - 40, 16, true), x + 20, 42, 16, fg, true);
    text(all ? to_string(done) + " of " + many(all, "day") + "  ·  " + to_string(100 * done / all) + "%" : c.topics.empty() ? "Getting started" : many(c.topics.size(), "topic"), x + 20, 66, 12, dim);
    progress({x + 20, 82, l - 40, 6}, all ? float(done) / all : 0);
    int top = 104;
    const auto *next = c.next();
    if (next && next->date < courseToday) { // Nobody studies every day.
        chatButton({x + 15, top, l - 30, 34}, CourseResume, "Continue from today", true);
        top += 44;
    }
    courseList = {x + 14, top, l - 24, s.h - 28 - top};
    const Box b = courseList;
    const SDL_Rect clip{b.x, b.y, b.w, b.h};
    SDL_SetRenderClipRect(r, &clip);
    int y = b.y - courseListScroll, stemTo = 0;
    const int start = y;
    auto row = [&](int n, int left, int tall) {
        hitDays.push_back(n);
        const Box v{left, y, b.x + b.w - 7 - left, tall - 3};
        const int action = CourseDayRow + int(hitDays.size()) - 1;
        const bool over = hit(overlap(v, b), action), now = courseDay == n;
        now ? surface(v, 13, Glass::Selected, over, pressed == action) : glow(v, 13, over, pressed == action);
        if (now) stemTo = v.y + v.h / 2;
        return v;
    };
    const Box topics = row(0, b.x, 40);
    icon("book", topics.x + 12, topics.y + 10, 17, ice);
    text("Topics", topics.x + 40, topics.y + 18, 14, fg, true);
    text(to_string(c.topics.size()), topics.x + topics.w - 10, topics.y + 18, 12, dim, 0, 1);
    y += 46;
    int week = -1, knot = 0;
    std::time_t first = 0;
    for (size_t i = 0; i < c.days.size(); ++i) {
        const auto &d = c.days[i];
        std::tm t{};
        sscanf(d.date.c_str(), "%d-%d-%d", &t.tm_year, &t.tm_mon, &t.tm_mday);
        t.tm_year -= 1900, --t.tm_mon, t.tm_hour = 12;
        const auto at = std::mktime(&t);
        if (!i) first = at;
        if (const int w = int((at - first) / 604800); w != week) {
            week = w;
            text("WEEK " + to_string(w + 1), b.x + 6, y + 10, 10, ice, true);
            y += 26;
            knot = y - 8;
        }
        if (y + 48 > b.y && y < b.y + b.h) {
            const bool last = i + 1 == c.days.size();
            branch(b.x + 12, std::max(knot, b.y - 20), y + 22, b.x + 26, last);
            const Box v = row(d.n, b.x + 26, 48);
            const bool today = d.date == courseToday, late = !d.done && d.date < courseToday;
            if (d.done) icon("check", v.x + 9, v.y + 14, 16, ice);
            else if (d.review) icon("rotate", v.x + 10, v.y + 15, 14, today ? fg : dim);
            else rect({v.x + 13, v.y + 18, 8, 8}, today ? 0xffffff : dim, 4, d.ready || today ? 255 : 110);
            const string side = d.total && d.done ? to_string(d.score) + "/" + to_string(d.total) : "";
            text(fit(d.title, v.w - 50 - (side.empty() ? 0 : 30), 13, true), v.x + 34, v.y + 14, 13, d.done && courseDay != d.n ? 0xc4c4d0 : fg, true);
            text(today ? "Today" : studyDay(d.date), v.x + 34, v.y + 32, 11, today ? ice : late ? accent : dim, today);
            text(side, v.x + v.w - 9, v.y + 14, 12, ice, 0, 1);
        }
        knot = y + 22;
        y += 48;
    }
    SDL_SetRenderClipRect(r, nullptr);
    courseListMost = std::max(0, y - start - b.h);
    if (courseListMost) {
        const int thumb = std::max(28, b.h * b.h / (b.h + courseListMost));
        rect({b.x + b.w - 3, b.y + (b.h - thumb) * courseListScroll / courseListMost, 3, thumb}, ice, 1, 100);
    }
    treeStem(CoursePage, stemTo, b);
}
void courseOverview(int x, int w) {
    const int count = courses.size(), tall = count ? std::min(s.h - 116, 70 + 74 * count) : 210;
    const Box b{x, 90, w, tall};
    surface(b, 25, Glass::Smoke);
    heading("Study", x + 24, 122, 17);
    chatButton({x + w - 142, 104, 122, 34}, CourseNew, "+  New study", chat.child);
    if (!count) {
        text("What do you want to learn?", x + 24, 174, 18, fg, true);
        paragraph("Say a subject, C++ for example. OpenClaw separates the topics, you choose what stays and for how long, and each day gets a lesson and a test.", x + 24, 192, std::min(w - 48, 720), 14, dim);
        return;
    }
    courseBody = {x + 8, 142, w - 16, tall - 62};
    courseMost = std::max(0, 74 * count - courseBody.h);
    const SDL_Rect clip{courseBody.x, courseBody.y, courseBody.w, courseBody.h};
    SDL_SetRenderClipRect(r, &clip);
    for (int i = 0; i < count; ++i) {
        const auto &c = courses[i];
        const int y = courseBody.y + i * 74 - courseScroll;
        if (i) divider(x + 24, y, w - 48);
        const Box row{x + 12, y + 1, w - 24, 72};
        hitCourses.push_back(c.id);
        const int action = CourseRow + int(hitCourses.size()) - 1, right = row.x + row.w - 14, cy = row.y + 36, done = c.finished(), all = c.days.size();
        const bool over = hit(overlap(row, courseBody), action);
        glow(row, 15, over, pressed == action);
        rect({row.x + 12, cy - 21, 42, 42}, ice, 13, 28);
        icon("course", row.x + 22, cy - 11, 22, ice);
        const auto *next = c.next();
        text(fit(c.title, w - 420, 15, true), row.x + 70, cy - 10, 15, fg, true);
        text(fit(!all ? c.topics.empty() ? "Separating the topics" : "Choose how long you want to study" : !next ? "Finished" : (next->date <= courseToday ? "Today: " : studyDay(next->date) + ": ") + next->title, w - 420, 12), row.x + 70, cy + 11, 12, next && next->date <= courseToday ? ice : dim);
        const auto *talk = chat.find(c.chat);
        if (talk && talk->active) spinner(right - 28, cy);
        icon("next", right - 12, cy - 8, 16, dim);
        if (all) {
            text(to_string(done) + " / " + many(all, "day"), right - 50, cy - 9, 12, dim, 0, 1);
            progress({right - 210, cy + 8, 160, 5}, float(done) / all);
        }
    }
    SDL_SetRenderClipRect(r, nullptr);
}
void coursePage(int x, int w) {
    courseSide = courseBody = {};
    transcriptBox = editorBox = {};
    panelBox = panelBody = gripBox = {};
    courseMost = 0;
    courseScroll = std::max(0, courseScroll);
    if (!inCourse()) return courseOverview(x, w), void(courseScroll = std::clamp(courseScroll, 0, courseMost));
    const auto &c = *courseNow();
    const int h = s.h - 109, gap = 14, side = std::clamp(w * 40 / 100, 340, 500);
    const bool room = w - side - gap >= 430;
    if (!room && courseTalk) { // One of them at a time
        courseSide = {x, 83, w, h};
        talkBeside(courseSide);
        return;
    }
    const Box b{x, 83, room ? w - side - gap : w, h};
    surface(b, 25, Glass::Smoke);
    int end = b.x + b.w - 20;
    if (onTasks()) chatButton({end - 76, 108, 76, 34}, TaskBack, "Back", true), end -= 90;
    if (!room) chatButton({end - 76, 108, 76, 34}, CourseTalk, "Chat", true), end -= 90;
    const auto *d = c.day(courseDay);
    text(fit(d ? "Day " + to_string(d->n) + "  ·  " + d->title : "Topics", end - b.x - 26, 18, true), b.x + 22, 113, 18, fg, true);
    string sub = c.title;
    if (d) {
        sub = (d->date == courseToday ? "Today" : studyDay(d->date, true)) + (d->review ? "  ·  Review" : "");
        string names;
        for (auto &t : c.topics) if (std::ranges::contains(d->topics, t.id)) names += (names.empty() ? "" : ", ") + t.title;
        if (!names.empty()) sub += "  ·  " + names;
    }
    text(fit(sub, end - b.x - 26, 12), b.x + 22, 139, 12, ice);
    divider(b.x + 20, 161, b.w - 40);
    const Box body{b.x + 14, 172, b.w - 28, b.y + b.h - 172 - 8};
    d ? courseDayView(c, *d, body) : courseTopics(c, body);
    courseScroll = std::clamp(courseScroll, 0, courseMost);
    if (courseMost && courseBody.w) {
        const int thumb = std::max(30, courseBody.h * courseBody.h / (courseBody.h + courseMost));
        rect({b.x + b.w - 11, courseBody.y + (courseBody.h - thumb) * courseScroll / courseMost, 4, thumb}, ice, 2, 120);
    }
    if (room) talkBeside(courseSide = {x + w - side, 83, side, h});
}
void talkBeside(Box b) {
    const bool narrow = courseTalk && b.w == s.w - edge() - 56;
    sideChat(b, "Chat", courseChat() && chat.find(chat.key), courseBusy() ? "Asking OpenClaw…" : "Ask about what you study", "Doubts, more examples or changes to the plan. OpenClaw knows this subject, your days and what you missed.");
    if (narrow) chatButton({b.x + b.w - 96, 108, 76, 34}, CourseTalk, "Back", true);
}
bool courseAction(int a) {
    if (a == Page + CoursePage) return courseId.clear(), courseScroll = 0, tellCourse("shut", {{"id", ""}}), learningOpen = true, false; // Always the overview
    if (a >= CourseOption && a < CourseOption + 400) {
        const int i = (a - CourseOption) / 8, k = (a - CourseOption) % 8;
        if (!lesson.checked && i < int(lesson.picks.size()) && k < int(lesson.test[i].options.size())) lesson.picks[i] = k;
        return true;
    }
    if (a >= CourseTopic && a < CourseOption) {
        if (auto *c = courseBy(courseId)) {
            const bool on = c->off.contains(pressedKey);
            on ? void(c->off.erase(pressedKey)) : void(c->off.insert(pressedKey));
            tellCourse("topic", {{"topic", pressedKey}, {"on", on}});
        }
        return true;
    }
    if (a >= CourseDayRow && a < CourseTopic) return showCourseDay(std::atoi(pressedKey.c_str())), courseTalk = false, true;
    if (a >= CourseRow && a < CourseDayRow) return openCourse(pressedKey), true;
    if (a >= CourseSpan && a < CourseSpan + 4) return planSpan = a - CourseSpan, true;
    if (a >= CourseStart && a < CourseStart + 3) return planStart = a - CourseStart, true;
    if (a >= CourseWeek && a < CourseWeek + 3) return planWeek = 3 + 2 * (a - CourseWeek), true;
    if (a >= CourseMinutes && a < CourseMinutes + 3) return planMinutes = 20 * (a - CourseMinutes + 1), true;
    if (a == CourseModel) return form.list = !form.list, form.scroll = 0, true;
    if (a >= CourseModelPick && a < TaskTopic) {
        const int i = a - CourseModelPick - 1;
        form.model = i < 0 || !chat.catalog.is_object() || i >= int(chat.catalog["items"].size()) ? "" : chat.catalog["items"][i].at("id").get<string>();
        return form.list = false, true;
    }
    const auto *c = courseNow();
    if (a == CourseNew) chat.request({{"op", "models"}}), openForm({.kind = "course", .title = "New study", .note = "OpenClaw separates the topics first. You choose the time after that.", .submit = "Start", .fields = {{"What do you want to study?", "", "C++"}, {"Level or goal (optional)", "", "I know Python. I want to make games"}}});
    else if (a < CourseTopics || a > CourseTalk || !c) return false;
    else if (a == CourseTopics) askCourse("topics");
    else if (a == CourseFix) askCourse("fix");
    else if (a == CoursePlan) planning = true;
    else if (a == CourseMake) {
        static constexpr const char *names[] = {"week", "month", "quarter", "fit"};
        planning = false;
        askCourse("plan", {{"span", names[planSpan]}, {"length", needOf(*c).days}, {"start", datePlus(planStart == 0 ? 0 : planStart == 1 ? 1 : toMonday())}, {"week", planWeek}, {"minutes", planMinutes}});
    } else if (a == CoursePrepare) askCourse("day", {{"day", courseDay}});
    else if (a == CourseMistakes) askCourse("mistakes", {{"day", courseDay}}), courseTalk = true;
    else if (a == CourseCheck) tellCourse("done", {{"day", courseDay}, {"on", true}, {"answers", lesson.picks}});
    else if (a == CourseAgain) lesson = {courseDay}, tellCourse("done", {{"day", courseDay}, {"on", false}});
    else if (a == CourseNext) showCourseDay(courseDay + 1), courseTalk = false;
    else if (a == CourseResume) tellCourse("resume");
    else if (a == CourseTalk) courseTalk = !courseTalk;
    return true;
}
// The model that will teach it. The default is whatever a new chat gets.
int courseModels(Box b, int y) {
    text("Model", b.x + 28, y + 10, 12, dim, true);
    const Box field{b.x + 26, y + 22, b.w - 52, 38};
    const bool over = hit(field, CourseModel);
    surface(field, 12, Glass::Well, over || form.list, pressed == CourseModel);
    struct Choice { string id, name, side; };
    const string first = chat.catalog.is_object() ? chat.catalog.value("first", string{}) : "";
    std::vector<Choice> list{{"", first.empty() ? "Default" : "Default  ·  " + first, "As a new chat"}};
    if (chat.catalog.is_object()) for (auto &m : chat.catalog.at("items")) list.push_back({m.at("id"), m.at("name"), m.at("provider")});
    for (auto &c : list) if (c.id == form.model) text(fit(c.name, field.w - 60, 14), field.x + 14, field.y + 19, 14, fg);
    for (int k = 0; k < 5; ++k) rect({field.x + field.w - 28 + k, field.y + (form.list ? 21 - k : 17 + k), 9 - 2 * k, 1}, over ? fg : ice);
    y += 68;
    if (!form.list) return y;
    constexpr int shown = 6;
    const int most = std::max(0, int(list.size()) - shown);
    form.scroll = std::clamp(form.scroll, 0, most);
    for (int i = form.scroll; i < std::min(int(list.size()), form.scroll + shown); ++i) {
        const Box row{b.x + 26, y + (i - form.scroll) * 34, b.w - 60, 32};
        const int action = CourseModelPick + i;
        const bool hot = hit(row, action), now = list[i].id == form.model;
        now ? surface(row, 11, Glass::Selected, hot, pressed == action) : glow(row, 11, hot, pressed == action);
        text(fit(list[i].name, row.w - 150, 13, now), row.x + 12, row.y + 16, 13, fg, now);
        text(fit(list[i].side, 120, 12), row.x + row.w - 12, row.y + 16, 12, dim, 0, 1);
    }
    if (most) rect({b.x + b.w - 30, y + (shown * 34 - 40) * form.scroll / most, 3, 38}, ice, 1, 130);
    if (list.size() == 1) text(chat.online ? "Reading the models…" : "OpenClaw is offline", b.x + 38, y + 50, 13, dim);
    return y + shown * 34 + 10;
}
// In OpenClaw these chats stand in groups of their own. Here they already have their pages, so the groups are not shown.
bool onlyOpenClaw(const string &section) const {
    if (section != "category:Study" && section != "category:Anki") return false;
    return std::none_of(chat.rows.begin(), chat.rows.end(), [&](auto &row) { return row.section == section && !courseOf(row.key); });
}
std::set<string> filed; // Put in their group once; moving them elsewhere in OpenClaw is respected.
void fileChats() {
    if (!chat.online || !chat.write || chat.rows.empty() || !prefs.is_object()) return;
    for (auto &row : chat.rows) {
        const char *group = courseOf(row.key) ? "Study" : row.key == study.chat && !study.chat.empty() ? "Anki" : nullptr;
        if (!group || filed.contains(row.key) || row.pinned) continue;
        filed.insert(row.key);
        savePrefs();
        if (row.category.empty()) return chat.move(string(row.key), group); // One at a time
    }
}
void startCourse(const string &subject, const string &note, const string &model = {}) {
    const string id = "s" + to_string(Conversations::now());
    chat.tell({{"op", "course-new"}, {"id", id}, {"subject", subject}, {"note", note}, {"model", model}});
    openCourse(id); // Its page opens when the helper has made the folder.
}
bool courseInput(SDL_Event &e) {
    if (!s.live || (s.page != CoursePage && !inCourse()) || s.modal || overlayOpen()) return false;
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_RIGHT) {
        if (const int a = actionAt(e.button.x, e.button.y); a >= CourseRow && a < CourseDayRow) {
            const string id = target(a);
            closeOverlays();
            menuSection = "course:" + id;
            menuX = e.button.x, menuY = e.button.y;
            return true;
        }
        return false;
    }
    if (e.type != SDL_EVENT_MOUSE_WHEEL) return false;
    const int by = -int(std::lround(e.wheel.y * (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1) * 66));
    if (!onTasks() && inCourse() && courseList.has(mx, my)) return courseListScroll = std::clamp(courseListScroll + by, 0, courseListMost), true;
    if (courseBody.has(mx, my)) return courseScroll = std::clamp(courseScroll + by, 0, courseMost), true;
    return false;
}
