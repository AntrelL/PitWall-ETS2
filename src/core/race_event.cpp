#include "race_event.h"
#include <algorithm>
#include <stdexcept>
#include "files.h"
#include "standings.h"

namespace pitwall {

RaceEvent::RaceEvent(std::string id, Track track, uint32_t seed) : id_(std::move(id)), at_(nowIso()), track_(std::move(track)), rng_(seed) {
    if (const std::string p = track_.problem(); !p.empty()) throw std::runtime_error(p);
    if (!track_.standingStart) throw std::runtime_error("Для общего старта выберите в трассе старт с места");
    if (track_.circuit && track_.laps == 0) throw std::runtime_error("Для гонки укажите в трассе число кругов");
}

void RaceEvent::update(double now, const Records& all) {
    if (state_ == State::Gather) {
        const auto old = slots_;
        std::erase_if(slots_, [&](const auto& s) { return std::none_of(all.begin(), all.end(), [&](const auto& r) { return r.first == s.first && r.second.value("live", false); }); });
        for (const auto& [id, r] : all) if (r.value("live", false) && !slots_.count(id)) {
            int free = 0;
            while (std::any_of(slots_.begin(), slots_.end(), [&](const auto& s) { return s.second == free; })) ++free;
            if (free < track_.grid.slots) slots_[id] = free;
        }
        if (slots_ != old) ++version_;
        ready_.clear();
        for (const auto& [id, r] : all) if (slots_.count(id) && r.value("event", "") == id_ && r.at("run").value("ready", false)) { ready_.push_back(id); last_[id] = r; }
        if (ready_.size() >= 2 && ready_.size() == slots_.size()) start(now);
        return;
    }
    if (state_ == State::Done) return;
    if (state_ == State::Start && now >= go_) { state_ = State::Race; ++version_; }
    bool all_done = state_ == State::Race;
    for (const std::string& id : ready_) {
        if (settled_[id]) continue;
        const auto it = std::find_if(all.begin(), all.end(), [&](const auto& r) { return r.first == id && r.second.value("event", "") == id_; });
        if (it != all.end()) {
            last_[id] = it->second; seen_[id] = now;
            const std::string s = it->second.at("run").value("state", "none");
            if (state_ == State::Race && (s == "finished" || s == "dnf" || (s != "running" && now > go_ + kNoStart))) settled_[id] = true;
        } else if (now > std::max(go_, seen_[id]) + kGone) settled_[id] = true;
        all_done &= settled_[id];
    }
    if (all_done) finish();
}

int RaceEvent::ready() const { return int(ready_.size()); }

void RaceEvent::start(double now) {
    if (state_ != State::Gather) return;
    if (ready_.empty()) throw std::runtime_error("На местах пока никого нет");
    light_ = now + kNotice;
    go_ = light_ + 5 + std::uniform_real_distribution<double>(0.4, 2.5)(rng_);
    for (const std::string& id : ready_) seen_[id] = now;
    state_ = State::Start; ++version_;
}

void RaceEvent::end() { if (state_ == State::Start || state_ == State::Race) finish(); }

void RaceEvent::finish() {
    std::vector<Json> records;
    order_ = ready_;
    for (const std::string& id : order_) {
        Json r = last_[id];
        if (r["run"]["state"] != "finished") { r["run"]["state"] = "dnf"; if (r["run"]["elapsed"] == 0) r["run"]["passes"] = Json::array(); }
        r["track"] = {{"id", "race"}, {"name", ""}};
        records.push_back(std::move(r));
    }
    const Json places = standings(records, "race");
    std::vector<size_t> by(records.size());
    for (size_t i = 0; i < by.size(); ++i) by[i] = i;
    std::sort(by.begin(), by.end(), [&](size_t a, size_t b) { return places[a]["place"] < places[b]["place"]; });
    Json rows = Json::array();
    std::vector<std::string> sorted;
    for (const size_t i : by) {
        const Json &r = records[i], &run = r["run"];
        const bool done = run["state"] == "finished";
        rows.push_back({{"place", places[i]["place"]}, {"name", r.value("name", "")}, {"team", r.value("team", "")}, {"teamColor", r.value("teamColor", "")}, {"color", r.value("color", "")}, {"vehicle", r.value("vehicle", "")},
                        {"finished", done}, {"total", done ? run.value("total", 0.0) + run.value("penalty", 0.0) : 0.0}, {"penalty", run.value("penalty", 0.0)}, {"gap", places[i]["gap"]},
                        {"best", run.value("best", 0.0)}, {"stops", run.value("stops", 0)}, {"laps", run.value("lap", 0)}});
        sorted.push_back(order_[i]);
    }
    order_ = std::move(sorted);
    result_ = checkedResult({{"id", id_}, {"at", at_}, {"track", track_.name}, {"circuit", track_.circuit}, {"laps", track_.circuit ? track_.laps : 1}, {"rows", rows}});
    state_ = State::Done; ++version_;
}

Json RaceEvent::message(const std::string& driver) const {
    static constexpr const char* names[] = {"gather", "start", "race", "done"};
    const auto slot = slots_.find(driver);
    Json j{{"id", id_}, {"state", names[int(state_)]}, {"slot", slot == slots_.end() ? -1 : slot->second}, {"name", track_.name}};
    if (state_ == State::Gather) j["track"] = track_;
    if (state_ == State::Start) { j["light"] = light_; j["go"] = go_; }
    if (state_ == State::Done) {
        j["result"] = result_;
        const auto own = std::find(order_.begin(), order_.end(), driver);
        j["result"]["own"] = own == order_.end() ? -1 : int(own - order_.begin());
    }
    return j;
}
}
