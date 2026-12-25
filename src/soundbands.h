#pragma once

#include <array>
#include <complex>
#include <deque>
#include <vector>

// What a speech model hears instead of sound: how strong each of 80 bands of
// pitch is, a hundred times a second. The numbers have to be the ones it was
// trained on, so every step here is NVIDIA NeMo's.
class SoundBands {
public:
    static constexpr int rate = 16000; // samples a second, from -1 to 1
    static constexpr int bands = 80;
    using Frame = std::array<float, bands>;

    SoundBands();
    void accept(const float *samples, int count);
    // The frames so far that haven't been dropped, oldest first.
    const std::deque<Frame> &frames() const { return m_frames; }
    void drop(int count);

private:
    static constexpr int window = 400, step = 160, size = 512;
    struct Band {
        int first = 0;
        std::vector<float> weights;
    };

    Frame measure(int start) const;
    void transform(std::array<std::complex<float>, size> &values) const;

    std::array<float, window> m_window;
    std::array<std::complex<float>, size / 2> m_turns;
    std::array<Band, bands> m_bands;
    // Where the next frame starts in m_samples. The first one starts before the sound.
    int m_start = step / 2 - window / 2;
    std::vector<float> m_samples;
    std::deque<Frame> m_frames;
};
