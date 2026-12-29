#include "screens.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <algorithm>
#include <chrono>
#include <map>
#include <stdexcept>

namespace pitwall {
namespace {
using Clock = std::chrono::steady_clock;
constexpr size_t kClients = 24, kHead = 8 * 1024, kQueue = 256 * 1024;
constexpr auto kPatience = std::chrono::seconds(10), kPing = std::chrono::seconds(5);

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket kNone = INVALID_SOCKET;
void startSockets() { static const int once = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d); }(); (void)once; }
void closeSocket(Socket s) { closesocket(s); }
void nonBlocking(Socket s) { u_long on = 1; ioctlsocket(s, FIONBIO, &on); }
bool wouldBlock() { return WSAGetLastError() == WSAEWOULDBLOCK; }
#else
using Socket = int;
constexpr Socket kNone = -1;
void startSockets() { static const auto once = std::signal(SIGPIPE, SIG_IGN); (void)once; }
void closeSocket(Socket s) { ::close(s); }
void nonBlocking(Socket s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK); fcntl(s, F_SETFD, FD_CLOEXEC); }
bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
#endif
void option(Socket s, int level, int name, int value) { setsockopt(s, level, name, reinterpret_cast<const char*>(&value), sizeof value); }

std::string decoded(const std::string& s) {                                  // %D0%9F, plus is a space
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        const auto hex = [&](size_t k) { const char c = k < s.size() ? s[k] : 'x'; return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
        if (s[i] == '%' && hex(i + 1) >= 0 && hex(i + 2) >= 0) { out += char(hex(i + 1) * 16 + hex(i + 2)); i += 2; } else out += s[i] == '+' ? ' ' : s[i];
    }
    return out;
}
int whole(const std::string& s) { return s.empty() || s.size() > 5 || s.find_first_not_of("0123456789") != std::string::npos ? 0 : std::stoi(s); }
bool equal(const std::string& a, const std::string& b) {                     // takes the same time wherever they differ
    if (a.size() != b.size()) return false;
    unsigned char d = 0;
    for (size_t i = 0; i < a.size(); ++i) d |= static_cast<unsigned char>(a[i] ^ b[i]);
    return !d;
}
}

struct Screens::Client {
    Socket socket;
    std::string in, out;
    Clock::time_point since = Clock::now(), wrote = since;
    bool stream = false, last = false, dead = false;
    Hello hello;
};

Screens::Screens(uint16_t port, std::string key, bool onlyThisPc, std::string page) : key_(std::move(key)), page_(std::move(page)) {
    startSockets();
    const Socket s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
#ifdef _WIN32
    option(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1);
#else
    option(s, SOL_SOCKET, SO_REUSEADDR, 1);
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(onlyThisPc ? INADDR_LOOPBACK : INADDR_ANY);
    if (s == kNone || bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) || listen(s, 8)) {
        if (s != kNone) closeSocket(s);
        throw std::runtime_error("Порт " + std::to_string(port) + " занят другой программой");
    }
    nonBlocking(s);
    socklen_t n = sizeof a; getsockname(s, reinterpret_cast<sockaddr*>(&a), &n);
    port_ = ntohs(a.sin_port); socket_ = uintptr_t(s);
}
Screens::~Screens() { for (const auto& c : clients_) closeSocket(c->socket); closeSocket(Socket(socket_)); }

bool Screens::active() const { return std::any_of(clients_.begin(), clients_.end(), [](const auto& c) { return c->stream && !c->dead; }); }
bool Screens::online(const std::string& id) const { return std::any_of(clients_.begin(), clients_.end(), [&](const auto& c) { return c->stream && !c->dead && c->hello.id == id; }); }

