#include "team.h"
#include <set>
#include <stdexcept>

namespace pitwall {

static Json checkedPeople(const Json& team) {
    const auto text = [](const Json& e, const char* key, size_t limit) { const std::string s = e.value(key, ""); if (s.size() > limit) throw std::runtime_error("Слишком длинный текст"); return s; };
    const auto color = [&](const Json& e) { const std::string s = text(e, "color", 7); if (!s.empty() && (s.size() != 7 || s[0] != '#' || s.find_first_not_of("0123456789abcdef", 1) != std::string::npos)) throw std::runtime_error("Неверный цвет"); return s; };
    const Json given = team.value("teams", Json::array()), crowd = team.value("people", Json::array());
    if (!given.is_array() || !crowd.is_array() || given.size() > 20 || crowd.size() > 100) throw std::runtime_error("Слишком много команд или участников");
    Json teams = Json::array(), people = Json::array();
    std::set<std::string> ids, members;
    for (const Json& t : given) {
        const std::string id = text(t, "id", 64), name = text(t, "name", 80);
        if (id.empty() || !ids.insert(id).second) throw std::runtime_error("Запись повреждена");
        if (name.empty()) throw std::runtime_error("Введите название команды");
        teams.push_back({{"id", id}, {"name", name}, {"color", color(t)}, {"pit", text(t, "pit", 64)}, {"key", text(t, "key", 20)}});
    }
    std::string self;
    for (const Json& p : crowd) {
        const std::string id = text(p, "id", 64), name = text(p, "name", 80), role = text(p, "role", 20), of = text(p, "team", 64);
        if (id.empty() || !members.insert(id).second) throw std::runtime_error("Запись повреждена");
        if (name.empty()) throw std::runtime_error("Введите имя участника");
        if (role != "driver" && role != "engineer") throw std::runtime_error("Неизвестная роль");
        people.push_back({{"id", id}, {"name", name}, {"role", role}, {"team", ids.count(of) ? of : ""}, {"color", color(p)}, {"car", text(p, "car", 200)}});     // a deleted team leaves its people
        if (role == "driver" && id == team.value("self", "")) self = id;
    }
    return {{"teams", teams}, {"people", people}, {"self", self}};
}

Json checkedTeam(const Json& team) {
    Json all = checkedPeople(team);
    static const std::set<std::string> kinds{"purchase", "repair", "tuning", "fuel", "fine", "prize", "other"};
    Json out = Json::array();
    std::set<std::string> ids;
    const auto text = [](const Json& e, const char* key, size_t limit) { const std::string s = e.value(key, ""); if (s.size() > limit) throw std::runtime_error("Слишком длинный текст"); return s; };
    for (const Json& e : team.value("entries", Json::array())) {
        const std::string id = text(e, "id", 64), kind = text(e, "kind", 20);
        if (id.empty() || !ids.insert(id).second) throw std::runtime_error("Запись повреждена");
        if (!kinds.count(kind)) throw std::runtime_error("Неизвестный вид расхода");
        const Json& sum = e.at("sum");
        if (!sum.is_number() || !std::isfinite(sum.get<double>()) || std::abs(sum.get<double>()) > 1e12) throw std::runtime_error("Введите сумму числом");
        out.push_back({{"id", id}, {"at", text(e, "at", 40)}, {"driver", text(e, "driver", 200)}, {"car", text(e, "car", 200)}, {"kind", kind}, {"sum", std::llround(sum.get<double>())}, {"note", text(e, "note", 800)}});
    }
    all["entries"] = std::move(out);
    return all;
}

Json teamTotals(const Json& team) {
    int64_t income = 0, expense = 0;
    Json drivers = Json::object(), cars = Json::object(), kinds = Json::object();
    const auto add = [](Json& to, const std::string& key, int64_t sum) { if (!key.empty()) to[key] = to.value(key, int64_t(0)) + sum; };
    for (const Json& e : team.value("entries", Json::array())) {
        const int64_t sum = e.at("sum");
        (sum < 0 ? expense : income) += sum;
        add(drivers, e.value("driver", ""), sum); add(cars, e.value("car", ""), sum); add(kinds, e.value("kind", ""), sum);
    }
    return {{"all", {{"income", income}, {"expense", -expense}, {"balance", income + expense}}}, {"drivers", drivers}, {"cars", cars}, {"kinds", kinds}};
}

} // namespace pitwall
