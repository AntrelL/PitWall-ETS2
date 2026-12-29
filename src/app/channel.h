#pragma once
// A connection that carries whole messages in order. Everything above it does not care how the bytes travel:
// TCP is implemented here, Steam will be another Channel.
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pitwall {

class Channel {
public:
    virtual ~Channel() = default;
    enum class State { Connecting, Ready, Closed };
    // Never blocks. Appends complete messages; call it many times a second.
    virtual State poll(std::vector<std::string>& in) = 0;
    // Bulk messages give way to the others, so a long download does not delay live data.
    virtual void send(const std::string& message, bool bulk = false) = 0;
    virtual size_t waiting() const = 0;                  // bytes not handed to the system yet
    virtual const std::string& error() const = 0;        // Russian text after Closed; empty when the peer has left
    virtual std::string peer() const = 0;
};

// Encrypted TCP. Both sides know the key; a session key is derived from it for every connection (keyed BLAKE2b),
// frames are sealed with XChaCha20-Poly1305 and numbered, so they cannot be read, changed, repeated or reordered.
class TcpListener {
public:
    // Throws with a Russian message when the port is busy.
    TcpListener(uint16_t port, std::string key, bool onlyThisPc);
    ~TcpListener();
    std::unique_ptr<Channel> accept();                   // null when nobody is waiting
    uint16_t port() const { return port_; }
private:
    uintptr_t socket_;
    uint16_t port_ = 0;
    std::string key_;
};
std::unique_ptr<Channel> tcpConnect(const std::string& ip, uint16_t port, const std::string& key);

// "192.168.0.5:47800 ABCD-EFGH-JKLM", what the driver sends to the engineer
struct Invite { std::string ip; uint16_t port = 0; std::string key; };
Invite parseInvite(const std::string& text);             // throws with a Russian message
std::string makeInvite(const std::string& ip, uint16_t port, const std::string& key);
std::string newLinkKey();
std::string randomString(size_t bytes);                 // from the system, good enough for keys
std::vector<std::string> localAddresses();               // IPv4 of this computer, without loopback

constexpr uint16_t kLinkPort = 47800;
}
