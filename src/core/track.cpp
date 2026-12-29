#include "track.h"

namespace pitwall {

std::string Track::problem() const {
    if (gates.empty()) return "Поставьте линию старта";
    if (!circuit && gates.size() < 2) return "Для трассы из точки в точку нужна линия финиша";
    for (size_t i = 0; i < gates.size(); ++i)
        for (size_t j = i + 1; j < gates.size(); ++j)
            if (length(Vec2{gates[i].x, gates[i].z} - Vec2{gates[j].x, gates[j].z}) < 5 &&
                std::abs(wrapHalfTurn(gates[i].heading - gates[j].heading)) < 0.25)
                return "Линии «" + gates[i].name + "» и «" + gates[j].name + "» стоят слишком близко";
    return {};
}

bool Track::sameTiming(const Track& o) const {
    if (circuit != o.circuit || standingStart != o.standingStart || gates.size() != o.gates.size()) return false;
    for (size_t i = 0; i < gates.size(); ++i) {
        const Gate &a = gates[i], &b = o.gates[i];
        if (a.id != b.id || std::abs(a.x - b.x) > 0.01 || std::abs(a.z - b.z) > 0.01 ||
            std::abs(wrapHalfTurn(a.heading - b.heading)) > 1e-4 || std::abs(a.width - b.width) > 0.01) return false;
    }
    return true;
}

void to_json(Json& j, const Gate& g) {
    j = {{"id", g.id}, {"name", g.name}, {"x", g.x}, {"y", g.y}, {"z", g.z},
         {"heading", g.heading}, {"width", g.width}, {"hasHeight", g.hasHeight}};
}
void from_json(const Json& j, Gate& g) {
    j.at("id").get_to(g.id);
    g.name = j.value("name", "");
    j.at("x").get_to(g.x);
    j.at("z").get_to(g.z);
    g.y = j.value("y", 0.0);
    g.heading = wrapTurn(j.value("heading", 0.0));
    g.width = std::clamp(j.value("width", 14.0), 3.0, 200.0);
    g.hasHeight = j.value("hasHeight", false);
}

void to_json(Json& j, const Track& t) {
    Json path = Json::array();
    for (const Vec2& p : t.path) path.push_back({std::round(p.x * 10) / 10, std::round(p.z * 10) / 10});
    j = {{"id", t.id}, {"name", t.name}, {"notes", t.notes}, {"circuit", t.circuit},
         {"standingStart", t.standingStart}, {"laps", t.laps}, {"revision", t.revision},
         {"gates", t.gates}, {"path", std::move(path)}, {"createdAt", t.createdAt}, {"updatedAt", t.updatedAt}};
}
void from_json(const Json& j, Track& t) {
    t.id = j.value("id", "");
    t.name = j.value("name", "Без названия");
    t.notes = j.value("notes", "");
    t.circuit = j.value("circuit", true);
    t.standingStart = j.value("standingStart", true);
    t.laps = std::clamp(j.value("laps", 3), 0, 999);
    t.revision = j.value("revision", 1);
    t.gates = j.value("gates", std::vector<Gate>{});
    t.createdAt = j.value("createdAt", "");
    t.updatedAt = j.value("updatedAt", "");
    t.path.clear();
    if (j.contains("path"))
        for (const Json& p : j.at("path")) t.path.push_back({p.at(0).get<double>(), p.at(1).get<double>()});
}

} // namespace pitwall
