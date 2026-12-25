#include "cli.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <cmath>
#include <cstdio>

#include "control.h"

namespace {

const char help[] = R"(Omaprompter: read your script while looking at the camera

omaprompter [FILE]            Open the app, and a script with it
omaprompter show | hide       Put the script on the prompter, or take it off
omaprompter toggle            Play or pause
omaprompter play | pause
omaprompter faster | slower [WORDS]
omaprompter speed WORDS       Words a minute, 40 to 400
omaprompter forward | back [LINES]
omaprompter next | previous   Go to the next or previous section
omaprompter restart           Back to the top
omaprompter return            Back to where you were before the last jump
omaprompter mirror            Flip the text for a prompter's glass, or back
omaprompter voice             Follow your voice, or scroll at the set speed again
omaprompter status            What is on the prompter, and how far along
omaprompter list              The scripts in your library
omaprompter script TITLE      Go to one of them, leaving the window where it is

Add --json to any command for a full answer. Commands other than opening and
status need the app to be running, and exit with 1 when it isn't.
)";

QString clock(double seconds) {
    const int whole = int(std::lround(seconds));
    return QStringLiteral("%1:%2").arg(whole / 60).arg(whole % 60, 2, 10, QChar('0'));
}

} // namespace

Cli::Invocation Cli::read(const QStringList &arguments) {
    Invocation invocation;
    QStringList words;
    // After "--" nothing is an option, and as the first word it isn't a command.
    bool options = true, literal = false;
    for (const QString &argument : arguments.mid(1)) {
        if (!options || !argument.startsWith('-')) {
            words << argument;
        } else if (argument == "--") {
            options = false;
            literal = words.isEmpty();
        } else if (argument == "--json") {
            invocation.json = true;
        } else if (argument == "--help" || argument == "-h") {
            return {Invocation::Help, {}, false, {}};
        } else if (argument == "--version" || argument == "-v") {
            return {Invocation::Version, {}, false, {}};
        } else {
            return {Invocation::Wrong, {}, false, "Unknown option: " + argument};
        }
    }
    auto wrong = [](const QString &problem) { return Invocation{Invocation::Wrong, {}, false, problem}; };

    static const QStringList plain{"play", "pause", "toggle", "show", "hide", "restart", "return",
                                   "next", "previous", "mirror", "voice", "status", "list"};
    static const QStringList counted{"faster", "slower", "forward", "back", "speed"};
    const QString command = words.value(0);
    // A file named like a command is still reachable, as ./play.
    if (!literal && plain.contains(command)) {
        if (words.size() > 1)
            return wrong(command + " takes nothing after it.");
        invocation.what = Invocation::Send;
        invocation.request = {{"command", command}};
        return invocation;
    }
    if (!literal && counted.contains(command)) {
        invocation.what = Invocation::Send;
        invocation.request = {{"command", command}};
        if (words.size() > 2 || (command == "speed" && words.size() != 2))
            return wrong(command + " takes one number.");
        if (words.size() == 2) {
            bool number = false;
            const double value = words[1].toDouble(&number);
            if (!number || !std::isfinite(value) || value <= 0)
                return wrong(command + " takes a number above 0, not " + words[1]);
            if (command == "speed" && (value < 40 || value > 400))
                return wrong("The speed goes from 40 to 400 words a minute.");
            invocation.request["value"] = value;
        }
        return invocation;
    }

    if (!literal && command == "script") {
        if (words.size() != 2)
            return wrong("script takes one title. Put quotes around it if it has spaces.");
        invocation.what = Invocation::Send;
        invocation.request = {{"command", command}, {"value", words[1]}};
        return invocation;
    }

    if (!literal && command == "open")
        words.removeFirst();
    if (words.size() > 1)
        return wrong("One script at a time, please.");
    invocation.request = {{"command", "open"}};
    if (!words.isEmpty()) {
        const QFileInfo file(words.first());
        if (!file.isFile())
            return wrong("There is no command or file called " + words.first());
        invocation.request["file"] = file.absoluteFilePath();
    }
    return invocation;
}

QJsonObject Cli::send(const QJsonObject &request, const QString &socketPath) {
    QLocalSocket socket;
    socket.connectToServer(socketPath);
    if (!socket.waitForConnected(300))
        return {};
    socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    QByteArray response;
    while (!response.contains('\n') && socket.waitForReadyRead(5000))
        response += socket.readAll();
    return QJsonDocument::fromJson(response).object();
}

int Cli::run(const Invocation &invocation) {
    if (invocation.what == Invocation::Help) {
        fputs(help, stdout);
        return 0;
    }
    if (invocation.what == Invocation::Version) {
        printf("omaprompter %s\n", qPrintable(QCoreApplication::applicationVersion()));
        return 0;
    }
    if (invocation.what == Invocation::Wrong) {
        fprintf(stderr, "%s\nRun omaprompter --help for the commands.\n", qPrintable(invocation.problem));
        return 1;
    }

    const QString command = invocation.request["command"].toString();
    QJsonObject answer = send(invocation.request, Control::socketPath());
    if (answer.isEmpty()) {
        // Not running is an answer to "status", and a failure for the rest.
        answer = {{"ok", command == "status"}, {"running", false}};
        if (command != "status")
            answer["error"] = "Omaprompter isn't open.";
    }
    const bool ok = answer["ok"].toBool();
    if (!ok)
        fprintf(stderr, "%s\n", qPrintable(answer["error"].toString()));
    if (invocation.json) {
        puts(QJsonDocument(answer).toJson(QJsonDocument::Compact).constData());
    } else if (ok && command == "list") {
        for (const auto &script : answer["scripts"].toArray())
            puts(qPrintable(script.toObject()["title"].toString()));
    } else if (ok && command == "status") {
        if (!answer["running"].toBool()) {
            puts("Not running");
        } else {
            const QString state = answer["countdown"].toInt() > 0 ? "Counting down"
                                  : answer["playing"].toBool()    ? "Playing"
                                                                  : "Paused";
            const QString title = answer["script"].toString();
            printf("%s: %s, %s left at %d words a minute, %s\n", qPrintable(state),
                   qPrintable(title.isEmpty() ? QStringLiteral("new script") : title),
                   qPrintable(clock(answer["secondsLeft"].toDouble())), answer["speed"].toInt(),
                   answer["shown"].toBool() ? "on the prompter" : "not on the prompter");
        }
    }
    return ok ? 0 : 1;
}
