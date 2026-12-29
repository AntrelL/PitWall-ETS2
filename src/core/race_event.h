#pragma once
// One race with a common start, run by the program that holds the room. Pure logic: fed with public records and the clock of the host.
//   Gather: everybody gets the track and a place on the grid; Start: the lights have been ordered; Race; Done: the result is known
#include <map>
#include <optional>
#include <random>
#include "run.h"

namespace pitwall {
class RaceEvent {
public:
    enum class State { Gather, Start, Race, Done };
    using Records = std::vector<std::pair<std::string, Json>>;              // id and public record of everybody here
    static constexpr double kNotice = 1.5;                                  // s, for the order to reach everybody before the first light
    static constexpr double kNoStart = 20, kGone = 30;                      // s, after which a driver counts as retired

    RaceEvent(std::string id, Track track, uint32_t seed = std::random_device{}());
    void update(double now, const Records& all);
    int ready() const;                                                      // drivers standing on their places
    void start(double now);                                                 // those who are ready start; throws when nobody is
    void end();                                                             // whoever still drives has not finished
    State state() const { return state_; }
    int version() const { return version_; }                                // grows when message() changes
    // For one driver: {"id", "state", "slot" (-1 = no place), "track", "light", "go": by the clock of the host, "result"}
    Json message(const std::string& driver) const;
private:
    void finish();
    std::string id_, at_;
    Track track_;
    std::mt19937 rng_;
    State state_ = State::Gather;
    int version_ = 1;
    double light_ = 0, go_ = 0;
    std::map<std::string, int> slots_;
    std::vector<std::string> ready_;                                        // during Gather, then those who start
    std::map<std::string, Json> last_;                                      // newest record of each starter
    std::map<std::string, double> seen_;
    std::map<std::string, bool> settled_;
    std::vector<std::string> order_;                                        // of the rows of the result
    Json result_;
};
}
