#include "script.h"

#include <QRegularExpression>

namespace {

struct Line {
    const QString &text; // the whole script
    ScriptBlock &block;

    void show(int from, int to, int style) {
        if (from >= to)
            return;
        if (style) {
            auto &spans = block.spans;
            const int start = int(block.text.size());
            if (!spans.isEmpty() && spans.last().style == style && spans.last().start + spans.last().length == start)
                spans.last().length += to - from;
            else
                spans.append({start, to - from, style});
        }
        for (int i = from; i < to; ++i) {
            block.text += text[i];
            block.source += i;
        }
    }

    bool space(int i, int from, int to) const { return i < from || i >= to || text[i].isSpace(); }
    bool word(int i, int from, int to) const { return i >= from && i < to && text[i].isLetterOrNumber(); }

    // Where a run of emphasis opened at `at` closes, or -1 when it is only a
    // stray asterisk or an underscore inside a name.
    int closing(int at, int from, int to, const QString &mark) const {
        const int inside = at + int(mark.size());
        if (space(inside, from, to) || (mark[0] == '_' && word(at - 1, from, to)))
            return -1;
        for (int i = inside + 1; i + mark.size() <= to; ++i) {
            if (text.mid(i, mark.size()) != mark || space(i - 1, from, to))
                continue;
            const int after = i + int(mark.size());
            if (mark.size() == 1 && after < to && text[after] == mark[0]) {
                ++i;
                continue;
            }
            if (mark[0] == '_' && word(after, from, to))
                continue;
            return i;
        }
        return -1;
    }

    void inlines(int from, int to, int style) {
        int plain = from;
        auto flush = [&](int until) { show(plain, until, style); };
        for (int i = from; i < to;) {
            const QChar c = text[i];
            if (c == '\\' && i + 1 < to && QStringLiteral("\\[]*_#-+").contains(text[i + 1])) {
                flush(i);
                plain = i + 1;
                i += 2;
                continue;
            }
            if (c == '[') {
                const int end = int(text.indexOf(']', i));
                if (end > i + 1 && end < to) {
                    // [words](address) is a link, whose words are spoken.
                    const int address = end + 1 < to && text[end + 1] == '(' ? int(text.indexOf(')', end)) : -1;
                    flush(i);
                    if (address > 0 && address < to) {
                        inlines(i + 1, end, style);
                        i = address + 1;
                    } else {
                        show(i, end + 1, style | ScriptBlock::Cue);
                        i = end + 1;
                    }
                    plain = i;
                    continue;
                }
            }
            if (c == '*' || c == '_') {
                int run = 1;
                while (run < 3 && i + run < to && text[i + run] == c)
                    ++run;
                const QString mark(run, c);
                const int end = closing(i, from, to, mark);
                if (end > 0) {
                    flush(i);
                    inlines(i + run, end,
                            style | (run > 1 ? ScriptBlock::Strong : 0) | (run != 2 ? ScriptBlock::Emphasis : 0));
                    i = plain = end + run;
                    continue;
                }
                i += run;
                continue;
            }
            ++i;
        }
        flush(to);
    }
};

// Written without spaces between words, so each character counts as one.
bool standsAlone(QChar c) {
    const auto script = c.script();
    return script == QChar::Script_Han || script == QChar::Script_Hiragana || script == QChar::Script_Katakana;
}

} // namespace

int Script::countWords(const QString &text) {
    int words = 0;
    bool counted = false;
    for (const QChar c : text) {
        if (standsAlone(c)) {
            ++words;
            counted = false;
        } else if (c.isSpace()) {
            counted = false;
        } else if (!counted && c.isLetterOrNumber()) {
            // A dash or a bullet on its own never gets here, so isn't a word.
            ++words;
            counted = true;
        }
    }
    return words;
}

QList<ScriptBlock> Script::parse(const QString &text) {
    static const QRegularExpression heading("^\\s{0,3}#{1,6}\\s+(\\S.*?)\\s*#*\\s*$");
    static const QRegularExpression bullet("^(\\s*)[-*+]\\s+(?=\\S)");
    static const QRegularExpression rule("^\\s*(?:-{3,}|\\*{3,}|_{3,})\\s*$");

    QList<ScriptBlock> blocks;
    int from = 0;
    while (from < text.size()) {
        int end = int(text.indexOf('\n', from));
        const int next = end < 0 ? int(text.size()) : end + 1;
        if (end < 0)
            end = int(text.size());

        ScriptBlock block;
        block.from = from;
        block.to = next;
        const QString line = text.mid(from, end - from);
        Line reader{text, block};
        if (line.trimmed().isEmpty() || rule.match(line).hasMatch()) {
            block.kind = ScriptBlock::Blank;
        } else if (const auto title = heading.match(line); title.hasMatch()) {
            block.kind = ScriptBlock::Section;
            reader.inlines(from + int(title.capturedStart(1)), from + int(title.capturedEnd(1)), 0);
        } else {
            block.kind = ScriptBlock::Text;
            int start = from;
            if (const auto item = bullet.match(line); item.hasMatch()) {
                block.text = QStringLiteral("\u2022 ");
                const int mark = from + int(item.capturedEnd(1));
                block.source = {mark, mark + 1};
                start = from + int(item.capturedEnd());
            }
            reader.inlines(start, end, 0);
            QString spoken = block.text;
            for (const auto &span : block.spans)
                if (span.style & ScriptBlock::Cue)
                    spoken.replace(span.start, span.length, QString(span.length, ' '));
            block.words = countWords(spoken);
        }
        blocks.append(block);
        from = next;
    }
    return blocks;
}
