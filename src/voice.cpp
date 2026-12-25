#include "voice.h"

#include <algorithm>
#include <cmath>

#include "ear.h"
#include "prompter.h"
#include "settings.h"
#include "voicemodel.h"

namespace {

constexpr qint64 remembered = 3000; // ms the reader's pace is worked out over
constexpr double fastest = 525;     // words a minute
constexpr double leap = 3.5;        // lines too far to scroll

} // namespace

Voice::Voice(Settings *settings, Prompter *prompter, VoiceModel *model, Ear *ear, QObject *parent)
    : QObject(parent), m_settings(settings), m_prompter(prompter), m_model(model), m_ear(ear) {
    m_steering.setTimerType(Qt::PreciseTimer);
    m_steering.setInterval(16);
    connect(&m_steering, &QTimer::timeout, this, &Voice::steer);
    if (!m_ear)
        return;
    connect(m_settings, &Settings::changed, this, &Voice::update);
    connect(m_model, &VoiceModel::changed, this, &Voice::update);
    connect(m_prompter, &Prompter::playingChanged, this, &Voice::update);
    connect(m_prompter, &Prompter::countdownChanged, this, &Voice::update);
    connect(m_prompter, &Prompter::movedByHand, this, [this] {
        if (m_listening)
            lookHere();
    });
    connect(m_prompter, &Prompter::layoutChanged, this, [this] {
        // The same places are at other heights now.
        m_path.clear();
        if (m_listening && m_prompter->text() != m_script)
            lookHere();
    });
    connect(m_ear, &Ear::opened, this, &Voice::changed);
    connect(m_ear, &Ear::heard, this, &Voice::hear);
    connect(m_ear, &Ear::failed, this, [this](const QString &why) {
        // Waits at the words it was at, as when a monitor is unplugged.
        m_prompter->pause();
        emit failed(tr("Couldn't follow your voice: %1").arg(why));
    });
    connect(m_ear, &Ear::overwhelmed, this, [this] {
        // It would be again, so this turns it off. The script goes on, since
        // they may be on camera.
        m_settings->set("followVoice", false);
        emit failed(tr("This computer is too slow for %1, so the script scrolls at the set speed.").arg(m_model->name()));
    });
}

bool Voice::following() const {
    return m_ear && m_settings->value("followVoice").toBool() && m_model->ready();
}

QString Voice::microphone() const {
    return m_listening ? m_ear->microphone() : QString();
}

void Voice::update() {
    const bool wanted = following() && (m_prompter->playing() || m_prompter->countdown() > 0);
    // Another speech model starts over with that one.
    if (wanted != m_listening || (wanted && m_model->folder() != m_folder)) {
        if (m_listening)
            end();
        if (wanted)
            begin();
    }
    emit changed();
}

void Voice::begin() {
    m_listening = true;
    m_total = 0;
    m_speed = 0;
    // After a pause they go on from the very word.
    if (std::abs(here() - m_left) > .5 || m_prompter->text() != m_script)
        lookHere();
    m_old = m_found = 0;
    m_path.clear();
    m_lastFound = m_lastHeard = m_prompter->now();
    m_lastSteer = m_prompter->now();
    m_prompter->setPace(0);
    m_folder = m_model->folder();
    m_ear->start(m_folder);
    m_steering.start();
}

void Voice::end() {
    m_listening = false;
    m_left = here();
    m_steering.stop();
    m_ear->stop();
    m_prompter->setPace({});
}

double Voice::here() const {
    return m_prompter->layout().sourceAt(m_prompter->position());
}

