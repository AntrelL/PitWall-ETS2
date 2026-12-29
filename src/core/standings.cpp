#include "standings.h"
#include <map>
#include <numeric>
#include <stdexcept>

namespace pitwall {

std::string trackPrint(const Track& t) {
    uint64_t h = 14695981039346656037ull;
    const auto add = [&](long long v) { for (int i = 0; i < 8; ++i) { h ^= uint8_t(v >> (8 * i)); h *= 1099511628211ull; } };
    add(t.circuit); add(t.circuit ? t.laps : 1);
    for (const Gate& g : t.gates) { add(std::llround(g.x)); add(std::llround(g.z)); add(std::llround(g.heading * 100)); }
    char b[20]; std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(h));
    return b;
}

static std::string text(const Json& j, const char* key, size_t limit) {
    if (!j.contains(key) || !j[key].is_string()) return "";
    std::string s = j[key];
    if (s.size() > limit) { s.resize(limit); while (!s.empty() && (uint8_t(s.back()) & 0xC0) == 0x80) s.pop_back(); if (!s.empty() && uint8_t(s.back()) >= 0xC0) s.pop_back(); }
    return s;
}
static double number(const Json& j, double limit) { const double v = j.is_number() ? j.get<double>() : 0; return std::isfinite(v) ? std::clamp(v, -limit, limit) : 0; }
static double number(const Json& j, const char* key, double limit) { return j.contains(key) ? number(j[key], limit) : 0; }
static bool flag(const Json& j, const char* key) { return j.contains(key) && j[key].is_boolean() && j[key].get<bool>(); }
static std::string color(const Json& j, const char* key) {
    const std::string s = text(j, key, 7);
    return s.size() == 7 && s[0] == '#' && s.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos ? s : "";
}

Json checkedPublic(const Json& r) {
    if (!r.is_object()) throw std::runtime_error("Неверные данные пилота");
    Json out{{"name", text(r, "name", 80)}, {"team", text(r, "team", 80)}, {"teamColor", color(r, "teamColor")}, {"color", color(r, "color")}, {"vehicle", text(r, "vehicle", 120)}, {"live", flag(r, "live")}};
    if (r.contains("car") && r["car"].is_array() && r["car"].size() == 5) { Json c = Json::array(); for (const Json& v : r["car"]) c.push_back(number(v, 1e9)); out["car"] = c; }
    if (r.contains("track") && r["track"].is_object()) out["track"] = {{"id", text(r["track"], "id", 16)}, {"name", text(r["track"], "name", 240)}};
    const Json q = r.contains("run") && r["run"].is_object() ? r["run"] : Json::object();
    const std::string state = text(q, "state", 10);
    Json run{{"state", state == "waiting" || state == "running" || state == "finished" || state == "dnf" ? state : "none"}, {"circuit", flag(q, "circuit")}, {"pit", flag(q, "pit")}, {"passes", Json::array()}};
    for (const char* k : {"gates", "lap", "laps", "stops"}) run[k] = int(std::max(0.0, number(q, k, 10000)));
    for (const char* k : {"elapsed", "total", "best"}) run[k] = std::max(0.0, number(q, k, 1e7));
    if (q.contains("passes") && q["passes"].is_array()) for (const Json& p : q["passes"]) {
        if (run["passes"].size() >= 200) break;
        if (p.is_array() && p.size() == 3) run["passes"].push_back({int(std::max(0.0, number(p[0], 10000))), int(std::max(0.0, number(p[1], 1000))), std::max(0.0, number(p[2], 1e7))});
    }
    out["run"] = run;
    return out;
}

Json standings(const std::vector<Json>& records, const std::string& print) {
    struct Car { size_t at; int rank, last = 0, gates = 1; double t = 0; std::map<int, double> line; };
    std::vector<Car> cars;
    Json out = Json::array();
    for (size_t i = 0; i < records.size(); ++i) {
        out.push_back({{"place", 0}, {"gap", nullptr}, {"interval", nullptr}, {"laps", 0}});
        const Json& run = records[i].at("run");
        const std::string state = run.at("state");
        if (print.empty() || !records[i].contains("track") || records[i]["track"].at("id") != print || state == "none") continue;
        Car c; c.at = i; c.rank = state == "waiting" ? 2 : state == "dnf" ? 1 : 0; c.gates = std::max(1, run.at("gates").get<int>());
        if (state != "waiting") for (const Json& p : run.at("passes")) {
            const int gate = p.at(1), n = p.at(0).get<int>() * c.gates + (gate == 0 && run.at("circuit").get<bool>() ? c.gates : gate);
            c.line[n] = p.at(2);
            if (n > c.last) { c.last = n; c.t = p.at(2); }
        }
        cars.push_back(std::move(c));
    }
    // More lines passed is ahead; at the same line the shorter time is. Retired cars come after the running ones, waiting ones last.
    std::stable_sort(cars.begin(), cars.end(), [](const Car& a, const Car& b) { return a.rank != b.rank ? a.rank < b.rank : a.last != b.last ? a.last > b.last : a.t < b.t; });
    for (size_t k = 0; k < cars.size(); ++k) {
        const Car& c = cars[k];
        Json& o = out[c.at];
        o["place"] = k + 1;
        if (!k || c.rank || !c.last) continue;
        const auto to = [&](const Car& other) { const auto it = other.line.find(c.last); return it == other.line.end() ? Json() : Json(std::round((c.t - it->second) * 1000) / 1000); };
        o["gap"] = to(cars[0]); o["interval"] = to(cars[k - 1]);
        o["laps"] = (cars[0].last - c.last) / c.gates;
    }
    return out;
}

} // namespace pitwall
