#pragma once
// A race of several drivers. One program holds the room, the others join it; nobody controls anybody. Messages:
//   guest -> host:  "J2 <token>" greeting, the token keeps the id over a lost connection, "P<own clock>", "S" + {"pub": public record, "sealed": text}
//   host -> guest:  "W" or "W<reason>", "T" + [{"id", "pub", "sealed"}, ...]: everybody but the guest itself,
//                   "P<clock of the guest> <clock of the host>", "V" + news of the race with a common start, {} = none
// The public record is all a rival ever gets. "sealed" is for the own team: encrypted with the key of the team, so the host cannot read it either.
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include "channel.h"
#include "track.h"

namespace pitwall {

std::string sealForTeam(const std::string& teamKey, const Json& data);                       // base64
std::optional<Json> openFromTeam(const std::string& teamKey, const std::string& sealed);     // nothing when it is of another team

class Room {
public:
    struct Seen { Json pub; std::string sealed; std::chrono::steady_clock::time_point at; };

    void host(const std::string& mode, uint16_t port, const std::string& key);               // "pc", "net"; throws when the port is busy
    void join(const std::string& invite);                                                    // throws when the invitation is wrong; keeps trying until leave()
    void leave();
    bool hosting() const { return !!listener_; }
    void announce(std::function<Json(const std::string&)> news);                             // host: a message for each guest, also for those who come later
    std::optional<Json> takeNews() { return std::exchange(news_, std::nullopt); }            // guest
    double hostAhead() const { return ahead_; }                                              // s, clock of the host minus own one
    bool on() const { return listener_ || invite_; }
    void share(const Json& pub, const std::string& sealed);                                  // about ten times a second
    void poll();
    const std::map<std::string, Seen>& others() const { return others_; }
    Json state() const;
    bool takeChange() { return std::exchange(changed_, false); }

private:
    struct Guest { std::string id; std::unique_ptr<Channel> channel; bool welcome = false; int told = 0; };
    void take(const std::string& id, const Json& m);

    std::string mode_ = "off", key_, error_;
    std::unique_ptr<TcpListener> listener_;
    std::vector<Guest> guests_;
    int next_ = 1;
    std::optional<Invite> invite_;
    std::unique_ptr<Channel> channel_;
    bool ready_ = false, changed_ = false;
    std::chrono::steady_clock::time_point retry_{};
    std::map<std::string, Seen> others_;
    std::function<Json(const std::string&)> tell_;
    int tellVersion_ = 1;
    std::optional<Json> news_;
    std::string token_;
    double ahead_ = 0;
    struct Beat { double at, trip, ahead; };
    std::deque<Beat> beats_;                                                                 // answers of the last half a minute
    std::chrono::steady_clock::time_point beat_{};
};

constexpr uint16_t kRoomPort = 47802;
}
