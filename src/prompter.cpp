#include "prompter.h"

#include <QElapsedTimer>
#include <algorithm>
#include <cmath>

#include "settings.h"

namespace {
constexpr double glideTime = 260;       // ms a jump takes
constexpr qint64 sameMove = 1500;       // ms between moves that count as one
} // namespace

Prompter::Prompter(Settings *settings, QObject *parent) : QObject(parent), m_settings(settings) {
    QElapsedTimer timer;
    timer.start();
    m_clock = [timer] { return timer.elapsed(); };
    m_lastByHand = -sameMove;

    // Only refreshes the readouts and notices the end; the views follow the
    // clock themselves.
    m_ticker.setInterval(100);
    connect(&m_ticker, &QTimer::timeout, this, &Prompter::tick);
    m_counter.setInterval(1000);
    connect(&m_counter, &QTimer::timeout, this, [this] {
        // First playing and then done counting, so nothing takes the moment
        // between the two for a pause.
        if (m_countdown == 1)
            setPlaying(true);
        startCountdown(m_countdown - 1);
    });
    connect(m_settings, &Settings::changed, this, &Prompter::applySettings);
    applySettings();
}

double Prompter::speed() const {
    if (m_pace)
        return *m_pace;
    // At so many words a minute the whole text passes in its reading time.
    return m_layout.words() > 0 ? m_layout.height() * m_speed / 60 / m_layout.words() : 0;
}

double Prompter::position() const {
    const double y = m_playing ? m_base + speed() * double(m_clock() - m_baseTime) / 1000 : m_base;
    return qBound(0.0, y, m_layout.height());
}

double Prompter::offset() const {
    const double through = double(m_clock() - m_glideTime) / glideTime;
    const double left = through < 1 ? std::pow(1 - qMax(0.0, through), 3) : 0;
    return position() + m_glide * left;
}

bool Prompter::moving() const {
    return m_playing || (m_glide != 0 && m_clock() - m_glideTime < glideTime);
}

QPointF Prompter::textOrigin() const {
    const double line = m_stage.height() * m_settings->value("readingLine").toDouble() / 100;
    return {(m_stage.width() - m_layout.style().width) / 2, line - m_layout.letterHeight() / 2 - offset()};
}

void Prompter::settle() {
    m_base = position();
    m_baseTime = m_clock();
}

void Prompter::setPace(std::optional<double> pace) {
    if (pace == m_pace)
        return;
    settle();
    m_pace = pace;
}

double Prompter::progress() const {
    return m_layout.height() > 0 ? position() / m_layout.height() : 0;
}

double Prompter::seconds() const {
    return m_layout.words() * 60 / m_speed;
}

double Prompter::secondsLeft() const {
    return seconds() * (1 - progress());
}

int Prompter::section() const {
    // Half a line early, as the title is already being read past by then.
    const double y = position() + m_layout.lineHeight() / 2;
    int current = -1;
    for (const auto &section : m_layout.sections()) {
        if (section.y > y)
            break;
        ++current;
    }
    return current;
}

QVariantList Prompter::sections() const {
    QVariantList list;
    for (const auto &section : m_layout.sections())
        list << section.title;
    return list;
}

void Prompter::setShown(bool shown) {
    if (shown == m_shown)
        return;
    m_shown = shown;
    // Taking the script off the prompter ends the reading.
    if (!shown)
        pause();
    emit shownChanged();
}

void Prompter::setStage(const QSizeF &stage) {
    if (stage == m_stage || stage.isEmpty())
        return;
    m_stage = stage;
    applySettings();
}

void Prompter::applySettings() {
    PromptLayout::Style style;
    const double shorter = std::min(m_stage.width(), m_stage.height());
    style.family = m_settings->value("font").toString();
    style.pixelSize = std::round(shorter * m_settings->value("textSize").toDouble() / 100);
    style.lineSpacing = m_settings->value("lineSpacing").toDouble();
    style.width = std::round(m_stage.width() * (1 - 2 * m_settings->value("margin").toDouble() / 100));
    style.centered = m_settings->value("align").toString() == "center";
    style.cue = QColor(m_settings->value("cueColor").toString());
    relayout([&] {
        m_speed = m_settings->value("speed").toDouble();
        m_layout.setStyle(style);
    });
}

void Prompter::relayout(const std::function<void()> &change) {
    settle();
    const double place = m_layout.sourceAt(m_base);
    const bool atEnd = m_layout.height() > 0 && m_base >= m_layout.height();
    change();
    m_base = atEnd ? m_layout.height() : m_layout.yAt(place);
    emit layoutChanged();
    emit positionChanged();
    emit moved();
}

void Prompter::load(const QString &text) {
    startCountdown(0);
    setPlaying(false);
    m_text = text;
    m_layout.setScript(text);
    m_base = m_glide = 0;
    m_return = -1;
    // The first move in this script isn't part of the last one in another.
    m_lastByHand = m_clock() - sameMove - 1;
    m_fresh = true;
    emit layoutChanged();
    emit positionChanged();
    emit moved();
}

