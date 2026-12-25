#pragma once

#include <QString>
#include <QStringList>
#include <memory>

// Writes down English speech as it is said, a fraction of a second behind.
// Runs NVIDIA's streaming FastConformer with ONNX Runtime, on this computer.
// It isn't tied to a thread, but takes one call at a time.
class Recogniser {
public:
    // From a VoiceModel's folder. Throws std::exception when it can't be read.
    explicit Recogniser(const QString &folder);
    ~Recogniser();

    // Sound at 16000 samples a second, from -1 to 1. True when there are new
    // words, or the last one grew.
    bool accept(const float *samples, int count);
    // The last few words, in lower case. The very last may still be growing.
    const QStringList &words() const;
    // How many there have been.
    int total() const;
    // Forgets everything heard, for new speech.
    void reset();

private:
    struct Model;
    std::unique_ptr<Model> m;
};
