#pragma once

#include <QSocketNotifier>
#include <QTimer>
#include <memory>
#include <optional>
#include <xf86drmMode.h>

#include "output.h"

struct udev;
struct udev_monitor;

// Draws on the displays that share/72-teleprompter.rules takes off the
// desktop's seat, such as the Elgato Prompter. The desktop never opens those,
// so the app can set their mode and flip frames with the kernel directly.
class DrmOutput : public Output {
    Q_OBJECT

public:
    explicit DrmOutput(QObject *parent = nullptr);
    ~DrmOutput() override;

    QList<Monitor> monitors() const override { return m_monitors; }
    QSize start(const QString &name, QString *why) override;
    void stop() override;
    void show(const QImage &frame) override;

    // The maker, model and serial number in a display's own description.
    static Monitor describe(const QByteArray &edid);

private:
    struct Display {
        Monitor monitor;
        QString path;
        uint32_t connector = 0, crtc = 0;
        drmModeModeInfo mode{};
    };
    struct Buffer {
        uint32_t handle = 0, pitch = 0, id = 0;
        uint64_t size = 0;
        uchar *pixels = nullptr;
    };

    static std::optional<Display> probe(int card);
    void refresh();
    bool makeBuffer(Buffer &buffer);
    bool setMode();
    void flip();
    void readEvents();
    // Something went wrong while drawing. Being unplugged isn't a failure.
    // The name is a copy, as another display may be taken meanwhile.
    void lose(QString name, const QString &why);

    udev *m_udev = nullptr;
    udev_monitor *m_events = nullptr;
    std::unique_ptr<QSocketNotifier> m_plugged, m_flips;
    QTimer m_settle, m_late, m_again;
    QList<Display> m_displays;
    QList<Monitor> m_monitors;

    int m_card = -1;
    Display m_display; // the one being drawn on
    Buffer m_buffers[2];
    int m_front = 0;
    int m_tries = 0;
    QImage m_frame; // the last one
    bool m_flipped = false;
};
