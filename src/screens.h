#pragma once

#include <QObject>
#include <QPointer>
#include <QScreen>
#include <QVariantList>
#include <QWindow>

class Settings;

// Which monitor is the prompter. It is remembered as the monitor itself, by
// maker and model, rather than the port it was in, since a USB display comes
// back under another name.
class Screens : public QObject {
    Q_OBJECT
    // Each {name, label, detail, chosen}. A chosen monitor that is unplugged
    // is listed too, so it is clear what is being waited for.
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    Q_PROPERTY(int index READ index NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(QString label READ label NOTIFY changed)
    // The prompter's size, kept while it is unplugged so the text stays put.
    Q_PROPERTY(QSizeF size READ size NOTIFY changed)

public:
    struct Monitor {
        QString maker, model, serial, name;
        QSize size;
        QString id() const { return QStringList{maker, model, serial}.join('|'); }
        QString label() const { return model.isEmpty() ? name : model; }
    };

    explicit Screens(Settings *settings, QObject *parent = nullptr);

    QVariantList list() const { return m_list; }
    int index() const { return m_index; }
    bool connected() const { return m_index >= 0 && m_index < m_monitors.size(); }
    QString label() const;
    QSizeF size() const;

    Q_INVOKABLE void choose(int index);
    // Tells which monitor the editor is on, which is the last one to pick.
    Q_INVOKABLE void setEditor(QWindow *window);
    // Puts a window over the whole of the chosen monitor, with the keyboard.
    // One that is already there is left as it is.
    Q_INVOKABLE void present(QWindow *window);

    // The monitor that was chosen: the same one in the same port, else the
    // same one in another. One that had a twin when it was chosen, or that
    // doesn't say what it is, only counts in its own port, so the script never
    // jumps to the other of two alike. -1 when it isn't there.
    static int find(const QList<Monitor> &monitors, const QVariantMap &chosen);
    // The one to start with: a prompter if one says it is, by its make or by
    // the name a virtual one was given, else any the editor isn't on.
    static int suggest(const QList<Monitor> &monitors, const QString &editor);

signals:
    void changed();

private:
    void refresh();

    Settings *m_settings;
    QPointer<QWindow> m_editor;
    QList<Monitor> m_monitors;
    QVariantList m_list;
    int m_index = -1;
};
