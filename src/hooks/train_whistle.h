// The Starflight Express's whistle, made to last (run_speed.cpp): its
// recording rewritten in place so that it can be held.
//
// The recording is 2.5 s of a chord that swells, drifts and dies away, and any
// stretch of it, however well blended, can be heard coming back. So only the
// start is kept, up to kBlendFrom. It blends into the same chord held still:
// one steady tone for each of its notes and overtones and the hiss under them,
// at the levels measured in the steady part of the recording. All of it fits a
// ring of 2 s exactly, so the loop has no seam.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

namespace dq9::whistle {

constexpr double kPi = 3.14159265358979323846;
constexpr int kRing = 65536;       // samples, a power of 2
constexpr int kLoopFrom = 16000;   // sample, a multiple of 8
constexpr int kBlend = 6000;       // samples of blending before it
constexpr int kBlendFrom = kLoopFrom - kBlend;
constexpr double kRate = 32728.0;

struct Level {
    double hz, level;
};
// The tones, by amplitude.
constexpr Level kTones[] = {
    {378, 3131},  {490, 3700},  {585, 9828},  {671, 4280},  {773, 3114},
    {870, 583},   {983, 739},   {1075, 998},  {1166, 1580}, {1354, 1203},
    {1476, 1674}, {1747, 1417}, {2011, 550},  {2343, 382},
};
// The hiss, by density: the amplitude a sample's worth of it has.
constexpr Level kHiss[] = {
    {60, 2},    {200, 4},   {300, 5},   {420, 14},  {560, 24},   {850, 22},
    {1250, 26}, {1500, 30}, {1800, 28}, {2200, 19}, {2700, 11},  {3300, 6.4},
    {4000, 3.3}, {5000, 2.1}, {6500, 1.05}, {8500, 0.8}, {16000, 0.7},
};

// The loop in the wave's header, in words (the first word is the ADPCM header).
constexpr uint32_t kLoopStart = kLoopFrom / 8 + 1;
constexpr uint32_t kLoopLength = kRing / 8;

// The DS's IMA ADPCM, as its sound hardware decodes it.
struct Adpcm {
    int value = 0, index = 0;
    static int Step(int index) {
        static const std::array<int, 89> steps = {
            7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37,
            41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157,
            173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
            598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707,
            1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
            5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635,
            13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
            32767};
        return steps[static_cast<size_t>(index)];
    }
    int After(int nibble) const {
        const int step = Step(index);
        int diff = step >> 3;
        if (nibble & 1) diff += step >> 2;
        if (nibble & 2) diff += step >> 1;
        if (nibble & 4) diff += step;
        return nibble & 8 ? std::max(-0x7FFF, value - diff)
                          : std::min(0x7FFF, value + diff);
    }
    void Take(int nibble) {
        static constexpr int kMove[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
        value = After(nibble);
        index = std::clamp(index + kMove[nibble & 7], 0, 88);
    }
    int Encode(double sample) {
        int best = 0;
        double error = 1e9;
        for (int n = 0; n < 16; ++n) {
            const double e = std::fabs(After(n) - sample);
            if (e < error) error = e, best = n;
        }
        Take(best);
        return best;
    }
};

inline double HissAt(double hz) {
    const Level* at = kHiss;
    const Level* const last = kHiss + std::size(kHiss) - 1;
    if (hz <= at->hz) return at->level;
    while (at != last && at[1].hz < hz) ++at;
    if (at == last) return last->level;
    const double part = std::log(hz / at->hz) / std::log(at[1].hz / at->hz);
    return at->level * std::pow(at[1].level / at->level, part);
}

// The sum of the waves in `x`, x[n] turning n times in the ring.
inline void Waves(std::vector<std::complex<double>>* x) {
    std::vector<std::complex<double>>& v = *x;
    const size_t n = v.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(v[i], v[j]);
    }
    std::vector<std::complex<double>> turn(n / 2);
    for (size_t i = 0; i < n / 2; ++i)
        turn[i] = std::polar(1.0, 2 * kPi * static_cast<double>(i) /
                                      static_cast<double>(n));
    for (size_t half = 1; half < n; half *= 2)
        for (size_t from = 0; from < n; from += 2 * half)
            for (size_t k = 0; k < half; ++k) {
                const auto a = v[from + k];
                const auto b = v[from + k + half] * turn[k * (n / 2 / half)];
                v[from + k] = a + b;
                v[from + k + half] = a - b;
            }
}

// The held chord. Each tone starts in step with `sound`, the recording, at
// kLoopFrom.
inline std::vector<double> Held(const std::vector<double>& sound) {
    std::vector<std::complex<double>> waves(kRing);
    uint32_t random = 0x2545F491u;
    for (int n = 1; n < kRing / 2; ++n) {
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        // Half the power of a real wave's is in its mirror image, left out.
        waves[static_cast<size_t>(n)] = std::polar(
            2.0 * HissAt(n * kRate / kRing), 2 * kPi * (random / 4294967296.0));
    }
    for (const Level& tone : kTones) {
        const double n = std::round(tone.hz * kRing / kRate);
        std::complex<double> heard = 0.0;
        for (int i = -kBlend; i < 0; ++i) {
            const double w = std::sin(kPi * (i + kBlend + 0.5) / kBlend);
            heard += w * w * sound[static_cast<size_t>(kLoopFrom + i)] *
                     std::polar(1.0, -2 * kPi * n * i / kRing);
        }
        waves[static_cast<size_t>(n)] += std::polar(tone.level, std::arg(heard));
    }
    Waves(&waves);
    std::vector<double> ring(kRing);
    for (size_t i = 0; i < ring.size(); ++i) ring[i] = waves[i].real();
    return ring;
}

// Rewrites the wave's data (its ADPCM header first), which must hold the
// recording: at least kLoopFrom + kRing samples.
inline bool Sustain(std::vector<uint8_t>* data) {
    const int count = static_cast<int>(data->size() - 4) * 2;
    if (data->size() < 4 || count < kLoopFrom + kRing) return false;
    const auto byte = [&](int sample) -> uint8_t& {
        return (*data)[4u + static_cast<size_t>(sample / 2)];
    };
    Adpcm state, at_blend;
    state.value = static_cast<int16_t>((*data)[0] | (*data)[1] << 8);
    state.index = std::min((*data)[2] & 0x7F, 88);
    std::vector<double> sound(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        if (i == kBlendFrom) at_blend = state;
        state.Take(i & 1 ? byte(i) >> 4 : byte(i) & 15);
        sound[static_cast<size_t>(i)] = state.value;
    }
    const std::vector<double> ring = Held(sound);

    state = at_blend;
    for (int i = kBlendFrom; i < kLoopFrom + kRing; ++i) {
        const int turn = (i - kLoopFrom + kRing) % kRing;
        double v = ring[static_cast<size_t>(turn)];
        if (i < kLoopFrom) {
            const double w =
                std::sin(kPi * (i - kBlendFrom + 0.5) / (2 * kBlend));
            v = w * w * v + (1.0 - w * w) * sound[static_cast<size_t>(i)];
        }
        const int nibble = state.Encode(v);
        uint8_t& b = byte(i);
        b = static_cast<uint8_t>(i & 1 ? (b & 0x0F) | nibble << 4
                                       : (b & 0xF0) | nibble);
    }
    return true;
}

}  // namespace dq9::whistle
