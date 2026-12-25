#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantMap>

// How the prompter looks and scrolls, kept in ~/.config/teleprompter/settings.json.
// Every value is checked on its way in, whether it comes from the file, the
// window or the command line, so the rest of the app can use it as it is.
class Settings : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap values READ values NOTIFY changed)

public:
    // Tests pass their own file.
    explicit Settings(const QString &file = {}, QObject *parent = nullptr);
    ~Settings() override;

    QVariantMap values() const { return m_values; }
    QVariant value(const QString &key) const { return m_values.value(key); }
    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    Q_INVOKABLE void toggle(const QString &key) { set(key, !value(key).toBool()); }
    // The look and scrolling back to how they came, keeping the monitor and
    // the speech model.
    Q_INVOKABLE void reset();
    // Saves what was changed here. With nothing changed the file is left
    // alone, since it may have been edited by hand meanwhile.
    void flush();

    static QString defaultFile();
    static QVariantMap defaults();
    // The value as it will be kept: in range, or the fallback when it makes no sense.
    static QVariant checked(const QString &key, const QVariant &value, const QVariant &fallback);

signals:
    void changed();
    void failed(const QString &message);

private:
    QString m_file;
    QVariantMap m_values;
    bool m_changed = false;
    QTimer m_save;
};
