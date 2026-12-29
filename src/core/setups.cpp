#include "setups.h"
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

std::string setupPackage(const Garage& g, const Json& all) {
    std::map<std::string, Json> cars;
    const Json entries = all.value("cars", Json::object());
    for (const auto& [id, c] : entries.items()) if (Json v = activeValues(all, id); !v.empty()) cars[id] = std::move(v);
    return g.build(cars, activeValues(all, all.value("physicsCar", "")).value("physics", Json::object()));
}
}
