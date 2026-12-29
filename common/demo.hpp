#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
using std::string;
using std::to_string;
#ifdef DEMO_B
inline constexpr char variant[] = "B  /  RmlUi";
#else
inline constexpr char variant[] = "A  /  Native UI";
#endif
inline const char *fonts[] = {"/usr/share/fonts/noto/NotoSans-Regular.ttf",
                              "/usr/share/fonts/noto/NotoSans-Bold.ttf"};
struct Entry {
    string title, sub;
};
inline const string nav[] = {"Overview", "Conversations", "Learning",  "Tasks",
                             "Projects", "Library",       "Playground", "Anki", "Usage", "Profile", "Settings", "Study"};
inline const string icons[] = {"home", "chat", "study", "tasks", "project", "book", "cube", "cards", "usage", "user", "settings", "course"};
inline const std::vector<Entry> items[] = {
    {},
    {{"Vulkan fluid simulation", "12 min ago"},
     {"Main scene lighting", "2 hr ago"},
     {"C++ pointer review", "Yesterday"}},
    {{"Modern C++", "Ownership and smart pointers"},
     {"Vulkan", "Command queues"},
     {"Blender", "Topology for animation"},
     {"Shaders", "UV coordinates"}},
    {{"Adjust the village lighting", "Harbor"},
     {"Review smart pointers", "C++"},
     {"Test the fluid mesh", "Vulkan"}},
    {{"Harbor", "Unity  /  3D environment"},
     {"Clanker Center", "C++  /  Interface"},
     {"Fluid Lab", "Vulkan  /  Simulation"}},
    {{"Rendering notes.md", "Vulkan"},
     {"Materials guide.md", "Blender"},
     {"Development journal.md", "Harbor"}},
    {{"Parametric waves", "Simulation"}, {"Mesh viewer", "3D model"}, {"Color study", "Shader"}}};
inline const string times[] = {"8 min ago", "1 hr ago", "Yesterday"};
inline const string days[][7] = {{"Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed"},
                                 {"11/24", "11/29", "12/04", "12/09", "12/14", "12/19", "12/23"}};
inline const string questions[] = {"How many unique_ptrs can own the same object?",
                                   "What does a command queue receive?", "Why use edge loops?",
                                   "What do UV coordinates represent?"};
inline const string answers[] = {"Only one at a time.", "Work submitted to the GPU.",
                                 "To control edge flow and deformation.",
                                 "Positions in the 2D texture space."};
