#pragma once

#include <QJsonObject>
#include <QStringList>

// The command line. Everything but opening the window is sent to the running
// app and needs no display of its own.
namespace Cli {

struct Invocation {
    enum What { OpenWindow, Send, Help, Version, Wrong } what = OpenWindow;
    QJsonObject request;
    bool json = false;
    QString problem;
};

Invocation read(const QStringList &arguments);
// The running app's answer, or nothing when it isn't running.
QJsonObject send(const QJsonObject &request, const QString &socketPath);
int run(const Invocation &invocation);

}
