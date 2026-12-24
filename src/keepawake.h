#pragma once

#include <QDBusServiceWatcher>
#include <QObject>

// Holds off the screensaver and lock while the script is up, through the
// desktop's org.freedesktop.ScreenSaver. The desktop lets go by itself if the
// app crashes.
class KeepAwake : public QObject {
    Q_OBJECT

public:
    explicit KeepAwake(QObject *parent = nullptr);
    ~KeepAwake() override;

    void setActive(bool active);

signals:
    void failed(const QString &message);

private:
    void ask();
    void release(uint cookie);

    QDBusServiceWatcher m_watcher;
    bool m_active = false;
    uint m_cookie = 0;
    int m_request = 0;
};
