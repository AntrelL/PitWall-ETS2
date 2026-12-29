#include "setups.h"
#include <algorithm>
#include <stdexcept>

namespace pitwall {
static std::string fileName(const Part& p) { return p.file.substr(p.file.rfind('/') + 1); }

Json activeValues(const Json& all, const std::string& car) {
    const Json none = Json::object();
    if (!all.contains("cars") || !all["cars"].contains(car)) return none;
    const Json& c = all["cars"][car];
    for (const Json& s : c["setups"]) if (s["id"] == c["active"]) return s["values"];
    return none;
}

Json ownZones(const Json& all, const std::string& car) {
    const Json z = all.value("cars", Json::object()).value(car, Json::object()).value("zones", Json::array());
    return z.size() == 3 ? z : Json::array();
}

Json checkedEntry(const Json& p) {
    Json list = Json::array();
    const std::string active = p.value("active", "");
    bool found = active.empty();
    for (const Json& s : p.at("setups")) {
        Garage::validate(s.at("values"));
        list.push_back({{"id", s.at("id").get<std::string>()}, {"name", s.at("name").get<std::string>()}, {"values", s.at("values")}});
        found |= s["id"] == active;
    }
    Json entry{{"active", found ? active : ""}, {"setups", list}};
    if (const Json z = p.value("zones", Json::array()); !z.empty()) {
        if (z.size() != 3 || !z[0].is_number() || !z[1].is_number() || !z[2].is_number() || !(z[0] > 0 && z[0] < z[1] && z[1] < z[2] && z[2] <= 50000)) throw std::runtime_error("Зоны оборотов должны идти по возрастанию");
        entry["zones"] = z;
    }
    return entry;
}

Json zonesJson(const RevZones& z) { return z.red > 0 ? Json{z.green, z.yellow, z.red} : Json::array(); }

Json autoZones(const Car& c, const Part& engine, const Json& all, double limit) {
    const Json active = activeValues(all, c.id);
    std::vector<double> ratios;
    for (const Part& p : c.transmissions) if (p.readable && ratios.empty()) {
        Json v = p.values;
        v.update(active.value("transmission/" + fileName(p), Json::object()));
        ratios = v.value("ratios_forward", std::vector<double>{});
    }
    Json v = engine.values;
    v.update(active.value("engine/" + fileName(engine), Json::object()));
    return zonesJson(revZones(v, v.contains("rpm_limit") ? 0 : limit, ratios));
}

Json presetValues(const Json& setup) {
    Json out = Json::object();
    for (const auto& [where, values] : setup.items()) {
        const std::string part = where.substr(0, where.find('/'));
        Json& to = out[part];
        if (to.is_null()) to = Json::object();
        for (const auto& [key, v] : values.items()) if (!to.contains(key)) to[key] = v;      // of several engines the first one counts
    }
    return out;
}

Json presetFor(const Json& preset, const Garage& g, const Car& c, const std::vector<std::string>& wanted, Json& missing) {
    Json out = Json::object();
    missing = Json::array();
    for (const auto& [part, values] : preset.items()) {
        if (std::find(wanted.begin(), wanted.end(), part) == wanted.end()) continue;
        const auto& parts = part == "engine" ? c.engines : part == "transmission" ? c.transmissions : c.chassis;
        const Part* to = nullptr;
        if (part == "physics") { if (g.physics()) to = &*g.physics(); }
        else for (const Part& p : parts) if (p.readable) { to = &p; break; }
        Json fits = Json::object();
        for (const auto& [key, v] : values.items()) {
            // Axles have to be as many as the car has; a pair of revs is written only where the file has one.
            const bool perAxle = key == "kerb_weight" || key == "powered_axle", pair = key.starts_with("rpm_range");
            if (!to || (perAxle && to->values.value(key, Json::array()).size() != v.size()) || (pair && !to->values.contains(key))) missing.push_back(part + "." + key);
            else if (to->values.value(key, Json()) != v) fits[key] = v;
        }
        if (!fits.empty()) out[part == "physics" ? part : part + "/" + fileName(*to)] = fits;
    }
    Garage::validate(out);
    return out;
}

void keepHistory(const Json& before, Json& after, const std::string& by, const std::string& at) {
    constexpr size_t kKept = 60;
    for (Json& s : after["setups"]) {
        Json was, history = Json::array();                            // null: a new setup
        if (before.contains("setups")) for (const Json& o : before["setups"]) if (o["id"] == s["id"]) { was = o["values"]; history = o.value("history", Json::array()); }
        s["history"] = history;
        if (was.is_null()) continue;
        const auto note = [&](const std::string& file, const std::string& key, const Json& a, const Json& b) {
            Json& h = s["history"];
            // Turning one knob is one change, however many steps it takes.
            if (!h.empty() && h.back()["file"] == file && h.back()["key"] == key && h.back()["by"] == by && h.back().value("at", "").substr(0, 16) == at.substr(0, 16)) { h.back()["now"] = b; if (h.back()["was"] == b) h.erase(h.size() - 1); return; }
            h.push_back({{"at", at}, {"by", by}, {"file", file}, {"key", key}, {"was", a}, {"now", b}});
            if (h.size() > kKept) h.erase(0);
        };
        const Json& now = s["values"];
        for (const auto& [file, values] : was.items()) for (const auto& [key, v] : values.items()) if (!now.value(file, Json::object()).contains(key)) note(file, key, v, nullptr);
        for (const auto& [file, values] : now.items()) for (const auto& [key, v] : values.items()) if (const Json o = was.value(file, Json::object()).value(key, Json()); o != v) note(file, key, o, v);
    }
}

std::string setupPackage(const Garage& g, const Json& all) {
    std::map<std::string, Json> cars;
    const Json entries = all.value("cars", Json::object());
    for (const auto& [id, c] : entries.items()) if (Json v = activeValues(all, id); !v.empty()) cars[id] = std::move(v);
    return g.build(cars, activeValues(all, all.value("physicsCar", "")).value("physics", Json::object()));
}
}
