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
// A preset is a setup without a car: {"id", "name", "from", "by", "at", "values": {"engine": {...}, "transmission": ...}}.
Json presetValues(const Json& setup);
// The preset as a setup of this car, only the given parts. What the car cannot take is listed in missing as "part.key".
Json presetFor(const Json& preset, const Garage& g, const Car& c, const std::vector<std::string>& parts, Json& missing);
// Keeps in every setup of the new entry what has changed: "history": [{"at", "by", "file", "key", "was", "now"}], the newest last.
void keepHistory(const Json& before, Json& after, const std::string& by, const std::string& at);
std::string setupPackage(const Garage& g, const Json& all);                 // the mod with all setups in use, empty when there are none
}
