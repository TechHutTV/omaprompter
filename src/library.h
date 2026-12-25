#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QPointer>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

class QQuickTextDocument;

// The scripts: plain .md and .txt files in one folder, so they can be read,
// synced, and edited by anything else too. One is open at a time, saved as it
// is typed and followed when another program changes it.
class Library : public QObject {
    Q_OBJECT
    // Each {file, title}, by title.
    Q_PROPERTY(QVariantList scripts READ scripts NOTIFY scriptsChanged)
    // The open script's file name; empty until a new script has something in it.
    Q_PROPERTY(QString file READ file NOTIFY fileChanged)
    Q_PROPERTY(QString title READ title NOTIFY fileChanged)
    Q_PROPERTY(QString text READ text NOTIFY textChanged)
    Q_PROPERTY(bool saved READ saved NOTIFY savedChanged)
    Q_PROPERTY(QString folder READ folder CONSTANT)

public:
    // Tests pass their own folder.
    explicit Library(const QString &folder = {}, QObject *parent = nullptr);
    ~Library() override;

    QVariantList scripts() const { return m_scripts; }
    QString file() const { return m_file; }
    QString title() const;
    QString text() const { return m_text; }
    bool saved() const { return m_text == m_savedText; }
    QString folder() const { return m_folder; }

    // Opens the script used last, or a new one. Given a language, the very
    // first time starts with a script that shows how the app works.
    void begin(const QString &lastFile, const QString &language = {});
    // Follows what is typed into this editor.
    Q_INVOKABLE void attach(QQuickTextDocument *document);
    void edit(const QString &text);

    Q_INVOKABLE void create();
    Q_INVOKABLE bool open(const QString &file);
    // Copies a file from elsewhere into the library, leaving the original be.
    Q_INVOKABLE bool import(const QUrl &url);
    Q_INVOKABLE bool rename(const QString &title);
    Q_INVOKABLE bool trash(const QString &file);
    Q_INVOKABLE void openFolder();
    // Saves now. False when it couldn't, with failed() saying why.
    Q_INVOKABLE bool flush();

    static QString defaultFolder();
    static bool decode(const QByteArray &bytes, QString *text);

signals:
    // Another script is about to take this one's place, or the app to close:
    // the last moment for a title still being typed to name this one.
    void leaving();
    void scriptsChanged();
    void fileChanged();
    void textChanged();
    void savedChanged();
    // The editor should show the text again: another script was opened, or
    // the open one was changed by another program.
    void opened();
    void changedOnDisk();
    void failed(const QString &message);

private:
    QString path(const QString &file) const { return m_folder + '/' + file; }
    QString freeName(const QString &title, const QString &suffix) const;
    bool read(const QString &path, QString *text, QByteArray *bytes);
    bool write(const QString &path, const QString &text);
    bool addDemo(const QString &language);
    bool add(const QString &title, const QString &suffix, const QString &text);
    void refresh();
    void followDisk();
    void setOpen(const QString &file, const QString &text, const QByteArray &bytes);

    QString m_folder;
    QVariantList m_scripts;
    QString m_file, m_text, m_savedText;
    // The open file as it was last read or written here, to notice a change
    // made by anyone else before saving over it.
    QByteArray m_disk;
    bool m_windowsLines = false;
    QPointer<QTextDocument> m_document;
    QTimer m_save, m_look;
    QFileSystemWatcher m_watcher;
};
