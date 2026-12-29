#include "pit_stop.h"
#include <stdexcept>

namespace pitwall {

PitPlan planStop(const PitRules& r, const PitOrder& o, double fuel, double capacity, double damage, double fuelPerLap) {
    PitPlan p;
    const double room = std::max(0.0, capacity - fuel);
    if (o.fuel == "full") p.litres = room;
    else if (o.fuel == "litres") p.litres = std::min(room, o.amount);
    else if (o.fuel == "laps") {
        p.unknownLap = fuelPerLap <= 0;
        if (!p.unknownLap) p.litres = std::clamp(o.amount * fuelPerLap - fuel, 0.0, room);
    }
    if (o.repair) p.damage = std::clamp(damage, 0.0, 1.0) * 100;
    p.seconds = r.base + p.litres / r.pump + p.damage * r.repairTime + (o.install ? r.setupTime : 0);
    p.fuelCost = std::llround(p.litres * r.fuelPrice);
    p.repairCost = std::llround(p.damage * r.repairPrice);
    p.setupCost = o.install ? std::llround(r.setupPrice) : 0;
    return p;
}

Json pitRulesJson(const PitRules& r) {
    return {{"radius", r.radius}, {"base", r.base}, {"pump", r.pump}, {"repairTime", r.repairTime}, {"setupTime", r.setupTime},
            {"fuelPrice", r.fuelPrice}, {"repairPrice", r.repairPrice}, {"setupPrice", r.setupPrice}};
}
Json pitOrderJson(const PitOrder& o) {
    return {{"fuel", o.fuel}, {"amount", o.amount}, {"repair", o.repair}, {"install", o.install}, {"car", o.car}, {"setup", o.setup}};
}

static double number(const Json& j, const char* key, double usual, double low, double high) {
    if (!j.contains(key)) return usual;
    const Json& v = j.at(key);
    if (!v.is_number() || !(v.get<double>() >= low && v.get<double>() <= high)) throw std::runtime_error("Недопустимое значение в правилах пит-стопа");
    return v;
}
PitRules pitRulesFrom(const Json& j) {
    const PitRules d;
    return {number(j, "radius", d.radius, 3, 200), number(j, "base", d.base, 0, 600), number(j, "pump", d.pump, 0.1, 100), number(j, "repairTime", d.repairTime, 0, 60),
            number(j, "setupTime", d.setupTime, 0, 3600), number(j, "fuelPrice", d.fuelPrice, 0, 1e6), number(j, "repairPrice", d.repairPrice, 0, 1e6), number(j, "setupPrice", d.setupPrice, 0, 1e8)};
}
PitOrder pitOrderFrom(const Json& j) {
    PitOrder o;
    o.fuel = j.value("fuel", o.fuel);
    if (o.fuel != "none" && o.fuel != "full" && o.fuel != "litres" && o.fuel != "laps") throw std::runtime_error("Недопустимое значение в правилах пит-стопа");
    o.amount = number(j, "amount", 0, 0, 10000);
    o.repair = j.value("repair", o.repair); o.install = j.value("install", false);
    o.car = j.value("car", ""); o.setup = j.value("setup", "");
    if (o.car.size() > 128 || o.setup.size() > 64) throw std::runtime_error("Слишком длинный текст");
    return o;
}

} // namespace pitwall
