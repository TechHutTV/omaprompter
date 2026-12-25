#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Finds someone's place in a script from the words they are heard to say. They
// skip lines, start over, say things that aren't in it, and are misheard, so
// the last few words together decide, and a leap takes more of them than going
// on to the next word.
class Follower {
public:
    struct Word {
        QString text; // as it is compared
        int from = 0; // in the script
    };

    void setScript(const QString &script);
    const QList<Word> &words() const { return m_words; }

    // How many words have been said: the next one is words()[at()].
    int at() const { return m_at; }
    void goTo(int at) { m_at = qBound(0, at, int(m_words.size())); }
    // The last words heard, the newest last. True when they moved the place.
    bool hear(const QStringList &heard);

    // How alike two words are, from 0 to 1, and 0 when they are others.
    static double alike(const QString &a, const QString &b);

private:
    QList<Word> m_words;
    int m_at = 0;
};
