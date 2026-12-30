#include "game_sound.h"
#include <chrono>

namespace pitwall {

void GameSound::open(bool on) {
    if (on == worker_.joinable()) return;
    if (!on) { stop_ = true; worker_.join(); stop_ = false; working_ = false; pass(false); return; }
    worker_ = std::thread([this] {
        while (!stop_) {
            captureGame(stop_, [this] { working_ = true; }, [this](const std::vector<int16_t>& s) {
                if (!pass_) return;
                std::lock_guard l(mutex_);
                if (data_.size() < size_t(kVoiceRate)) data_.insert(data_.end(), s.begin(), s.end());       // nobody takes it: a second is enough
            });
            working_ = false;
            for (int i = 0; i < 20 && !stop_; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));   // the game may start later
        }
    });
}

void GameSound::pass(bool on) { std::lock_guard l(mutex_); pass_ = on; data_.clear(); }
std::vector<int16_t> GameSound::take() { std::lock_guard l(mutex_); return std::exchange(data_, {}); }
}
