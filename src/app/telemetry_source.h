#pragma once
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
};
}
