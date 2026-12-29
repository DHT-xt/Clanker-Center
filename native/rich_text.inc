// Transcript layout: links and the Markdown subset common in replies. Included in Native.
struct Span {
    size_t start, end;
    int font = 0, link = -1; // Font 3 is inline code.
};
struct RichLine {
    string body;
    std::vector<Span> spans;
    int size = 15, height = 22, indent = 0;
    enum { Text, Code, Quote, Rule, Table, Media, Step, Fold } kind = Text;
    string marker;
    std::vector<std::vector<RichLine>> cells{}; // Table row: wrapped lines per column.
    std::vector<int> columns{};
    bool head = false, wrapped = false; // Continues the line above
    int media = -1, w = 0, h = 0;
    Conversations::Step step{};
};
struct Block {
    string source;
    bool user = false;
    string id{}; // Saved message, for reading aloud.
    std::vector<RichLine> lines;
    std::vector<string> links;
    std::vector<Conversations::Media> media;
    int height = 0, width = 0; // Width of the bubble around a person's message.
};
std::set<string> openSteps;
std::vector<Block> blocks;
#include "selection.inc"
int laidOut = -1, layoutWidth = 0, totalHeight = 0;
std::function<bool(const string &)> openLink = [](const string &url) { return SDL_OpenURL(url.c_str()); };

