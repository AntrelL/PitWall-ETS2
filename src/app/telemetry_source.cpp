#include "telemetry_source.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstring>

namespace pitwall {

bool ShmSource::open() {
    if (block_) return true;
    mapping_ = OpenFileMappingA(FILE_MAP_READ, FALSE, kSharedMemoryName);
    if (!mapping_) return false;
    block_ = static_cast<const SharedBlock*>(MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0));
    if (!block_) { close(); return false; }
    session_ = 0;
    return true;
}

void ShmSource::close() {
    if (block_) { UnmapViewOfFile(block_); block_ = nullptr; }
    if (mapping_) { CloseHandle(mapping_); mapping_ = nullptr; }
}

Connection ShmSource::poll(std::vector<MotionSample>& out, Snapshot& snapshot) {
    if (!open()) return Connection::Offline;
    // An old plugin (protocol 1-2) keeps its version in the first field and has no magic.
    if (block_->magic != kProtocolMagic) {
        const bool old = block_->magic == 1 || block_->magic == 2;
        close();
        return old ? Connection::WrongVersion : Connection::Offline;
    }
    if (block_->version != kProtocolVersion || block_->blockSize != sizeof(SharedBlock)) { close(); return Connection::WrongVersion; }
    if (block_->session != session_) { session_ = block_->session; read_ = 0; }

    bool ok = false;
    for (int attempt = 0; attempt < 100 && !ok; ++attempt) {
        const uint32_t before = block_->seq.load(std::memory_order_acquire);
        if (before & 1) { YieldProcessor(); continue; }
        std::memcpy(&snapshot, &block_->snapshot, sizeof snapshot);
        std::atomic_thread_fence(std::memory_order_acquire);
        ok = block_->seq.load(std::memory_order_relaxed) == before;
    }
    if (!ok || snapshot.updatedMs == 0) return Connection::Waiting;
    // The game process died without a clean shutdown while we still hold the memory.
    if (GetTickCount64() - snapshot.updatedMs > 5000) { close(); return Connection::Offline; }

    const uint64_t count = block_->ringCount.load(std::memory_order_acquire);
    if (count < read_) read_ = 0;
    constexpr uint64_t margin = 64;       // the writer may be overwriting the oldest slots
    if (count - read_ > kRingCapacity - margin) read_ = count - (kRingCapacity - margin);
    const size_t first = out.size();
    const uint64_t from = read_;
    for (; read_ < count; ++read_) out.push_back(block_->ring[read_ % kRingCapacity]);
    std::atomic_thread_fence(std::memory_order_acquire);
    // Drop whatever could have been overwritten while we were copying.
    const uint64_t now = block_->ringCount.load(std::memory_order_relaxed);
    if (now >= kRingCapacity && now - kRingCapacity + 1 > from) {
        const uint64_t bad = std::min<uint64_t>(now - kRingCapacity + 1 - from, count - from);
        out.erase(out.begin() + first, out.begin() + first + static_cast<ptrdiff_t>(bad));
    }
    if (snapshot.paused) return Connection::Paused;
    return snapshot.hasPlacement ? Connection::Live : Connection::Waiting;
}
}
