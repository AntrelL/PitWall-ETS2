#pragma once
// What is done in a pit stop, how long it takes and what it costs. Pure arithmetic: the steps are in App.
#include "track.h"

namespace pitwall {

struct PitRules {
    double radius = 12;            // m around the marker "Pits"
    double base = 3;               // s, jacks and the crew
    double pump = 2;               // l/s
    double repairTime = 1.5;       // s for one per cent of damage
    double setupTime = 20;         // s
    double fuelPrice = 1.6, repairPrice = 150, setupPrice = 500;       // for a litre, a per cent, a change of the setup
};
struct PitOrder {
    std::string fuel = "full";     // "none", "full", "litres": add so many, "laps": enough for so many laps
    double amount = 0;
    bool repair = true, install = false;
    std::string car, setup;        // used with install; an empty setup is the factory one
};
struct PitPlan {
    double litres = 0, damage = 0;                 // damage: per cent taken away
    double seconds = 0;
    int64_t fuelCost = 0, repairCost = 0, setupCost = 0;
    bool unknownLap = false;                       // "laps" without a measured consumption
    int64_t cost() const { return fuelCost + repairCost + setupCost; }
};
PitPlan planStop(const PitRules& r, const PitOrder& o, double fuel, double capacity, double damage, double fuelPerLap);

Json pitRulesJson(const PitRules& r);
Json pitOrderJson(const PitOrder& o);
PitRules pitRulesFrom(const Json& j);              // missing values are the usual ones; throws a Russian message
PitOrder pitOrderFrom(const Json& j);
}
