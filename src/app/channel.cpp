#include "channel.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <bcrypt.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include "monocypher.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <deque>
#include <stdexcept>

namespace pitwall {
namespace {
constexpr size_t kChunk = 16 * 1024, kTag = 16, kHello = 40, kLimit = 64 * 1024 * 1024;
constexpr char kMagic[8] = {'P', 'T', 'W', 'L', 'I', 'N', 'K', '1'};
constexpr auto kHandshakeTime = std::chrono::seconds(6), kSilence = std::chrono::seconds(15);
using Clock = std::chrono::steady_clock;

// ---- the few differences between the systems ----
#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket kNone = INVALID_SOCKET;
void startSockets() { static const int once = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d); }(); (void)once; }
void closeSocket(Socket s) { closesocket(s); }
void nonBlocking(Socket s) { u_long on = 1; ioctlsocket(s, FIONBIO, &on); }
bool wouldBlock() { return WSAGetLastError() == WSAEWOULDBLOCK; }
void randomBytes(void* p, size_t n) { if (BCryptGenRandom(nullptr, PUCHAR(p), ULONG(n), BCRYPT_USE_SYSTEM_PREFERRED_RNG)) throw std::runtime_error("random"); }
int pollSocket(pollfd& p) { return WSAPoll(&p, 1, 0); }
#else
using Socket = int;
constexpr Socket kNone = -1;
void startSockets() { static const auto once = std::signal(SIGPIPE, SIG_IGN); (void)once; }
void closeSocket(Socket s) { ::close(s); }
void nonBlocking(Socket s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK); }
bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
void randomBytes(void* p, size_t n) { if (getrandom(p, n, 0) != ssize_t(n)) throw std::runtime_error("random"); }
int pollSocket(pollfd& p) { return ::poll(&p, 1, 0); }
#endif
template <class T> void option(Socket s, int level, int name, T value) { setsockopt(s, level, name, reinterpret_cast<const char*>(&value), sizeof value); }

const uint8_t* bytes(const std::string& s) { return reinterpret_cast<const uint8_t*>(s.data()); }
uint8_t* bytes(std::string& s) { return reinterpret_cast<uint8_t*>(s.data()); }

std::string derive(const std::string& key, const std::string& text) {
    std::string out(32, '\0');
    crypto_blake2b_keyed(bytes(out), 32, bytes(key), key.size(), bytes(text), text.size());
    return out;
}

// One direction of the traffic: its own key and a counter as the nonce.
class Cipher {
public:
    explicit Cipher(std::string key) : key_(std::move(key)) {}
    ~Cipher() { crypto_wipe(key_.data(), key_.size()); }
    Cipher(const Cipher&) = delete;
    std::string seal(const std::string& plain) {
        std::string out(plain.size() + kTag, '\0');
        crypto_aead_lock(bytes(out), bytes(out) + plain.size(), bytes(key_), next(), nullptr, 0, bytes(plain), plain.size());
        return out;
    }
    bool open(const char* data, size_t size, std::string& plain) {        // size includes the tag
        plain.assign(size - kTag, '\0');
        const auto* d = reinterpret_cast<const uint8_t*>(data);
        return !crypto_aead_unlock(bytes(plain), d + size - kTag, bytes(key_), next(), nullptr, 0, d, size - kTag);
    }
private:
    const uint8_t* next() { for (int i = 0; i < 8; ++i) nonce_[size_t(i)] = uint8_t(count_ >> (8 * i)); ++count_; return nonce_.data(); }
    std::string key_;
    uint64_t count_ = 0;
    std::array<uint8_t, 24> nonce_{};
};

class TcpChannel final : public Channel {
public:
    TcpChannel(Socket s, std::string key, bool server, std::string peer) : socket_(s), key_(std::move(key)), server_(server), connected_(server), peer_(std::move(peer)), began_(Clock::now()), heard_(began_) {
        nonBlocking(s);
        option(s, IPPROTO_TCP, TCP_NODELAY, int(1));
        option(s, SOL_SOCKET, SO_SNDBUF, int(64 * 1024));  // a small system buffer keeps the queue here, where live data can overtake
        hello_.assign(kMagic, sizeof kMagic); hello_.resize(kHello);
        randomBytes(hello_.data() + sizeof kMagic, kHello - sizeof kMagic);
        out_ = hello_;
    }
    ~TcpChannel() override { if (socket_ != kNone) closeSocket(socket_); }