void Voice::lookHere() {
    if (m_prompter->text() != m_script) {
        m_script = m_prompter->text();
        m_follower.setScript(m_script);
    }
    m_old = m_found = m_total;
    m_path.clear();
    m_lastFound = m_lastHeard = m_prompter->now();

    // The line on the reading line, from its first word, unless the reader was
    // in it already.
    const PromptLayout &layout = m_prompter->layout();
    const int line = layout.lineAt(m_prompter->position() + layout.lineHeight() / 4);
    if (line < 0)
        return;
    const int from = layout.lines()[line].from, to = layout.lines()[line].to;
    const auto &words = m_follower.words();
    const auto first = std::find_if(words.begin(), words.end(), [from](const Follower::Word &word) { return word.from >= from; });
    const int at = m_follower.at();
    if (at >= words.size() || words[at].from < from || words[at].from >= to)
        m_follower.goTo(int(first - words.begin()));
}

void Voice::hear(const QStringList &words, int total) {
    if (!m_listening)
        return;
    m_total = total;
    m_lastHeard = m_prompter->now();
    const qsizetype fresh = std::min(words.size(), qsizetype(total - m_old));
    if (fresh <= 0 || !m_follower.hear(words.last(fresh)))
        return;
    m_found = total;
    m_lastFound = m_lastHeard;
    const double here = place(), line = m_prompter->layout().lineHeight();
    if (!m_path.isEmpty() && std::abs(here - m_path.last().second) > leap * line)
        m_path.clear();
    m_path << qMakePair(m_lastFound, here);
    // They skipped a part or went back, so go there rather than scroll past it all.
    if (m_prompter->playing() && std::abs(here - m_prompter->position()) > leap * line) {
        m_path.clear();
        m_speed = 0;
        m_prompter->setPace(0);
        m_prompter->glideTo(here);
    }
}

bool Voice::finished() const {
    // When the last word or two are misheard, about as many other words were
    // said instead, and then nothing. Only silence is a pause before them.
    const qsizetype left = m_follower.words().size() - m_follower.at(), others = m_total - m_found;
    const bool misheard = left <= 2 && others >= left && others <= left + 1 && m_prompter->now() - m_lastHeard > 2000;
    return left == 0 || misheard;
}

double Voice::place() const {
    const PromptLayout &layout = m_prompter->layout();
    if (finished())
        return layout.height() + layout.lineHeight();
    // The layout has a line go by while it is read, from the reading line to
    // just above it. Half a line less has it pass through the middle, and from
    // there it is up to the reader.
    const double next = layout.yAt(m_follower.words()[m_follower.at()].from);
    return std::max(0.0, std::min(next + (m_settings->value("voiceLead").toDouble() - .5) * layout.lineHeight(), last()));
}

double Voice::last() const {
    return m_prompter->layout().height() - m_prompter->layout().lineHeight() / 4;
}

void Voice::steer() {
    const qint64 now = m_prompter->now();
    const double passed = double(now - m_lastSteer) / 1000;
    m_lastSteer = now;
    const PromptLayout &layout = m_prompter->layout();
    if (!m_listening || !m_prompter->playing() || layout.words() == 0)
        return;

    // As fast as they have been reading, but not on into a silence.
    while (m_path.size() > 2 && now - m_path.first().first > remembered)
        m_path.removeFirst();
    double pace = 0;
    if (m_path.size() > 2)
        pace = (m_path.last().second - m_path.first().second) / std::max(.6, double(now - m_path.first().first) / 1000);
    const double silent = double(now - m_lastFound) / 1000;
    pace *= qBound(0.0, 1 - (silent - .7) / .4, 1.0);

    // Faster when behind and slower when ahead, changing gently.
    const double wordPixels = layout.height() / layout.words();
    // Hearing a word takes about a quarter of a second.
    const double behind = place() + pace * .25 - m_prompter->position();
    const double wanted = qBound(0.0, pace + 1.3 * behind, fastest / 60 * wordPixels);
    m_speed += (wanted - m_speed) * (1 - std::exp(-passed / .22));
    if (!finished())
        m_speed = std::min(m_speed, 4 * std::max(0.0, last() - m_prompter->position()));
    if (m_speed < .01 * wordPixels)
        m_speed = 0;
    m_prompter->setPace(m_speed);
}
