#pragma once

#include <QImage>
#include <QPointer>
#include <QQmlParserStatus>
#include <QQuickItem>
#include <QTimer>
#include <memory>

#include "output.h"

class QOffscreenSurface;
class QOpenGLContext;
class QOpenGLFramebufferObject;
class QQuickRenderControl;
class QQuickWindow;

// The prompter's stage on a display the desktop leaves alone. There is no
// window there, so Qt Quick draws into memory, at the pace the display asks.
class DirectView : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(Output *output MEMBER m_output)
    // What to draw. It is the display's size.
    Q_PROPERTY(QQuickItem *stage MEMBER m_stage)
    // The name of the display to draw on; empty for none.
    Q_PROPERTY(QString display READ display WRITE setDisplay NOTIFY displayChanged)

public:
    explicit DirectView(QObject *parent = nullptr);
    ~DirectView() override;

    QString display() const { return m_display; }
    void setDisplay(const QString &display);

    void classBegin() override {}
    void componentComplete() override;

signals:
    void displayChanged();
    void failed(const QString &why);

private:
    void start();
    void stop();
    bool prepare(const QSize &size);
    // Draws a frame, once the last one is on the display.
    void wake();
    void draw();
    void fail(const QString &why);

    QPointer<Output> m_output;
    QPointer<QQuickItem> m_stage;
    QString m_display;
    int m_session = 0; // counts the displays
    bool m_complete = false;
    bool m_changed = false; // since the last frame
    bool m_busy = false;    // a frame is on its way

    std::unique_ptr<QOpenGLContext> m_context;
    std::unique_ptr<QOffscreenSurface> m_surface;
    std::unique_ptr<QOpenGLFramebufferObject> m_target;
    std::unique_ptr<QQuickWindow> m_window;
    std::unique_ptr<QQuickRenderControl> m_control;
    QImage m_frame;
    QTimer m_next;
};
