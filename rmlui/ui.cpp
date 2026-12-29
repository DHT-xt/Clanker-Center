#include "RmlUi_Platform_SDL.h"
#include "RmlUi_Renderer_SDL.h"
#include "demo.hpp"
#include <RmlUi/Core.h>
namespace {
string px(int n) { return to_string(n) + "px"; }
string img(string key, int w, int h = 0, string cl = "") {
    return "<img class='" + cl + "' src='../assets/" + key + ".png' width='" + to_string(w) + "' height='" +
           to_string(h ? h : w) + "'/>";
}
string div(string cl, string content, int action = 0, string style = "") {
    return "<div class='" + cl + (action ? " click' action='" + to_string(action) : "") + "' style='" +
           style + "'>" + content + "</div>";
}
const string grow = "<div class='grow'></div>";
string button(string t, int a) { return div("cta", div("caption", t) + grow + img("arrowb", 18), a); }
class Markup final : public UI, public Rml::EventListener {
    SystemInterface_SDL system;
    RenderInterface_SDL renderer;
    Rml::Context *ctx{};
    Rml::ElementDocument *doc{};
    int version = -1;
    Rml::Element *el(string id) { return doc->GetElementById(id); }
    string menu() {
        string out =
            div("flex brandline",
                img("logo", 34) + (s.compact ? "" : div("brand", "Clanker") + div("caption", "Center")));
        for (int i = 0; i < 7; i++) {
            if (i == 0 || i == 4)
                out += div(i ? "label second" : "label", s.compact ? "" : i ? "CREATE" : "WORKSPACE");
            string line = img(icons[i] + (s.page == i ? "a" : ""), 20);
            if (!s.compact) {
                line += div("caption", nav[i]) + grow;
                if (i == 2 || i == 3)
                    line += div("count", div("caption", i == 2 ? "4" : to_string(s.todo())));
            }
            out += div(i == s.page ? "nav selected" : "nav", line, Page + i);
        }
        return out + div("profile flex",
                         div("avatar", div("caption", "Y")) +
                             (s.compact ? ""
                                        : div("user",
                                              div("strong", "You") + div("small", "Personal workspace"))));
    }
    string list(int p, int w, int h, bool full = false) {
        string heading = full     ? nav[p]
                         : p == 4 ? "Recent projects"
                         : p == 3 ? "Today's tasks"
                                  : "Recent conversations";
        string link = full ? "Back" : p == 4 ? "View all" : "View all";
        string content = div(
            "head flex", div("title", heading) + grow +
                             div("link", div("caption", link) + img("arrowa", 16), Page + (full ? 0 : p)));
        string rows;
        int count = items[p].size();
        int rh = full ? 74 : (h - 68) / count;
        for (int i = 0; i < count; i++) {
            auto &e = items[p][i];
            string line;
            if (p == 4)
                line = img("proj" + to_string(i), 51, 40, "thumb") +
                       div("details", div("name", e.title) + div("sub", e.sub)) + grow +
                       div("meta", times[i]) + img("next", 16, 16, "chev");
            else if (p == 3)
                line = (s.checked[i] ? div("tick done", img("checkb", 16)) + div("faint", e.title)
                                     : div("tick", "") + div("caption", e.title)) +
                       grow + div("tag t" + to_string(i), div("caption", e.sub));
            else
                line = img(icons[p], 18, 18, "type") + div("caption", e.title) + grow +
                       ((full || w > 376) ? div("meta", e.sub) : "");
            if (i)
                rows += div("line", "");
            rows += div("row", line, s.rowAction(p, i), "height:" + px(rh - 1) + ";");
        }
        return div("card", content + div("rows", rows), 0, "width:" + px(w) + ";height:" + px(h) + ";");
    }
    string graph(int w, int h) {
        string dates;
        for (auto &day : days[s.month])
            dates += div("day", day);
        string head =
            div("head flex", div("title", "Retention") + grow +
                                 div("period", div("caption", s.month ? "30 days" : "7 days"), Period));
        string stat = div("score flex", div("caption", s.month ? "81%" : "86%") + img("upa", 16) +
                                            div("change", s.month ? "+5 pp" : "+8 pp"));
        return div("card",
                   head + stat + img("chart" + to_string(s.month), w - 44, h - 149, "plot") +
                       div("dates", dates),
                   0, "width:" + px(w) + ";");
    }
    string dashboard() {
        int w = s.w - s.side() - 56;
        if (s.page)
            return list(s.page, w, 70 + 74 * items[s.page].size(), true);
        string hero =
            div("hero", img("waves", std::min(700, w - 320), 194, "art") +
                            div("date flex", img("sparka", 18) + div("caption", "WEDNESDAY, DECEMBER 23")) +
                            div("greet", "Hi there.") + div("summary", s.summary()) +
                            button("Start review", Review));
        int l = (w - 20) * 56 / 100, right = w - 20 - l, h = (s.h - 352) * 53 / 100, low = s.h - 352 - h;
        return hero + div("band", list(4, l, h) + graph(right, h), 0, "height:" + px(h) + ";") +
               div("band", list(3, l, low) + list(1, right, low), 0, "height:" + px(low) + ";");
    }
    string dialog() {
        string body =
            div("dialog-title flex", div("caption", s.title())) + div("square", img("close", 20), Close);
        if (s.modal == Search) {
            body += div(s.query.empty() ? "input faint" : "input",
                        s.query.empty() ? "Type to search..." : Rml::StringUtilities::EncodeRml(s.query));
            int i = 0;
            for (auto &[a, t] : s.results())
                body += div(i++ ? "result flex" : "result flex first",
                            div("caption", t) + grow + img("next", 16), a);
            if (!i)
                body += div("faint", "No results");
        } else
            body += div("desc", s.description()) +
                    div(s.modal == Review && s.revealed ? "hint answer" : "hint", s.hint()) +
                    button(s.cta(), s.ctaAction());
        return div("card dialog", body, 0, s.modal == Search ? "height:376px;" : "height:258px;");
    }

