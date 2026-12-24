// The portal file dialog follows Omacut (MIT, David Heinemeier Hansson).
#include "portalfilepicker.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QRandomGenerator>
#include <QStandardPaths>

namespace {

struct PortalFilterRule {
    uint type;
    QString pattern;
};

struct PortalFileFilter {
    QString name;
    QList<PortalFilterRule> rules;
};

QDBusArgument &operator<<(QDBusArgument &argument, const PortalFilterRule &rule) {
    argument.beginStructure();
    argument << rule.type << rule.pattern;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PortalFilterRule &rule) {
    argument.beginStructure();
    argument >> rule.type >> rule.pattern;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const PortalFileFilter &filter) {
    argument.beginStructure();
    argument << filter.name << filter.rules;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PortalFileFilter &filter) {
    argument.beginStructure();
    argument >> filter.name >> filter.rules;
    argument.endStructure();
    return argument;
}

const QString portalService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString requestInterface = QStringLiteral("org.freedesktop.portal.Request");

} // namespace

PortalFilePicker::PortalFilePicker(QObject *parent) : FilePicker(parent) {
    qDBusRegisterMetaType<PortalFilterRule>();
    qDBusRegisterMetaType<QList<PortalFilterRule>>();
    qDBusRegisterMetaType<PortalFileFilter>();
    qDBusRegisterMetaType<QList<PortalFileFilter>>();
}

PortalFilePicker::~PortalFilePicker() {
    closePendingRequest();
}

void PortalFilePicker::openScript() {
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QByteArray folder = (QDir(documents).exists() ? documents : QDir::homePath()).toUtf8();
    folder.append('\0');
    const QList<PortalFileFilter> filters{
        {tr("Scripts"), {{0, "*.md"}, {0, "*.markdown"}, {0, "*.txt"}, {1, "text/plain"}, {1, "text/markdown"}}},
        {tr("All files"), {{0, "*"}}},
    };
    requestFile(tr("Open a script"), {
        {"accept_label", tr("Open")},
        {"modal", true},
        {"multiple", false},
        {"current_folder", folder},
        {"filters", QVariant::fromValue(filters)},
        {"current_filter", QVariant::fromValue(filters.first())},
    });
}

bool PortalFilePicker::connectToRequestPath(const QString &path) {
    m_pendingPath = path;
    return QDBusConnection::sessionBus().connect(portalService, m_pendingPath, requestInterface, "Response", this,
                                                 SLOT(handleResponse(uint,QVariantMap)));
}

void PortalFilePicker::closePendingRequest() {
    if (!m_pendingPath.isEmpty())
        QDBusConnection::sessionBus().send(
            QDBusMessage::createMethodCall(portalService, m_pendingPath, requestInterface, "Close"));
}

void PortalFilePicker::requestFile(const QString &title, QVariantMap options) {
    // A request whose Response never arrives (the portal crashed or was
    // killed with the dialog up) must not wedge every later dialog behind
    // it: close the stuck one best-effort and replace it.
    if (m_pending) {
        closePendingRequest();
        clearPending();
    }

    // Subscribe to the Response signal at the request path the portal will
    // derive from our handle_token *before* making the call, so a response
    // can't slip past while our match rule is still being installed.
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString token = QStringLiteral("teleprompter_%1").arg(QRandomGenerator::global()->generate());
    options.insert("handle_token", token);
    QString sender = bus.baseService().mid(1);
    sender.replace('.', '_');

    m_pending = true;
    if (!connectToRequestPath(QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token))) {
        clearPending();
        emit failed(tr("The file dialog isn't available: %1").arg(bus.lastError().message()));
        return;
    }

    // Sent as a message rather than through QDBusInterface, whose constructor
    // waits for the portal on the GUI thread.
    QDBusMessage message = QDBusMessage::createMethodCall(portalService, "/org/freedesktop/portal/desktop",
                                                          "org.freedesktop.portal.FileChooser", "OpenFile");
    message << QString() << title << options;
    const int generation = ++m_pendingGeneration;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
    m_pendingWatcher = watcher;
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, generation] {
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (m_pendingWatcher == watcher)
            m_pendingWatcher = nullptr;

        // Superseded by a newer request, or a response may already have
        // been handled while the reply was in flight.
        if (generation != m_pendingGeneration || !m_pending)
            return;
        if (reply.isError()) {
            clearPending();
            emit failed(tr("The file dialog isn't available: %1").arg(reply.error().message()));
            return;
        }

        // Old portal versions can hand back a different request path than the
        // handle_token predicts; move our subscription over if so.
        const QString actualPath = reply.value().path();
        if (actualPath != m_pendingPath) {
            QDBusConnection::sessionBus().disconnect(portalService, m_pendingPath, requestInterface, "Response", this,
                                                     SLOT(handleResponse(uint,QVariantMap)));
            connectToRequestPath(actualPath);
        }
    });
}

void PortalFilePicker::handleResponse(uint response, const QVariantMap &results) {
    clearPending();
    const QStringList uris = results.value("uris").toStringList();
    if (response == 0 && !uris.isEmpty())
        emit openSelected(QUrl(uris.first()));
}

void PortalFilePicker::clearPending() {
    // A caller that never gets its reply must not outlive the request it
    // belonged to (repeated stuck requests would otherwise pile them up).
    if (m_pendingWatcher) {
        m_pendingWatcher->deleteLater();
        m_pendingWatcher = nullptr;
    }
    if (!m_pendingPath.isEmpty())
        QDBusConnection::sessionBus().disconnect(portalService, m_pendingPath, requestInterface, "Response", this,
                                                 SLOT(handleResponse(uint,QVariantMap)));
    m_pendingPath.clear();
    m_pending = false;
}
