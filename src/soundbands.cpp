#include "soundbands.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr double pi = 3.14159265358979323846;

// Slaney's scale of pitch: even steps up to 1000 Hz, and even ratios above.
double melOf(double hertz) {
    return hertz < 1000 ? hertz * 3 / 200 : 15 + std::log(hertz / 1000) * 27 / std::log(6.4);
}
double hertzOf(double mel) {
    return mel < 15 ? mel * 200 / 3 : 1000 * std::exp((mel - 15) * std::log(6.4) / 27);
}

} // namespace

SoundBands::SoundBands() {
    for (int i = 0; i < window; ++i)
        m_window[i] = float(.5 - .5 * std::cos(2 * pi * i / window));
    for (int i = 0; i < size / 2; ++i)
        m_turns[i] = std::complex<float>(std::polar(1.0, -2 * pi * i / size));

    // Triangles that overlap by half, each with the same area.
    const double top = melOf(rate / 2.0) / (bands + 1);
    for (int band = 0; band < bands; ++band) {
        const double low = hertzOf(band * top), middle = hertzOf((band + 1) * top), high = hertzOf((band + 2) * top);
        for (int i = 0; i <= size / 2; ++i) {
            const double hertz = double(rate) / size * i;
            if (hertz <= low || hertz >= high)
                continue;
            if (m_bands[band].weights.empty())
                m_bands[band].first = i;
            const double share = hertz <= middle ? (hertz - low) / (middle - low) : (high - hertz) / (high - middle);
            m_bands[band].weights.push_back(float(share * 2 / (high - low)));
        }
    }
}

void SoundBands::accept(const float *samples, int count) {
    m_samples.insert(m_samples.end(), samples, samples + count);
    while (m_start + window <= int(m_samples.size())) {
        m_frames.push_back(measure(m_start));
        m_start += step;
    }
    if (m_start > 0) {
        m_samples.erase(m_samples.begin(), m_samples.begin() + m_start);
        m_start = 0;
    }
}

void SoundBands::drop(int count) {
    m_frames.erase(m_frames.begin(), m_frames.begin() + std::min(count, int(m_frames.size())));
}

SoundBands::Frame SoundBands::measure(int start) const {
    // Before the sound begins it is mirrored.
    auto sample = [&](int i) { return m_samples[i < 0 ? -i - 1 : i]; };
    std::array<std::complex<float>, size> values{};
    for (int i = 0; i < window; ++i) {
        const float before = sample(start + std::max(0, i - 1));
        values[i] = (sample(start + i) - .97f * before) * m_window[i];
    }
    transform(values);

    Frame frame;
    for (int band = 0; band < bands; ++band) {
        float sum = 0;
        for (size_t i = 0; i < m_bands[band].weights.size(); ++i)
            sum += std::norm(values[m_bands[band].first + i]) * m_bands[band].weights[i];
        frame[band] = std::log(sum + 0x1p-24f);
    }
    return frame;
}

// The fast Fourier transform, in place.
void SoundBands::transform(std::array<std::complex<float>, size> &values) const {
    for (int i = 1, j = 0; i < size; ++i) {
        int bit = size >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(values[i], values[j]);
    }
    for (int length = 2; length <= size; length *= 2) {
        for (int from = 0; from < size; from += length) {
            for (int i = 0; i < length / 2; ++i) {
                const auto even = values[from + i], odd = values[from + i + length / 2] * m_turns[i * (size / length)];
                values[from + i] = even + odd;
                values[from + i + length / 2] = even - odd;
            }
        }
    }
}
