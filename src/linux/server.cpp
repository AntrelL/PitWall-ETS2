#include "server.h"
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdexcept>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

namespace pitwall {
static constexpr size_t kLargest = 64 * 1024 * 1024, kSlow = 32 * 1024 * 1024;

// Only for the WebSocket greeting, which prescribes SHA-1.
static std::string sha1(std::string m) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    const uint64_t bits = m.size() * 8;
    m += char(0x80);
    while (m.size() % 64 != 56) m += '\0';
    for (int i = 7; i >= 0; --i) m += char(bits >> (i * 8));
    const auto rol = [](uint32_t v, int n) { return v << n | v >> (32 - n); };
    for (size_t p = 0; p < m.size(); p += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i) w[i] = uint32_t(uint8_t(m[p + i * 4])) << 24 | uint32_t(uint8_t(m[p + i * 4 + 1])) << 16 | uint32_t(uint8_t(m[p + i * 4 + 2])) << 8 | uint8_t(m[p + i * 4 + 3]);
        for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            const uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d : i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d;
            const uint32_t k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6;
            const uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    std::string out;
    for (const uint32_t v : h) for (int i = 3; i >= 0; --i) out += char(v >> (i * 8));
    return out;
}
static std::string base64(const std::string& d) {
    static constexpr char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < d.size(); i += 3) {
        const uint32_t v = uint32_t(uint8_t(d[i])) << 16 | (i + 1 < d.size() ? uint32_t(uint8_t(d[i + 1])) << 8 : 0) | (i + 2 < d.size() ? uint8_t(d[i + 2]) : 0);
        out += abc[v >> 18]; out += abc[v >> 12 & 63]; out += i + 1 < d.size() ? abc[v >> 6 & 63] : '='; out += i + 2 < d.size() ? abc[v & 63] : '=';
    }
    return out;
}

Server::Server(uint16_t port, std::string key) : key_(std::move(key)) {
    for (uint16_t p = port; p < port + 20; ++p) {
        fd_ = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        const int on = 1; setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(p); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (!bind(fd_, reinterpret_cast<sockaddr*>(&a), sizeof a) && !listen(fd_, 16)) { port_ = p; return; }
        ::close(fd_); fd_ = -1;
    }
    throw std::runtime_error("No free port for the interface");
}
Server::~Server() { for (auto& [fd, c] : clients_) ::close(fd); if (fd_ >= 0) ::close(fd_); }
std::string Server::address(const std::string& query) const { return "http://127.0.0.1:" + std::to_string(port_) + "/?k=" + key_ + (query.empty() ? "" : "&" + query); }

void Server::poll(int waitMs) {
    std::vector<pollfd> p{{fd_, POLLIN, 0}};
    for (const auto& [fd, c] : clients_) p.push_back({fd, short(POLLIN | (c->out.empty() ? 0 : POLLOUT)), 0});
    if (::poll(p.data(), p.size(), waitMs) < 0) return;
    for (size_t i = 1; i < p.size(); ++i) {
        const auto it = clients_.find(p[i].fd);
        if (it == clients_.end()) continue;
        if (p[i].revents & (POLLIN | POLLHUP | POLLERR)) read(*it->second);
        if (!it->second->dead) write(*it->second);
    }
    if (p[0].revents & POLLIN) for (int fd; clients_.size() < 64 && (fd = accept4(fd_, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK)) >= 0;) {
        const int on = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
        auto c = std::make_unique<Client>(); c->fd = fd; clients_[fd] = std::move(c);
    }
    std::vector<int> gone;
    for (auto it = clients_.begin(); it != clients_.end();) {
        if (!it->second->dead) { ++it; continue; }
        if (it->second->socket) gone.push_back(it->second->window);
        ::close(it->first); it = clients_.erase(it);
    }
    for (const int w : gone) onClose(w);
}

void Server::read(Client& c) {
    char b[64 * 1024];
    for (;;) {
        const ssize_t n = recv(c.fd, b, sizeof b, 0);
        if (n > 0) { c.in.append(b, size_t(n)); if (c.in.size() > kLargest) { c.dead = true; return; } continue; }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        if (n < 0 && errno == EINTR) continue;
        c.dead = true; break;
    }
    if (c.socket) frames(c); else request(c);
}

