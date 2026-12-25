#include "app.h"

#include <QCoreApplication>
#include <QQmlContext>
#include <QtQml>

#include "directview.h"
#include "portalfilepicker.h"
#include "prompttext.h"

App::App(const Places &places, std::unique_ptr<FilePicker> given, std::unique_ptr<Output> direct,
         std::unique_ptr<Ear> listening, QObject *parent)
    : QObject(parent), settings(places.settings), library(places.library), prompter(&settings),
      output(std::move(direct)), screens(&settings, output.get()), voiceModel(places.voice), ear(std::move(listening)),
      voice(&settings, &prompter, &voiceModel, ear.get()),
      control(&prompter, &library, &settings, &screens),
      picker(given ? std::move(given) : std::make_unique<PortalFilePicker>()) {
    connect(&library, &Library::opened, this, [this] { prompter.load(library.text()); });
    connect(&library, &Library::textChanged, this, [this] { prompter.setText(library.text()); });
    connect(&library, &Library::textChanged, this, [this] { m_quitAgain = false; });
    connect(&library, &Library::savedChanged, this, [this] { m_quitAgain = false; });
    connect(&library, &Library::fileChanged, this, [this] {
        if (!library.file().isEmpty())
            settings.set("lastScript", library.file());
    });

    connect(&screens, &Screens::changed, this, [this] {
        prompter.setStage(screens.size());
        // Unplugged in the middle of a take: wait at the words it was at.
        if (!screens.connected())
            prompter.pause();
    });
    prompter.setStage(screens.size());
    connect(&prompter, &Prompter::shownChanged, this, [this] { keepAwake.setActive(prompter.shown()); });

    connect(picker.get(), &FilePicker::openSelected, &library, &Library::import);
    connect(picker.get(), &FilePicker::failed, this, &App::notice);
    connect(&library, &Library::failed, this, &App::notice);
    connect(&settings, &Settings::failed, this, &App::notice);
    connect(&keepAwake, &KeepAwake::failed, this, &App::notice);
    connect(&settings, &Settings::changed, this, [this] { voiceModel.choose(settings.value("voiceModel").toString()); });
    voiceModel.choose(settings.value("voiceModel").toString());
    connect(&voiceModel, &VoiceModel::failed, this, &App::notice);
    connect(&voice, &Voice::failed, this, &App::notice);
}

void App::expose(QQmlContext *context) {
    qmlRegisterType<PromptText>("Omaprompter", 1, 0, "PromptText");
    qmlRegisterType<DirectView>("Omaprompter", 1, 0, "DirectView");
    context->setContextProperty("app", this);
    context->setContextProperty("settings", &settings);
    context->setContextProperty("library", &library);
    context->setContextProperty("prompter", &prompter);
    context->setContextProperty("screens", &screens);
    context->setContextProperty("output", output.get());
    context->setContextProperty("voice", &voice);
    context->setContextProperty("voiceModel", &voiceModel);
    context->setContextProperty("picker", picker.get());
    context->setContextProperty("control", &control);
}

void App::begin(const QString &language) {
    library.begin(settings.value("lastScript").toString(), language);
}

void App::save() {
    library.flush();
    settings.flush();
}

void App::quit() {
    emit library.leaving();
    QString why;
    const auto told = connect(&library, &Library::failed, this, [&why](const QString &message) { why = message; });
    const bool saved = library.flush();
    disconnect(told);
    if (!saved && !m_quitAgain) {
        m_quitAgain = true;
        emit notice(tr("%1. Quit again to leave without saving.").arg(why));
        return;
    }
    QCoreApplication::exit(0);
}