enum Action { Collapse = 1, Search, Period, Review, Close, Reveal, Next, Motion, SwitchTheme, Page = 10, Theme = 30, Detail = 100 };
struct State {
    int w = 1320, h = 840, page = 0, modal = 0, question = 0;
    bool compact = false, month = false, revealed = false;
    std::array<bool, 3> checked{};
    string query;
    bool live = false;
    int reviews = 4;  // Below zero: not known yet
    int tasks = -1;   // For today in a live window; below zero the examples count
    string folder;    // Where a live window keeps its preferences; checks leave it empty
    static constexpr int Pso = 0, Jupiter = 1, Ascii = 2, Looks = 3;
    static constexpr const char *lookName[] = {"PSO J318.5", "Jupiter", "ASCII Void"};
    static constexpr const char *lookNote[] = {"Art Deco, faceted", "Aurora, soft glass", "Black soft UI, live ASCII"};
    int theme = Pso;
    bool paused = false;
    double seconds = 0;
    bool animating() const {
#ifdef DEMO_B
        return false;
#else
        return !paused && !page && !modal;
#endif
    }
    int revision = 0;
    int side() const { return compact ? 76 : 222; }
    int todo() const { return 3 - std::count(checked.begin(), checked.end(), true); }
    string summary() const {
        int n = tasks < 0 ? todo() : tasks;
        return "You have " + (reviews < 0 ? "" : to_string(reviews) + (reviews == 1 ? " review" : " reviews") + " and ") +
               (n == 0 ? string("no tasks") : to_string(n) + (n == 1 ? " task" : " tasks")) + " due today.";
    }
    int rowAction(int p, int i) const { return Detail + p * 10 + i; }
    void act(int a) {
        if (!a)
            return;
        revision++;
        if (a == Motion)
            paused = !paused;
        else if (a >= Theme && a < Theme + Looks) {
            if (!modal)
                theme = a - Theme;
        }
        else if (a == Collapse)
            compact = !compact;
        else if (a == Period)
            month = !month;
        else if (a == Close)
            modal = 0;
        else if (a == Search) {
            modal = Search;
            query.clear();
        } else if (a == Review) {
            modal = Review;
            question = 0;
            revealed = false;
        } else if (a == Reveal)
            revealed = true;
        else if (a == Next) {
            revealed = false;
            if (++question == 4)
                modal = 0;
        } else if (a >= Page && a < Page + int(std::size(nav))) {
            page = a - Page;
            modal = 0;
        } else if (a >= Detail) {
            int p = (a - Detail) / 10, i = a % 10;
            if (p == 3) {
                checked[i] = !checked[i];
                modal = 0;
            } else if (p == 2) {
                modal = Review;
                question = i;
                revealed = false;
            } else
                modal = a;
        }
    }
    std::vector<std::pair<int, string>> results() const {
        auto lower = [](string t) {
            for (auto &c : t)
                if (c >= 'A' && c <= 'Z')
                    c += 32;
            return t;
        };
        std::vector<std::pair<int, string>> list;
        auto add = [&](int a, string t) {
            if (list.size() < 5 && lower(t).find(lower(query)) != string::npos)
                list.emplace_back(a, t);
        };
        for (int p = 0; p < 7; p++)
            add(Page + p, nav[p]);
        for (int p = live ? 2 : 1; p < 7; p++)
            for (int i = 0; i < (int)items[p].size(); i++)
                add(rowAction(p, i), items[p][i].title);
        return list;
    }
    string title() const {
        return modal == Search   ? "Search workspace"
               : modal == Review ? "Review  /  " + to_string(question + 1) + " of 4"
                                 : items[(modal - Detail) / 10][modal % 10].title;
    }
    string description() const {
        return modal == Review
                   ? questions[question]
                   : nav[(modal - Detail) / 10] + "   /   " + items[(modal - Detail) / 10][modal % 10].sub;
    }
    string hint() const {
        return modal == Review
                   ? (revealed ? answers[question] : "Try answering before you reveal the answer.")
                   : "Local preview. No files or services connected.";
    }
    string cta() const {
        return modal != Review ? "Back"
               : !revealed     ? "Show answer"
               : question == 3 ? "Finish"
                               : "Next question";
    }
    int ctaAction() const { return modal != Review ? Close : !revealed ? Reveal : Next; }
};
// The chosen style is remembered by name, so adding or reordering styles never changes it.
inline int readLook(const string &path) {
    int look = State::Pso;
    if (auto *text = static_cast<char *>(SDL_LoadFile(path.c_str(), nullptr))) {
        for (int i = 0; i < State::Looks; ++i)
            if (string(text) == State::lookName[i])
                look = i;
        SDL_free(text);
    }
    return look;
}
inline bool writeLook(const string &path, int look) {
    const string name = State::lookName[look];
    return SDL_SaveFile(path.c_str(), name.data(), name.size());
}
struct UI {
    SDL_Renderer *r;
    State &s;
    UI(SDL_Renderer *r, State &s) : r(r), s(s) {}
    virtual bool wantsText() const { return false; }
    virtual bool poll() { return false; }
    virtual bool ownsKeys() const { return false; } // Plain keys belong to the page, not to navigation.
    virtual bool dismiss() { return false; }
    virtual bool searchInput(SDL_Event &) { return false; } // Lets a view run its own search field.
    virtual bool animated() const { return false; }
    virtual int cadence() const { return 32; } // Milliseconds between frames while something moves
    virtual void draw() = 0;
    virtual void event(SDL_Event &) = 0;
    virtual ~UI() = default;
};
std::unique_ptr<UI> create(SDL_Window *, SDL_Renderer *, State &);
#ifndef DEMO_B
void releaseModelDevice(); // Only after SDL_DestroyRenderer.
#endif
