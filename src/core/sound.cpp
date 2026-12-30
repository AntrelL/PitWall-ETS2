#include "sound.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace pitwall {

Decimator::Decimator() {
    // A windowed sinc (Blackman) that ends at 3.4 kHz; 60 dB down before 4.6 kHz, which folds to 3.4 kHz.
    double sum = 0;
    constexpr double pi = 3.14159265358979323846, cut = 3400.0 / (kVoiceRate * kFactor);
    for (int i = 0; i < kTaps; ++i) {
        const double x = i - (kTaps - 1) / 2.0, w = 0.42 - 0.5 * std::cos(2 * pi * i / (kTaps - 1)) + 0.08 * std::cos(4 * pi * i / (kTaps - 1));
        const double v = std::sin(2 * pi * cut * x) / (pi * x) * w;          // x is never 0: the number of taps is even
        taps_[i] = float(v); sum += v;
    }
    for (float& t : taps_) t = float(t / sum);
}

void Decimator::add(const float* mono, size_t n, std::vector<int16_t>& out) {
    for (size_t i = 0; i < n; ++i) {
        past_[at_] = mono[i]; at_ = (at_ + 1) % kTaps;
        if (++wait_ < kFactor) continue;
        wait_ = 0;
        float s = 0;
        for (int k = 0; k < kTaps; ++k) s += taps_[k] * past_[(at_ + k) % kTaps];
        out.push_back(int16_t(std::lround(std::clamp(s, -1.0f, 1.0f) * 32767)));
    }
}

int gameStream(const std::string& text) {
    int stream = -1;
    for (size_t a = 0; a < text.size();) {
        size_t b = text.find('\n', a); if (b == std::string::npos) b = text.size();
        std::string line = text.substr(a, b - a); a = b + 1;
        for (char& c : line) if (c >= 'A' && c <= 'Z') c = char(c + 32);
        // A block begins without an indent: "Sink Input #42". The name of the program is in its properties: the game itself or Wine tells it.
        if (line.starts_with("sink input #")) stream = std::atoi(line.c_str() + 12);
        else if (stream >= 0 && line.find("eurotrucks2") != std::string::npos && line.find(" = \"") != std::string::npos) return stream;
    }
    return -1;
}
}
