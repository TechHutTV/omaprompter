#pragma once

#include <QCryptographicHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSaveFile>
#include <QUrl>
#include <memory>

// The speech model that following a voice needs, in ~/.local/share/teleprompter/voice.
// It is too large to come with the app, so it is downloaded when asked for.
class VoiceModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(bool downloading READ downloading NOTIFY changed)
    // Of the download, from 0 to 1.
    Q_PROPERTY(double progress READ progress NOTIFY progressed)
    Q_PROPERTY(int megabytes READ megabytes CONSTANT)

public:
    struct File {
        QString name;
        qint64 size = 0;
        QByteArray sha256; // in hexadecimal
    };
    // Where the files come from, and what they have to be.
    struct Source {
        QUrl url;
        QList<File> files;
    };

    // Tests pass their own folder and files.
    explicit VoiceModel(const QString &folder = {}, const Source &source = english(), QObject *parent = nullptr);
    ~VoiceModel() override;

    QString folder() const { return m_folder; }
    bool ready() const { return m_ready; }
    bool downloading() const { return m_reply; }
    double progress() const;
    int megabytes() const;

    Q_INVOKABLE void download();
    Q_INVOKABLE void cancel();

    static QString defaultFolder();
    static Source english();

signals:
    void changed();
    void progressed();
    void failed(const QString &message);

private:
    bool has(const File &file) const;
    void next();
    void receive();
    void finish();
    void end(const QString &problem = {});

    QString m_folder;
    Source m_source;
    bool m_ready = false;

    QNetworkAccessManager m_network;
    QNetworkReply *m_reply = nullptr;
    File m_file;
    std::unique_ptr<QSaveFile> m_saving;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_received = 0;
};
