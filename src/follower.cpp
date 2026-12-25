#include "follower.h"

#include <QRegularExpression>
#include <algorithm>
#include <vector>

#include "script.h"

namespace {

constexpr int listened = 7;  // words that decide
constexpr int around = 300;  // how far from the place to look, about two minutes of reading

QString plain(const QString &word) {
    QString letters;
    for (const QChar c : word)
        if (c.isLetterOrNumber() || c.isMark())
            letters += c.toLower();
    return letters;
}

// Letters in the longest stretch the two share, and on each side of it.
int shared(QStringView a, QStringView b) {
    qsizetype length = 0, inA = 0, inB = 0;
    for (qsizetype i = 0; i < a.size(); ++i) {
        for (qsizetype j = 0; j < b.size(); ++j) {
            qsizetype n = 0;
            while (i + n < a.size() && j + n < b.size() && a[i + n] == b[j + n])
                ++n;
            if (n > length) {
                length = n;
                inA = i;
                inB = j;
            }
        }
    }
    if (length == 0)
        return 0;
    return int(length) + shared(a.left(inA), b.left(inB)) + shared(a.mid(inA + length), b.mid(inB + length));
}

// Words in a row a leap this far needs to have matched.
int needed(int step) {
    if (step < -25 || step > 60)
        return 5;
    if (step < 0 || step > 12)
        return 4;
    return step <= 3 ? 1 : step <= 6 ? 2 : 3;
}

} // namespace

double Follower::alike(const QString &a, const QString &b) {
    if (a == b)
        return 1;
    // In short words one letter makes another word.
    if (a.size() < 3 || b.size() < 3)
        return 0;
    // Too different in length to be alike, whatever the letters.
    if (2.0 * double(std::min(a.size(), b.size())) < .7 * double(a.size() + b.size()))
        return 0;
    const double share = 2.0 * shared(a, b) / double(a.size() + b.size());
    return share >= .7 ? share : 0;
}

void Follower::setScript(const QString &script) {
    static const QRegularExpression word("[^\\W_]+(?:['\u2019][^\\W_]+)*", QRegularExpression::UseUnicodePropertiesOption);
    m_words.clear();
    m_at = 0;
    for (const ScriptBlock &block : Script::parse(script)) {
        if (block.kind != ScriptBlock::Text)
            continue;
        QString spoken = block.text;
        for (const auto &span : block.spans)
            if (span.style & ScriptBlock::Cue)
                spoken.replace(span.start, span.length, QString(span.length, ' '));
        for (auto it = word.globalMatch(spoken); it.hasNext();) {
            const auto found = it.next();
            m_words << Word{plain(found.captured()), block.source[found.capturedStart()]};
        }
    }
}

bool Follower::hear(const QStringList &heard) {
    QStringList last;
    for (qsizetype i = heard.size() - 1; i >= 0 && last.size() < listened; --i)
        if (const QString word = plain(heard[i]); !word.isEmpty())
            last.prepend(word);
    if (last.isEmpty())
        return false;

    // Lines the words up with every stretch of the script nearby that could
    // end here. A word can be another one, extra, or left out, at a price, and
    // the newest words count the most.
    struct Cell {
        double score = 0;
        int streak = 0; // words in a row that matched, up to here
    };
    const int low = std::max(0, m_at - around), high = std::min(int(m_words.size()), m_at + around);
    std::vector<Cell> before(high - low + 1), row(before.size());
    for (qsizetype k = 0; k < last.size(); ++k) {
        const double weight = .5 + .5 * double(k + 1) / double(last.size());
        row[0] = {before[0].score - .6 * weight, 0};
        for (int j = 1; j <= high - low; ++j) {
            const double match = alike(last[k], m_words[low + j - 1].text);
            row[j] = {before[j - 1].score + weight * (match > 0 ? match : -.7), match > 0 ? before[j - 1].streak + 1 : 0};
            const Cell extra{before[j].score - .6 * weight, 0}, leftOut{row[j - 1].score - .5 * weight, 0};
            if (extra.score > row[j].score)
                row[j] = extra;
            if (leftOut.score > row[j].score)
                row[j] = leftOut;
        }
        std::swap(before, row);
    }

    double best = .55;
    int place = -1;
    for (int j = 1; j <= high - low; ++j) {
        const int step = low + j - m_at;
        if (before[j].streak < 1 || before[j].streak < needed(step))
            continue;
        // A nearer place is likelier.
        const double score = before[j].score - std::min(2.1, .035 * (step > 0 ? std::max(0, step - 3) : -step));
        if (place < 0 ? score >= best : score > best) {
            best = score;
            place = low + j;
        }
    }
    if (place < 0 || place == m_at)
        return false;
    m_at = place;
    return true;
}
