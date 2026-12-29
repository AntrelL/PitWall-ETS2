#include "run.h"

namespace pitwall {

static double r3(double v) { return std::round(v * 1000) / 1000; }

Json runSummary(const Run& r) {
    Json passes = Json::array(), laps = Json::array();
    for (const GatePass& p : r.passes)
        passes.push_back({{"lap", p.lap}, {"gate", p.gate}, {"t", r3(p.t)}, {"segment", r3(p.segment)},
                          {"speed", r3(p.speed)}, {"missed", p.missed}});
    for (const Lap& l : r.laps) laps.push_back({{"time", r3(l.time)}, {"valid", l.valid}});
    Json stops = Json::array();
    for (const PitStop& p : r.stops) stops.push_back({{"lap", p.lap}, {"t", r3(p.t)}, {"seconds", r3(p.seconds)}, {"litres", r3(p.litres)}, {"damage", r3(p.damage)}, {"setup", p.setup}, {"cost", p.cost}});
    return {{"id", r.id}, {"trackId", r.trackId}, {"trackName", r.trackName}, {"trackRevision", r.trackRevision},
            {"startedAt", r.startedAt}, {"vehicle", r.vehicle}, {"comment", r.comment}, {"plannedLaps", r.plannedLaps},
            {"circuit", r.circuit}, {"standingStart", r.standingStart}, {"slot", r.slot}, {"finished", r.finished}, {"valid", r.valid},
            {"notes", r.notes}, {"total", r3(r.total)}, {"reaction", r3(r.reaction)}, {"falseStarts", r.falseStarts}, {"penalty", r3(r.penalty)},
            {"distance", r3(r.distance)}, {"topSpeed", r3(r.topSpeed)}, {"fuelUsed", r3(r.fuelUsed)},
            {"damage", std::round(r.damage * 1e5) / 1e5}, {"bestLap", r3(r.bestLap())},
            {"passes", std::move(passes)}, {"laps", std::move(laps)}, {"stops", std::move(stops)}};
}

Json runToJson(const Run& r) {
    Json j = runSummary(r);
    j["gates"] = r.gates;
    j["grid"] = r.grid;
    Json path = Json::array();
    for (const Vec2& p : r.path) path.push_back({r3(p.x), r3(p.z)});
    j["path"] = std::move(path);
    // Column layout: several times smaller than an array of objects.
    Json c = Json::object();
    const auto column = [&](const char* name, auto get) {
        Json& a = c[name] = Json::array();
        for (const TracePoint& p : r.trace) a.push_back(get(p));
    };
    column("t", [](auto& p) { return r3(p.t); });
    column("x", [](auto& p) { return r3(p.x); });
    column("y", [](auto& p) { return r3(p.y); });
    column("z", [](auto& p) { return r3(p.z); });
    column("h", [](auto& p) { return std::round(p.heading * 1e5) / 1e5; });
    column("v", [](auto& p) { return r3(p.speed); });
    column("rpm", [](auto& p) { return std::round(p.rpm); });
    column("thr", [](auto& p) { return r3(p.throttle); });
    column("brk", [](auto& p) { return r3(p.brake); });
    column("str", [](auto& p) { return r3(p.steer); });
    column("fuel", [](auto& p) { return r3(p.fuel); });
    column("d", [](auto& p) { return r3(p.dist); });
    column("gear", [](auto& p) { return p.gear; });
    column("clu", [](auto& p) { return r3(p.clutch); });
    column("slip", [](auto& p) { return r3(p.slip); });
    j["trace"] = std::move(c);
    return j;
}

Run runFromJson(const Json& j) {
    Run r;
    r.id = j.at("id"); r.trackId = j.value("trackId", ""); r.trackName = j.value("trackName", "");
    r.trackRevision = j.value("trackRevision", 0); r.startedAt = j.value("startedAt", "");
    r.vehicle = j.value("vehicle", ""); r.comment = j.value("comment", ""); r.plannedLaps = j.value("plannedLaps", 0);
    r.circuit = j.value("circuit", true); r.standingStart = j.value("standingStart", true); r.slot = j.value("slot", 0); r.grid = j.value("grid", Grid{});
    r.finished = j.value("finished", false); r.valid = j.value("valid", false);
    r.notes = j.value("notes", std::vector<std::string>{});
    r.total = j.value("total", 0.0); r.reaction = j.value("reaction", -1.0); r.falseStarts = j.value("falseStarts", 0); r.penalty = j.value("penalty", 0.0);
    r.distance = j.value("distance", 0.0); r.topSpeed = j.value("topSpeed", 0.0);
    r.fuelUsed = j.value("fuelUsed", 0.0); r.damage = j.value("damage", 0.0);
    for (const Json& p : j.value("passes", Json::array()))
        r.passes.push_back({p.at("lap"), p.at("gate"), p.at("t"), p.at("segment"), p.at("speed"), p.at("missed")});
    for (const Json& l : j.value("laps", Json::array())) r.laps.push_back({l.at("time"), l.at("valid")});
    for (const Json& p : j.value("stops", Json::array())) r.stops.push_back({p.at("lap"), p.at("t"), p.at("seconds"), p.at("litres"), p.at("damage"), p.at("setup"), p.at("cost")});
    r.gates = j.value("gates", std::vector<Gate>{});
    for (const Json& p : j.value("path", Json::array())) r.path.push_back({p.at(0), p.at(1)});
    if (j.contains("trace")) {
        const Json& c = j.at("trace");
        const size_t n = c.at("t").size();
        r.trace.resize(n);
        for (size_t i = 0; i < n; ++i)
            r.trace[i] = {c.at("t").at(i), c.at("x").at(i), c.at("y").at(i), c.at("z").at(i), c.at("h").at(i),
                          c.at("v").at(i), c.at("rpm").at(i), c.at("thr").at(i), c.at("brk").at(i), c.at("str").at(i),
                          c.at("fuel").at(i), c.at("d").at(i), c.at("gear").at(i)};
        // Runs recorded before 0.4.0 do not have these.
        if (c.contains("clu") && c.contains("slip")) for (size_t i = 0; i < n; ++i) { r.trace[i].clutch = c["clu"].at(i); r.trace[i].slip = c["slip"].at(i); }
    }
    return r;
}

} // namespace pitwall