    State poll(std::vector<std::string>& in) override {
        if (state_ == State::Closed) return state_;
        try {
            if (!connected_ && !finishConnect()) return state_;
            receive(in);
            if (state_ != State::Closed) flush();
        } catch (const std::exception&) { close("Ошибка шифрования связи"); }
        if (state_ == State::Connecting && Clock::now() - began_ > kHandshakeTime) close("Пилот не отвечает");
        if (state_ == State::Ready && Clock::now() - heard_ > (proven_ ? kSilence : kHandshakeTime)) close("Связь пропала");
        return state_;
    }
    void send(const std::string& m, bool bulk) override {
        if (state_ == State::Closed) return;
        waiting_ += m.size();
        (bulk ? bulk_ : fast_).push_back({m, 0});
        if (waiting_ > kLimit) close("Связь слишком медленная");
    }
    size_t waiting() const override { return waiting_ + out_.size() - sent_; }
    const std::string& error() const override { return error_; }
    std::string peer() const override { return peer_; }

private:
    struct Message { std::string text; size_t at; };

    bool finishConnect() {
        pollfd p{}; p.fd = socket_; p.events = POLLOUT;
        if (pollSocket(p) > 0) {
            int failed = 0; socklen_t n = sizeof failed;
            getsockopt(socket_, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&failed), &n);
            if (failed || (p.revents & (POLLERR | POLLHUP))) { close("Пилот не отвечает: проверьте адрес и что доступ включён"); return false; }
            connected_ = true;
        } else if (Clock::now() - began_ > kHandshakeTime) close("Пилот не отвечает: проверьте адрес и что доступ включён");
        return connected_;
    }
    void receive(std::vector<std::string>& in) {
        char part[64 * 1024];
        bool ended = false;
        // Bounded, so a fast sender cannot freeze the program.
        for (int i = 0; i < 64; ++i) {
            const auto n = recv(socket_, part, sizeof part, 0);
            if (n > 0) { in_.append(part, size_t(n)); heard_ = Clock::now(); continue; }
            ended = n == 0 || !wouldBlock();
            break;
        }
        size_t at = 0;
        if (state_ == State::Connecting && in_.size() >= kHello) {
            if (std::memcmp(in_.data(), kMagic, sizeof kMagic)) return close("По этому адресу отвечает другая программа");
            const std::string other = in_.substr(0, kHello), both = server_ ? other + hello_ : hello_ + other;
            const std::string toServer = derive(key_, "to driver" + both), toClient = derive(key_, "to engineer" + both);
            seal_ = std::make_unique<Cipher>(server_ ? toClient : toServer);
            open_ = std::make_unique<Cipher>(server_ ? toServer : toClient);
            at = kHello;
            state_ = State::Ready;
        }
        std::string plain;
        while (state_ == State::Ready && in_.size() - at >= 4) {
            uint32_t size; std::memcpy(&size, in_.data() + at, 4);          // both systems are little-endian
            if (size <= kTag || size > kChunk + 1 + kTag) return close(server_ ? "" : "Данные связи повреждены");
            if (in_.size() - at - 4 < size) break;
            if (!open_->open(in_.data() + at + 4, size, plain)) return close("Неверный ключ");
            at += 4 + size;
            proven_ = true;
            const uint8_t flags = uint8_t(plain[0]);
            std::string& whole = parts_[flags & 1];
            whole.append(plain, 1);
            if (whole.size() > kLimit) return close("Данные связи повреждены");
            if (!(flags & 2)) { in.push_back(std::move(whole)); whole.clear(); }
        }
        in_.erase(0, at);
        // The driver's side hangs up without a word when the key is wrong.
        if (ended) close(!server_ && !proven_ && state_ == State::Ready ? "Неверный ключ" : "");
    }
    void flush() {
        for (;;) {
            if (sent_ == out_.size()) {
                out_.clear(); sent_ = 0;
                auto& queue = fast_.empty() ? bulk_ : fast_;
                if (state_ != State::Ready || queue.empty()) return;
                Message& m = queue.front();
                const size_t n = std::min(kChunk, m.text.size() - m.at);
                const bool more = m.at + n < m.text.size();
                std::string plain(1, char((&queue == &bulk_ ? 1 : 0) | (more ? 2 : 0)));
                plain.append(m.text, m.at, n);
                m.at += n; waiting_ -= n;
                if (!more) queue.pop_front();
                const std::string sealed = seal_->seal(plain);
                const uint32_t size = uint32_t(sealed.size());
                out_.assign(reinterpret_cast<const char*>(&size), 4); out_ += sealed;
            }
            const auto n = ::send(socket_, out_.data() + sent_, int(out_.size() - sent_), 0);
            if (n > 0) { sent_ += size_t(n); continue; }
            if (!wouldBlock()) close(!server_ && !proven_ && state_ == State::Ready ? "Неверный ключ" : "");
            return;
        }
    }
    void close(const std::string& why) {
        if (state_ == State::Closed) return;
        state_ = State::Closed; error_ = why;
        closeSocket(socket_); socket_ = kNone;
        fast_.clear(); bulk_.clear(); waiting_ = 0; out_.clear(); sent_ = 0;
    }

    Socket socket_;
    std::string key_;
    bool server_, connected_, proven_ = false;           // proven: the peer has the same key
    std::string peer_, hello_, in_, out_, error_, parts_[2];
    size_t sent_ = 0, waiting_ = 0;
    std::deque<Message> fast_, bulk_;
    std::unique_ptr<Cipher> seal_, open_;
    State state_ = State::Connecting;
    Clock::time_point began_, heard_;
};

