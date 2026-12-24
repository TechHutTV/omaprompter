#include "keepawake.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace {

const QString service = QStringLiteral("org.freedesktop.ScreenSaver");

QDBusMessage call(const QString &method) {
    return QDBusMessage::createMethodCall(service, "/org/freedesktop/ScreenSaver", service, method);
}

} // namespace

KeepAwake::KeepAwake(QObject *parent)
    : QObject(parent),
      m_watcher(service, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForRegistration) {
    // A desktop shell that restarts forgets who asked, so ask again.
    connect(&m_watcher, &QDBusServiceWatcher::serviceRegistered, this, [this] {
        m_cookie = 0;
        if (m_active)
            ask();
    });
}

KeepAwake::~KeepAwake() {
    if (m_cookie)
        release(m_cookie);
}

void KeepAwake::setActive(bool active) {
    if (active == m_active)
        return;
    m_active = active;
    if (active) {
        ask();
    } else {
        ++m_request;
        if (m_cookie)
            release(m_cookie);
        m_cookie = 0;
    }
}

void KeepAwake::ask() {
    QDBusMessage message = call("Inhibit");
    message << QStringLiteral("Teleprompter") << tr("A script is on the prompter");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 5000), this);
    const int request = ++m_request;
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, request] {
        watcher->deleteLater();
        const QDBusPendingReply<uint> reply = *watcher;
        if (reply.isError()) {
            if (request == m_request)
                emit failed(tr("The screen may turn off while you read: the desktop didn't agree to stay awake."));
            return;
        }
        // Answered after the script came down, or after asking again.
        if (request != m_request)
            release(reply.value());
        else
            m_cookie = reply.value();
    });
}

void KeepAwake::release(uint cookie) {
    QDBusMessage message = call("UnInhibit");
    message << cookie;
    QDBusConnection::sessionBus().send(message);
}
