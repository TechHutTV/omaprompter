#include "control.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <cmath>

#include "library.h"
#include "prompter.h"
#include "screens.h"
#include "settings.h"
#include "voice.h"

Control::Control(Prompter *prompter, Library *library, Settings *settings, Screens *screens, Voice *voice, QObject *parent)
    : QObject(parent), m_prompter(prompter), m_library(library), m_settings(settings), m_screens(screens), m_voice(voice) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *socket = m_server.nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            // Someone who connects and says nothing doesn't stay.
            QTimer::singleShot(5000, socket, &QLocalSocket::abort);
            auto answer = [this, socket] {
                if (!socket->canReadLine()) {
                    if (socket->bytesAvailable() > 65536)
                        socket->abort();
                    return;
                }
                const QJsonObject response = handle(QJsonDocument::fromJson(socket->readLine()).object());
                socket->write(QJsonDocument(response).toJson(QJsonDocument::Compact) + '\n');
                socket->disconnectFromServer();
            };
            connect(socket, &QLocalSocket::readyRead, this, answer);
            answer();
        }
    });

    m_soon.setSingleShot(true);
    m_soon.setInterval(50);
    m_everySecond.setInterval(1000);
    connect(&m_soon, &QTimer::timeout, this, &Control::publish);
    connect(&m_everySecond, &QTimer::timeout, this, &Control::publish);
    const auto soon = [this] {
        if (!m_soon.isActive())
            m_soon.start();
    };
    connect(m_prompter, &Prompter::playingChanged, this, soon);
    connect(m_prompter, &Prompter::countdownChanged, this, soon);
    connect(m_prompter, &Prompter::shownChanged, this, soon);
    connect(m_prompter, &Prompter::layoutChanged, this, soon);
    connect(m_library, &Library::fileChanged, this, soon);
    connect(m_settings, &Settings::changed, this, soon);
    connect(m_screens, &Screens::changed, this, soon);
    connect(m_voice, &Voice::changed, this, soon);
    // Moving along is told once a second.
    connect(m_prompter, &Prompter::positionChanged, this, [this, soon] {
        if (!m_prompter->playing())
            soon();
    });
}

Control::~Control() {
    if (!m_statusPath.isEmpty())
        QFile::remove(m_statusPath);
}

QString Control::socketPath() {
    QString folder = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (folder.isEmpty())
        folder = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    return folder + "/omaprompter.sock";
}

QString Control::statusPath(const QString &socketPath) {
    return QFileInfo(socketPath).dir().filePath("omaprompter.json");
}

bool Control::listen(const QString &path) {
    // Only called while holding the lock, so a socket here was left by a crash.
    QLocalServer::removeServer(path);
    m_statusPath = statusPath(path);
    publish();
    return m_server.listen(path);
}

void Control::publish() {
    if (m_statusPath.isEmpty())
        return;
    const bool moving = m_prompter->playing() || m_prompter->countdown() > 0;
    if (moving != m_everySecond.isActive())
        moving ? m_everySecond.start() : m_everySecond.stop();
    QJsonObject now = status();
    // A new one every second tells a script that waits from an app that crashed.
    now["time"] = QDateTime::currentSecsSinceEpoch();
    QSaveFile file(m_statusPath);
    if (file.open(QIODevice::WriteOnly)) {
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        file.write(QJsonDocument(now).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

QJsonObject Control::status() const {
    const QVariantList sections = m_prompter->sections();
    return {
        {"ok", true},
        {"running", true},
        {"script", m_library->title()},
        {"file", m_library->file()},
        {"shown", m_prompter->shown()},
        {"playing", m_prompter->playing()},
        {"countdown", m_prompter->countdown()},
        {"followVoice", m_settings->value("followVoice").toBool()},
        {"listening", m_voice->listening()},
        {"speed", m_settings->value("speed").toDouble()},
        {"words", m_prompter->words()},
        {"seconds", std::round(m_prompter->seconds())},
        {"secondsLeft", std::round(m_prompter->secondsLeft())},
        {"progress", std::round(m_prompter->progress() * 1000) / 1000},
        {"section", sections.value(m_prompter->section()).toString()},
        {"monitor", m_screens->label()},
        {"monitorConnected", m_screens->connected()},
    };
}

QJsonObject Control::handle(const QJsonObject &request) {
    const QString command = request["command"].toString();
    auto refuse = [](const QString &why) { return QJsonObject{{"ok", false}, {"error", why}}; };

    if (command == "open") {
        const QString file = request["file"].toString();
        bool opened = true;
        QString why;
        if (!file.isEmpty()) {
            const auto told = connect(m_library, &Library::failed, this, [&why](const QString &message) { why = message; });
            opened = m_library->import(QUrl::fromLocalFile(file));
            disconnect(told);
        }
        // The launcher's permission to take the focus, which it gave to the
        // second app. Qt's Wayland plugin looks for it here when a window asks
        // to be activated, and takes it out again.
        if (const QString token = request["activationToken"].toString(); !token.isEmpty())
            qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
        emit openRequested();
        if (!opened)
            return refuse(why);
    } else if (command == "list") {
        QJsonObject answer = status();
        answer["scripts"] = QJsonArray::fromVariantList(m_library->scripts());
        answer["folder"] = m_library->folder();
        return answer;
    } else if (command == "script") {
        const QString title = request["value"].toString();
        // "a.md" is the file, even when there is an "a.md.txt" with that title.
        QString file;
        for (const QVariant &script : m_library->scripts()) {
            if (script.toMap()["title"] == title)
                file = script.toMap()["file"].toString();
            if (script.toMap()["file"] == title) {
                file = title;
                break;
            }
        }
        if (file.isEmpty())
            return refuse(tr("There is no script called %1.").arg(title));
        QString why;
        const auto told = connect(m_library, &Library::failed, this, [&why](const QString &message) { why = message; });
        const bool opened = m_library->open(file);
        disconnect(told);
        if (!opened)
            return refuse(why);
    } else if (command == "play" || command == "toggle") {
        if (m_prompter->words() == 0)
            return refuse(tr("The script has no words to read yet."));
        command == "play" ? m_prompter->play() : m_prompter->toggle();
    } else if (command == "pause") {
        m_prompter->pause();
    } else if (command == "show") {
        m_prompter->setShown(true);
    } else if (command == "hide") {
        m_prompter->setShown(false);
    } else if (command == "restart") {
        m_prompter->restart();
    } else if (command == "next") {
        m_prompter->next();
    } else if (command == "previous") {
        m_prompter->previous();
    } else if (command == "return") {
        m_prompter->goBack();
    } else if (command == "forward" || command == "back") {
        const double lines = request["value"].toDouble(1);
        m_prompter->nudge(command == "back" ? -lines : lines);
    } else if (command == "faster" || command == "slower") {
        const double by = request["value"].toDouble(5);
        m_prompter->faster(command == "slower" ? -by : by);
    } else if (command == "speed") {
        m_settings->set("speed", request["value"].toDouble());
    } else if (command == "mirror") {
        m_settings->toggle("mirrorHorizontal");
    } else if (command == "voice") {
        m_settings->toggle("followVoice");
    } else if (command != "status") {
        return refuse(tr("Unknown command: %1").arg(command));
    }
    return status();
}
