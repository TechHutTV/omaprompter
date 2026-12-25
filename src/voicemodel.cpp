#include "voicemodel.h"

#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QStandardPaths>
#include <cmath>

QList<VoiceModel::Source> VoiceModel::all() {
    // NVIDIA's models for English as it is spoken, in the format of ONNX
    // Runtime. They run on the processor, so any graphics card will do. The
    // addresses each name one version of the files for good.
    return {
        // stt_en_fastconformer_hybrid_large_streaming_80ms
        {"fastconformer", "FastConformer",
         QUrl("https://huggingface.co/csukuangfj/sherpa-onnx-nemo-streaming-fast-conformer-transducer-en-80ms-int8/"
              "resolve/3fafd319033af1c552e7bc8394f7258afdce91b0/"),
         {
             {"tokens.txt", 11896, "618dc110fc2213886b52e063ff42329bbdf37a266ca7705184090fa5f39f3131"},
             {"joiner.int8.onnx", 1408182, "67f4291dc170fd06b3695a8511f5199fd5965ee3c77cfbd59afc10e145f173f2"},
             {"decoder.int8.onnx", 3955863, "76eec598da07c204747a859a723b99077ef0bbdc19ef4b3f51eb43275662475d"},
             {"encoder.int8.onnx", 131507579, "8b982c67b45e3b735d3fee49a4fea525b3149b450ba437f4c8a933f4aa6744c0"},
         }},
        // nemotron-speech-streaming-en-0.6b
        {"nemotron", "Nemotron Speech",
         QUrl("https://huggingface.co/csukuangfj2/sherpa-onnx-nemotron-speech-streaming-en-0.6b-160ms-int8-2026-04-25/"
              "resolve/237e551abd7a411ef92d3595454d9f6ab5fe7d6c/"),
         {
             {"tokens.txt", 8952, "dc0b4584ab2e4ddbf888425c076c61b736e7356a015250db7d307e6f1a8188ff"},
             {"joiner.int8.onnx", 1735862, "a35eac38a22ebceb04d230ed7afe0d68f446ba6914a036b97f14fece95967e23"},
             {"decoder.int8.onnx", 7257753, "0be9702c2f427a2b6bb241d298e0d3836a558de1f5b9fd3018f1cce6e2b3fa98"},
             {"encoder.int8.onnx", 652916849, "71111f61b18e1e65e01e369434a5c0434868d2f44892742ae54240600c681209"},
         }},
    };
}

QString VoiceModel::defaultFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/teleprompter/voice";
}

VoiceModel::VoiceModel(const QString &folder, const QList<Source> &sources, QObject *parent)
    : QObject(parent), m_folder(folder.isEmpty() ? defaultFolder() : folder), m_sources(sources) {
    m_ready = has(source());
}

VoiceModel::~VoiceModel() {
    cancel();
}

void VoiceModel::choose(const QString &id) {
    for (int i = 0; i < m_sources.size(); ++i) {
        if (m_sources[i].id != id || i == m_index)
            continue;
        cancel();
        m_index = i;
        m_ready = has(source());
        emit changed();
        emit progressed();
        return;
    }
}

QVariantList VoiceModel::list() const {
    QVariantList list;
    for (const Source &source : m_sources)
        list << QVariantMap{{"id", source.id}, {"name", source.name}, {"megabytes", megabytes(source)},
                            {"recommended", list.isEmpty()}, {"ready", has(source)}};
    return list;
}

// By their sizes: what they hold was checked when they were downloaded.
bool VoiceModel::has(const Source &source) const {
    return std::all_of(source.files.begin(), source.files.end(), [&](const File &file) { return has(source, file); });
}

bool VoiceModel::has(const Source &source, const File &file) const {
    return QFileInfo(folder(source) + '/' + file.name).size() == file.size;
}

double VoiceModel::progress() const {
    qint64 all = 0, here = m_received;
    for (const File &file : source().files) {
        all += file.size;
        here += has(source(), file) ? file.size : 0;
    }
    return all > 0 ? qBound(0.0, double(here) / double(all), 1.0) : 0;
}

int VoiceModel::megabytes() const {
    return megabytes(source());
}

int VoiceModel::megabytes(const Source &source) {
    qint64 all = 0;
    for (const File &file : source.files)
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
    const auto &files = source().files;
    const auto missing = std::find_if(files.begin(), files.end(), [this](const File &file) { return !has(source(), file); });
    if (missing == files.end()) {
        m_ready = true;
        end();
        return;
    }
    m_file = *missing;
    QDir().mkpath(folder());
    m_saving = std::make_unique<QSaveFile>(folder() + '/' + m_file.name);
    if (!m_saving->open(QIODevice::WriteOnly)) {
        end(m_saving->errorString());
        return;
    }
    m_hash.reset();
    m_received = 0;

    QNetworkRequest request(source().url.resolved(QUrl(m_file.name)));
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
        emit failed(tr("Couldn't download %1: %2").arg(name(), problem));
}
