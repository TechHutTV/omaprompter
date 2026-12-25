// Omaprompter: read a script while looking at the camera.

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QLockFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <csignal>
#include <fcntl.h>
#include <unistd.h>

#include "app.h"
#include "cli.h"
#include "drmoutput.h"
#include "speech.h"
#include "theme.h"
#include "translator.h"

static int terminationPipe[2] = {-1, -1};
static void requestTermination(int) {
    const char byte = 1;
    [[maybe_unused]] const auto ignored = ::write(terminationPipe[1], &byte, 1);
}

int main(int argc, char *argv[]) {
    QCoreApplication::setApplicationName("omaprompter");
    QCoreApplication::setApplicationVersion("0.1.0");

    // Decided before there is an application object, since the graphical one
    // can't start without a display and the commands don't need any.
    QStringList arguments;
    for (int i = 0; i < argc; ++i)
        arguments << QString::fromLocal8Bit(argv[i]);
    Cli::Invocation invocation = Cli::read(arguments);
    if (invocation.what != Cli::Invocation::OpenWindow) {
        QCoreApplication app(argc, argv);
        return Cli::run(invocation);
    }

    // Read before Qt does, which takes it out of the environment.
    invocation.request["activationToken"] = qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
    QGuiApplication app(argc, argv);

    // One app at a time: a second one hands over its file and leaves. The
    // screenshots of `omarchy agent look app` stay clear of the user's own, and
    // work on a copy of the scripts and settings, so the keys pressed for one
    // change neither.
    const bool look = qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");
    QLockFile lock(Control::socketPath() + ".lock");
    lock.setStaleLockTime(0);
    for (int tries = 0; !look; ++tries) {
        const QJsonObject answer = Cli::send(invocation.request, Control::socketPath());
        if (!answer.isEmpty()) {
            if (!answer["ok"].toBool())
                fprintf(stderr, "%s\n", qPrintable(answer["error"].toString()));
            return answer["ok"].toBool() ? 0 : 1;
        }
        // Held but not answering is one that is still starting.
        if (lock.tryLock(0))
            break;
        if (tries == 30) {
            fputs("Omaprompter is already open but doesn't answer.\n", stderr);
            return 1;
        }
        QThread::msleep(100);
    }

    // Matches the window to omaprompter.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("omaprompter");
    app.setWindowIcon(QIcon::fromTheme("omaprompter", QIcon(":/omaprompter.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    QTemporaryDir copy;
    App::Places places;
    if (look) {
        // Without a folder the places would be empty, which stands for the
        // user's own.
        if (!copy.isValid()) {
            fprintf(stderr, "Couldn't make a folder for the screenshot: %s\n", qPrintable(copy.errorString()));
            return 1;
        }
        places = {copy.filePath("settings.json"), copy.filePath("scripts"), {}};
        QDir().mkpath(places.library);
        QList<std::pair<QString, QString>> files;
        if (QFile::exists(Settings::defaultFile()))
            files.append({Settings::defaultFile(), places.settings});
        const QDir scripts(Library::defaultFolder());
        for (const QString &file : scripts.entryList(QDir::Files | QDir::Readable))
            files.append({scripts.filePath(file), places.library + '/' + file});
        for (const auto &[from, to] : std::as_const(files)) {
            QFile file(from);
            if (!file.copy(to)) {
                fprintf(stderr, "Couldn't copy %s for the screenshot: %s\n", qPrintable(from), qPrintable(file.errorString()));
                return 1;
            }
        }
    }

    Theme theme;
    // Screenshots stay off the prompter and the microphone, which may be in use.
    App omaprompter(places, nullptr, look ? nullptr : std::make_unique<DrmOutput>(),
                     look ? nullptr : std::make_unique<Speech>());

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    omaprompter.expose(engine.rootContext());
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    omaprompter.begin(translator.language());
    if (const QString file = invocation.request["file"].toString(); !file.isEmpty())
        omaprompter.library.import(QUrl::fromLocalFile(file));
    if (!look && !omaprompter.control.listen(Control::socketPath()))
        emit omaprompter.notice(App::tr("Keybindings and the command line can't reach the app right now."));

    // Logging out or being told to stop saves what was just typed. The signal
    // only writes a byte; the rest happens in the event loop.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &omaprompter, &App::save);
    if (pipe2(terminationPipe, O_NONBLOCK | O_CLOEXEC) != 0)
        return 1;
    QSocketNotifier termination(terminationPipe[0], QSocketNotifier::Read);
    QObject::connect(&termination, &QSocketNotifier::activated, &app, [] { QCoreApplication::exit(0); });
    std::signal(SIGTERM, requestTermination);
    std::signal(SIGINT, requestTermination);
    std::signal(SIGHUP, requestTermination);

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
