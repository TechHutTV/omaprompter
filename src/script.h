#pragma once

#include <QList>
#include <QString>

// One line of a script as the prompter shows it. Scripts are plain text with a
// little Markdown: "# Title" starts a section, [square brackets] hold a cue
// that is shown but not spoken, and emphasis is drawn rather than spelled out.
struct ScriptBlock {
    enum Kind { Blank, Text, Section };
    enum Style { Cue = 1, Strong = 2, Emphasis = 4 };
    struct Span {
        int start = 0;
        int length = 0;
        int style = 0;
        bool operator==(const Span &o) const { return start == o.start && length == o.length && style == o.style; }
    };

    Kind kind = Blank;
    QString text;
    QList<Span> spans;
    // Where each shown character comes from in the script, so a place on the
    // prompter can be found again after an edit. One entry per character.
    QList<int> source;
    // The line in the script, with its line break.
    int from = 0;
    int to = 0;
    // Spoken words: none in sections and cues.
    int words = 0;

    bool looksLike(const ScriptBlock &o) const { return kind == o.kind && text == o.text && spans == o.spans; }
};

namespace Script {
QList<ScriptBlock> parse(const QString &text);
int countWords(const QString &text);
}
