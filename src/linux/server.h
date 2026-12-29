#pragma once
// A web server for this computer only: gives out the interface and talks to its windows over WebSocket.
// Every address needs the key, so other programs' pages in the browser cannot reach it.
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace pitwall {
class Server {
public:
    std::function<std::string(int window, const std::map<std::string, std::string>& query)> page;   // HTML for a new window
    std::function<void(int window, const std::string& text)> onMessage;
    std::function<void(int window)> onOpen, onClose;

    Server(uint16_t port, std::string key);              // takes the next free port when this one is busy; throws
    ~Server();
    uint16_t port() const { return port_; }
    std::string address(const std::string& query = "") const;
    void poll(int waitMs);                               // waits for traffic at most this long
    void send(int window, const std::string& text);      // 0 = every window
    void close(int window);
private:
    struct Client { int fd = -1, window = 0; bool socket = false, dead = false, last = false; std::string in, out, message; };
    void read(Client& c);
    void request(Client& c);
    void frames(Client& c);
    void write(Client& c);
    int fd_ = -1;
    uint16_t port_ = 0;
    std::string key_;
    int nextWindow_ = 1;
    std::map<int, std::unique_ptr<Client>> clients_;     // by descriptor
};
}
