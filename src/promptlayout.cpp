#include "promptlayout.h"

#include <QFontMetricsF>
#include <QTextOption>
#include <algorithm>

namespace {

QFont fontFor(const PromptLayout::Style &style, bool section) {
    QFont font(style.family.isEmpty() ? QStringLiteral("sans-serif") : style.family);
    // Sections are signposts for whoever is reading, not lines to read out.
    font.setPixelSize(std::max(1, qRound(style.pixelSize * (section ? .55 : 1))));
    font.setWeight(section ? QFont::Bold : QFont::Medium);
    return font;
}

} // namespace

std::shared_ptr<QTextLayout> PromptLayout::layOut(const ScriptBlock &block) const {
    if (block.kind == ScriptBlock::Blank)
        return nullptr;
    const bool section = block.kind == ScriptBlock::Section;
    auto layout = std::make_shared<QTextLayout>(block.text, fontFor(m_style, section));
    layout->setCacheEnabled(true);

    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    const bool rightToLeft = block.text.isRightToLeft();
    option.setTextDirection(rightToLeft ? Qt::RightToLeft : Qt::LeftToRight);
    option.setAlignment(m_style.centered ? Qt::AlignHCenter
                                         : (rightToLeft ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignAbsolute);
    layout->setTextOption(option);

    QList<QTextLayout::FormatRange> formats;
    if (section) {
        QTextLayout::FormatRange range{0, int(block.text.size()), {}};
        range.format.setForeground(m_style.cue);
        formats << range;
    }
    for (const auto &span : block.spans) {
        QTextLayout::FormatRange range{span.start, span.length, {}};
        if (span.style & ScriptBlock::Cue)
            range.format.setForeground(m_style.cue);
        if (span.style & (ScriptBlock::Cue | ScriptBlock::Emphasis))
            range.format.setFontItalic(true);
        if (span.style & ScriptBlock::Strong)
            range.format.setFontWeight(QFont::ExtraBold);
        formats << range;
    }
    layout->setFormats(formats);

    layout->beginLayout();
    double y = 0;
    for (QTextLine line = layout->createLine(); line.isValid(); line = layout->createLine()) {
        line.setLineWidth(m_style.width);
        line.setPosition(QPointF(0, y));
        y += line.height() * m_style.lineSpacing;
    }
    layout->endLayout();
    return layout;
}

void PromptLayout::setScript(const QString &text) {
    const QList<ScriptBlock> blocks = Script::parse(text);
    // Typing changes one paragraph; the ones before and after keep their lines.
    qsizetype before = 0, after = 0;
    const qsizetype shorter = std::min(blocks.size(), m_blocks.size());
    while (before < shorter && blocks[before].looksLike(m_blocks[before]))
        ++before;
    while (after < shorter - before
           && blocks[blocks.size() - 1 - after].looksLike(m_blocks[m_blocks.size() - 1 - after]))
        ++after;
    QList<std::shared_ptr<QTextLayout>> layouts;
    layouts.reserve(blocks.size());
    for (qsizetype i = 0; i < blocks.size(); ++i) {
        if (i < before)
            layouts << m_layouts[i];
        else if (i >= blocks.size() - after)
            layouts << m_layouts[m_layouts.size() - (blocks.size() - i)];
        else
            layouts << layOut(blocks[i]);
    }
    m_blocks = blocks;
    m_layouts = layouts;
    arrange();
}

void PromptLayout::setStyle(const Style &style) {
    if (style == m_style && m_revision > 0)
        return;
    m_style = style;
    m_layouts.clear();
    for (const auto &block : std::as_const(m_blocks))
        m_layouts << layOut(block);
    arrange();
}

void PromptLayout::arrange() {
    m_letterHeight = QFontMetricsF(fontFor(m_style, false)).height();
    m_lineHeight = m_letterHeight * m_style.lineSpacing;
    m_lines.clear();
    m_sections.clear();
    m_paragraphs.clear();
    m_words = 0;

    double y = 0;
    bool paragraph = true;
    for (int i = 0; i < m_blocks.size(); ++i) {
        const ScriptBlock &block = m_blocks[i];
        m_words += block.words;
        if (block.kind == ScriptBlock::Blank) {
            m_lines.append({y, m_lineHeight * .5, block.from, block.to, i, -1, 0});
            y += m_lineHeight * .5;
            paragraph = true;
            continue;
        }
        // Room above a section belongs to the line before it, so a jump to
        // the section puts its title, not a gap, on the reading line.
        if (block.kind == ScriptBlock::Section && !m_lines.isEmpty()) {
            m_lines.last().advance += m_lineHeight * .3;
            y += m_lineHeight * .3;
        }
        if (block.kind == ScriptBlock::Section)
            m_sections.append({block.text, block.from, y});
        else if (paragraph)
            m_paragraphs.append({block.text.left(60), block.from, y});
        paragraph = block.kind == ScriptBlock::Section;

        // A section's smaller letters sit in the middle of a full line, and so
        // in the middle of the reading line too.
        const QTextLayout *layout = m_layouts[i].get();
        const double inset = std::max(0.0, (m_letterHeight - layout->lineAt(0).height()) / 2);
        for (int n = 0; n < layout->lineCount(); ++n) {
            const QTextLine line = layout->lineAt(n);
            const double advance = line.height() * m_style.lineSpacing;
            const int from = n == 0 ? block.from : block.source.value(line.textStart(), block.to);
            if (n > 0)
                m_lines.last().to = from;
            m_lines.append({y, advance, from, block.to, i, n, inset});
            y += advance;
        }
        m_lines.last().advance += 2 * inset;
        y += 2 * inset;
    }
    m_height = y;
    ++m_revision;
}

int PromptLayout::lineAt(double y) const {
    if (m_lines.isEmpty())
        return -1;
    auto after = std::upper_bound(m_lines.begin(), m_lines.end(), y, [](double v, const Line &l) { return v < l.y; });
    return std::max(0, int(after - m_lines.begin()) - 1);
}

double PromptLayout::sourceAt(double y) const {
    const int i = lineAt(y);
    if (i < 0)
        return 0;
    const Line &line = m_lines[i];
    const double through = line.advance > 0 ? qBound(0.0, (y - line.y) / line.advance, 1.0) : 0;
    return line.from + through * (line.to - line.from);
}

double PromptLayout::yAt(double source) const {
    if (m_lines.isEmpty())
        return 0;
    auto after = std::upper_bound(m_lines.begin(), m_lines.end(), source,
                                  [](double v, const Line &l) { return v < l.from; });
    const Line &line = m_lines[std::max(0, int(after - m_lines.begin()) - 1)];
    const double length = line.to - line.from;
    return line.y + (length > 0 ? qBound(0.0, (source - line.from) / length, 1.0) : 0) * line.advance;
}

double PromptLayout::lineTopAt(int source) const {
    if (m_lines.isEmpty())
        return 0;
    auto after = std::upper_bound(m_lines.begin(), m_lines.end(), source, [](int v, const Line &l) { return v < l.from; });
    return m_lines[std::max(0, int(after - m_lines.begin()) - 1)].y;
}
