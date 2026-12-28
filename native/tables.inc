// Markdown tables and media lines. Included in rich_text.inc.
static std::vector<string> tableCells(const string &row) {
    std::vector<string> cells{""};
    size_t a = row.find_first_not_of(' '), b = row.find_last_not_of(' ');
    if (a == string::npos)
        return {};
    if (row[a] == '|')
        ++a;
    bool code = false;
    for (size_t i = a; i <= b; ++i) {
        if (row[i] == '\\' && i < b && row[i + 1] == '|') {
            cells.back() += '|';
            ++i;
        } else if (row[i] == '|' && !code) {
            if (i < b)
                cells.emplace_back();
        } else {
            code ^= row[i] == '`';
            cells.back() += row[i];
        }
    }
    for (auto &c : cells)
        c = Conversations::trimmed(c);
    return cells;
}
static bool tableRule(const string &row) {
    return row.find('-') != string::npos && row.find('|') != string::npos &&
           row.find_first_not_of(" |:-") == string::npos;
}
bool table(Block &block, const string &source, size_t &pos, const string &first, int width) {
    if (first.find('|') == string::npos || pos >= source.size())
        return false;
    auto line = [&](size_t at) { return source.substr(at, std::min(source.find('\n', at), source.size()) - at); };
    string rule = line(pos);
    auto head = tableCells(first);
    if (!tableRule(rule) || head.empty() || head.size() != tableCells(rule).size() || head.size() > 12)
        return false;
    std::vector<std::vector<string>> rows{head};
    pos += rule.size() + 1;
    while (pos < source.size()) {
        string row = line(pos);
        if (row.find('|') == string::npos)
            break;
        rows.push_back(tableCells(row));
        rows.back().resize(head.size());
        pos += row.size() + 1;
    }
    // Narrow columns keep their natural width; the wide ones share what is left.
    const int n = head.size(), pad = 20;
    std::vector<std::vector<RichLine>> parsed(rows.size(), std::vector<RichLine>(n));
    std::vector<int> natural(n, 24), columns(n, 0);
    for (size_t i = 0; i < rows.size(); ++i)
        for (int k = 0; k < n; ++k) {
            auto &cell = parsed[i][k];
            cell.size = 14;
            cell.height = 20;
            inlineText(rows[i][k], block, cell, i ? 0 : 1, true);
            int w = 0;
            for (auto &span : cell.spans)
                w += measure(cell.body.substr(span.start, span.end - span.start), 14, span.font);
            natural[k] = std::max(natural[k], w + 2);
        }
    int room = width - n * pad, open = n;
    for (bool again = true; again && open;) {
        again = false;
        for (int k = 0; k < n && open; ++k)
            if (!columns[k] && natural[k] <= room / open) {
                columns[k] = natural[k];
                room -= natural[k];
                --open;
                again = true;
            }
    }
    for (int k = 0; k < n; ++k)
        if (!columns[k])
            columns[k] = std::max(24, room / open);
    for (size_t i = 0; i < parsed.size(); ++i) {
        RichLine row;
        row.kind = RichLine::Table;
        row.head = !i;
        row.columns = columns;
        size_t tall = 1;
        for (int k = 0; k < n; ++k) {
            Block scratch;
            flow(scratch, std::move(parsed[i][k]), columns[k]);
            tall = std::max(tall, scratch.lines.size());
            row.cells.push_back(std::move(scratch.lines));
        }
        row.height = int(tall) * 20 + 10;
        block.lines.push_back(std::move(row));
    }
    return true;
}
void drawRow(const Block &block, const RichLine &line, int x, int y, Box clip) {
    int width = 0;
    for (int w : line.columns)
        width += w + 20;
    if (line.head)
        rect({x, y, width, line.height}, ice, 0, 34);
    rect({x, y + line.height - 1, width, 1}, ice, 0, line.head ? 120 : 45);
    for (size_t k = 0; k < line.cells.size(); ++k) {
        int top = y + 5;
        here.cell = int(k);
        here.part = 0;
        for (auto &part : line.cells[k]) {
            richLine(block, part, x + 10, top, line.columns[k], clip);
            top += part.height;
            ++here.part;
        }
        x += line.columns[k] + 20;
    }
    here.cell = here.part = 0;
}
void layoutMedia(Block &block, const Conversations::Media &m, int width) {
    RichLine line;
    line.kind = RichLine::Media;
    line.media = block.media.size();
    block.media.push_back(m);
    auto [w, h] = pictureSize(m);
    if (m.model) {
        line.w = std::min(width, 640);
        line.h = 380;
    } else if (showsPicture(m)) {
        if (!w || !h)
            w = 320, h = 200;
        float k = std::min({1.f, std::min(width, 520) / float(w), 340.f / h});
        line.w = std::max(48, int(w * k));
        line.h = std::max(32, int(h * k));
    } else {
        line.w = std::min(width, 460);
        line.h = 48;
    }
    line.height = line.h + 12;
    block.lines.push_back(std::move(line));
}
