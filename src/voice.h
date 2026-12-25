#pragma once

#include <QList>
#include <QObject>
#include <QPair>
#include <QTimer>

#include "follower.h"

class Ear;
class Prompter;
class Settings;
class VoiceModel;

// Moves the script along with whoever reads it, while the setting asks for it.
// It listens only while the script plays or counts down to it.
class Voice : public QObject {
    Q_OBJECT
    // Whether scripts follow a voice rather than the set speed.
    Q_PROPERTY(bool following READ following NOTIFY changed)
    // The one that is on, or nothing while none is.
    Q_PROPERTY(QString microphone READ microphone NOTIFY changed)

public:
    // Without an ear, scripts only scroll by themselves.
    Voice(Settings *settings, Prompter *prompter, VoiceModel *model, Ear *ear, QObject *parent = nullptr);

    bool following() const;
    bool listening() const { return m_listening; }
    QString microphone() const;
    const Follower &follower() const { return m_follower; }

    // Gives the script the speed that takes it to the reader. Runs by itself
    // many times a second; tests with a clock of their own call it.
    void steer();

signals:
    void changed();
    void failed(const QString &message);

private:
    void update();
    void begin();
    void end();
    void hear(const QStringList &words, int total);
    // Looks for the reader where the script is now, rather than where they were.
    void lookHere();
    // The place in the script that is on the reading line.
    double here() const;
    bool finished() const; // the last word was said
    double place() const;  // where the script should be, in pixels from its top
    double last() const;   // as far as it goes before the last word, since the end stops it

    Settings *m_settings;
    Prompter *m_prompter;
    VoiceModel *m_model;
    Ear *m_ear;
    Follower m_follower;
    QString m_script, m_folder;
    bool m_listening = false;
    // Words heard, and how many of them there were when the script was last
    // moved by hand, and when the reader was last found.
    int m_total = 0, m_old = 0, m_found = 0;

    // The places of the last few seconds and when the reader was there.
    QList<QPair<qint64, double>> m_path;
    // When they were last found, and last heard to say anything.
    qint64 m_lastFound = 0, m_lastHeard = 0;
    qint64 m_lastSteer = 0;
    double m_speed = 0; // pixels a second
    double m_left = -1; // the place in the script when it was last paused
    QTimer m_steering;
};
