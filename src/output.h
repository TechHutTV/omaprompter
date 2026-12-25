#pragma once

#include <QImage>
#include <QObject>
#include <QSize>
#include <QStringList>

// A monitor, as it describes itself.
struct Monitor {
    QString maker, model, serial, name;
    QSize size;
    // One the desktop leaves alone, which the app draws on itself.
    bool direct = false;
    QString id() const { return QStringList{maker, model, serial}.join('|'); }
    QString label() const { return model.isEmpty() ? name : model; }
};

// The displays the desktop leaves alone. One at a time can be drawn on. The
// tests have one without any hardware.
class Output : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    virtual QList<Monitor> monitors() const = 0;
    // Takes the display with this name. Returns its size, or an empty one and
    // the reason in the user's language.
    virtual QSize start(const QString &name, QString *why) = 0;
    virtual void stop() = 0;
    // Puts a frame of the display's size on it. Followed by shown() when it is
    // time for another, or by failed().
    virtual void show(const QImage &frame) = 0;

signals:
    void changed();
    void shown();
    void failed(const QString &why);
};