void Server::request(Client& c) {
    const size_t end = c.in.find("\r\n\r\n");
    if (end == std::string::npos) { if (c.in.size() > 32 * 1024) c.dead = true; return; }
    const std::string head = c.in.substr(0, end); c.in.erase(0, end + 4);
    const auto header = [&](std::string name) {
        for (size_t p = head.find("\r\n"); p != std::string::npos; p = head.find("\r\n", p + 2))
            if (!strncasecmp(head.c_str() + p + 2, name.c_str(), name.size()) && head[p + 2 + name.size()] == ':') {
                size_t a = p + 3 + name.size(), b = head.find("\r\n", a); if (b == std::string::npos) b = head.size();
                while (a < b && head[a] == ' ') ++a;
                return head.substr(a, b - a);
            }
        return std::string();
    };
    const auto answer = [&](const std::string& status, const std::string& type, const std::string& body) {
        c.out += "HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) +
                 "\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\nConnection: close\r\n\r\n" + body;
        c.last = true;
    };
    const size_t a = head.find(' '), b = a == std::string::npos ? a : head.find(' ', a + 1);
    if (b == std::string::npos || head.substr(0, a) != "GET") return answer("405 Method Not Allowed", "text/plain", "");
    const std::string target = head.substr(a + 1, b - a - 1), path = target.substr(0, target.find('?'));
    std::map<std::string, std::string> query;
    if (const size_t q = target.find('?'); q != std::string::npos)
        for (size_t p = q + 1; p <= target.size();) { size_t e = target.find('&', p); if (e == std::string::npos) e = target.size(); const std::string kv = target.substr(p, e - p); const size_t s = kv.find('='); query[kv.substr(0, s)] = s == std::string::npos ? "" : kv.substr(s + 1); p = e + 1; }
    // The name check stops foreign sites that point their own domain at 127.0.0.1.
    const std::string own = "127.0.0.1:" + std::to_string(port_), origin = header("Origin");
    if (header("Host") != own || (!origin.empty() && origin != "http://" + own)) return answer("403 Forbidden", "text/plain", "");
    if (path == "/favicon.ico") return answer("204 No Content", "image/x-icon", "");
    if (query["k"].size() != key_.size() || query["k"] != key_) return answer("403 Forbidden", "text/plain; charset=utf-8", "This address is out of date. Start PitWall again.");
    if (path == "/") return answer("200 OK", "text/html; charset=utf-8", page(nextWindow_++, query));
    if (path == "/ws" && !header("Sec-WebSocket-Key").empty()) {
        c.window = std::atoi(query["id"].c_str());
        if (c.window <= 0 || c.window >= nextWindow_) return answer("400 Bad Request", "text/plain", "");
        c.out += "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + base64(sha1(header("Sec-WebSocket-Key") + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11")) + "\r\n\r\n";
        c.socket = true;
        onOpen(c.window);
        frames(c);
        return;
    }
    answer("404 Not Found", "text/plain", "");
}

static std::string frame(int kind, const std::string& body) {
    std::string f(1, char(0x80 | kind));
    if (body.size() < 126) f += char(body.size());
    else if (body.size() < 65536) { f += char(126); f += char(body.size() >> 8); f += char(body.size()); }
    else { f += char(127); for (int i = 7; i >= 0; --i) f += char(uint64_t(body.size()) >> (i * 8)); }
    return f + body;
}

void Server::frames(Client& c) {
    size_t at = 0;
    while (!c.dead && c.in.size() - at >= 6) {
        const auto byte = [&](size_t i) { return uint64_t(uint8_t(c.in[at + i])); };
        const bool fin = byte(0) & 0x80, masked = byte(1) & 0x80;
        const int kind = int(byte(0) & 15);
        uint64_t size = byte(1) & 127; size_t head = 2;
        if (size == 126) { if (c.in.size() - at < 8) break; size = byte(2) << 8 | byte(3); head = 4; }
        else if (size == 127) { if (c.in.size() - at < 14) break; size = 0; for (int i = 0; i < 8; ++i) size = size << 8 | byte(2 + size_t(i)); head = 10; }
        if (!masked || size > kLargest) { c.dead = true; break; }
        if (c.in.size() - at < head + 4 + size) break;
        std::string body = c.in.substr(at + head + 4, size);
        for (size_t i = 0; i < body.size(); ++i) body[i] = char(body[i] ^ c.in[at + head + i % 4]);
        at += head + 4 + size;
        if (kind == 8) { c.dead = true; break; }
        if (kind == 9) { c.out += frame(10, body); continue; }
        if (kind > 2) continue;
        c.message += body;
        if (c.message.size() > kLargest) { c.dead = true; break; }
        if (fin) { const std::string m = std::move(c.message); c.message.clear(); onMessage(c.window, m); }
    }
    c.in.erase(0, at);
}

void Server::write(Client& c) {
    while (!c.out.empty()) {
        const ssize_t n = ::send(c.fd, c.out.data(), c.out.size(), MSG_NOSIGNAL);
        if (n > 0) { c.out.erase(0, size_t(n)); continue; }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
        c.dead = true; return;
    }
    if (c.last) c.dead = true;
}

void Server::send(int window, const std::string& text) {
    const std::string f = frame(1, text);
    for (auto& [fd, c] : clients_) if (c->socket && !c->dead && (!window || c->window == window)) {
        c->out += f; write(*c);
        if (c->out.size() > kSlow) c->dead = true;       // a frozen window must not fill the memory
    }
}
void Server::close(int window) { for (auto& [fd, c] : clients_) if (c->socket && c->window == window) { c->out += frame(8, ""); write(*c); c->dead = true; } }
}
