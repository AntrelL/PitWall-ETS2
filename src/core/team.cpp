#include "team.h"
#include <set>
#include <stdexcept>

namespace pitwall {

Json checkedTeam(const Json& team) {
    static const std::set<std::string> kinds{"purchase", "repair", "tuning", "fuel", "fine", "prize", "other"};
    Json out = Json::array();
    std::set<std::string> ids;
    const auto text = [](const Json& e, const char* key, size_t limit) { const std::string s = e.value(key, ""); if (s.size() > limit) throw std::runtime_error("Слишком длинный текст"); return s; };
    for (const Json& e : team.at("entries")) {
        const std::string id = text(e, "id", 64), kind = text(e, "kind", 20);
        if (id.empty() || !ids.insert(id).second) throw std::runtime_error("Запись повреждена");
        if (!kinds.count(kind)) throw std::runtime_error("Неизвестный вид расхода");
        const Json& sum = e.at("sum");
        if (!sum.is_number() || !std::isfinite(sum.get<double>()) || std::abs(sum.get<double>()) > 1e12) throw std::runtime_error("Введите сумму числом");
        out.push_back({{"id", id}, {"at", text(e, "at", 40)}, {"driver", text(e, "driver", 200)}, {"car", text(e, "car", 200)}, {"kind", kind}, {"sum", std::llround(sum.get<double>())}, {"note", text(e, "note", 800)}});
    }
    return {{"entries", out}};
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
