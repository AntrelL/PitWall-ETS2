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

Slot Track::slot(int i) const {
    const Gate& g = gates.front();
    const double back = grid.first + i * grid.spacing, side = grid.slots < 2 ? 0 : g.width / 4 * ((i % 2 == 0) == grid.poleRight ? 1 : -1);
    const auto straight = [&] { const Vec2 d = headingToDir(g.heading); return Slot{Vec2{g.x, g.z} - d * back + rightOf(d) * side, g.heading}; };
    if (grid.slots < 2 || path.size() < 2) return straight();
    std::vector<Vec2> road = path;
    if (circuit && path.size() > 2) road.push_back(path.front());
    const PathPoint line = nearestOnPath(road, {g.x, g.z});
    // The route may be drawn against the driving direction; then its beginning is ahead.
    const Vec2 there = road[line.segment + 1] - road[line.segment];
    const double sign = dot(there, headingToDir(g.heading)) < 0 ? -1 : 1, middle = dot(Vec2{g.x, g.z} - (road[line.segment] + there * line.fraction), rightOf(headingToDir(g.heading)));
    double total = 0;
    for (size_t k = 0; k + 1 < road.size(); ++k) total += length(road[k + 1] - road[k]);
    double d = line.distance - sign * back;
    if (circuit && total > 0) d = std::fmod(std::fmod(d, total) + total, total);
    if (line.offset > g.width || d < 0 || d > total) return straight();          // no road there
    const auto on = [&](double at) {
        if (circuit) at = std::fmod(std::fmod(at, total) + total, total);
        for (size_t k = 0; k + 1 < road.size(); ++k) {
            const double len = length(road[k + 1] - road[k]);
            if (at <= len && len > 0) return road[k] + (road[k + 1] - road[k]) * (at / len);
            at -= len;
        }
        return road.back();
    };
    // The direction is taken over 6 m: points of a recorded route are not exact.
    const Vec2 dir = (on(d + 3) - on(d - 3)) * sign;
    if (length(dir) < 1) return straight();
    const Vec2 unit = dir * (1 / length(dir));
    return {on(d) + rightOf(unit) * (middle + side), dirToHeading(unit)};
}

bool Track::sameTiming(const Track& o) const {
    if (circuit != o.circuit || standingStart != o.standingStart || gates.size() != o.gates.size()) return false;
    if (standingStart && (std::abs(grid.first - o.grid.first) > 0.01 || (grid.slots > 1 && o.grid.slots > 1 && std::abs(grid.spacing - o.grid.spacing) > 0.01))) return false;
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

void to_json(Json& j, const Grid& g) { j = {{"slots", g.slots}, {"first", g.first}, {"spacing", g.spacing}, {"tolerance", g.tolerance}, {"poleRight", g.poleRight}}; }
void from_json(const Json& j, Grid& g) {
    g.slots = std::clamp(j.value("slots", 1), 1, 20);
    g.tolerance = std::clamp(j.value("tolerance", 1.5), 0.3, 4.0);
    g.first = std::clamp(j.value("first", 4.0), g.tolerance + 0.1, 40.0);        // the whole place is behind the line
    g.spacing = std::clamp(j.value("spacing", 8.0), 4.0, 30.0);
    g.poleRight = j.value("poleRight", false);
}

void to_json(Json& j, const Track& t) {
    const auto list = [](const std::vector<Vec2>& points) {
        Json a = Json::array();
        for (const Vec2& p : points) a.push_back({std::round(p.x * 10) / 10, std::round(p.z * 10) / 10});
        return a;
    };
    j = {{"id", t.id}, {"name", t.name}, {"notes", t.notes}, {"circuit", t.circuit},
         {"standingStart", t.standingStart}, {"grid", t.grid}, {"laps", t.laps}, {"revision", t.revision},
         {"gates", t.gates}, {"path", list(t.path)}, {"points", list(t.points)}, {"createdAt", t.createdAt}, {"updatedAt", t.updatedAt}};
}
void from_json(const Json& j, Track& t) {
    t.id = j.value("id", "");
    t.name = j.value("name", "Без названия");
    t.notes = j.value("notes", "");
    t.circuit = j.value("circuit", true);
    t.standingStart = j.value("standingStart", true);
    t.grid = j.value("grid", Grid{});
    t.laps = std::clamp(j.value("laps", 3), 0, 999);
    t.revision = j.value("revision", 1);
    t.gates = j.value("gates", std::vector<Gate>{});
    t.createdAt = j.value("createdAt", "");
    t.updatedAt = j.value("updatedAt", "");
    const auto list = [&](const char* key, std::vector<Vec2>& out) {
        out.clear();
        if (j.contains(key)) for (const Json& p : j.at(key)) out.push_back({p.at(0).get<double>(), p.at(1).get<double>()});
    };
    list("path", t.path); list("points", t.points);
}

} // namespace pitwall
