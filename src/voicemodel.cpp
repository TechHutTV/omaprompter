#include "voicemodel.h"

#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QStandardPaths>
#include <cmath>

VoiceModel::Source VoiceModel::english() {
    // NVIDIA's stt_en_fastconformer_hybrid_large_streaming_80ms, in the format
    // of ONNX Runtime. The address names one version of the files for good.
    return {QUrl("https://huggingface.co/csukuangfj/sherpa-onnx-nemo-streaming-fast-conformer-transducer-en-80ms-int8/"
                 "resolve/3fafd319033af1c552e7bc8394f7258afdce91b0/"),
            {
                {"tokens.txt", 11896, "618dc110fc2213886b52e063ff42329bbdf37a266ca7705184090fa5f39f3131"},
                {"joiner.int8.onnx", 1408182, "67f4291dc170fd06b3695a8511f5199fd5965ee3c77cfbd59afc10e145f173f2"},
                {"decoder.int8.onnx", 3955863, "76eec598da07c204747a859a723b99077ef0bbdc19ef4b3f51eb43275662475d"},
                {"encoder.int8.onnx", 131507579, "8b982c67b45e3b735d3fee49a4fea525b3149b450ba437f4c8a933f4aa6744c0"},
            }};
}

QString VoiceModel::defaultFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/teleprompter/voice/en-1";
}

VoiceModel::VoiceModel(const QString &folder, const Source &source, QObject *parent)
    : QObject(parent), m_folder(folder.isEmpty() ? defaultFolder() : folder), m_source(source) {
    m_ready = std::all_of(m_source.files.begin(), m_source.files.end(), [this](const File &file) { return has(file); });
}

VoiceModel::~VoiceModel() {
    cancel();
}

// By its size: what it holds was checked when it was downloaded.
bool VoiceModel::has(const File &file) const {
    return QFileInfo(m_folder + '/' + file.name).size() == file.size;
}

double VoiceModel::progress() const {
    qint64 all = 0, here = m_received;
    for (const File &file : m_source.files) {
        all += file.size;
        here += has(file) ? file.size : 0;
    }
    return all > 0 ? qBound(0.0, double(here) / double(all), 1.0) : 0;
}

int VoiceModel::megabytes() const {
    qint64 all = 0;
    for (const File &file : m_source.files)
        all += file.size;
    return int(std::ceil(double(all) / 1e6));
}

void VoiceModel::download() {
    if (!m_ready && !m_reply)
        next();
}

void VoiceModel::cancel() {
    if (m_reply)
        end();
}

// The next file that isn't here yet. One that came through stays when a later
// one doesn't.
void VoiceModel::next() {
    const auto missing = std::find_if(m_source.files.begin(), m_source.files.end(), [this](const File &file) { return !has(file); });
    if (missing == m_source.files.end()) {
        m_ready = true;
        end();
        return;
    }
    m_file = *missing;
    QDir().mkpath(m_folder);
    m_saving = std::make_unique<QSaveFile>(m_folder + '/' + m_file.name);
    if (!m_saving->open(QIODevice::WriteOnly)) {
        end(m_saving->errorString());
        return;
    }
    m_hash.reset();
    m_received = 0;

    QNetworkRequest request(m_source.url.resolved(QUrl(m_file.name)));
    // Only when nothing arrives for this long.
    request.setTransferTimeout(30000);
    const bool first = !m_reply;
    m_reply = m_network.get(request);
    connect(m_reply, &QNetworkReply::readyRead, this, &VoiceModel::receive);
    connect(m_reply, &QNetworkReply::finished, this, &VoiceModel::finish);
    if (first)
        emit changed();
}

void VoiceModel::receive() {
    const QByteArray some = m_reply->readAll();
    m_received += some.size();
    m_hash.addData(some);
    if (m_received > m_file.size)
        end(tr("the server sent another file"));
    else if (m_saving->write(some) != some.size())
        end(m_saving->errorString());
    else
        emit progressed();
}

void VoiceModel::finish() {
    if (m_reply->error() != QNetworkReply::NoError) {
        end(m_reply->errorString());
        return;
    }
    if (m_reply->bytesAvailable() > 0) {
        receive();
        if (!m_reply)
            return;
    }
    if (m_received != m_file.size || m_hash.result().toHex() != m_file.sha256) {
        end(tr("the server sent another file"));
        return;
    }
    if (!m_saving->commit()) {
        end(m_saving->errorString());
        return;
    }
    m_received = 0;
    m_reply->deleteLater();
    next();
}

void VoiceModel::end(const QString &problem) {
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    // Not committed, so what there is of the file goes.
    m_saving.reset();
    m_received = 0;
    emit changed();
    emit progressed();
    if (!problem.isEmpty())
        emit failed(tr("Couldn't download the speech model: %1").arg(problem));
}