  public:
    Markup(SDL_Window *w, SDL_Renderer *r, State &s) : UI(r, s), system(w), renderer(r) {
        Rml::SetSystemInterface(&system);
        Rml::SetRenderInterface(&renderer);
        if (!Rml::Initialise())
            throw std::runtime_error("RmlUi");
        for (int i = 0; i < 2; i++)
            if (!Rml::LoadFontFace(fonts[i], "noto", Rml::Style::FontStyle::Normal,
                                   i ? Rml::Style::FontWeight::Bold : Rml::Style::FontWeight::Normal))
                throw std::runtime_error(fonts[i]);
        ctx = Rml::CreateContext("cc", {s.w, s.h});
        doc = ctx->LoadDocument("rmlui/dashboard.rml");
        if (!doc)
            throw std::runtime_error("dashboard.rml");
        doc->AddEventListener("click", this);
        doc->Show();
    }
    ~Markup() {
        doc->RemoveEventListener("click", this);
        Rml::Shutdown();
    }
    void ProcessEvent(Rml::Event &e) override {
        for (auto p = e.GetTargetElement(); p; p = p->GetParentNode()) {
            int a = p->GetAttribute<int>("action", 0);
            if (a) {
                s.act(a);
                break;
            }
        }
    }
    void event(SDL_Event &e) override {
        if (e.type == SDL_EVENT_MOUSE_MOTION)
            ctx->ProcessMouseMove(e.motion.x, e.motion.y, 0);
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            ctx->ProcessMouseMove(e.button.x, e.button.y, 0);
            if (e.button.button == SDL_BUTTON_LEFT) {
                if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
                    ctx->ProcessMouseButtonDown(0, 0);
                else
                    ctx->ProcessMouseButtonUp(0, 0);
            }
        }
        if (e.type == SDL_EVENT_WINDOW_MOUSE_LEAVE)
            ctx->ProcessMouseLeave();
    }
    void draw() override {
        if (version != s.revision) {
            version = s.revision;
            ctx->SetDimensions({s.w, s.h});
            el("menu")->SetProperty("width", px(s.side()));
            el("menu")->SetClass("compact", s.compact);
            el("menu")->SetInnerRML(menu());
            el("main")->SetProperty("left", px(s.side()));
            el("crumb")->SetInnerRML(nav[s.page]);
            el("workspace")->SetInnerRML(dashboard());
            el("layer")->SetProperty("display", s.modal ? "flex" : "none");
            el("layer")->SetInnerRML(s.modal ? dialog() : "");
        }
        ctx->Update();
        renderer.BeginFrame();
        ctx->Render();
        renderer.EndFrame();
    }
};
} // namespace
std::unique_ptr<UI> create(SDL_Window *w, SDL_Renderer *r, State &s) {
    return std::make_unique<Markup>(w, r, s);
}
