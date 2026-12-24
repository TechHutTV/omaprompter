#pragma once

#include <QObject>
#include <QUrl>

// Asks the user for a script to open. Tests stand in their own.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    Q_INVOKABLE virtual void openScript() = 0;

signals:
    void openSelected(const QUrl &url);
    void failed(const QString &message);
};
