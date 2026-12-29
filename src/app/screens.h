#pragma once
// Extra screens: a phone opens an address of this program in its browser and shows a dashboard. A tiny HTTP server for the local
// network: the page, and a stream of events (SSE) with the values. Nothing a device sends can change anything here.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pitwall {

constexpr uint16_t kScreensPort = 47801;

class Screens {
public:
    struct Hello { std::string id, name; int w = 0, h = 0; };                // what a device tells about itself

    // Port 0 takes a free one. Throws with a Russian message when the port is busy.
    Screens(uint16_t port, std::string key, bool onlyThisPc, std::string page);
    ~Screens();
    Screens(const Screens&) = delete;
    std::function<void(const Hello&)> onOpen;                                // a device has connected, also after turning it
    std::function<void()> onClose;

    void poll();                                                             // never blocks
    bool active() const;                                                     // somebody is watching
    bool online(const std::string& id) const;
    void send(const std::string& id, const std::string& json);               // to one device; empty id = to all
    void live(const std::string& json);                                      // dropped for a device that has not taken the last one yet
    uint16_t port() const { return port_; }
private:
    struct Client;
    void read(Client& c);
    void request(Client& c);
    void write(Client& c);
    uintptr_t socket_;
    uint16_t port_ = 0;
    std::string key_, page_;
    std::vector<std::unique_ptr<Client>> clients_;
};
}
