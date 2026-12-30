#pragma once
// Sound of the game for the radio: conversion to the rate of the voice, and finding the stream of the game on Linux.
#include <cstdint>
#include <string>
#include <vector>

namespace pitwall {

constexpr int kVoiceRate = 8000;                      // Hz

// 48 kHz to 8 kHz, one channel. Everything above the band of the radio is removed first, otherwise it would fold into the voice.
class Decimator {
public:
    static constexpr int kFactor = 6;
    Decimator();
    void add(const float* mono, size_t n, std::vector<int16_t>& out);
private:
    static constexpr int kTaps = 96;
    float taps_[kTaps], past_[kTaps] = {};
    int at_ = 0, wait_ = 0;
};

// Number of the stream of the game in the answer of "pactl list sink-inputs", -1 when it makes no sound.
int gameStream(const std::string& pactl);
}
