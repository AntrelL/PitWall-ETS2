#pragma once
// Updates from GitHub releases: check, download, verify, replace the running exe.
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

namespace pitwall {
// "0.4.10" is newer than "0.4.9".
bool isNewerVersion(const std::string& candidate, const std::string& current);

class Updater {
public:
    enum class Status { Idle, Checking, UpToDate, Available, Downloading, Ready, Failed };
    struct State { Status status = Status::Idle; std::string version, notes, error; };

    explicit Updater(std::filesystem::path workDir) : dir_(std::move(workDir)) {}
    ~Updater() { if (worker_.joinable()) worker_.join(); }

    void check();                 // both return at once, the work goes on in a thread
    void download();
    State state() const { std::lock_guard l(mutex_); return state_; }
    // True once after every change of the state.
    bool takeChange() { std::lock_guard l(mutex_); const bool c = changed_; changed_ = false; return c; }

    // Puts the downloaded file in place of this exe and starts it. Throws with a Russian message.
    void replaceAndRestart();
    // Removes what the previous update left behind.
    static void cleanUp();

private:
    void set(State s) { std::lock_guard l(mutex_); state_ = std::move(s); changed_ = true; }
    bool busy() const { const Status s = state().status; return s == Status::Checking || s == Status::Downloading; }
    void run(void (Updater::*job)());
    void doCheck();
    void doDownload();

    std::filesystem::path dir_;
    mutable std::mutex mutex_;
    State state_;
    bool changed_ = false, viaCli_ = false;
    std::string url_, sha256_;
    std::thread worker_;
};
}
