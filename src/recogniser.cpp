#include "recogniser.h"

#include <QFile>
#include <algorithm>
#include <array>
#include <onnxruntime_cxx_api.h>
#include <stdexcept>
#include <vector>

#include "soundbands.h"

namespace {

constexpr int kept = 32;      // words
constexpr int mostTokens = 10; // in one step, in case the model never stops

} // namespace

// Three networks. The encoder turns a stretch of sound into steps, the
// predictor knows what was last said, and the joiner says from both which piece
// of a word comes next, or that nothing more was said in this step.
struct Recogniser::Model {
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "teleprompter"};
    Ort::SessionOptions options;
    Ort::Session encoder{nullptr}, predictor{nullptr}, joiner{nullptr};
    Ort::AllocatorWithDefaultOptions allocator;
    Ort::MemoryInfo memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    QStringList pieces; // parts of words; one that starts a word starts with "▁"
    int window = 0, shift = 0, blank = 0, width = 0;
    std::vector<int64_t> heardShape, soundShape, predictedShape;

    SoundBands bands{0};
    int bandCount = 0;
    // What the encoder and the predictor remember between runs.
    std::vector<Ort::Value> encoded, predicted;
    Ort::Value prediction{nullptr};
    QStringList words;
    int total = 0;

    explicit Model(const QString &folder) {
        options.SetIntraOpNumThreads(2);
        // Between two stretches of sound the threads sleep rather than wait.
        options.AddConfigEntry("session.intra_op.allow_spinning", "0");
        const auto open = [&](const char *file) {
            return Ort::Session(env, QFile::encodeName(folder + '/' + file).constData(), options);
        };
        encoder = open("encoder.int8.onnx");
        predictor = open("decoder.int8.onnx");
        joiner = open("joiner.int8.onnx");

        const auto described = encoder.GetModelMetadata();
        const auto number = [&](const char *key) {
            const auto value = described.LookupCustomMetadataMapAllocated(key, allocator);
            const int found = value ? atoi(value.get()) : 0;
            if (found <= 0)
                throw std::runtime_error(std::string("no ") + key + " in the speech model");
            return found;
        };
        window = number("window_size");
        shift = number("chunk_shift");
        blank = number("vocab_size");
        width = number("cache_last_channel_dim3");
        heardShape = {1, number("cache_last_channel_dim1"), number("cache_last_channel_dim2"), width};
        soundShape = {1, number("cache_last_time_dim1"), number("cache_last_time_dim2"), number("cache_last_time_dim3")};
        predictedShape = {number("pred_rnn_layers"), 1, number("pred_hidden")};
        if (encoder.GetInputCount() != 5 || encoder.GetOutputCount() != 5 || predictor.GetInputCount() != 4
            || predictor.GetOutputCount() != 4 || joiner.GetInputCount() != 2)
            throw std::runtime_error("not the kind of speech model this app knows");
        const auto sound = encoder.GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape(); // 1, bands, frames
        bandCount = sound.size() == 3 ? int(sound[1]) : 0;
        if (bandCount <= 0)
            throw std::runtime_error("the speech model doesn't say which sound it needs");

        QFile list(folder + "/tokens.txt");
        if (!list.open(QIODevice::ReadOnly))
            throw std::runtime_error(list.errorString().toStdString());
        // A piece and its number on each line, in order.
        for (const QString &line : QString::fromUtf8(list.readAll()).split('\n', Qt::SkipEmptyParts))
            pieces << line.left(line.lastIndexOf(' '));
        if (pieces.size() != blank + 1)
            throw std::runtime_error("the speech model's word list doesn't fit it");
        reset();
    }

    Ort::Value zeros(const std::vector<int64_t> &shape) {
        auto value = Ort::Value::CreateTensor<float>(allocator, shape.data(), shape.size());
        std::fill_n(value.GetTensorMutableData<float>(), value.GetTensorTypeAndShapeInfo().GetElementCount(), 0.f);
        return value;
    }
    template<typename T> Ort::Value single(T number, const std::vector<int64_t> &shape) {
        auto value = Ort::Value::CreateTensor<T>(allocator, shape.data(), shape.size());
        *value.template GetTensorMutableData<T>() = number;
        return value;
    }
    std::vector<Ort::Value> run(Ort::Session &session, std::vector<Ort::Value> &inputs) {
        std::vector<std::string> in = session.GetInputNames(), out = session.GetOutputNames();
        std::vector<const char *> inNames, outNames;
        for (const auto &name : in)
            inNames.push_back(name.c_str());
        for (const auto &name : out)
            outNames.push_back(name.c_str());
        return session.Run({}, inNames.data(), inputs.data(), inputs.size(), outNames.data(), outNames.size());
    }

    void reset() {
        bands = SoundBands(bandCount);
        words.clear();
        total = 0;
        encoded.clear();
        encoded.push_back(zeros(heardShape));
        encoded.push_back(zeros(soundShape));
        encoded.push_back(single<int64_t>(0, {1}));
        predicted.clear();
        predicted.push_back(zeros(predictedShape));
        predicted.push_back(zeros(predictedShape));
        predict(blank);
    }

    void predict(int piece) {
        std::vector<Ort::Value> inputs;
        inputs.push_back(single<int32_t>(piece, {1, 1}));
        inputs.push_back(single<int32_t>(1, {1}));
        for (auto &state : predicted)
            inputs.push_back(std::move(state));
        auto outputs = run(predictor, inputs);
        prediction = std::move(outputs[0]);
        predicted.clear();
        predicted.push_back(std::move(outputs[2]));
        predicted.push_back(std::move(outputs[3]));
    }

    // One window of sound, which is a little longer than the steps it adds.
    bool listen() {
        std::vector<float> sound(size_t(window) * bandCount);
        for (int i = 0; i < window; ++i)
            for (int band = 0; band < bandCount; ++band)
                sound[size_t(band) * window + i] = bands.frames()[i][band];
        bands.drop(shift);

        const std::array<int64_t, 3> shape{1, bandCount, window};
        std::vector<Ort::Value> inputs;
        inputs.push_back(Ort::Value::CreateTensor(memory, sound.data(), sound.size(), shape.data(), shape.size()));
        inputs.push_back(single<int64_t>(window, {1}));
        for (auto &state : encoded)
            inputs.push_back(std::move(state));
        auto outputs = run(encoder, inputs);
        encoded.clear();
        for (int i = 2; i < 5; ++i)
            encoded.push_back(std::move(outputs[i]));

        const auto size = outputs[0].GetTensorTypeAndShapeInfo().GetShape(); // 1, width, steps
        if (size.size() != 3 || size[1] != width)
            throw std::runtime_error("the speech model gave an answer of another size");
        const float *steps = outputs[0].GetTensorData<float>();
        bool more = false;
        std::vector<float> now(width);
        for (int64_t step = 0; step < size[2]; ++step) {
            for (int i = 0; i < width; ++i)
                now[i] = steps[i * size[2] + step];
            for (int said = 0; said < mostTokens; ++said) {
                const int piece = next(now);
                if (piece == blank)
                    break;
                write(pieces[piece]);
                predict(piece);
                more = true;
            }
        }
        return more;
    }

    int next(std::vector<float> &now) {
        const std::array<int64_t, 3> shape{1, width, 1};
        std::vector<Ort::Value> inputs;
        inputs.push_back(Ort::Value::CreateTensor(memory, now.data(), now.size(), shape.data(), shape.size()));
        inputs.push_back(std::move(prediction));
        auto outputs = run(joiner, inputs);
        prediction = std::move(inputs[1]);
        const float *scores = outputs[0].GetTensorData<float>();
        return int(std::max_element(scores, scores + blank + 1) - scores);
    }

    void write(const QString &piece) {
        if (piece.startsWith(QChar(0x2581)) || words.isEmpty()) {
            words << QString();
            ++total;
            if (words.size() > kept)
                words.removeFirst();
        }
        words.last() += piece.startsWith(QChar(0x2581)) ? piece.mid(1) : piece;
    }
};

Recogniser::Recogniser(const QString &folder) : m(std::make_unique<Model>(folder)) {}
Recogniser::~Recogniser() = default;

bool Recogniser::accept(const float *samples, int count) {
    m->bands.accept(samples, count);
    bool more = false;
    while (int(m->bands.frames().size()) >= m->window)
        more |= m->listen();
    return more;
}

const QStringList &Recogniser::words() const { return m->words; }
int Recogniser::total() const { return m->total; }
void Recogniser::reset() { m->reset(); }
