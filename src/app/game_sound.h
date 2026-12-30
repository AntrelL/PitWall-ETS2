#pragma once
// The sound of the running game for the microphone in the car: only the game, so the radio itself does not get in.
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>
#include "sound.h"

namespace pitwall {

using SoundSink = std::function<void(const std::vector<int16_t>&)>;     // 8 kHz, one channel

// Hears the game until it ends or stop is set. False: the game does not run, makes no sound, or the system cannot do it.
// "heard" is called when the capture works. Windows: src/app/sound_capture.cpp, Linux: src/linux/sound_capture.cpp.
bool captureGame(const std::atomic<bool>& stop, const std::function<void()>& heard, const SoundSink& sink);
#ifdef _WIN32
bool captureProcess(unsigned long process, const std::atomic<bool>& stop, const std::function<void()>& heard, const SoundSink& sink);
#endif

class GameSound {
public:
    ~GameSound() { open(false); }
    void open(bool on);                                                  // waits for the game and listens while on
    void pass(bool on);                                                  // the sound is kept only while the driver talks
    bool working() const { return working_; }
    std::vector<int16_t> take();                                         // what has come since the last call
private:
    std::thread worker_;
    std::atomic<bool> stop_{false}, working_{false}, pass_{false};
    std::mutex mutex_;
    std::vector<int16_t> data_;
};
}
