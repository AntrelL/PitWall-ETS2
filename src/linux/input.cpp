// Talk button. Wheels and gamepads: /dev/input/js*, readable by the logged-in user. Keys: the X server is asked which keys are down.
// Under Wayland that is XWayland, which knows the keys while an X11 window has the focus, and the game under Proton is one.
#include "input.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <linux/joystick.h>
#include <map>
#include <poll.h>
#include <set>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace pitwall::input {
namespace {
struct Pad { int fd = -1; uint32_t down = 0; };
Pad g_pads[16];
std::set<std::string> g_before;

uint32_t pad(unsigned n) {
    Pad& p = g_pads[n];
    if (p.fd < 0) return 0;
    js_event e;
    ssize_t r;
    while ((r = read(p.fd, &e, sizeof e)) == sizeof e) if ((e.type & ~JS_EVENT_INIT) == JS_EVENT_BUTTON && e.number < 32) p.down = e.value ? p.down | 1u << e.number : p.down & ~(1u << e.number);
    if (r == 0 || (r < 0 && errno != EAGAIN)) { ::close(p.fd); p = {}; }        // unplugged
    return p.down;
}
void openPads() { for (int n = 0; n < 16; ++n) if (g_pads[n].fd < 0) g_pads[n].fd = open(("/dev/input/js" + std::to_string(n)).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC); }

// The few bytes of the X11 protocol needed here; a static program cannot load libX11.
class Keys {
public:
    const uint8_t* state() {                             // 32 bytes, a bit for every key code; null without an X server
        if (fd_ < 0 && !connect()) return nullptr;
        const uint8_t ask[4] = {44, 0, 1, 0};            // QueryKeymap
        uint8_t answer[40];
        do { if (::send(fd_, ask, 4, MSG_NOSIGNAL) != 4 || !get(answer, 32)) { drop(); return nullptr; }
             if (answer[0] == 1 && !get(answer + 32, 8)) { drop(); return nullptr; } } while (answer[0] != 1);
        std::memcpy(down_, answer + 8, 32);
        return down_;
    }
private:
    void drop() { if (fd_ >= 0) ::close(fd_); fd_ = -1; }
    bool get(void* p, size_t n) {
        for (auto* b = static_cast<uint8_t*>(p); n;) {
            pollfd w{fd_, POLLIN, 0};
            if (::poll(&w, 1, 200) <= 0) return false;
            const ssize_t r = recv(fd_, b, n, 0);
            if (r <= 0) return false;
            b += r; n -= size_t(r);
        }
        return true;
    }
    static std::string cookie(const std::string& display) {
        const char* own = std::getenv("XAUTHORITY"); const char* home = std::getenv("HOME");
        std::ifstream f(own ? std::string(own) : std::string(home ? home : "") + "/.Xauthority", std::ios::binary);
        const std::string d{std::istreambuf_iterator<char>(f), {}};
        std::string any;
        for (size_t p = 0; p + 2 <= d.size();) {
            std::string part[4]; p += 2;
            for (std::string& s : part) { if (p + 2 > d.size()) return any; const size_t n = size_t(uint8_t(d[p])) << 8 | uint8_t(d[p + 1]); if (p + 2 + n > d.size()) return any; s = d.substr(p + 2, n); p += 2 + n; }
            if (part[2] != "MIT-MAGIC-COOKIE-1") continue;   // address, display, name, data
            if (part[1] == display) return part[3];
            if (any.empty()) any = part[3];
        }
        return any;
    }
    bool connect() {
        const time_t now = time(nullptr);
        if (now - tried_ < 3) return false;
        tried_ = now;
        const char* env = std::getenv("DISPLAY");
        if (!env || env[0] != ':') return false;
        const std::string number(env + 1, strcspn(env + 1, "."));
        fd_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        sockaddr_un a{}; a.sun_family = AF_UNIX; std::snprintf(a.sun_path, sizeof a.sun_path, "/tmp/.X11-unix/X%s", number.c_str());
        if (::connect(fd_, reinterpret_cast<sockaddr*>(&a), sizeof a)) { drop(); return false; }
        const std::string key = cookie(number), name = key.empty() ? "" : "MIT-MAGIC-COOKIE-1";
        std::string m{'l', 0, 11, 0, 0, 0, char(name.size()), 0, char(key.size()), 0, 0, 0};
        for (const std::string& s : {name, key}) { m += s; while (m.size() % 4) m += '\0'; }
        uint8_t head[8];
        if (::send(fd_, m.data(), m.size(), MSG_NOSIGNAL) != ssize_t(m.size()) || !get(head, 8) || head[0] != 1) { drop(); return false; }
        std::string rest((size_t(head[7]) << 8 | head[6]) * 4, '\0');
        if (!get(rest.data(), rest.size())) { drop(); return false; }
        return true;
    }
    int fd_ = -1;
    time_t tried_ = 0;
    uint8_t down_[32]{};
} g_keys;

std::set<std::string> pressed() {
    std::set<std::string> now;
    if (const uint8_t* k = g_keys.state()) for (int i = 8; i < 256; ++i) if (k[i / 8] >> (i % 8) & 1) now.insert(i == 9 ? "key:27" : "x11:" + std::to_string(i));   // Esc cancels
    for (unsigned d = 0; d < 16; ++d) for (uint32_t b = 0, on = pad(d); b < 32; ++b) if (on >> b & 1) now.insert("joy:" + std::to_string(d) + ":" + std::to_string(b));
    return now;
}
}

