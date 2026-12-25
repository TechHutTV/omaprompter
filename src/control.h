#pragma once

#include <QJsonObject>
#include <QLocalServer>
#include <QObject>
#include <QTimer>

class Library;
class Prompter;
class Screens;
class Settings;
class Voice;

// Runs the commands sent by `omaprompter play` and the like, which is how
// Hyprland keybindings reach the prompter while another app has the keyboard.
// One line of JSON in, one line out.
//
// While the app is open, its status is also in a file next to the socket, which
// is what the bar plugin watches.
class Control : public QObject {
    Q_OBJECT

public:
    Control(Prompter *prompter, Library *library, Settings *settings, Screens *screens, Voice *voice,
            QObject *parent = nullptr);
    ~Control() override;

    bool listen(const QString &path);
    QJsonObject handle(const QJsonObject &request);

    static QString socketPath();
    static QString statusPath(const QString &socketPath);

signals:
    // The editor should come to the front.
    void openRequested();

private:
    QJsonObject status() const;
    void publish();

    Prompter *m_prompter;
    Library *m_library;
    Settings *m_settings;
    Screens *m_screens;
    Voice *m_voice;
    QLocalServer m_server;
    QString m_statusPath;
    QTimer m_soon, m_everySecond;
};