std::string addressText(const sockaddr* a, socklen_t size) {
    char name[NI_MAXHOST] = "";
    getnameinfo(a, size, name, sizeof name, nullptr, 0, NI_NUMERICHOST);
    std::string s = name;
    return s.starts_with("::ffff:") ? s.substr(7) : s;
}
}

TcpListener::TcpListener(uint16_t port, std::string key, bool onlyThisPc) : key_(std::move(key)) {
    startSockets();
    const Socket s = socket(onlyThisPc ? AF_INET : AF_INET6, SOCK_STREAM, IPPROTO_TCP);
#ifdef _WIN32
    option(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, int(1));
#else
    option(s, SOL_SOCKET, SO_REUSEADDR, int(1));         // here it only allows a quick restart
#endif
    sockaddr_storage a{};
    socklen_t size;
    if (onlyThisPc) {
        auto& v4 = reinterpret_cast<sockaddr_in&>(a); v4.sin_family = AF_INET; v4.sin_port = htons(port); v4.sin_addr.s_addr = htonl(INADDR_LOOPBACK); size = sizeof v4;
    } else {
        option(s, IPPROTO_IPV6, IPV6_V6ONLY, int(0));
        auto& v6 = reinterpret_cast<sockaddr_in6&>(a); v6.sin6_family = AF_INET6; v6.sin6_port = htons(port); size = sizeof v6;
    }
    if (s == kNone || bind(s, reinterpret_cast<sockaddr*>(&a), size) || listen(s, 4)) {
        if (s != kNone) closeSocket(s);
        throw std::runtime_error("Порт " + std::to_string(port) + " занят другой программой");
    }
    nonBlocking(s);
    socklen_t n = sizeof a; getsockname(s, reinterpret_cast<sockaddr*>(&a), &n);
    port_ = ntohs(onlyThisPc ? reinterpret_cast<sockaddr_in&>(a).sin_port : reinterpret_cast<sockaddr_in6&>(a).sin6_port);
    socket_ = uintptr_t(s);
}
TcpListener::~TcpListener() { closeSocket(Socket(socket_)); }

std::unique_ptr<Channel> TcpListener::accept() {
    sockaddr_storage a{}; socklen_t size = sizeof a;
    const Socket s = ::accept(Socket(socket_), reinterpret_cast<sockaddr*>(&a), &size);
    return s == kNone ? nullptr : std::make_unique<TcpChannel>(s, key_, true, addressText(reinterpret_cast<sockaddr*>(&a), size));
}

