#pragma once

#include <QObject>
#include <QStringList>

// Listens to someone reading and tells which words they say. The tests have
// one without a microphone.
class Ear : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    // With the speech model in this folder. Followed by heard() as they speak,
    // or by failed(), until stop().
    virtual void start(const QString &model) = 0;
    virtual void stop() = 0;
    // The name of the microphone that is on, or nothing while none is.
    virtual QString microphone() const = 0;

signals:
    // The microphone is on.
    void opened();
    // The last few words, the newest last, and how many there were since the
    // start. The newest may still be growing.
    void heard(const QStringList &words, int total);
    void failed(const QString &why);
    // This computer can't keep up with the speech model.
    void overwhelmed();
};
