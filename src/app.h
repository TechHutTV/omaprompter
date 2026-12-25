#pragma once

#include <QObject>
#include <memory>

#include "control.h"
#include "ear.h"
#include "filepicker.h"
#include "keepawake.h"
#include "library.h"
#include "output.h"
#include "prompter.h"
#include "screens.h"
#include "settings.h"
#include "voice.h"
#include "voicemodel.h"

class QQmlContext;

// The parts of the app and how they follow each other. The tests build the
// same one, over a folder of their own.
class App : public QObject {
    Q_OBJECT

public:
    struct Places {
        QString settings, library, voice;
    };
    // Without an output, only the desktop's own monitors can be the prompter,
    // and without an ear no voice can be followed.
    explicit App(const Places &places = {}, std::unique_ptr<FilePicker> picker = nullptr,
                 std::unique_ptr<Output> output = nullptr, std::unique_ptr<Ear> ear = nullptr,
                 QObject *parent = nullptr);

    // Hands everything to the window.
    void expose(QQmlContext *context);
    // Opens the last script; once the window is there to hear about problems.
    // In the language of the desktop, for a script to start with.
    void begin(const QString &language = {});
    void save();
    // Leaves for good, saving on the way. Qt's own quit asks every window to
    // close first, and the editor only hides while the script is up. When the
    // script can't be saved it stays open once to say so.
    Q_INVOKABLE void quit();

    Settings settings;
    Library library;
    Prompter prompter;
    std::unique_ptr<Output> output;
    Screens screens;
    KeepAwake keepAwake;
    VoiceModel voiceModel;
    std::unique_ptr<Ear> ear;
    Voice voice;
    Control control;
    std::unique_ptr<FilePicker> picker;

signals:
    // Something the user should know, in their language.
    void notice(const QString &message);

private:
    // Asked to quit with text that couldn't be saved, so asking again leaves.
    // Typing, a save that works, or another script starts over.
    bool m_quitAgain = false;
};
