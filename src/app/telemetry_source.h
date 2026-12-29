#pragma once
#include <chrono>
#include <string>
#include <vector>
#include "telemetry_protocol.h"

namespace pitwall {

enum class Connection { Offline, Waiting, Paused, Live, WrongVersion };

// Reads what the plugin publishes. Opens and reopens the shared memory by itself.
class ShmSource {
public:
    ~ShmSource() { close(); }
    // Appends motion samples that arrived since the previous call.
    Connection poll(std::vector<MotionSample>& out, Snapshot& snapshot);
private:
    bool open();
    void close();
    void* mapping_ = nullptr;
    const SharedBlock* block_ = nullptr;
    uint64_t session_ = 0, read_ = 0;
    // Clocks of the two systems cannot be compared, so on Linux a block that stops changing is a game that is gone.
    [[maybe_unused]] uint64_t lastMs_ = 0;
    std::chrono::steady_clock::time_point changed_{};
    [[maybe_unused]] bool alive_ = false;
public:
    std::vector<std::string> files;        // Linux: where to look besides the memory file system
};
}