std::unique_ptr<Channel> tcpConnect(const std::string& ip, uint16_t port, const std::string& key) {
    startSockets();
    addrinfo hints{}, *found = nullptr;
    hints.ai_flags = AI_NUMERICHOST; hints.ai_socktype = SOCK_STREAM;     // no names: looking them up would block
    if (getaddrinfo(ip.c_str(), std::to_string(port).c_str(), &hints, &found) || !found) throw std::runtime_error("Неверный IP-адрес: " + ip);
    const Socket s = socket(found->ai_family, SOCK_STREAM, IPPROTO_TCP);
    if (s == kNone) { freeaddrinfo(found); throw std::runtime_error("Не удалось открыть соединение"); }
    auto channel = std::make_unique<TcpChannel>(s, key, false, ip);        // makes the socket non-blocking
    ::connect(s, found->ai_addr, socklen_t(found->ai_addrlen));
    freeaddrinfo(found);
    return channel;
}

// ---- invitations ----
static constexpr char kAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";    // 32 letters, none look alike

std::string randomString(size_t n) { std::string s(n, '\0'); randomBytes(s.data(), n); return s; }

std::string newLinkKey() {
    uint8_t r[12]; randomBytes(r, sizeof r);
    std::string s;
    for (int i = 0; i < 12; ++i) { if (i && i % 4 == 0) s += '-'; s += kAlphabet[r[i] % 32]; }
    return s;
}
std::string makeInvite(const std::string& ip, uint16_t port, const std::string& key) { return (ip.find(':') == std::string::npos ? ip : "[" + ip + "]") + ":" + std::to_string(port) + " " + key; }

Invite parseInvite(const std::string& text) {
    std::vector<std::string> words;
    std::string w;
    for (const char c : text + " ") if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { if (!w.empty()) words.push_back(std::move(w)); w.clear(); } else w += c;
    if (words.size() != 2) throw std::runtime_error("Вставьте приглашение целиком: адрес и ключ через пробел");
    Invite out;
    std::string a = words[0], port;
    if (a[0] == '[') { const size_t e = a.find(']'); if (e != std::string::npos) { port = a.substr(e + 1); a = a.substr(1, e - 1); } }
    else if (std::count(a.begin(), a.end(), ':') == 1) { port = a.substr(a.find(':')); a.resize(a.find(':')); }
    out.ip = a == "localhost" ? "127.0.0.1" : a;
    int number = kLinkPort;
    if (!port.empty()) number = port.size() > 1 && port.size() < 7 && port[0] == ':' && port.find_first_not_of("0123456789", 1) == std::string::npos ? std::stoi(port.substr(1)) : 0;
    if (number < 1 || number > 65535) throw std::runtime_error("Неверный порт в адресе");
    out.port = uint16_t(number);
    for (const char c : words[1]) if (c != '-') {
        const char up = c >= 'a' && c <= 'z' ? char(c - 32) : c;
        if (!std::strchr(kAlphabet, up)) throw std::runtime_error("Ключ введён с ошибкой");
        if (!out.key.empty() && out.key.size() % 5 == 4) out.key += '-';
        out.key += up;
    }
    if (out.key.size() != 14) throw std::runtime_error("Ключ введён с ошибкой");
    return out;
}

std::vector<std::string> localAddresses() {
    std::vector<std::string> out;
#ifdef _WIN32
    ULONG size = 32 * 1024;
    std::vector<char> buffer(size);
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    auto* list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    ULONG r = GetAdaptersAddresses(AF_INET, flags, nullptr, list, &size);
    if (r == ERROR_BUFFER_OVERFLOW) { buffer.resize(size); list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()); r = GetAdaptersAddresses(AF_INET, flags, nullptr, list, &size); }
    if (r) return out;
    for (auto* a = list; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            const std::string ip = addressText(u->Address.lpSockaddr, u->Address.iSockaddrLength);
            if (!ip.empty() && !ip.starts_with("169.254.")) out.push_back(ip);
        }
    }
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list)) return out;
    for (auto* a = list; a; a = a->ifa_next)
        if (a->ifa_addr && a->ifa_addr->sa_family == AF_INET && (a->ifa_flags & IFF_UP) && !(a->ifa_flags & IFF_LOOPBACK)) out.push_back(addressText(a->ifa_addr, sizeof(sockaddr_in)));
    freeifaddrs(list);
#endif
    return out;
}
}
