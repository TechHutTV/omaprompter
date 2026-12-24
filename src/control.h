#pragma once

#include <QJsonObject>
#include <QLocalServer>
#include <QObject>

class Library;
class Prompter;
class Screens;
class Settings;

// Runs the commands sent by `teleprompter play` and the like, which is how
// Hyprland keybindings reach the prompter while another app has the keyboard.
// One line of JSON in, one line out.
class Control : public QObject {
    Q_OBJECT

public:
    Control(Prompter *prompter, Library *library, Settings *settings, Screens *screens, QObject *parent = nullptr);

    bool listen(const QString &path);
    QJsonObject handle(const QJsonObject &request);

    static QString socketPath();

signals:
    // The editor should come to the front, with the launcher's permission to
    // take the focus when there is one.
    void openRequested(const QString &activationToken);

private:
    QJsonObject status() const;

    Prompter *m_prompter;
    Library *m_library;
    Settings *m_settings;
    Screens *m_screens;
    QLocalServer m_server;
};
