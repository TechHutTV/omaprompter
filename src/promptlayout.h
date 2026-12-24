#pragma once

#include <QColor>
#include <QFont>
#include <QList>
#include <QString>
#include <QTextLayout>
#include <memory>

#include "script.h"

// The script laid out for the prompter, in the prompter's own pixels. The
// preview and the prompter view both draw this one layout, so they can't
// disagree about where a line breaks or how far the text has scrolled.
class PromptLayout {
public:
    struct Style {
        QString family;
        double pixelSize = 72;
        double lineSpacing = 1.25;
        double width = 860;
        bool centered = false;
        QColor cue = QColor("#ffd60a");
        bool operator==(const Style &o) const {
            return family == o.family && pixelSize == o.pixelSize && lineSpacing == o.lineSpacing && width == o.width
                   && centered == o.centered && cue == o.cue;
        }
    };
    // One line on the prompter. Lines cover the whole script without gaps,
    // [from, to) in the script and [y, y + advance) on screen, so any place in
    // one maps to a place in the other and back.
    struct Line {
        double y = 0;
        double advance = 0;
        int from = 0;
        int to = 0;
        int block = 0;
        int index = -1; // in the block's layout; -1 for a blank line
        double inset = 0; // from y down to where the line is drawn
    };
    struct Section {
        QString title;
        int from = 0;
        double y = 0;
    };

    void setScript(const QString &text);
    void setStyle(const Style &style);

    const Style &style() const { return m_style; }
    double height() const { return m_height; }
    // The height of one line of spoken text, with its spacing.
    double lineHeight() const { return m_lineHeight; }
    // The same without the spacing: the height of the letters themselves.
    double letterHeight() const { return m_letterHeight; }
    int words() const { return m_words; }
    const QList<Line> &lines() const { return m_lines; }
    const QList<Section> &sections() const { return m_sections; }
    // Where each paragraph starts, for scripts without sections.
    const QList<Section> &paragraphs() const { return m_paragraphs; }
    QTextLayout *textLayout(int block) const { return m_layouts.at(block).get(); }
    // Changes with every new layout, so a view knows to draw its lines again.
    int revision() const { return m_revision; }

    int lineAt(double y) const;
    double sourceAt(double y) const;
    double yAt(double source) const;
    // The top of the line that holds this place in the script.
    double lineTopAt(int source) const;

private:
    std::shared_ptr<QTextLayout> layOut(const ScriptBlock &block) const;
    void arrange();

    Style m_style;
    QList<ScriptBlock> m_blocks;
    QList<std::shared_ptr<QTextLayout>> m_layouts;
    QList<Line> m_lines;
    QList<Section> m_sections, m_paragraphs;
    double m_height = 0;
    double m_lineHeight = 90;
    double m_letterHeight = 72;
    int m_words = 0;
    int m_revision = 0;
};
