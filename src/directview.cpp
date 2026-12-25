#include "directview.h"

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QQuickGraphicsDevice>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>

DirectView::DirectView(QObject *parent) : QObject(parent) {
    // Once everything that changes together has changed.
    m_next.setSingleShot(true);
    connect(&m_next, &QTimer::timeout, this, &DirectView::draw);
}

DirectView::~DirectView() {
    stop();
}

void DirectView::componentComplete() {
    m_complete = true;
    if (m_output) {
        connect(m_output, &Output::shown, this, [this] {
            if (!m_window)
                return;
            m_busy = false;
            // What moves asks for its next frame when it hears this one is up.
            emit m_window->frameSwapped();
            if (m_changed)
                wake();
        });
        connect(m_output, &Output::failed, this, &DirectView::fail);
    }
    start();
}

void DirectView::setDisplay(const QString &display) {
    if (display == m_display)
        return;
    stop();
    ++m_session;
    m_display = display;
    start();
    emit displayChanged();
}

void DirectView::start() {
    if (!m_complete || m_display.isEmpty() || !m_output || !m_stage)
        return;
    QString why;
    const QSize size = m_output->start(m_display, &why);
    if (size.isEmpty()) {
        fail(why);
        return;
    }
    if (!prepare(size)) {
        fail(tr("OpenGL isn't available"));
        return;
    }
    wake();
}

bool DirectView::prepare(const QSize &size) {
    m_control = std::make_unique<QQuickRenderControl>();
    m_window = std::make_unique<QQuickWindow>(m_control.get());
    m_window->setGeometry({{}, size});
    m_window->contentItem()->setSize(size);
    m_window->setColor(Qt::black);
    m_stage->setParentItem(m_window->contentItem());

    const auto api = m_window->rendererInterface()->graphicsApi();
    if (api == QSGRendererInterface::OpenGL) {
        m_context = std::make_unique<QOpenGLContext>();
        m_surface = std::make_unique<QOffscreenSurface>();
        if (!m_context->create())
            return false;
        m_surface->setFormat(m_context->format());
        m_surface->create();
        if (!m_context->makeCurrent(m_surface.get()))
            return false;
        m_window->setGraphicsDevice(QQuickGraphicsDevice::fromOpenGLContext(m_context.get()));
        if (!m_control->initialize())
            return false;
        m_target = std::make_unique<QOpenGLFramebufferObject>(size);
        if (!m_target->isValid())
            return false;
        auto target = QQuickRenderTarget::fromOpenGLTexture(m_target->texture(), size);
        // OpenGL reads from the bottom up.
        target.setMirrorVertically(true);
        m_window->setRenderTarget(target);
    } else if (api == QSGRendererInterface::Software) {
        m_frame = QImage(size, QImage::Format_RGB32);
        if (m_frame.isNull())
            return false;
        m_window->setRenderTarget(QQuickRenderTarget::fromPaintDevice(&m_frame));
    } else {
        return false;
    }
    connect(m_control.get(), &QQuickRenderControl::sceneChanged, this, &DirectView::wake);
    connect(m_control.get(), &QQuickRenderControl::renderRequested, this, &DirectView::wake);
    return true;
}

void DirectView::stop() {
    m_next.stop();
    if (m_context)
        m_context->makeCurrent(m_surface.get());
    if (m_control)
        m_control->disconnect(this);
    // Frees what was made for drawing, so it goes before the window.
    m_control.reset();
    if (m_stage && m_window)
        m_stage->setParentItem(nullptr);
    m_window.reset();
    m_target.reset();
    if (m_context)
        m_context->doneCurrent();
    m_surface.reset();
    m_context.reset();
    m_changed = m_busy = false;
    if (m_output)
        m_output->stop();
}

void DirectView::wake() {
    m_changed = true;
    if (m_busy)
        return;
    m_busy = true;
    m_next.start();
}

void DirectView::draw() {
    m_changed = false;
    m_control->polishItems();
    // Without OpenGL it paints right into the frame.
    if (m_context) {
        m_context->makeCurrent(m_surface.get());
        m_control->beginFrame();
    }
    m_control->sync();
    m_control->render();
    if (m_context) {
        m_control->endFrame();
        m_context->makeCurrent(m_surface.get());
        m_frame = m_target->toImage(false);
    }
    m_output->show(m_frame);
}

void DirectView::fail(const QString &why) {
    stop();
    // Later, since this can be on the way to showing the script. By then it may
    // be on another display, which this says nothing about.
    QMetaObject::invokeMethod(this, [this, why, session = m_session] {
        if (session == m_session)
            emit failed(why);
    }, Qt::QueuedConnection);
}
