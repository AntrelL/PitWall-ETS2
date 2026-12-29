#pragma once
// Two copies of PitWall working together. The driver's copy does all the work; the engineer's copy sends the requests
// of its windows there and shows the answers and events. Messages between them:
//   engineer -> driver:  "H<version>"            greeting
//                        "C<window>\n<request>"  request of a window, the same JSON as in docs/API.md
//                        "P<number>"             echo, measures the delay
//   driver -> engineer:  "W" or "W<reason>"      accepted or refused
//                        "R<window>\n<answer>", "E\n<event>", "P<number>"
#include <functional>
#include <map>
#include <optional>
#include "channel.h"
#include "track.h"

namespace pitwall {

class Link {
public:
    // Windows of engineers get numbers of their own: base + number of the window.
    static constexpr int kStep = 1000;

    std::function<void(int window, const std::string& request)> onRequest;           // on the driver's side
    std::function<void(int window, const std::string& method, const Json& params, const std::string& text)> onAnswer;   // on the engineer's side
    std::function<void(const std::string& text)> onEvent;
    std::function<void(bool up)> onLink;                                             // the driver has appeared or gone

    // ---- driver
    void listen(const std::string& mode, uint16_t port, const std::string& key);     // "off", "pc", "net"; throws when the port is busy
    void answer(int window, const std::string& text, bool bulk);
    void broadcast(const std::string& event, const Json& data, const std::string& ready);   // ready = the same event as text
    // ---- engineer
    void connect(const std::string& invite);                                         // throws when the invitation is wrong; keeps trying until disconnect()
    void disconnect();
    bool remote() const { return invite_.has_value(); }
    bool ready() const { return welcomed_; }
    void request(int window, const Json& id, const std::string& method, const Json& params, const std::string& text);

    void poll();
    bool takeChange() { return std::exchange(changed_, false); }
    Json state() const;

private:
    struct Client { int base; std::unique_ptr<Channel> channel; bool welcome = false; };
    struct Waiting { std::string method; Json params; };
    void pollDriver();
    void pollEngineer();
    void lost(const std::string& why);

    std::string mode_ = "off", key_, error_;
    std::unique_ptr<TcpListener> listener_;
    std::vector<std::unique_ptr<Client>> clients_;
    int nextBase_ = kStep;
    bool changed_ = false;

    std::optional<Invite> invite_;
    std::unique_ptr<Channel> channel_;
    bool welcomed_ = false;
    std::map<std::pair<int, std::string>, Waiting> waiting_;                         // by window and request id
    std::chrono::steady_clock::time_point retry_{}, ping_{};
    int delay_ = -1;                                                                 // ms there and back
};
}
