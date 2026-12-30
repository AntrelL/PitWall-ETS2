// Sound of the game through the tools of PulseAudio, which PipeWire answers too. Without them the radio makes the noise itself.
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include "game_sound.h"
#include "process.h"

namespace pitwall {
bool captureGame(const std::atomic<bool>& stop, const std::function<void()>& heard, const SoundSink& sink) {
    if (findProgram("pactl").empty() || findProgram("parec").empty()) return false;
    const int stream = gameStream(output({"env", "LC_ALL=C", "pactl", "list", "sink-inputs"}));
    if (stream < 0) return false;
    int p[2];
    if (pipe2(p, O_CLOEXEC)) return false;
    const pid_t pid = start({"parec", "--monitor-stream=" + std::to_string(stream), "--format=s16le", "--rate=" + std::to_string(kVoiceRate), "--channels=1", "--latency-msec=30", "--client-name=PitWall"}, p[1]);
    ::close(p[1]);
    bool ok = false, ended = !pid;
    std::vector<int16_t> out; std::string rest; char b[4096];
    while (!ended && !stop) {
        pollfd q{p[0], POLLIN, 0};
        if (poll(&q, 1, 100) <= 0) continue;
        const ssize_t n = read(p[0], b, sizeof b);
        if (n <= 0) { ended = true; break; }                             // the game has closed its stream
        if (!ok) { ok = true; heard(); }
        rest.append(b, size_t(n));
        out.resize(rest.size() / 2);
        std::copy_n(rest.data(), out.size() * 2, reinterpret_cast<char*>(out.data()));
        rest.erase(0, out.size() * 2);
        sink(out);
    }
    if (!ended) kill(pid, SIGTERM);                                      // the main loop collects it
    ::close(p[0]);
    return ok;
}
}
