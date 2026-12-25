#include "screens.h"

#include <QGuiApplication>

#include "settings.h"

Screens::Screens(Settings *settings, Output *output, QObject *parent)
    : QObject(parent), m_settings(settings), m_output(output) {
    auto watch = [this](QScreen *screen) {
        connect(screen, &QScreen::geometryChanged, this, &Screens::refresh);
        refresh();
    };
    connect(qApp, &QGuiApplication::screenAdded, this, watch);
    // The screen is still listed while it is being removed.
    connect(qApp, &QGuiApplication::screenRemoved, this, &Screens::refresh, Qt::QueuedConnection);
    connect(m_settings, &Settings::changed, this, &Screens::refresh);
    if (m_output)
        connect(m_output, &Output::changed, this, &Screens::refresh);
    for (QScreen *screen : QGuiApplication::screens())
        watch(screen);
    refresh();
}

int Screens::find(const QList<Monitor> &monitors, const QVariantMap &chosen) {
    const QString id = chosen.value("id").toString(), name = chosen.value("name").toString();
    const bool byPort = id.isEmpty() || id == Monitor().id() || chosen.value("twin").toBool();
    int same = -1;
    for (int i = 0; i < monitors.size(); ++i) {
        if (monitors[i].id() != id)
            continue;
        if (monitors[i].name == name)
            return i;
        if (same < 0)
            same = i;
    }
    return byPort ? -1 : same;
}

int Screens::suggest(const QList<Monitor> &monitors, const QString &editor) {
    for (int i = 0; i < monitors.size(); ++i) {
        const QString says = QStringList{monitors[i].maker, monitors[i].model, monitors[i].name}.join(' ');
        // Elgato's own calls itself "Elgato Prom.", as a display's name has
        // room for 13 letters.
        if (monitors[i].direct || says.contains("prompter", Qt::CaseInsensitive)
            || says.contains("elgato prom", Qt::CaseInsensitive))
            return i;
    }
    for (int i = 0; i < monitors.size(); ++i)
        if (!editor.isEmpty() && monitors[i].name != editor)
            return i;
    return monitors.isEmpty() ? -1 : 0;
}

void Screens::refresh() {
    QList<Monitor> monitors;
    for (const QScreen *screen : QGuiApplication::screens()) {
        // A placeholder Qt keeps while no monitor is connected at all.
        if (screen->name().isEmpty() && screen->geometry().isEmpty())
            continue;
        monitors.append({screen->manufacturer(), screen->model(), screen->serialNumber(), screen->name(), screen->size()});
    }
    if (m_output)
        monitors += m_output->monitors();
    const QVariantMap chosen = m_settings->value("monitor").toMap();
    const QString editor = m_editor && m_editor->screen() ? m_editor->screen()->name() : QString();
    int index = chosen.isEmpty() ? suggest(monitors, editor) : find(monitors, chosen);

    QVariantList list;
    for (const Monitor &monitor : std::as_const(monitors))
        list << QVariantMap{{"name", monitor.name}, {"label", monitor.label()}, {"connected", true},
                            {"width", monitor.size.width()}, {"height", monitor.size.height()}};
    if (index < 0 && !chosen.isEmpty()) {
        index = int(list.size());
        list << QVariantMap{{"name", chosen.value("name")}, {"label", chosen.value("label")}, {"connected", false},
                            {"width", chosen.value("width")}, {"height", chosen.value("height")}};
    }
    if (list == m_list && index == m_index)
        return;
    m_monitors = monitors;
    m_list = list;
    m_index = index;
    emit changed();
}

QString Screens::label() const {
    return m_list.value(m_index).toMap().value("label").toString();
}

QString Screens::direct() const {
    return connected() && m_monitors[m_index].direct ? m_monitors[m_index].name : QString();
}

QSizeF Screens::size() const {
    const QVariantMap monitor = m_list.value(m_index).toMap();
    const QSizeF size(monitor.value("width").toDouble(), monitor.value("height").toDouble());
    return size.isEmpty() ? QSizeF(1920, 1080) : size;
}

void Screens::choose(int index) {
    if (index < 0 || index >= m_monitors.size())
        return;
    const Monitor &monitor = m_monitors[index];
    int same = 0;
    for (const Monitor &other : std::as_const(m_monitors))
        same += other.id() == monitor.id();
    m_settings->set("monitor", QVariantMap{{"id", monitor.id()}, {"name", monitor.name}, {"label", monitor.label()},
                                           {"twin", same > 1},
                                           {"width", monitor.size.width()}, {"height", monitor.size.height()}});
}

void Screens::setEditor(QWindow *window) {
    m_editor = window;
    if (window)
        connect(window, &QWindow::screenChanged, this, &Screens::refresh);
    refresh();
}

void Screens::present(QWindow *window) {
    if (!window || !connected())
        return;
    // A monitor that was only suggested is the prompter from here on, or
    // unplugging it would send the script to the next suggestion.
    if (m_settings->value("monitor").toMap().isEmpty())
        choose(m_index);
    if (m_monitors[m_index].direct) {
        window->hide();
        return;
    }
    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen->name() != m_monitors[m_index].name)
            continue;
        // Already there: something else about the monitors changed, and the
        // keyboard stays with whatever has it, such as the recorder.
        if (window->isVisible() && window->screen() == screen)
            return;
        // Wayland only takes a monitor for a window along with the request to
        // fill it, so a window that is already up goes away first.
        if (window->isVisible())
            window->hide();
        window->setScreen(screen);
        window->setGeometry(screen->geometry());
        window->showFullScreen();
        window->requestActivate();
        return;
    }
}
