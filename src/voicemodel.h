#pragma once

#include <QCryptographicHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSaveFile>
#include <QUrl>
#include <QVariantList>
#include <memory>

// The speech models that following a voice can use, one of which is chosen.
// They are too large to come with the app, so one is downloaded when asked for,
// to a folder of its own in ~/.local/share/teleprompter/voice.
class VoiceModel : public QObject {
    Q_OBJECT
    // Each one's id, name, megabytes, and whether it is recommended and ready.
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    // The chosen one: its place in the list, its name, and whether it is here.
    Q_PROPERTY(int index READ index NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(bool downloading READ downloading NOTIFY changed)
    // Of the download, from 0 to 1.
    Q_PROPERTY(double progress READ progress NOTIFY progressed)
    Q_PROPERTY(int megabytes READ megabytes NOTIFY changed)

public:
    struct File {
        QString name;
        qint64 size = 0;
        QByteArray sha256; // in hexadecimal
    };
    // Where the files come from, and what they have to be.
    struct Source {
        QString id, name;
        QUrl url;
        QList<File> files;
    };

    // Tests pass their own folder and files. The first one is recommended.
    explicit VoiceModel(const QString &folder = {}, const QList<Source> &sources = all(), QObject *parent = nullptr);
    ~VoiceModel() override;

    void choose(const QString &id);
    QVariantList list() const;
    int index() const { return m_index; }
    QString name() const { return source().name; }
    QString folder() const { return folder(source()); }
    bool ready() const { return m_ready; }
    bool downloading() const { return m_reply; }
    double progress() const;
    int megabytes() const;

    Q_INVOKABLE void download();
    Q_INVOKABLE void cancel();

    static QString defaultFolder();
    static QList<Source> all();

signals:
    void changed();
    void progressed();
    void failed(const QString &message);

private:
    const Source &source() const { return m_sources[m_index]; }
    QString folder(const Source &source) const { return m_folder + '/' + source.id; }
    static int megabytes(const Source &source);
    bool has(const Source &source) const;
    bool has(const Source &source, const File &file) const;
    void next();
    void receive();
    void finish();
    void end(const QString &problem = {});

    QString m_folder;
    QList<Source> m_sources;
    int m_index = 0;
    bool m_ready = false;

    QNetworkAccessManager m_network;
    QNetworkReply *m_reply = nullptr;
    File m_file;
    std::unique_ptr<QSaveFile> m_saving;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_received = 0;
};
