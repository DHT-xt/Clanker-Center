// Included in Native: reuse the same renderer, text atlas, theme and hit-test layer.
Conversations chat;
#include "projects.inc"
enum {
    ChatRefresh = 500,
    ChatNew,
    ChatEdit,
    ChatSend,
    ChatStop,
    ChatOlder,
    ChatBottom,
    ChatCopy,
    ChatMove,
    ChatAttach,
    ChatDismiss,
    ChatDelete,
    ChatConfirm,
    ChatCancel,
    ChatMic,
    ChatAutoRead,
    PanelToggle,
    PanelDetails,
    PanelDoc,
    PanelMore,
    DocClose,
    DocCopy,
    DocSource,
    DocNet,
    DocOpen,
    DocReload,
    DocLink,
    DocSave,
    DocNatural,
    DocReads,
    DocModeSafe,
    DocModeAccelerated,
    DocBackendX11,
    DocBackendWayland,
    ChatModelSettings,
    ChatSelectionCopy,
    NavLearning,
    StudyFlip,
    StudyAgain, // Then hard, good and easy
    StudyUndo = StudyAgain + 4,
    StudyReplay,
    StudyDecks,
    StudyRetry,
    StudyLight,
    StudySide,
    StudyExplain,
    StudyExamples,
    StudyTrick,
    StudyPractice,
    ChatEffortWord,
    ChatSpeedWord,
    ChatPeekMove, // A picture over the whole window
    ChatPeekIn,
    ChatPeekOut,
    ChatPeekFit,
    ChatPeekOpen,
    ChatPeekSave,
    ChatModelsTab = 570,
    ChatModelRetry = 573,
    ChatModelChoice = 600,
    StudyFold = 640,
    StudyDeck = 670,
    ChatSection = 700,
    ChatRow = 1000,
    ChatLink = 2000,
    ChatMenu = 3000,
    ChatSectionNew = 4000,
    ChatMedia = 5000,
    ChatDetach = 6000,
    ChatDecide = 7000,
    ChatModel = 8000,
    ChatModelTool = 8100,
    ChatSpeak = 9000,
    ChatHeaderMenu = 9900,
    ChatSteps = 10000,
    PanelFile = 11000,
    PanelStep = 12000,
    FilePreview = 13000,
    FileSave = 14000,
    AskFold = 14800,
    AskSend,
    AskSkip,
    AskBack,
    AskLink,
    AskPick = 14810,
    AgentButton = 14880,
    FormField = 14882,
    FormSubmit = 14887,
    FormToggle,
    FormPicture,
    ToastUndo,
    AgentPick = 14900,
    SearchFrame = 14999,
    SearchPick = 15000,
    UsageItem = 16000, // Up to 16899
    ProfileOpen = 17000,
    ProfileName,
    ProfilePhoto,
    ProfileNameBack,
    ProfilePhotoBack,
    ProfileSyncName,
    ProfileSyncPhoto,
    ProfileRefresh,
    CornerPick = 17100, // Up to 17107
    SettingsFont = 17110,
    SettingsFontAdd = 17114,
    ProjectArt = 17120,
    ProjectNew = 17130,
    ProjectGroupNew,
    CourseNew = 17140,
    CourseTopics,
    CourseFix,
    CoursePlan,
    CourseMake,
    CoursePrepare,
    CourseMistakes,
    CourseCheck,
    CourseAgain,
    CourseNext,
    CourseResume,
    CourseTalk,
    CourseSpan = 17160,
    CourseStart = 17164,
    CourseWeek = 17168,
    CourseMinutes = 17172,
    CourseModel = 17180,
    CourseModelPick = 17200, // Up to 17299
    TaskTopic = 17300,
    TaskRow = 17400,
    TaskDate = 17900,
    TaskPrevMonth = 17940,
    TaskNextMonth,
    TaskEvery,
    TaskBack,
    TaskResume,
    TaskGlance = 17950,
    ProjectRow = 18000,
    PinRow = 18400,  // Attached to the project
    PinFile = 18600, // Attach it, or take it out again
    CourseRow = 19000,
    CourseDayRow = 19500,
    CourseTopic = 20000,
    CourseOption = 20200 // Eight for each question
};
std::set<string> savedFolds; // As in the preferences
std::vector<string> hitKeys, hitLinks, hitMedia, hitFiles, hitDecisions, hitModels, hitTools, hitSpeech, hitSteps, hitFilesTouched, hitActivity, hitPreview, hitSave, menuGroups;
string menuKey; // Conversation whose group menu is open.
string hoverLink;
bool chatModelMenu = false;
int modelTab = 0, modelScroll = 0, modelScrollMax = 0;
string modelQuery;
Box chatModelAnchor{};
std::vector<string> modelPickerHits;
// Stable identity for a dynamic target. Updates can reorder rows between press and release.
string target(int a) const {
    auto at = [](auto &list, int i) { return i < int(list.size()) ? list[i] : string{}; };
    if (a >= CourseOption) return courseId + ':' + to_string(lesson.day);
    if (a >= CourseTopic) return at(hitTopics, a - CourseTopic);
    if (a >= CourseDayRow) return a - CourseDayRow < int(hitDays.size()) ? to_string(hitDays[a - CourseDayRow]) : string{};
    if (a >= CourseRow) return at(hitCourses, a - CourseRow);
    if (a >= PinFile) return at(hitAttach, a - PinFile);
    if (a >= PinRow) return at(hitPins, a - PinRow);
    if (a >= ProjectRow) return at(hitProjects, a - ProjectRow);
    if (a >= TaskDate && a < TaskPrevMonth) return at(hitTaskDates, a - TaskDate);
    if (a >= TaskRow && a < TaskDate) return at(hitTasks, a - TaskRow);
    if (a >= TaskTopic && a < TaskRow) return at(hitTaskTopics, a - TaskTopic);
    if (a >= ProfileOpen) return {};
    if (a >= UsageItem) return at(hitUsage, a - UsageItem);
    if (a >= SearchPick) return a - SearchPick < int(found.size()) ? found[a - SearchPick].key() : string{};
    if (a == SearchFrame) return {};
    if (a >= ChatModelChoice && a < ChatModelChoice + 40) return at(modelPickerHits, a - ChatModelChoice);
    if (a >= StudyFold && a < ChatSection) return at(hitDecks, a < StudyDeck ? a - StudyFold : a - StudyDeck);
    if (a >= AgentPick) return at(hitAgents, a - AgentPick);
    if (a >= AgentButton) return {};
    if (a >= AskPick) return at(hitAsk, a - AskPick);
    if (a >= AskFold) return askShown;
    if (a >= FileSave) return at(hitSave, a - FileSave);
    if (a >= FilePreview) return at(hitPreview, a - FilePreview);
    if (a >= PanelStep) return at(hitActivity, a - PanelStep);
    if (a >= PanelFile) return at(hitFilesTouched, a - PanelFile);
    if (a >= ChatSteps) return at(hitSteps, a - ChatSteps);
    if (a >= ChatHeaderMenu) return {};
    if (a >= ChatSpeak) return at(hitSpeech, a - ChatSpeak);
    if (a >= ChatModelTool) return at(hitTools, a - ChatModelTool);
    if (a >= ChatModel) return at(hitModels, a - ChatModel);
    if (a >= ChatDecide) return at(hitDecisions, a - ChatDecide);
    if (a >= ChatDetach) return at(hitFiles, a - ChatDetach);
    if (a >= ChatMedia) return at(hitMedia, a - ChatMedia);
    if (a >= ChatSectionNew)
        return a - ChatSectionNew < int(chat.sections.size()) ? chat.sections[a - ChatSectionNew].id : string{};
    if (a >= ChatMenu) return at(menuGroups, a - ChatMenu);
    if (a >= ChatLink) return at(hitLinks, a - ChatLink);
    if (a >= ChatRow) return at(hitKeys, a - ChatRow);
    if (a >= ChatSection && a - ChatSection < int(chat.sections.size())) return chat.sections[a - ChatSection].id;
    return {};
}
static Box overlap(Box a, Box b) {
    int x = std::max(a.x, b.x), y = std::max(a.y, b.y);
    return {x, y, std::max(0, std::min(a.x + a.w, b.x + b.w) - x),
            std::max(0, std::min(a.y + a.h, b.y + b.h) - y)};
}
#include "activity.inc"
#include "shapes.inc"
#include "chat_extras.inc"
#include "model_view.inc"
#include "voice.inc"
#include "overlays.inc"
string pressedKey;
int hitPage = 0;
Box rosterBox{}, transcriptBox{}, editorBox{};
struct Line {
    size_t start, end;
    int width;
};
std::vector<Line> editing;
int editorScroll = 0, editorScrollMax = 0; // Layout pixels
bool editorDrag = false;
int editorGrab = 0;
Box editorThumb{};
static constexpr int EditorLine = 21, EditorTop = 9;
struct {
    string text, key;
    int width = 0;
    float scale = 0;
    size_t caret = 0;
} edited; // What the lines below were measured for
int measure(const string &str, int size, int font = 0) {
    float w = 0;
    auto p = str.c_str();
    while (*p)
        w += glyph(SDL_StepUTF8(&p, nullptr), size, font).advance;
    return int(std::ceil(w));
}
string fit(const string &value, int width, int size, bool bold = false) {
    if (measure(value, size, bold) <= width)
        return value;
    const char *p = value.c_str();
    float left = width - measure("…", size, bold);
    while (*p) {
        const char *prev = p;
        left -= glyph(SDL_StepUTF8(&p, nullptr), size, bold).advance;
        if (left < 0)
            return string(value.c_str(), prev) + "…";
    }
    return value;
}
std::vector<Line> wrap(const string &str, int limit, int size) {
    std::vector<Line> result;
    const char *base = str.c_str(), *p = base, *begin = p, *space = nullptr;
    float w = 0, beforeSpace = 0;
    while (*p) {
        auto prev = p;
        Uint32 ch = SDL_StepUTF8(&p, nullptr);
        float a = ch == '\n' ? 0 : glyph(ch, size, false).advance;
        if (ch == '\n' || (w + a > limit && prev != begin)) {
            auto end = prev;
            if (ch != '\n') {
                if (space) {
                    end = p = space;
                    w = beforeSpace;
                } else
                    p = prev;
            }
            result.push_back({size_t(begin - base), size_t(end - base), int(std::ceil(w))});
            begin = p;
            space = nullptr;
            w = 0;
            continue;
        }
        w += a;
        if (ch == ' ') {
            space = p;
            beforeSpace = w;
        }
    }
    result.push_back({size_t(begin - base), str.size(), int(std::ceil(w))});
    return result;
}
void chatButton(Box b, int action, const string &label, bool enabled = true, bool primary = false) {
    bool over = enabled && hit(b, action);
    surface(b, b.h / 2, primary && enabled ? Glass::Ice : Glass::Clear, over, enabled && pressed == action);
    text(label, b.x + b.w / 2, b.y + b.h / 2, 13,
         !enabled  ? dim
         : primary ? ink
         : over    ? fg
                   : ice,
         true, 2);
}
string age(long long updated) {
    auto mins = std::max(0LL, (static_cast<long long>(std::time(nullptr)) - updated / 1000) / 60);
    if (mins < 1)
        return "now";
    return mins < 60     ? to_string(mins) + "m"
           : mins < 1440 ? to_string(mins / 60) + "h"
                         : to_string(mins / 1440) + "d";
}
void chatRow(Box b, int i, bool home, Box clip) {
    const auto &row = chat.rows[i];
    int action = ChatRow + i;
    bool selected = !home && chat.key == row.key, over = chat.online && hit(overlap(b, clip), action);
    selected ? surface(b, 15, Glass::Selected, over, pressed == action) : glow(b, 15, over, pressed == action);
    int l = b.x + 12, y = b.y + b.h / 2;
    if (home) {
        icon("chat", l, y - 10, 20, ice);
        l += 32;
    }
    const bool fresh = chat.unread(row);
    if (const Color c = rowColor(row.color)) { // The colour a person gave it
        const SDL_FColor k = tint(c, 1);
        SDL_SetRenderDrawColorFloat(r, k.r, k.g, k.b, .10f);
        const SDL_FRect wash{float(b.x + 4), float(b.y + 3), float(b.w - 8), float(b.h - 6)};
        SDL_RenderFillRect(r, &wash);
        SDL_SetRenderDrawColorFloat(r, k.r, k.g, k.b, 1);
        const SDL_FRect stripe{float(b.x + 3), float(b.y + 9), 3, float(b.h - 18)};
        SDL_RenderFillRect(r, &stripe);
    }
    if (row.pinned && row.section != "pinned" && !home) icon("pin", l - 1, y - 17, 13, ice), l += 17;
    if (!row.icon.empty() && !home) text(row.icon, l, y - 10, 14, fg), l += measure(row.icon, 14) + 7;
    int tw = b.x + b.w - l - (home && fresh ? 80 : 57);
    text(fit(row.title, tw, 14, true), l, home ? y : y - 10, 14, fg, true);
    if (!home)
        text(fit(agentName(row.agent) + "  /  " + (row.model.empty() ? "OpenClaw" : row.model), b.w - (fresh ? 52 : 30), 12), l, y + 12,
             12, dim);
    if (fresh) unreadBall(b.x + b.w - (home ? 62 : 19), home ? y : y + 11, home ? 6 : 7);
    bool waiting = std::any_of(chat.approvals.begin(), chat.approvals.end(),
                               [&](auto &a) { return a.session == row.key; }) ||
                   std::any_of(chat.questions.begin(), chat.questions.end(), [&](auto &q) { return q.session == row.key; });
    if (waiting) {
        rect({b.x + b.w - 28, (home ? y : y - 10) - 9, 18, 18}, accent, 9);
        text("!", b.x + b.w - 19, home ? y : y - 10, 13, 0x16152e, true, 2);
    } else if (row.active)
        spinner(b.x + b.w - 20, home ? y : y - 10);
    else
        text(row.state == "snoozed" ? clockTime(row.wake) : age(row.updated), b.x + b.w - 11, home ? y : y - 10, 12, dim, false, 1);
}
void sectionHeader(Box b, int i, Box clip) {
    const auto &section = chat.sections[i];
    bool closed = chat.collapsed.contains(section.id), busy = false;
    int count = 0;
    for (auto &row : chat.rows)
        if (row.section == section.id && listed(row)) {
            ++count;
            busy |= row.active;
        }
    const int cy = b.y + b.h / 2, cx = b.x + 14;
    const bool named = section.id.starts_with("category:"), add = (named || section.id == "ungrouped") && chat.online && chat.write;
    const Box plus{b.x + b.w - 28, cy - 13, 26, 26};
    // One highlight at a time: the header rests while the pointer is on its button.
    const bool over = hit(overlap(b, clip), ChatSection + i) && !(add && plus.has(mx, my));
    glow(b, 12, over, pressed == ChatSection + i);
    for (int k = 0; k < 5; ++k)
        closed ? rect({cx - 2 + k, cy - 4 + k, 1, 9 - 2 * k}, ice) : rect({cx - 4 + k, cy - 2 + k, 9 - 2 * k, 1}, ice);
    text(fit(section.title, b.w - 104, 13, true), b.x + 27, cy, 13, count ? fg : dim, true);
    if (busy && closed)
        spinner(b.x + b.w - 66, cy);
    else if (const int fresh = closed ? unreadChats(section.id) : 0)
        unreadBall(b.x + b.w - 66, cy, 9, fresh);
    if (add)
        addButton(plus, ChatSectionNew + i, true, clip, true);
    text(to_string(count), b.x + b.w - 36, cy, 12, dim, false, 1);
}
void roster(Box b) {
    constexpr int header = 36, item = 57;
    auto each = [&](auto &&visit) {
        int y = 0;
        for (int k = 0; k < int(chat.sections.size()); ++k) {
            if (!sectionShown(chat.sections[k].id)) continue;
            visit(true, k, y);
            y += header;
            if (!chat.collapsed.contains(chat.sections[k].id) && !(carry.on && carry.group)) // Moving a group, only headers are in the way.
                for (int i : rowsOf(chat.sections[k].id)) {
                    visit(false, i, y);
                    y += item;
                }
            y += 6;
        }
        return y;
    };
    int focus = -1;
    int total = each([&](bool head, int i, int y) {
        if (!head && chat.rows[i].key == chat.reveal) focus = y;
    });
    if (focus >= 0) {
        chat.listScroll = std::clamp(chat.listScroll, std::max(0, focus + item - b.h), focus);
        chat.reveal.clear();
    }
    int limit = std::max(0, total - b.h);
    chat.listScroll = std::clamp(chat.listScroll, 0, limit);
    SDL_Rect clip{b.x, b.y, b.w, b.h};
    SDL_SetRenderClipRect(r, &clip);
    slots.clear();
    string under; // The section the rows below belong to
    each([&](bool head, int i, int y) {
        y += b.y - chat.listScroll;
        if (head) under = chat.sections[i].id;
        slots.push_back({head, head ? under : chat.rows[i].key, under, {b.x, y, b.w - 7, (head ? header : item) - 3}});
        if (y >= b.y + b.h || y + item <= b.y) return;
        if (head)
            sectionHeader({b.x, y, b.w - 7, header - 3}, i, b);
        else
            chatRow({b.x, y, b.w - 7, item - 3}, i, false, b);
        if (carry.on && carry.id == slots.back().id) rect(slots.back().box, base, 13, 165); // The place it left
    });
    carryMarks(b);
    SDL_SetRenderClipRect(r, nullptr);
    if (limit) {
        int thumb = std::max(28, b.h * b.h / total);
        rect({b.x + b.w - 3, b.y + (b.h - thumb) * chat.listScroll / limit, 3, thumb}, ice, 1, 100);
    }
}
void recent(Box b) {
    surface(b, 25, Glass::Smoke);
    heading("Recent conversations", b.x + 22, b.y + 32, 17);
    Box link{b.x + b.w - 94, b.y + 15, 80, 34};
    bool over = hit(link, Page + 1);
    text("View all", link.x + 32, b.y + 32, 13, over ? fg : ice, false, 2);
    icon("next", link.x + 60, b.y + 24, 16, ice);
    if (chat.rows.empty())
        text(chat.online           ? "No conversations yet"
             : chat.notice.empty() ? "Connecting to OpenClaw…"
                                   : "Gateway offline",
             b.x + 24, b.y + 83, 14, dim);
    for (int i = 0, shown = 0; i < int(chat.rows.size()) && shown < 3; ++i) {
        if (chat.rows[i].state != "active") continue;
        int h = (b.h - 66) / 3, y = b.y + 53 + shown * h;
        if (shown++)
            divider(b.x + 24, y, b.w - 48);
        chatRow({b.x + 12, y + 1, b.w - 24, h - 2}, i, true, b);
    }
}
#include "unread.inc"
#include "people.inc"
#include "arrange.inc"
#include "rich_text.inc"
#include "course.inc"
#include "tasks.inc"
#include "panel.inc"
#include "search.inc"
#include "chat_settings.inc"
#include "anki.inc"
#include "questions.inc"
#include "usage.inc"
#include "profile.inc"
#include "viewer.inc"
static int editorWidth(int w) { return w < 430 ? w - 98 : w - 148; }
// How much taller than three lines the message box is. It grows with the text, then scrolls.
int growEditor(int width, int room) {
    auto &draft = chat.draft();
    const bool changed = edited.text != draft.text || edited.width != width || edited.scale != scale || edited.key != chat.key;
    if (changed) editing = wrap(draft.text, width - 30, 15);
    const int lines = std::clamp(int(editing.size()), 3, std::clamp(3 + room / EditorLine, 3, 12)), view = lines * EditorLine;
    editorScrollMax = std::max(0, int(editing.size()) * EditorLine - view);
    if (changed || edited.caret != draft.caret) { // Typing brings the cursor back into view; the wheel may leave it.
        const int y = caretLine() * EditorLine;
        editorScroll = std::clamp(editorScroll, y + EditorLine - view, y);
        edited = {draft.text, chat.key, width, scale, draft.caret};
    }
    editorScroll = std::clamp(editorScroll, 0, editorScrollMax);
    return view - 3 * EditorLine;
}
void freshLines() { // Several keys can arrive before the next frame measures the text again.
    if (editing.empty() || edited.text != chat.draft().text) editing = wrap(chat.draft().text, std::max(60, edited.width - 30), 15);
}
int caretLine() {
    int line = 0;
    while (line + 1 < int(editing.size()) && editing[line + 1].start <= chat.draft().caret)
        ++line;
    return line;
}
// The place in a line nearest to a distance from its start.
size_t caretAt(int index, float x) {
    const auto &line = editing[index];
    const auto &str = chat.draft().text;
    size_t at = line.start, last = at;
    while (at < line.end) {
        auto p = str.c_str() + at;
        const float w = glyph(SDL_StepUTF8(&p, nullptr), 15, false).advance;
        if (x < w / 2)
            return at;
        x -= w;
        last = at;
        at = p - str.c_str();
    }
    // A word cut at the edge has no space there: its end already belongs to the next line.
    return index + 1 < int(editing.size()) && editing[index + 1].start == at ? last : at;
}
void compose(Box b, int grown) {
    auto &draft = chat.draft();
    const int base = b.y + grown; // Buttons and hints stay where they are; only the box grows upwards.
    bool enabled = chat.editable();
    if (!draft.files.empty())
        fileChips({b.x, b.y - chipHeight(), b.w, chipHeight() - 6});
    bool canAttach = enabled && chat.online && chat.write;
    micButton({b.x, base + 42, 36, 36});
    Box clip{b.x, base + 1, 36, 36};
    addButton(clip, ChatAttach, canAttach, clip, false);
    const bool slim = b.w < 430; // The study assistant is narrow: icons instead of words.
    editorBox = {b.x + 46, b.y, editorWidth(b.w), 80 + grown};
    bool over = enabled && hit(editorBox, ChatEdit);
    if (over && !drawingBackdrop) hand = false, overText = true;
    if (editorHold && (my < editorBox.y + 6 || my > editorBox.y + editorBox.h - 6) && editorScrollMax) { // Dragging past an edge goes on.
        editorScroll = std::clamp(editorScroll + (my < editorBox.y + 6 ? -7 : 7), 0, editorScrollMax);
        editorPoint(mx, my);
        easing = true;
    }
    surface(editorBox, 17, Glass::Well, over || chat.focused);
    int left = editorBox.x + 15, top = b.y + 19;
    const int line = caretLine();
    if (draft.text.empty())
        text(chat.disabled && !chat.waiting() ? "Read-only session" : fit("Message " + agentName(chat.agent) + "…", editorBox.w - 34, 15), left + 3, top, 15, dim);
    const SDL_Rect inside{editorBox.x + 3, editorBox.y + EditorTop - 2, editorBox.w - 6, 65 + grown};
    SDL_SetRenderClipRect(r, &inside);
    for (int i = editorScroll / EditorLine; i < int(editing.size()); ++i) {
        int cy = top + i * EditorLine - editorScroll;
        if (cy > inside.y + inside.h + EditorLine) break;
        auto &part = editing[i];
        if (const auto [from, to] = draft.chosen(); from < to && from <= part.end && to > part.start) {
            const size_t a = std::max(from, part.start), z = std::min(to, part.end);
            const int x0 = measure(draft.text.substr(part.start, a - part.start), 15), x1 = measure(draft.text.substr(part.start, z - part.start), 15);
            const bool on = to > part.end && i + 1 < int(editing.size()) && editing[i + 1].start > part.end; // The line break is in it too.
            rect({left + x0, cy - 10, std::max(0, x1 - x0) + (on ? 6 : 0), 21}, ice, 0, chat.focused ? 82 : 48);
        }
        text(draft.text.substr(part.start, part.end - part.start), left, cy, 15);
        if (i == line && enabled && chat.focused && !s.modal) {
            int dx = measure(draft.text.substr(part.start, draft.caret - part.start), 15);
            rect({left + dx, cy - 9, 1, 19}, ice);
        }
    }
    SDL_SetRenderClipRect(r, nullptr);
    editorThumb = {};
    if (editorScrollMax) {
        const Box track{editorBox.x + editorBox.w - 11, editorBox.y + 13, 5, editorBox.h - 26};
        const int thumb = std::max(20, track.h * track.h / (track.h + editorScrollMax));
        editorThumb = {track.x, track.y + (track.h - thumb) * editorScroll / editorScrollMax, track.w, thumb};
        const bool hot = editorDrag || editorBar().has(mx, my);
        rect(track, ice, 2, 26);
        rect(editorThumb, ice, 2, hot ? 230 : 125);
    }
    const bool stop = chat.canStop && chat.active;
    const bool may = chat.sendable() && (!draft.files.empty() || draft.text.find_first_not_of(" \t\r\n") != string::npos);
    const Box go = slim ? Box{b.x + b.w - 42, base + 20, 42, 40} : Box{b.x + b.w - 92, base + 20, 92, 40};
    // While a reply is being written both are here: Send adds to it, Stop ends it.
    const int bw = slim ? 36 : 78, bx = go.x + (go.w - bw) / 2;
    const Box halt{bx, base + 47, bw, 30}, send = stop ? Box{bx, base + 3, bw, 30} : go;
    chatButton(send, ChatSend, slim ? "" : "Send", may, true);
    if (slim) icon("arrow", send.x + (send.w - 18) / 2, send.y + (send.h - 18) / 2, 18, may ? ink : dim);
    if (stop) {
        redButton(halt, ChatStop, slim ? "" : "Stop", chat.online);
        if (slim) icon("stop", halt.x + 10, halt.y + 7, 16, 0xffffff);
    }
    string status = chat.dictation != Conversations::Quiet ? voiceStatus()
                    : !chat.notice.empty()           ? chat.notice
                    : !chat.online                 ? "Offline · draft kept in this window"
                    : !chat.pending.empty()        ? "Sending…"
                    : chat.modelSettings.saving    ? "Saving model settings…"
                    : chat.active && (std::any_of(chat.messages.begin(), chat.messages.end(), [](auto &m) { return m.queued; }) || (chat.joined && !chat.submitted.empty()))
                        ? "Sent · read at the next step"
                    : chat.active                  ? "OpenClaw is working…"
                    : !chat.write || (chat.disabled && !chat.waiting()) ? "Read only"
                                                   : "";
    // One quiet line of words: model, effort and speed first, so they never move, then what is going on.
    const int cy = base + 100, right = b.x + b.w - (slim ? 0 : autoReadToggle(b.x + b.w, cy) + 14);
    const bool link = !hoverLink.empty();
    left = modelWord(left, cy, link || !status.empty() ? std::max(150, (right - left) * 55 / 100) : right - left);
    // Labels can hide a link's destination, so show the real address before it is opened.
    if (link || !status.empty()) text(fit("/   " + (link ? "Open  " + hoverLink : status), right - left, 12), left, cy, 12, link ? ice : chat.notice.empty() ? dim : accent);
}
string rosterCount() {
    const int n = std::count_if(chat.rows.begin(), chat.rows.end(), [&](auto &row) { return listed(row) && belongs(row); });
    return to_string(n) + (chat.view == "active" ? "" : ' ' + chat.view) + (n == 1 ? " conversation" : " conversations");
}
void roster(int x, int l, int h) {
    rosterBox = {x, 83, l, h};
    surface(rosterBox, 24, Glass::Smoke);
    rosterHead(x, l);
    rect({x + 20, 147, 7, 7}, chat.online ? ice : accent, 3);
    text(chat.online           ? rosterCount()
         : chat.notice.empty() ? "Connecting…"
                               : "Offline",
         x + 35, 150, 12, dim);
    if (const int fresh = chat.online ? unreadHere(false) : 0) {
        text(to_string(fresh) + " new", x + l - 19, 150, 12, 0xff6b74, true, 1);
        unreadBall(x + l - 30 - measure(to_string(fresh) + " new", 12, 1), 150, 6);
    }
    chatButton({x + 15, 173, l - 30, 39}, ChatNew, chat.creating ? "Creating…" : "+  New chat",
               chat.online && chat.write && !chat.creating && chat.pending.empty(), true);
    roster({x + 10, 222, l - 17, h - 152});
}
void conversations(int x, int w) {
    int h = s.h - 109, l = inProject() ? -16 : std::clamp(w * 28 / 100, 240, 320); // In a project the list is part of the sidebar.
    // The side panel takes room from the chat, then from the list, and last covers the chat.
    int px = x + l + 16, pw = w - l - 16, side = panelWidth(pw);
    const bool covered = side && w - panelWidth(w) - 14 < 400;
    const bool narrow = side && !covered && pw - side - 14 < 420;
    if (narrow || covered) {
        px = x;
        pw = w;
        side = covered ? w : panelWidth(w);
        if (!treeRoom) rosterBox = {};
    } else if (!inProject())
        roster(x, l, h);
    panelBox = panelBody = {};
    if (side) {
        sidePanel({px + pw - side, 83, side, h});
        if (covered) {
            transcriptBox = editorBox = {};
            return;
        }
        pw -= side + 14;
    }
    const int end = px + pw, mid = px + pw / 2;
    surface({px, 83, pw, h}, 25, Glass::Smoke);
    auto row = chat.find(chat.key);
    // A quick load keeps the page in place; only a slow one is worth announcing.
    if (!row || (chat.loading && SDL_GetTicks() - chat.opened > 400)) {
        const bool bare = inProject() && !tally(*nowProject()).chats;
        markLarge(mid, 83 + h / 2 - 142, std::min(122, h / 2 - 170));
        text(chat.loading   ? "Loading conversation…"
             : !chat.online ? "OpenClaw Gateway"
             : bare          ? "Nothing here yet"
                            : "Choose a conversation",
             mid, 83 + h / 2 + 9, 22, fg, true, 2);
        string sub = !chat.notice.empty() ? chat.notice
                     : chat.loading       ? "Reading history from OpenClaw"
                     : !chat.online       ? "Connecting to the local Gateway…"
                     : bare               ? "Start a new chat, or add a group to this project."
                                          : "Open an existing chat or start a new one.";
        text(fit(sub, pw - 42, 14), mid, 83 + h / 2 + 47, 14, dim, false, 2);
        if (int card = approvalHeight(pw - 36))
            approvalCard({px + 18, s.h - 40 - card, pw - 36, card - 14});
        return;
    }
    int hx = end - 53;
    Box panelButton{hx, 108, 34, 34};
    bool overPanel = hit(panelButton, PanelToggle);
    surface(panelButton, 17, side ? Glass::Selected : Glass::Clear, overPanel, pressed == PanelToggle);
    icon("panel-right", hx + 8, 116, 18, side || overPanel ? fg : ice);
    if (pw >= 560) {
        chatButton({hx -= 104, 108, 96, 34}, ChatCopy, "Copy reply",
                   std::any_of(chat.messages.begin(), chat.messages.end(), [](auto &m) { return !m.user; }));
        chatButton({hx -= 82, 108, 74, 34}, ChatMove, "Group", chat.online && chat.write);
    }
    if (chat.more)
        chatButton({hx -= 94, 108, 86, 34}, ChatOlder, chat.fetching ? "Loading" : "Earlier",
                   !chat.fetching && chat.online);
    text(fit(row->title, hx - px - 36, 18, true), px + 22, 113, 18, fg, true);
    text(fit(agentName(row->agent) + "  /  " + (chat.model.empty() ? row->model : chat.model), hx - px - 36, 12), px + 22, 139, 12, ice);
    divider(px + 20, 161, pw - 40);
    const int files = chipHeight(), asked = questionHeight(pw - 36), card = approvalHeight(pw - 36) + asked;
    const int grown = growEditor(editorWidth(pw - 36), s.h - 173 - files - card - 171 - 150);
    const int bottom = s.h - 173 - files - card - grown;
    transcript({px + 7, 171, pw - 19, bottom - 171});
    if (asked) questionCard({px + 18, bottom + 6 + card - asked, pw - 36, asked - 14});
    if (card > asked)
        approvalCard({px + 18, bottom + 6, pw - 36, card - asked - 14});
    if (blocks.empty() && !working() && !chat.waiting())
        text(chat.more ? "Load earlier messages above." : "Start the conversation below.", mid, s.h / 2, 15,
             dim, false, 2);
    if (chat.scroll > 0)
        chatButton({end - 109, bottom - 34, 89, 30}, ChatBottom, "Latest");
    compose({px + 18, s.h - 145 - grown, pw - 36, 115 + grown}, grown);
}
bool editorHold = false; // Selecting with the mouse
void editorPoint(int x, int y) { // Puts the caret at the place nearest to the pointer.
    freshLines();
    auto &d = chat.draft();
    const int line = (y - editorBox.y - EditorTop + editorScroll) >= 0 ? (y - editorBox.y - EditorTop + editorScroll) / EditorLine : -1;
    if (line < 0) d.caret = 0;
    else if (line >= int(editing.size())) d.caret = d.text.size();
    else d.caret = caretAt(line, x - editorBox.x - 15);
    edited.caret = d.caret; // The pointer decides what is in view.
}
bool editorMouse(SDL_Event &e) { // One click places the caret, two take a word, three a paragraph, dragging takes any part.
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
        if (actionAt(e.button.x, e.button.y) != ChatEdit) return false;
        mx = e.button.x, my = e.button.y;
        auto &d = chat.draft();
        const bool shift = (SDL_GetModState() & SDL_KMOD_SHIFT) && chat.focused;
        if (shift && d.anchor == string::npos) d.anchor = d.caret;
        clearSelection();
        editorPoint(mx, my);
        chat.focused = true;
        askFocus = false;
        pressed = 0;
        editorHold = true;
        if (!shift) d.anchor = d.caret;
        if (e.button.clicks == 2) {
            auto inside = [&](size_t i) { return i < d.text.size() && ((d.text[i] & 0x80) || isalnum((unsigned char)d.text[i]) || d.text[i] == '_'); };
            size_t a = d.caret, b = d.caret;
            if (!inside(a) && a && inside(a - 1)) --a;
            while (a && inside(a - 1)) --a;
            while (inside(b)) ++b;
            d.anchor = a, d.caret = b, editorHold = false;
        } else if (e.button.clicks >= 3) {
            const size_t a = d.caret ? d.text.rfind('\n', d.caret - 1) : string::npos, b = d.text.find('\n', d.caret);
            d.anchor = a == string::npos ? 0 : a + 1, d.caret = b == string::npos ? d.text.size() : b, editorHold = false;
        }
        edited.caret = d.caret;
        return true;
    }
    if (!editorHold) return false;
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
        mx = e.motion.x, my = e.motion.y;
        editorPoint(mx, my);
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
        editorHold = false;
        if (!chat.draft().selected()) chat.draft().letGo();
        return true;
    }
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) editorHold = false;
    return false;
}
Box editorBar() const { return editorScrollMax ? Box{editorBox.x + editorBox.w - 17, editorBox.y + 8, 17, editorBox.h - 16} : Box{}; }
bool editorBarInput(SDL_Event &e) {
    auto follow = [&](float y) {
        const int span = editorBox.h - 26 - editorThumb.h;
        if (span > 0) editorScroll = std::clamp(int(std::lround((y - editorGrab - editorBox.y - 13) * editorScrollMax / span)), 0, editorScrollMax);
    };
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT && editorBar().has(e.button.x, e.button.y)) {
        editorDrag = true;
        editorGrab = editorThumb.has(editorThumb.x, e.button.y) ? int(e.button.y) - editorThumb.y : editorThumb.h / 2;
        follow(e.button.y);
        return true;
    }
    if (editorDrag && e.type == SDL_EVENT_MOUSE_MOTION) {
        mx = e.motion.x;
        my = e.motion.y;
        follow(e.motion.y);
        return true;
    }
    if (editorDrag && e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        editorDrag = false;
        return true;
    }
    return false;
}
void editDraft(string value) {
    if (!chat.editable() || value.empty())
        return;
    auto &d = chat.draft();
    const auto [from, to] = d.chosen();
    if (d.text.size() - (to - from) + value.size() > 32768) {
        chat.notice = "Message exceeds 32 KiB.";
        return;
    }
    d.cut(); // What is selected gives way.
    d.text.insert(d.caret, value);
    d.caret += value.size();
}
bool chatInput(SDL_Event &e) {
    if (!chatOn())
        return false;
    if (chatSettingsInput(e)) return true;
    if (overlayOpen() && (e.type == SDL_EVENT_MOUSE_WHEEL || e.type == SDL_EVENT_KEY_DOWN ||
                             e.type == SDL_EVENT_TEXT_INPUT || e.type == SDL_EVENT_DROP_FILE))
        return true;
    if (overlayOpen()) editorHold = false;
    else if (editorBarInput(e) || editorMouse(e)) return true;
    if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) {
        chat.attach(chat.key, e.drop.data);
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_RIGHT) {
        int a = actionAt(e.button.x, e.button.y);
        if (a >= ChatRow && a < ChatLink && chat.write)
            openMenu(target(a), e.button.x, e.button.y);
        auto group = (a >= ChatSection && a < ChatRow) || (a >= ChatSectionNew && a < ChatMedia) ? target(a) : string{};
        if (!group.empty() && (group.starts_with("category:") || isSub(group) ? chat.write : manual.contains(manualKey(group)))) {
            closeOverlays();
            menuSection = group;
            menuX = e.button.x;
            menuY = e.button.y;
        }
        return true;
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL) {
        if (approvalText.has(mx, my)) {
            approvalScroll = std::max(0, approvalScroll - int(std::lround(e.wheel.y * 3)));
            return true;
        }
        int step = std::lround(e.wheel.y * (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1) * 3);
        if (rosterBox.has(mx, my))
            chat.listScroll = std::max(0, chat.listScroll - step * 20); // Upper bound is applied on draw.
        else if (editorBox.has(mx, my) && editorScrollMax)
            editorScroll = std::clamp(editorScroll - step * EditorLine / 2, 0, editorScrollMax);
        else if (transcriptBox.has(mx, my))
            chat.scroll = std::clamp(chat.scroll + step * 22, 0, chat.maxScroll);
        return true;
    }
    if (e.type == SDL_EVENT_TEXT_INPUT && chat.focused) {
        editDraft(e.text.text);
        return true;
    }
    if (e.type != SDL_EVENT_KEY_DOWN)
        return false;
    auto k = e.key.key;
    bool ctrl = e.key.mod & SDL_KMOD_CTRL;
    if (k == SDLK_PAGEUP || k == SDLK_PAGEDOWN) {
        chat.scroll =
            std::clamp(chat.scroll + (k == SDLK_PAGEUP ? 1 : -1) * std::max(80, transcriptBox.h - 45), 0,
                       chat.maxScroll);
        return true;
    }
    if (!chat.focused || !chat.editable())
        return false;
    edited.caret = string::npos; // Any key shows the cursor again.
    auto &d = chat.draft();
    auto prev = [&]() {
        size_t p = d.caret;
        if (p)
            do {
                --p;
            } while (p && (d.text[p] & 0xc0) == 0x80);
        return p;
    };
    auto next = [&]() {
        size_t p = d.caret;
        if (p < d.text.size())
            do {
                ++p;
            } while (p < d.text.size() && (d.text[p] & 0xc0) == 0x80);
        return p;
    };
    const bool shift = e.key.mod & SDL_KMOD_SHIFT;
    // Shift extends the selection from where it began; moving without it lets go.
    auto moving = [&] {
        if (!shift) d.letGo();
        else if (d.anchor == string::npos) d.anchor = d.caret;
    };
    auto word = [&](int by) { // The next edge of a word
        auto space = [&](size_t i) { return strchr(" \n\t", d.text[i]) != nullptr; };
        size_t p = d.caret;
        if (by < 0) {
            while (p && space(p - 1)) --p;
            while (p && !space(p - 1)) --p;
        } else {
            while (p < d.text.size() && !space(p)) ++p;
            while (p < d.text.size() && space(p)) ++p;
        }
        return p;
    };
    if (ctrl && k == SDLK_A)
        d.all();
    else if (ctrl && k == SDLK_V) {
        char *p = pasteImage() ? nullptr : SDL_GetClipboardText();
        if (p) {
            editDraft(p);
            SDL_free(p);
        }
    } else if (ctrl && (k == SDLK_C || k == SDLK_X)) {
        if (const auto [a, b] = d.chosen(); a != b) {
            SDL_SetClipboardText(d.text.substr(a, b - a).c_str());
            if (k == SDLK_X) d.cut();
        }
    } else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
        if (e.key.mod & SDL_KMOD_SHIFT)
            editDraft("\n");
        else if (!e.key.repeat)
            chat.send();
    } else if (k == SDLK_BACKSPACE || k == SDLK_DELETE) {
        if (d.cut()) {
        } else if (k == SDLK_BACKSPACE) {
            auto p = prev();
            d.text.erase(p, d.caret - p);
            d.caret = p;
        } else
            d.text.erase(d.caret, next() - d.caret);
    } else if (k == SDLK_UP || k == SDLK_DOWN) {
        moving();
        freshLines();
        const int line = caretLine(), to = line + (k == SDLK_UP ? -1 : 1);
        if (to < 0 || to >= int(editing.size())) d.caret = to < 0 ? 0 : d.text.size();
        else d.caret = caretAt(to, measure(d.text.substr(editing[line].start, d.caret - editing[line].start), 15));
    } else if (k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_HOME || k == SDLK_END) {
        const auto [a, b] = d.chosen();
        if (!shift && !ctrl && a != b && (k == SDLK_LEFT || k == SDLK_RIGHT)) d.caret = k == SDLK_LEFT ? a : b, d.letGo(); // To that side of it
        else {
            moving();
            d.caret = k == SDLK_LEFT ? ctrl ? word(-1) : prev() : k == SDLK_RIGHT ? ctrl ? word(1) : next() : k == SDLK_HOME ? 0 : d.text.size();
        }
    }
    return true;
}
void activate(int a) {
    if (a >= StudyFold && target(a) != pressedKey)
        return;
    if (a == SearchFrame)
        return;
    if (profileAction(a) || usageAction(a) || settingsAction(a) || projectAction(a) || taskAction(a) || courseAction(a)) return;
    if (a >= SearchPick) {
        const auto chosen = found[a - SearchPick];
        return openFound(chosen);
    }
    if (peopleAction(a) || questionAction(a) || studyAction(a) || chatSettingsAction(a) || panelAction(a) || extraAction(a))
        return;
    if (a >= ChatLink) {
        if (!openLink(pressedKey))
            chat.notice = "Could not open the link in your browser.";
    } else if (a >= ChatSection && a < ChatRow) {
        if (!chat.collapsed.erase(pressedKey))
            chat.collapsed.insert(pressedKey);
    } else if (a >= ChatRow) {
        if (chat.find(pressedKey) && chat.online) {
            goTo(pressedKey);
        }
    } else if (a == ChatRefresh)
        chat.refresh();
    else if (a == ChatNew)
        chat.newChat(inProject() ? category(nowProject()->home) : "");
    else if (a == ChatSend)
        chat.send();
    else if (a == ChatStop)
        chat.stop();
    else if (a == ChatOlder)
        chat.older();
    else if (a == ChatBottom)
        chat.scroll = 0;
    else if (a == ChatCopy) {
        for (auto it = chat.messages.rbegin(); it != chat.messages.rend(); ++it)
            if (!it->user) {
                SDL_SetClipboardText(it->body.c_str());
                break;
            }
    } else if (a == ChatEdit) {
        chat.focused = true;
        askFocus = false;
    } else
        s.act(a);
}
bool wantsText() const override {
    if (form.open) return true;
    return chatOn() && (chatModelMenu ? modelTab == 0 : !overlayOpen() && (pageFocus || (chat.focused && chat.editable()) || askTyping()));
}
bool poll() override {
    if (!s.live)
        return false;
    bool change = chat.pump();
    chat.cast = [this](const Json_t &e) { peopleEvent(e); };
    pollStudy();
    pollUsage();
    pollProfile();
    pollFonts();
    settle();
    pollPlaces();
    pollPins();
    pollCourse();
    pollTasks();
    fileChats();
    chat.pins = [this](const Json_t &e) { pinEvent(e); };
    if (prefs.is_object() && chat.collapsed != savedFolds) savePrefs(); // Folded groups stay folded next time.
    pollModel();
    change |= pollCard();
    acknowledge();
    change |= pollFiles();
    change |= pollPanel();
    return pollVoice() || change;
}
bool dismiss() override {
    if (carry.on || navDrag) { // Escape puts it back where it was.
        if (carry.on && carry.group) chat.listScroll = carry.scroll;
        carry = {};
        navHeld = navDrag = false;
        return true;
    }
    if (chatOn() && !overlayOpen() && chat.dictation != Conversations::Quiet) {
        cancelDictation();
        return true;
    }
    if (pageFocus && !overlayOpen()) {
        pageFocus = false;
        return true;
    }
    bool open = overlayOpen();
    closeOverlays();
    if (!open && askFocus && chatOn()) { // Leave the question without answering it.
        askFolded = true;
        askFocus = false;
        return true;
    }
    return open;
}