bool held(const std::string& button) {
    unsigned a = 0, b = 0;
    if (std::sscanf(button.c_str(), "x11:%u", &a) == 1) { const uint8_t* k = a < 256 ? g_keys.state() : nullptr; return k && (k[a / 8] >> (a % 8) & 1); }
    if (std::sscanf(button.c_str(), "joy:%u:%u", &a, &b) != 2 || a > 15 || b > 31) return false;
    static time_t tried = 0;
    if (const time_t now = time(nullptr); g_pads[a].fd < 0 && now - tried > 2) { tried = now; openPads(); }
    return pad(a) >> b & 1;
}
void startLearning() { openPads(); g_before = pressed(); }
std::string learn() {
    const auto now = pressed();
    for (const std::string& b : now) if (!g_before.contains(b)) return b;
    g_before = now;
    return "";
}
std::string name(const std::string& button) {
    unsigned a = 0, b = 0;
    if (std::sscanf(button.c_str(), "joy:%u:%u", &a, &b) == 2) return "Joystick " + std::to_string(a + 1) + ", " + std::to_string(b + 1);
    if (std::sscanf(button.c_str(), "x11:%u", &a) != 1) return "";
    static const std::map<unsigned, std::string> names{{105, "Right Ctrl"}, {37, "Left Ctrl"}, {50, "Left Shift"}, {62, "Right Shift"}, {64, "Left Alt"}, {108, "Right Alt"}, {65, "Space"}, {23, "Tab"}, {66, "Caps Lock"}, {36, "Enter"}, {22, "Backspace"},
        {118, "Insert"}, {119, "Delete"}, {110, "Home"}, {115, "End"}, {112, "Page Up"}, {117, "Page Down"}, {111, "Up"}, {116, "Down"}, {113, "Left"}, {114, "Right"}, {104, "Num Enter"}, {95, "F11"}, {96, "F12"}, {127, "Pause"}, {78, "Scroll Lock"}, {49, "`"}};
    if (const auto it = names.find(a); it != names.end()) return it->second;
    if (a >= 67 && a <= 76) return "F" + std::to_string(a - 66);
    if (a >= 10 && a <= 19) return std::to_string((a - 9) % 10);
    for (const auto& [first, row] : std::map<unsigned, std::string>{{24, "QWERTYUIOP[]"}, {38, "ASDFGHJKL;'"}, {52, "ZXCVBNM,./"}}) if (a >= first && a < first + row.size()) return std::string(1, row[a - first]);
    return "Key " + std::to_string(a);
}
}
