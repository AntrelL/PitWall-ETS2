// This driver in a race of several: what is told to the others, and the table made of everybody's records.
#include "app.h"
#include "standings.h"

namespace pitwall {

Json App::selfPerson() const {
    const std::string id = team_.value("self", "");
    for (const Json& p : team_.value("people", Json::array())) if (!id.empty() && p.value("id", "") == id) return p;
    return Json::object();
}
Json App::ownTeam() const {
    const std::string id = selfPerson().value("team", "");
    for (const Json& t : team_.value("teams", Json::array())) if (!id.empty() && t.value("id", "") == id) return t;
    return Json::object();
}

void App::startRoom() {
    room_.leave();
    Json& r = config_["room"];
    if (!r.is_object()) r = Json::object();
    if (r.value("key", "").empty()) r["key"] = newLinkKey();
    if (link_.remote()) return;                                            // the engineer sees the race through the driver
    const std::string mode = r.value("mode", "off");
    try {
        if (mode == "join") room_.join(r.value("invite", ""));
        else if (mode == "pc" || mode == "net") room_.host(mode, uint16_t(r.value("port", int(kRoomPort))), r["key"]);
    } catch (...) { r["mode"] = "off"; saveConfig(); throw; }
}

Json App::publicRecord() const {
    const Json me = selfPerson(), own = ownTeam();
    std::string name = me.value("name", ""), color = me.value("color", "");
    if (me.empty()) if (const Json d = config_.value("ui", Json::object()).value("drivers", Json::array()); !d.empty()) { name = d[0].value("name", ""); color = d[0].value("color", ""); }
    if (color.empty()) color = own.value("color", "");
    const bool seen = connection_ == Connection::Live || connection_ == Connection::Paused || pit_.phase >= PitPhase::Save;
    Json out{{"name", name}, {"team", own.value("name", "")}, {"teamColor", own.value("color", "")}, {"color", color}, {"vehicle", vehicleName_}, {"live", seen}};
    if (seen) out["car"] = {car_.t, car_.x, car_.z, car_.heading, car_.speed};
    const bool racing = !joined_.empty() && engine_.track() && engine_.track()->id == eventTrack_;
    if (racing) out["event"] = joined_;
    Json run{{"state", "none"}};
    if (engine_.track()) {
        const Track& t = *engine_.track();
        out["track"] = {{"id", trackPrint(t)}, {"name", t.name}};
        const bool running = engine_.phase() == Phase::Running;
        const Run* r = running ? &engine_.current() : lastRun_ ? &*lastRun_ : nullptr;
        run = {{"state", running ? "running" : r ? r->finished ? "finished" : "dnf" : engine_.phase() == Phase::Idle || engine_.phase() == Phase::NoTrack ? "none" : "waiting"},
               {"circuit", t.circuit}, {"gates", t.gates.size()}, {"laps", t.circuit ? t.laps : 1}, {"pit", pit_.phase >= PitPhase::Save}, {"passes", Json::array()}};
        run["ready"] = engine_.together() && engine_.ready();
        if (r) {
            run["penalty"] = r->penalty;
            run["lap"] = running ? engine_.lap() : int(r->laps.size()); run["elapsed"] = running ? engine_.elapsed() : r->total; run["total"] = running ? 0 : r->total;
            run["best"] = r->bestLap(); run["stops"] = r->stops.size();
            for (size_t i = r->passes.size() > 100 ? r->passes.size() - 100 : 0; i < r->passes.size(); ++i) if (const GatePass& p = r->passes[i]; !p.missed) run["passes"].push_back({p.lap, p.gate, std::round(p.t * 1000) / 1000});
        }
    }
    out["run"] = run;
    return checkedPublic(out);
}

void App::roomStep(double seconds) {
    room_.poll();
    if (room_.takeChange()) send("room", room_.state());
    eventStep();
    if ((sinceRoom_ += seconds) < 0.1) return;
    sinceRoom_ = 0;
    if (!room_.on()) { race_ = Json(); return; }
    const std::string key = ownTeam().value("key", "");
    std::vector<Json> all{publicRecord()};
    const bool seen = all[0].value("live", false);
    room_.share(all[0], !seen || key.empty() ? "" : sealForTeam(key, {{"throttle", car_.throttle}, {"brake", car_.brake}, {"steer", car_.steer}, {"gear", car_.gear}, {"rpm", car_.rpm}, {"slip", car_.slip},
        {"fuel", car_.fuel}, {"capacity", snapshot_.fuelCapacity}, {"damage", car_.damage}, {"perLap", pit_.perLap}, {"water", snapshot_.waterTemp}, {"oil", snapshot_.oilTemp}, {"brakes", snapshot_.brakeTemp}}));
    std::vector<Json> extra{Json{{"id", "me"}, {"own", true}}};
    for (const auto& [id, s] : room_.others()) {
        all.push_back(s.pub);
        if (std::chrono::steady_clock::now() - s.at > std::chrono::seconds(5)) all.back()["live"] = false;
        Json e{{"id", id}, {"own", false}};
        if (const auto inside = openFromTeam(key, s.sealed)) {              // one of the own team; still only numbers are taken over
            Json n = Json::object();
            for (const auto& [k, v] : inside->items()) if (v.is_number() && k.size() < 12 && n.size() < 20) n[k] = v;
            e["mate"] = n;
        }
        extra.push_back(std::move(e));
    }
    const Json places = standings(all, all[0].contains("track") ? all[0]["track"].value("id", "") : "");
    race_ = Json::array();
    for (size_t i = 0; i < all.size(); ++i) {
        if (!all[i].contains("car") && all[i]["name"] == "" && all[i]["run"]["state"] == "none") continue;      // only holds the room
        Json d = std::move(all[i]);
        d["run"].erase("passes");
        d.update(extra[i]); d.update(places[i]);
        race_.push_back(std::move(d));
    }
    std::stable_sort(race_.begin(), race_.end(), [](const Json& a, const Json& b) { const int x = a["place"], y = b["place"]; return (x ? x : 999) < (y ? y : 999); });
}

} // namespace pitwall
