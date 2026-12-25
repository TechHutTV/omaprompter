#pragma once

#include <QAudioSource>
#include <QThread>
#include <QTimer>
#include <memory>

#include "ear.h"

class Listener;

// Hears words in the desktop's default microphone. The microphone is only open
// between start() and stop(), and the sound goes no further than this process.
class Speech : public Ear {
    Q_OBJECT

public:
    explicit Speech(QObject *parent = nullptr);
    ~Speech() override;

    void start(const QString &model) override;
    void stop() override;
    QString microphone() const override { return m_name; }

private:
    void open(const QString &model);
    void fail(const QString &why);

    std::unique_ptr<QAudioSource> m_source;
    QString m_name;
    // Recognising takes a while, so it has a thread of its own.
    QThread m_thread;
    Listener *m_listener;
    // Counts the starts, so words still on their way from the last one are dropped.
    int m_session = 0;
    // The model takes a few hundred megabytes, which it gives back after a while.
    QTimer m_rest;
};
