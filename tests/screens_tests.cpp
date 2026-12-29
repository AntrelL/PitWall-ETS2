// The server for phones, driven through a real connection to this computer.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#ifdef _WIN32
#include <winsock2.h>
#define closeIt closesocket
#else
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define closeIt ::close
#endif
#include "screens.h"
using namespace pitwall;
static int failures = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

struct Phone {
    decltype(socket(0, 0, 0)) s; std::string got;
    explicit Phone(uint16_t port) : s(socket(AF_INET, SOCK_STREAM, 0)) { sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); CHECK(!connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a)); }
    ~Phone() { closeIt(s); }
    void say(const std::string& t) { ::send(s, t.data(), int(t.size()), 0); }
    void ask(const std::string& target) { say("GET " + target + " HTTP/1.1\r\nHost: x\r\n\r\n"); }
    // Runs the server until the text has come or the time is over.
    bool until(Screens& server, const std::string& text, int ms = 1500) {
        for (const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms); std::chrono::steady_clock::now() < end;) {
            server.poll();
            fd_set f; FD_ZERO(&f); FD_SET(s, &f); timeval t{0, 2000};
            if (select(int(s) + 1, &f, nullptr, nullptr, &t) > 0) { char b[4096]; const auto n = recv(s, b, sizeof b, 0); if (n > 0) got.append(b, size_t(n)); else return got.find(text) != std::string::npos; }
            if (got.find(text) != std::string::npos) return true;
        }
        return false;
    }
};
int main() {
    Screens s(0, "ABCD-EFGH-JKLM", true, "<p>page</p>");
    std::vector<Screens::Hello> seen; int closed = 0;
    s.onOpen = [&](const Screens::Hello& h) { seen.push_back(h); s.send(h.id, "{\"layout\":1}"); };
    s.onClose = [&] { ++closed; };
    { Phone p(s.port()); p.ask("/?k=ABCD-EFGH-JKLM"); CHECK(p.until(s, "<p>page</p>") && p.got.starts_with("HTTP/1.1 200")); }
    for (const char* t : {"/", "/?k=ABCD-EFGH-JKLX", "/?k=ABCD", "/events?id=a1&w=800&h=400"}) { Phone p(s.port()); p.ask(t); CHECK(p.until(s, "403 Forbidden")); }
    { Phone p(s.port()); p.say("POST /?k=ABCD-EFGH-JKLM HTTP/1.1\r\n\r\n"); CHECK(p.until(s, "405")); }
    { Phone p(s.port()); p.ask("/x?k=ABCD-EFGH-JKLM"); CHECK(p.until(s, "404")); }
    for (const char* t : {"id=&w=800&h=400", "id=../a&w=800&h=400", "id=a&w=0&h=400", "id=a&w=99999999999&h=400", "id=a"}) { Phone p(s.port()); p.ask(std::string("/events?k=ABCD-EFGH-JKLM&") + t); CHECK(p.until(s, "400")); }
    { Phone p(s.port()); p.say(std::string(20000, 'x')); CHECK(!p.until(s, "HTTP", 200)); }
    CHECK(seen.empty() && !s.active());
    {
        Phone p(s.port()); p.ask("/events?k=ABCD-EFGH-JKLM&id=a1&w=800&h=400&name=%D0%9F+1");
        CHECK(p.until(s, "data: {\"layout\":1}\n\n") && p.got.find("text/event-stream") != std::string::npos);
        CHECK(seen.size() == 1 && seen[0].name == "\xD0\x9F 1" && seen[0].w == 800 && s.active() && s.online("a1") && !s.online("b"));
        s.live("{\"v\":7}"); CHECK(p.until(s, "{\"v\":7}")); s.send("b", "{\"other\":1}"); CHECK(!p.until(s, "other", 100));
        // A device that stops reading loses frames, not the program its memory.
        const std::string big(3000, 'z'); for (int i = 0; i < 20000; ++i) s.live(big); s.poll(); CHECK(s.online("a1"));
        Phone again(s.port()); again.ask("/events?k=ABCD-EFGH-JKLM&id=a1&w=400&h=800"); CHECK(again.until(s, "layout")); CHECK(seen.size() == 2 && s.online("a1"));
        s.poll(); CHECK(closed == 1);
    }
    for (int i = 0; i < 100 && s.active(); ++i) { s.live("{}"); s.poll(); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
    CHECK(!s.active() && closed == 2);
    bool busy = false; try { Screens other(s.port(), "x", true, ""); } catch (const std::exception&) { busy = true; } CHECK(busy);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
