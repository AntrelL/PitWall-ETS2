#pragma once
// The contents of garage.json: {"cars": {"<id>": {"active", "setups": [{"id", "name", "values"}], "zones"}}, "physicsCar"}.
// Shared by the program and the command line tool car.exe.
#include "garage.h"

namespace pitwall {
Json activeValues(const Json& all, const std::string& car);                 // values of the setup in use, or an empty object
Json ownZones(const Json& all, const std::string& car);                     // [green, yellow, red] set by hand, or an empty array
Json checkedEntry(const Json& entry);                                       // what may be stored for a car; throws a Russian message
Json zonesJson(const RevZones& z);
// Calculated for one engine of the car with the setup in use; limit is needed when the engine file does not tell it.
Json autoZones(const Car& c, const Part& engine, const Json& all, double limit = 0);
std::string setupPackage(const Garage& g, const Json& all);                 // the mod with all setups in use, empty when there are none
}