void Screens::poll() {
    for (Socket s; clients_.size() < kClients && (s = ::accept(Socket(socket_), nullptr, nullptr)) != kNone;) {
        nonBlocking(s);
        option(s, IPPROTO_TCP, TCP_NODELAY, 1);
        auto c = std::make_unique<Client>(); c->socket = s;
        clients_.push_back(std::move(c));
    }
    const auto now = Clock::now();
    for (size_t i = 0; i < clients_.size(); ++i) {                           // a greeting may add no clients, but keep the index anyway
        Client& c = *clients_[i];
        read(c);
        // A comment now and then shows whether the device is still there.
        if (c.stream && c.out.empty() && now - c.wrote > kPing) c.out = ":\n\n";
        if (!c.dead) write(c);
        if (c.stream ? !c.out.empty() && now - c.wrote > kPatience * 2 : now - c.since > kPatience) c.dead = true;
    }
    bool gone = false;
    std::erase_if(clients_, [&](const auto& c) { if (!c->dead) return false; gone |= c->stream; closeSocket(c->socket); return true; });
    if (gone && onClose) onClose();
}

void Screens::read(Client& c) {
    char b[4096];
    for (int i = 0; i < 16 && !c.dead; ++i) {
        const auto n = recv(c.socket, b, sizeof b, 0);
        if (n > 0) { if (!c.stream && !c.last) c.in.append(b, size_t(n)); if (c.in.size() > kHead) c.dead = true; continue; }
        if (n == 0 || !wouldBlock()) c.dead = true;
        break;
    }
    if (!c.dead && !c.stream && !c.last) request(c);
}

void Screens::request(Client& c) {
    if (c.in.find("\r\n\r\n") == std::string::npos) return;
    const std::string line = c.in.substr(0, c.in.find("\r\n"));
    c.in.clear();
    const auto answer = [&](const char* status, const char* type, const std::string& body) {
        c.out = std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) +
                "\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nConnection: close\r\n\r\n" + body;
        c.last = true;
    };
    const size_t end = line.find(' ', 4);
    if (!line.starts_with("GET ") || end == std::string::npos) return answer("405 Method Not Allowed", "text/plain", "");
    const std::string target = line.substr(4, end - 4), path = target.substr(0, target.find('?'));
    std::map<std::string, std::string> query;
    if (const size_t q = target.find('?'); q != std::string::npos)
        for (size_t p = q + 1; p <= target.size();) {
            const size_t e = std::min(target.find('&', p), target.size()), s = target.find('=', p);
            if (s != std::string::npos && s < e) query[target.substr(p, s - p)] = decoded(target.substr(s + 1, e - s - 1));
            p = e + 1;
        }
    if (path == "/favicon.ico") return answer("204 No Content", "image/x-icon", "");
    if (!equal(query["k"], key_)) return answer("403 Forbidden", "text/plain; charset=utf-8", "PitWall: this address is out of date, scan the code again.");
    if (path == "/") return answer("200 OK", "text/html; charset=utf-8", page_);
    if (path != "/events") return answer("404 Not Found", "text/plain", "");
    Hello h{query["id"], query["name"].substr(0, 60), whole(query["w"]), whole(query["h"])};
    if (h.id.empty() || h.id.size() > 32 || h.id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") != std::string::npos || h.w < 50 || h.h < 50) return answer("400 Bad Request", "text/plain", "");
    for (const auto& o : clients_) if (o.get() != &c && o->stream && o->hello.id == h.id) o->dead = true;      // the same device again, for example turned round
    c.out = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\n\r\nretry: 1000\n\n";
    c.stream = true; c.hello = h; c.wrote = Clock::now();
    if (onOpen) onOpen(h);
}

void Screens::write(Client& c) {
    while (!c.out.empty()) {
        const auto n = ::send(c.socket, c.out.data(), int(std::min<size_t>(c.out.size(), 64 * 1024)), 0);
        if (n > 0) { c.out.erase(0, size_t(n)); c.wrote = Clock::now(); continue; }
        if (wouldBlock()) return;
        c.dead = true; return;
    }
    if (c.last) c.dead = true;
}

void Screens::send(const std::string& id, const std::string& json) {
    for (const auto& c : clients_) if (c->stream && !c->dead && (id.empty() || c->hello.id == id)) {
        c->out += "data: " + json + "\n\n";
        if (c->out.size() > kQueue) c->dead = true; else write(*c);
    }
}
void Screens::live(const std::string& json) {
    for (const auto& c : clients_) if (c->stream && !c->dead && c->out.empty()) { c->out = "data: " + json + "\n\n"; write(*c); }
}
}