// Replies are untrusted text: only web addresses open, never files or custom schemes.
static bool webAddress(const string &url) {
    auto rest = url.starts_with("https://") ? 8u : url.starts_with("http://") ? 7u : 0u;
    return rest && url.size() > rest && url.size() < 4096 &&
           std::none_of(url.begin(), url.end(), [](unsigned char c) { return c <= ' ' || c == 127; });
}
static size_t addressEnd(const string &s, size_t from) {
    size_t end = from;
    while (end < s.size() && (unsigned char)s[end] > ' ' && !strchr("<>\"`", s[end]))
        ++end;
    while (end > from) {
        char c = s[end - 1];
        bool open = c == ')' && std::count(s.begin() + from, s.begin() + end, '(') >=
                                    std::count(s.begin() + from, s.begin() + end, ')');
        if (!strchr(".,;:!?'*_)]}", c) || open)
            break;
        --end;
    }
    return end;
}
void inlineText(const string &s, Block &block, RichLine &out, int base, bool markdown) {
    int font = base;
    auto put = [&](const string &part, int f, int link = -1) {
        if (part.empty())
            return;
        size_t at = out.body.size();
        out.body += part;
        if (!out.spans.empty() && out.spans.back().font == f && out.spans.back().link == link)
            out.spans.back().end = out.body.size();
        else
            out.spans.push_back({at, out.body.size(), f, link});
    };
    auto link = [&](const string &label, const string &url) {
        block.links.push_back(url);
        put(label, font, int(block.links.size()) - 1);
    };
    for (size_t i = 0; i < s.size();) {
        if (markdown && s[i] == '\\' && i + 1 < s.size() && ispunct((unsigned char)s[i + 1])) {
            put(s.substr(i + 1, 1), font);
            i += 2;
            continue;
        }
        if (markdown && s[i] == '`') {
            size_t n = 1;
            while (i + n < s.size() && s[i + n] == '`')
                ++n;
            auto close = s.find(string(n, '`'), i + n);
            if (close != string::npos) {
                put(s.substr(i + n, close - i - n), 3);
                i = close + n;
                continue;
            }
        }
        if (markdown && s.compare(i, 2, "**") == 0 &&
            (font != base || (base == 0 && s.find("**", i + 2) != string::npos) || base == 1)) {
            if (base == 0)
                font = font ? 0 : 1;
            i += 2;
            continue;
        }
        // Remote pictures stay links: loading them would tell another server you read this.
        if (markdown && s.compare(i, 2, "![") == 0 && s.find("](", i) != string::npos) {
            ++i;
            continue;
        }
        if (markdown && s[i] == '[') {
            auto mid = s.find("](", i + 1);
            if (mid != string::npos && s.find('[', i + 1) >= mid) {
                size_t end = mid + 2;
                for (int depth = 1; end < s.size(); ++end)
                    if ((depth += s[end] == '(' ? 1 : s[end] == ')' ? -1 : 0) == 0)
                        break;
                if (end < s.size()) {
                    string label = s.substr(i + 1, mid - i - 1), url = s.substr(mid + 2, end - mid - 2);
                    if (url.size() > 1 && url.front() == '<' && url.back() == '>')
                        url = url.substr(1, url.size() - 2);
                    if (auto title = url.find(" \""); title != string::npos)
                        url.resize(title);
                    std::erase_if(label, [](char c) { return c == '*' || c == '`'; });
                    if (webAddress(url))
                        link(label.empty() ? url : label, url);
                    else
                        put(label + " (" + url + ")", font);
                    i = end + 1;
                    continue;
                }
            }
        }
        if (s.compare(i, 7, "http://") == 0 || s.compare(i, 8, "https://") == 0) {
            auto end = addressEnd(s, i);
            auto url = s.substr(i, end - i);
            if (webAddress(url)) {
                // Autolink brackets are syntax, not text.
                bool angled = markdown && i && s[i - 1] == '<' && end < s.size() && s[end] == '>';
                if (angled && !out.body.empty() && out.body.back() == '<') {
                    out.body.pop_back();
                    if (--out.spans.back().end == out.spans.back().start)
                        out.spans.pop_back();
                }
                link(url, url);
                i = end + angled;
                continue;
            }
        }
        put(s.substr(i, 1), font);
        ++i;
    }
}
void flow(Block &block, RichLine line, int width) {
    const char *base = line.body.c_str(), *p = base, *begin = p, *space = nullptr;
    float w = 0, limit = std::max(24, width - line.indent);
    size_t span = 0;
    bool first = true;
    auto emit = [&](const char *end) {
        RichLine part = line;
        size_t from = begin - base, to = end - base;
        part.body = line.body.substr(from, to - from);
        part.spans.clear();
        for (auto v : line.spans)
            if (v.end > from && v.start < to)
                part.spans.push_back({std::max(v.start, from) - from, std::min(v.end, to) - from, v.font, v.link});
        part.wrapped = !first;
        if (!first)
            part.marker.clear();
        first = false;
        block.lines.push_back(std::move(part));
    };
    while (*p) {
        auto prev = p;
        Uint32 ch = SDL_StepUTF8(&p, nullptr);
        while (span + 1 < line.spans.size() && size_t(prev - base) >= line.spans[span].end)
            ++span;
        float advance = glyph(ch, line.size, line.spans.empty() ? 0 : line.spans[span].font).advance;
        if (w + advance > limit && prev != begin) {
            const char *cut = space ? space : prev;
            emit(cut);
            begin = p = cut;
            space = nullptr;
            w = 0;
            span = 0;
            continue;
        }
        w += advance;
        if (ch == ' ')
            space = p;
    }
    emit(p);
}
#include "tables.inc"
using Part = Conversations::Part;
void layoutText(Block &block, string source, bool user, int width) {
    std::erase(source, '\r');
    bool code = false;
    for (size_t pos = 0; pos <= source.size();) {
        auto end = std::min(source.find('\n', pos), source.size());
        string raw = source.substr(pos, end - pos), s;
        pos = end + 1;
        for (char c : raw)
            c == '\t' ? s += "    " : s += c;
        if (!user && !code && table(block, source, pos, s, width))
            continue;
        RichLine line;
        size_t lead = std::min(s.find_first_not_of(' '), s.size());
        if (user) {
            inlineText(s, block, line, 0, false);
        } else if (s.compare(lead, 3, "```") == 0) {
            code = !code;
            continue;
        } else if (code) {
            line.kind = RichLine::Code;
            line.size = 13;
            line.height = 20;
            line.indent = 12;
            line.body = s;
            line.spans = {{0, s.size(), 3, -1}};
        } else {
            string t = s.substr(lead);
            size_t hashes = std::min(t.find_first_not_of('#'), t.size());
            size_t digits = std::min(t.find_first_not_of("0123456789"), t.size());
            line.indent = std::min<int>(lead, 12) * 5;
            if (hashes >= 1 && hashes <= 6 && hashes < t.size() && t[hashes] == ' ') {
                line.size = hashes == 1 ? 20 : hashes == 2 ? 18 : 16;
                line.height = line.size + 12;
                line.indent = 0;
                inlineText(t.substr(hashes + 1), block, line, 1, true);
            } else if (t.size() >= 3 && (t.find_first_not_of('-') == string::npos ||
                                         t.find_first_not_of('*') == string::npos)) {
                line.kind = RichLine::Rule;
            } else if (t.starts_with("> ") || t == ">") {
                line.kind = RichLine::Quote;
                line.indent = 14;
                inlineText(t.size() > 2 ? t.substr(2) : "", block, line, 0, true);
            } else if (t.starts_with("- ") || t.starts_with("* ") || t.starts_with("+ ")) {
                line.marker = "•";
                line.indent += 18;
                inlineText(t.substr(2), block, line, 0, true);
            } else if (digits && digits < 4 && digits + 1 < t.size() && (t[digits] == '.' || t[digits] == ')') &&
                       t[digits + 1] == ' ') {
                line.marker = t.substr(0, digits + 1);
                line.indent += 10 + measure(line.marker, 15);
                inlineText(t.substr(digits + 2), block, line, 0, true);
            } else
                inlineText(t, block, line, 0, true);
        }
        flow(block, std::move(line), width - (code ? 12 : 0));
    }
}
int lineWidth(const RichLine &line) {
    int w = line.kind == RichLine::Media ? line.w : 0;
    for (int c : line.columns)
        w += c + 20;
    for (auto &span : line.spans)
        w += measure(line.body.substr(span.start, span.end - span.start), line.size, span.font);
    return w + line.indent;
}
Block layoutBlock(const string &source, const std::vector<Part> &parts, bool user, int width) {
    Block block{source, user, {}, {}, {}, {}, 0, 0};
    auto gap = [&](int h) {
        RichLine space;
        space.height = h;
        block.lines.push_back(space);
    };
    for (size_t i = 0; i < parts.size(); ++i) {
        auto &part = parts[i];
        if (part.isStep) {
            // Long stretches of work keep only the latest steps in view until opened.
            size_t end = i;
            while (end < parts.size() && parts[end].isStep)
                ++end;
            const string first = part.step.id;
            const bool open = openSteps.contains(first);
            const size_t hidden = end - i > 4 && !open ? end - i - 3 : 0;
            if (end - i > 4) {
                RichLine fold;
                fold.kind = RichLine::Fold;
                fold.height = 24;
                fold.body = open ? "Hide steps" : to_string(hidden) + " earlier steps";
                fold.marker = first;
                block.lines.push_back(fold);
            }
            for (size_t k = i + hidden; k < end; ++k) {
                RichLine line;
                line.kind = RichLine::Step;
                line.height = 24;
                line.step = parts[k].step;
                block.lines.push_back(line);
            }
            i = end - 1;
            if (end < parts.size())
                gap(8);
        } else {
            part.isMedia ? layoutMedia(block, part.media, width) : layoutText(block, part.text, user, width);
            if (i + 1 < parts.size() && !part.isMedia)
                gap(parts[i + 1].isMedia ? 6 : 10);
        }
    }
    for (auto &line : block.lines) {
        block.height += line.height;
        block.width = std::max(block.width, lineWidth(line));
    }
    block.height += user ? 36 : 56;
    block.width = std::min(width, block.width) + 32;
    return block;
}
// Quiet by design: what the agent is running, under what it says.
void stepLine(const RichLine &line, int x, int y, int width) {
    const int cy = y + line.height / 2;
    const bool running = line.step.state == "running" && working(), failed = line.step.state == "failed";
    if (running)
        spinner(x + 7, cy);
    else
        icon(failed ? "close" : "code", x, cy - 7, 14, failed ? 0xff9aa8 : dim);
    string label = fit(line.step.label, line.step.detail.empty() ? width - 26 : std::max(120, width * 45 / 100), 13);
    int left = x + 24, w = measure(label, 13);
    SDL_Color quiet{Uint8(dim >> 16), Uint8(dim >> 8), Uint8(dim), 255};
    auto fade = [&](float k) { // Blend toward the panel, so text keeps clean edges.
        auto mix = [&](int c, int to) { return Uint32(c * k + to * (1 - k)); };
        return mix(quiet.r, base >> 16) << 16 | mix(quiet.g, base >> 8 & 255) << 8 | mix(quiet.b, base & 255);
    };
    text(label, left, cy, 13, failed ? 0xe0909c : fade(running ? 1.f : .72f));
    if (!line.step.detail.empty())
        text(fit(line.step.detail, std::max(20, width - (left - x) - w - 14), 12, 3), left + w + 12, cy, 12,
             fade(running ? .78f : .52f), 3);
}
void richLine(const Block &block, const RichLine &line, int x, int y, int width, Box clip) {
    int cy = y + line.height / 2, left = x + line.indent;
    if (line.kind == RichLine::Rule)
        return divider(x, cy, width);
    if (line.kind == RichLine::Step)
        return stepLine(line, x, y, width);
    if (line.kind == RichLine::Fold) {
        hitSteps.push_back(line.marker);
        int w = measure(line.body, 12) + 34, action = ChatSteps + int(hitSteps.size()) - 1;
        bool over = hit(overlap({x, y, w, line.height}, clip), action), open = line.body[0] == 'H';
        for (int k = 0; k < 5; ++k)
            open ? rect({x + 3 + k, cy - 2 + k, 9 - 2 * k, 1}, dim) : rect({x + 5 + k, cy - 4 + k, 1, 9 - 2 * k}, dim);
        text(line.body, x + 24, cy, 12, over ? fg : dim);
        return;
    }
    if (line.kind == RichLine::Media)
        return drawMedia(block.media[line.media], {x, y, line.w, line.h}, clip);
    if (line.kind == RichLine::Table)
        return drawRow(block, line, x, y, clip);
    if (line.kind == RichLine::Code)
        rect({x, y, width, line.height}, 0x05060f, 0, 125);
    if (line.kind == RichLine::Quote)
        rect({x, y, 3, line.height}, ice, 0, 120);
    if (!line.marker.empty())
        text(line.marker, left - (line.marker == "•" ? 14 : 8 + measure(line.marker, 15)), cy, 15, ice);
    if (selectable) markSelection(line, left, y);
    for (auto &span : line.spans) {
        string part = line.body.substr(span.start, span.end - span.start);
        int w = measure(part, line.size, span.font);
        bool over = false;
        if (span.link >= 0) {
            const auto &url = block.links[span.link];
            hitLinks.push_back(url);
            over = hit(overlap({left, y, w, line.height}, clip), ChatLink + int(hitLinks.size()) - 1);
            if (over)
                hoverLink = url;
        } else if (span.font == 3 && line.kind != RichLine::Code)
            rect({left - 1, cy - 9, w + 2, 19}, ice, 4, 30);
        Color c = span.link >= 0 ? (over ? fg : ice) : line.kind == RichLine::Quote ? dim : fg;
        text(part, left, cy, line.size, c, span.font);
        if (span.link >= 0)
            rect({left, cy + line.size / 2 + 1, w, 1}, c, 0, over ? 255 : 140);
        left += w;
    }
}
void transcript(Box b) {
    transcriptBox = b;
    if (chat.revision != laidOut || layoutWidth != b.w) {
        // Streaming only changes the tail, so keep every block whose text is the same.
        auto old = std::move(blocks);
        if (layoutWidth != b.w)
            old.clear();
        laidOut = chat.revision;
        layoutWidth = b.w;
        blocks.clear();
        totalHeight = 0;
        auto add = [&](const string &body, std::vector<Part> parts, bool user, const string &id = {}) {
            if (parts.empty())
                parts.push_back({body, {}, false});
            string source;
            for (auto &p : parts) {
                if (p.isMedia) {
                    auto [w, h] = pictureSize(p.media);
                    source += "\x01" + p.media.id + "\x01" + p.media.name + "\x01" + to_string(w) + "x" + to_string(h);
                } else if (p.isStep)
                    source += "\x02" + p.step.id + p.step.state + p.step.label + p.step.detail + (openSteps.contains(p.step.id) ? "+" : "");
                else
                    source += "\x03" + p.text;
            }
            size_t i = blocks.size();
            if (i < old.size() && old[i].user == user && old[i].source == source)
                blocks.push_back(std::move(old[i]));
            else
                blocks.push_back(layoutBlock(source, parts, user, user ? std::min(760, b.w * 72 / 100) - 32 : b.w - 52));
            blocks.back().id = id;
            totalHeight += blocks.back().height + (id.empty() ? 0 : 24);
        };
        // Everything the agent does between two messages of yours reads as one reply.
        std::vector<Part> reply;
        string spoken;
        auto flush = [&]() {
            if (!reply.empty())
                add("", std::move(reply), false, spoken);
            reply.clear();
            spoken.clear();
        };
        for (auto &m : chat.messages) {
            if (m.queued) continue; // Below the reply being written.
            auto parts = m.parts;
            if (parts.empty())
                parts.push_back({m.body, {}, false});
            if (m.user) {
                flush();
                add(m.body, std::move(parts), true);
                continue;
            }
            if (!m.body.empty())
                spoken = m.id;
            for (auto &p : parts) {
                if (p.isMedia && p.media.doc) // One card per document, where it was last mentioned.
                    std::erase_if(reply, [&](auto &v) { return v.isMedia && v.media.id == p.media.id; });
                reply.push_back(std::move(p));
            }
        }
        auto sent = [&] {
            if (!chat.submitted.empty() || !chat.sentFiles.empty()) {
                flush();
                std::vector<Part> parts;
                if (!chat.submitted.empty())
                    parts.push_back({chat.submitted, {}, false});
                for (auto &f : chat.sentFiles)
                    parts.push_back({"", fileMedia(f), true});
                add(chat.submitted, std::move(parts), true);
            }
        };
        const bool during = chat.joined && chat.active;
        if (!during) sent();
        if (!chat.live.empty()) {
            for (auto &p : chat.live)
                reply.push_back(p);
            spoken.clear(); // Offer reading once the reply is complete.
        } else if (!chat.stream.empty())
            reply.push_back({chat.stream, {}, false});
        for (auto &m : chat.messages)
            if (m.queued) {
                flush();
                add(m.body, {{m.body, {}, false}}, true);
            }
        if (during) sent();
        flush();
        keepSelection();
    }
    fragments.clear();
    const int total = totalHeight + (working() ? 46 : 0);
    chat.maxScroll = std::max(0, total - b.h);
    chat.scroll = std::clamp(chat.scroll, 0, chat.maxScroll);
    SDL_Rect clip{b.x, b.y, b.w, b.h};
    SDL_SetRenderClipRect(r, &clip);
    int y = b.y - chat.maxScroll + chat.scroll;
    for (auto &block : blocks) {
        if (y >= b.y + b.h)
            break;
        const int tall = block.height + (block.id.empty() ? 0 : 24);
        if (y + tall > b.y) {
            int left = b.x + 17, top = y + 34, room = b.w - 52;
            if (block.user) {
                Box bubble{b.x + b.w - 16 - block.width, y + 4, block.width, block.height - 14};
                rect(bubble, ice, 14, 34);
                left = bubble.x + 16;
                top = y + 15;
                room = block.width - 32;
            } else {
                const string name = agentName(chat.agent);
                portrait("agent:" + chat.agent, b.x + 15, y + 9, 20, name);
                text(name, b.x + 43, y + 19, 12, ice, true);
            }
            here = {int(&block - blocks.data()), 0, 0, 0, 0};
            selectable = true;
            for (auto &line : block.lines) {
                if (top >= b.y + b.h)
                    break;
                if (top + line.height > b.y)
                    richLine(block, line, left, top, room, b);
                top += line.height;
                ++here.line;
            }
            selectable = false;
            if (!block.id.empty())
                speechButton(block.id, left - 5, y + block.height - 2, b);
        }
        y += tall;
    }
    if (working() && y < b.y + b.h)
        workingLine(b.x + 15, y + 20);
    SDL_SetRenderClipRect(r, nullptr);
    if (chat.maxScroll > 0) {
        int thumb = std::max(28, b.h * b.h / total);
        rect({b.x + b.w - 4, b.y + int((b.h - thumb) * (1. - double(chat.scroll) / chat.maxScroll)), 3, thumb},
             ice, 1, 100);
    }
    selectionOverlay(b);
}