void Prompter::setText(const QString &text) {
    if (text == m_text)
        return;
    settle();
    // What was typed is between the start and the end the two texts share, so
    // a place in one is found in the other by which side of it it's on.
    const qsizetype shorter = std::min(text.size(), m_text.size());
    qsizetype before = 0, after = 0;
    while (before < shorter && text[before] == m_text[before])
        ++before;
    while (after < shorter - before && text[text.size() - 1 - after] == m_text[m_text.size() - 1 - after])
        ++after;
    const double changedTo = double(m_text.size() - after), grown = double(text.size() - m_text.size());
    auto follow = [&](double place) {
        if (place <= before)
            return place;
        return place >= changedTo ? place + grown : std::min(place, double(text.size() - after));
    };
    // At the very top, stay there: text added above is meant to be read.
    const double place = m_base <= 0 ? 0 : follow(m_layout.sourceAt(m_base));
    if (m_return >= 0)
        m_return = follow(m_return);
    m_text = text;
    m_layout.setScript(text);
    m_base = m_layout.yAt(place);
    if (m_layout.words() == 0) {
        startCountdown(0);
        setPlaying(false);
    }
    emit layoutChanged();
    emit positionChanged();
    emit moved();
}

void Prompter::setPlaying(bool playing) {
    if (playing == m_playing)
        return;
    settle();
    m_playing = playing;
    if (playing) {
        m_fresh = false;
        m_ticker.start();
    } else {
        m_ticker.stop();
    }
    emit playingChanged();
    emit positionChanged();
    emit moved();
}

void Prompter::startCountdown(int seconds) {
    if (seconds > 0 && !m_counter.isActive())
        m_counter.start();
    else if (seconds <= 0)
        m_counter.stop();
    if (std::max(0, seconds) == m_countdown)
        return;
    m_countdown = std::max(0, seconds);
    emit countdownChanged();
}

void Prompter::play() {
    if (m_playing || m_countdown > 0 || m_layout.words() == 0)
        return;
    if (m_base >= m_layout.height())
        restart();
    const int seconds = m_settings->value("countdown").toInt();
    // Resuming after a pause starts at once; the countdown is for a take's
    // beginning, to look up and take a breath.
    if (m_fresh && seconds > 0)
        startCountdown(seconds);
    else
        setPlaying(true);
}

void Prompter::pause() {
    startCountdown(0);
    setPlaying(false);
}

void Prompter::toggle() {
    m_playing || m_countdown > 0 ? pause() : play();
}

void Prompter::moveTo(double y, bool byHand) {
    const double seen = offset();
    settle();
    const qint64 now = m_clock();
    // Several turns of the wheel are one move, and going back undoes all of it.
    if (byHand) {
        if (now - m_lastByHand > sameMove)
            m_return = m_layout.sourceAt(m_base);
        m_lastByHand = now;
    }
    m_base = qBound(0.0, y, m_layout.height());
    m_glide = seen - m_base;
    m_glideTime = now;
    if (byHand)
        emit movedByHand();
    emit positionChanged();
    emit moved();
}

void Prompter::restart() {
    moveTo(0, true);
    m_fresh = !m_playing;
}

void Prompter::nudge(double lines) {
    moveTo(position() + lines * m_layout.lineHeight(), true);
}

QList<double> Prompter::stops() const {
    // The top counts as one even when the first section starts further down.
    QList<double> stops{0};
    const auto &marks = m_layout.sections().isEmpty() ? m_layout.paragraphs() : m_layout.sections();
    for (const auto &mark : marks)
        if (mark.y > stops.last())
            stops << mark.y;
    return stops;
}

void Prompter::next() {
    const double here = position();
    for (const double stop : stops()) {
        if (stop > here + 1) {
            moveTo(stop, true);
            m_fresh = !m_playing;
            return;
        }
    }
}

void Prompter::previous() {
    // Past a section's first line this goes to its start, and only from there
    // to the one before, like the back button of a music player.
    const double here = position() - m_layout.lineHeight();
    double target = 0;
    for (const double stop : stops())
        if (stop < here)
            target = stop;
    if (position() - target > 0) {
        moveTo(target, true);
        m_fresh = !m_playing;
    }
}

void Prompter::goToSection(int index) {
    if (index < 0 || index >= m_layout.sections().size())
        return;
    moveTo(m_layout.sections()[index].y, true);
    m_fresh = !m_playing;
}

void Prompter::goToSource(int position) {
    moveTo(m_layout.lineTopAt(position), true);
    m_fresh = !m_playing;
}

void Prompter::seek(double progress) {
    moveTo(qBound(0.0, progress, 1.0) * m_layout.height(), true);
}

void Prompter::goBack() {
    if (m_return < 0)
        return;
    const double place = m_return;
    // Going back is a move too, so doing it twice compares the two places.
    m_lastByHand = m_clock() - sameMove - 1;
    moveTo(m_layout.yAt(place), true);
    m_lastByHand = m_clock() - sameMove - 1;
}

void Prompter::faster(double by) {
    m_settings->set("speed", m_settings->value("speed").toDouble() + by);
}

void Prompter::tick() {
    if (m_playing && position() >= m_layout.height()) {
        setPlaying(false);
        return;
    }
    emit positionChanged();
}
