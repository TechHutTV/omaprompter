#pragma once

#include <QObject>
#include <QSizeF>
#include <QTimer>
#include <QVariantList>
#include <functional>
#include <optional>

#include "promptlayout.h"

class Settings;

// Where the script is and how it moves. The position is worked out from the
// clock whenever a view draws a frame rather than stepped by a timer, so the
// scrolling is as smooth as each monitor allows and never drifts from the
// speed that was asked for.
class Prompter : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    // Seconds left of the countdown; 0 when none is running.
    Q_PROPERTY(int countdown READ countdown NOTIFY countdownChanged)
    // Whether the script should be up on the prompter.
    Q_PROPERTY(bool shown READ shown WRITE setShown NOTIFY shownChanged)
    Q_PROPERTY(double progress READ progress NOTIFY positionChanged)
    Q_PROPERTY(double secondsLeft READ secondsLeft NOTIFY positionChanged)
    Q_PROPERTY(int section READ section NOTIFY positionChanged)
    Q_PROPERTY(bool canReturn READ canReturn NOTIFY positionChanged)
    Q_PROPERTY(double seconds READ seconds NOTIFY layoutChanged)
    Q_PROPERTY(int words READ words NOTIFY layoutChanged)
    Q_PROPERTY(QVariantList sections READ sections NOTIFY layoutChanged)
    Q_PROPERTY(double lineHeight READ lineHeight NOTIFY layoutChanged)
    Q_PROPERTY(QSizeF stage READ stage WRITE setStage NOTIFY layoutChanged)

public:
    explicit Prompter(Settings *settings, QObject *parent = nullptr);

    bool playing() const { return m_playing; }
    int countdown() const { return m_countdown; }
    bool shown() const { return m_shown; }
    void setShown(bool shown);
    double progress() const;
    double secondsLeft() const;
    int section() const;
    bool canReturn() const { return m_return >= 0; }
    double seconds() const;
    int words() const { return m_layout.words(); }
    QVariantList sections() const;
    double lineHeight() const { return m_layout.lineHeight(); }
    QSizeF stage() const { return m_stage; }
    void setStage(const QSizeF &stage);

    const QString &text() const { return m_text; }
    const PromptLayout &layout() const { return m_layout; }
    // The place in the text that is on the reading line right now, in pixels
    // from its top. Views call this once a frame.
    double offset() const;
    // The same without the easing: where a jump is going.
    double position() const;
    // Whether the offset is changing, so views keep drawing.
    bool moving() const;
    // Where the text's top left corner goes on a stage, for the offset now.
    QPointF textOrigin() const;

    // A different script, from its start; or the same one after an edit, which
    // stays at the words it was at.
    void load(const QString &text);
    void setText(const QString &text);

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void restart();
    // Lines down, or up when negative, keeping the scrolling going.
    Q_INVOKABLE void nudge(double lines);
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void goToSection(int index);
    // To the line holding this place in the script, such as the editor's cursor.
    Q_INVOKABLE void goToSource(int position);
    Q_INVOKABLE void seek(double progress);
    // Back to where the script was before it was last moved by hand.
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void faster(double by = 5);

    // Pixels a second to scroll at instead of the set speed, or nothing to go
    // back to that.
    void setPace(std::optional<double> pace);
    // Eases to a place, in pixels from the top, without it counting as moved by hand.
    void glideTo(double y) { moveTo(y, false); }

    // Milliseconds; tests put their own clock here.
    void setClock(std::function<qint64()> clock) { m_clock = std::move(clock); }
    qint64 now() const { return m_clock(); }
    // Catches up with the clock: stops at the end, and refreshes what's shown.
    void tick();

signals:
    void playingChanged();
    void countdownChanged();
    void shownChanged();
    void positionChanged();
    void layoutChanged();
    // The script went elsewhere because someone said so.
    void movedByHand();
    // Views draw again.
    void moved();

private:
    double speed() const;    // pixels a second
    void settle();           // makes the position now the one to count from
    void moveTo(double y, bool byHand);
    void applySettings();
    // Runs a change to the layout and stays at the same words.
    void relayout(const std::function<void()> &change);
    void setPlaying(bool playing);
    void startCountdown(int seconds);
    QList<double> stops() const;

    Settings *m_settings;
    PromptLayout m_layout;
    QString m_text;
    QSizeF m_stage{1920, 1080};
    std::function<qint64()> m_clock;
    double m_base = 0;      // the position at m_baseTime
    qint64 m_baseTime = 0;
    double m_glide = 0;     // what is left of a jump, eased away from m_glideTime
    qint64 m_glideTime = 0;
    double m_speed = 0;     // words a minute
    std::optional<double> m_pace;
    double m_return = -1;   // a place in the script
    qint64 m_lastByHand = 0;
    bool m_playing = false;
    bool m_shown = false;
    // At the top or freshly at a section, where playing counts down first.
    bool m_fresh = true;
    int m_countdown = 0;
    QTimer m_ticker, m_counter;
};
