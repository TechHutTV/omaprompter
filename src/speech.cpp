#include "speech.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QMediaDevices>
#include <chrono>
#include <exception>

#include "recogniser.h"
#include "soundbands.h"

namespace {

qint64 now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

// The part of Speech that lives in its thread.
class Listener : public QObject {
    Q_OBJECT

public:
    // The first look for microphones takes most of a second, as Qt gets
    // everything for video ready too. The window can't wait for that.
    void look(int session, const QString &model) {
        QMediaDevices::defaultAudioInput();
        emit looked(session, model);
    }
    void begin(int session, const QString &model) {
        m_session = session;
        m_rest.clear();
        try {
            if (!m_recogniser || model != m_model) {
                m_recogniser.reset();
                m_recogniser = std::make_unique<Recogniser>(model);
                m_model = model;
            } else {
                m_recogniser->reset();
            }
        } catch (const std::exception &error) {
            fail(error);
        }
        m_began = now();
    }
    // Sound, and when it was heard.
    void accept(const QByteArray &sound, qint64 when) {
        if (!m_recogniser)
            return;
        // Pieces of sound may end in the middle of a sample.
        m_rest += sound;
        const int count = int(m_rest.size() / qsizetype(sizeof(float)));
        try {
            if (m_recogniser->accept(reinterpret_cast<const float *>(m_rest.constData()), count))
                emit heard(m_session, m_recogniser->words(), m_recogniser->total());
        } catch (const std::exception &error) {
            fail(error);
        }
        m_rest.remove(0, count * qsizetype(sizeof(float)));
        // It catches up with what was said while the model was read. One that
        // is still behind after that only falls further back.
        if (m_recogniser && now() - when > 3000 && now() - m_began > 10000) {
            m_recogniser.reset();
            emit overwhelmed(m_session);
        }
    }
    void forget() { m_recogniser.reset(); }

signals:
    void looked(int session, const QString &model);
    void heard(int session, const QStringList &words, int total);
    void failed(int session, const QString &why);
    void overwhelmed(int session);

private:
    void fail(const std::exception &error) {
        m_recogniser.reset();
        emit failed(m_session, QString::fromUtf8(error.what()));
    }

    std::unique_ptr<Recogniser> m_recogniser;
    QString m_model;
    QByteArray m_rest;
    int m_session = 0;
    qint64 m_began = 0;
};

Speech::Speech(QObject *parent) : Ear(parent), m_listener(new Listener) {
    m_listener->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_listener, &QObject::deleteLater);
    connect(m_listener, &Listener::looked, this, [this](int session, const QString &model) {
        if (session == m_session)
            open(model);
    });
    connect(m_listener, &Listener::heard, this, [this](int session, const QStringList &words, int total) {
        if (m_source && session == m_session)
            emit heard(words, total);
    });
    connect(m_listener, &Listener::failed, this, [this](int session, const QString &why) {
        if (m_source && session == m_session)
            fail(why);
    });
    connect(m_listener, &Listener::overwhelmed, this, [this](int session) {
        if (!m_source || session != m_session)
            return;
        stop();
        emit overwhelmed();
    });
    m_rest.setSingleShot(true);
    m_rest.setInterval(5 * 60 * 1000);
    connect(&m_rest, &QTimer::timeout, m_listener, &Listener::forget);
    m_thread.start();
}

Speech::~Speech() {
    stop();
    m_thread.quit();
    m_thread.wait();
}

void Speech::start(const QString &model) {
    stop();
    m_rest.stop();
    QMetaObject::invokeMethod(m_listener, [listener = m_listener, session = m_session, model] { listener->look(session, model); });
}

void Speech::open(const QString &model) {
    const QAudioDevice microphone = QMediaDevices::defaultAudioInput();
    if (microphone.isNull()) {
        fail(tr("no microphone is connected"));
        return;
    }
    QAudioFormat format;
    format.setSampleRate(SoundBands::rate);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Float);

    // What is said while the model is being read waits for it.
    QMetaObject::invokeMethod(m_listener, [listener = m_listener, session = m_session, model] { listener->begin(session, model); });
    m_name = microphone.description();
    m_source = std::make_unique<QAudioSource>(microphone, format);
    m_source->setBufferSize(format.bytesForDuration(50000));
    connect(m_source.get(), &QAudioSource::stateChanged, this, [this](QAudio::State state) {
        if (state == QAudio::StoppedState && m_source && m_source->error() != QAudio::NoError)
            fail(tr("%1 stopped").arg(m_name));
    });
    QIODevice *sound = m_source->start();
    if (!sound || m_source->error() != QAudio::NoError) {
        fail(tr("%1 can't be used").arg(m_name));
        return;
    }
    connect(sound, &QIODevice::readyRead, this, [this, sound] {
        QMetaObject::invokeMethod(m_listener, [listener = m_listener, some = sound->readAll(), when = now()] { listener->accept(some, when); });
    });
    emit opened();
}

void Speech::stop() {
    ++m_session;
    m_rest.start();
    if (!m_source)
        return;
    // Not deleted here, as this may be its own signal that got us here.
    QAudioSource *source = m_source.release();
    source->disconnect(this);
    source->stop();
    source->deleteLater();
    m_name.clear();
}

void Speech::fail(const QString &why) {
    stop();
    emit failed(why);
}

#include "speech.moc"
