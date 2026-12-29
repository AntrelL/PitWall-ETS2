#pragma once
// Cars found in mod packages, their setups and the mod that brings a setup into the game.
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "archive.h"
#include "track.h"

namespace pitwall {

struct Field {
    enum Kind { Number, Flag, Range, List, Curve, Whole };       // Range: (a, b); List: one number per line; Curve: (rpm, share) per line
    const char* part;                                     // engine, transmission, chassis, f_tire, r_tire, physics
    const char* key;                                      // attribute of the definition
    Kind kind;
    double min, max;
};
const std::vector<Field>& setupFields();

struct Part { std::string file, name, source; bool readable = false; Json values = Json::object(); };   // file: path in the package

struct Car {
    std::string id, name, package, icon;                  // icon: jpg bytes
    bool packed = false;                                  // the package is inside a zip: the game sees it only after unpacking
    std::vector<Part> engines, transmissions, chassis, frontTires, rearTires;
    const std::vector<Part>& parts(const std::string& part) const;       // by the name used in setups; throws when unknown
};

// What the running game reports about the vehicle.
struct Fitted { std::string id; double rpmLimit = 0, differential = 0; std::vector<double> ratios; };

class Garage {
public:
    static constexpr const char* kPackage = "pitwall_setup.scs";

    void scan(const std::vector<fs::path>& modFolders, const fs::path& gameFolder);
    const std::map<std::string, Car>& cars() const { return cars_; }
    const std::vector<std::string>& unreadable() const { return unreadable_; }    // packages that could not be opened
    const std::optional<Part>& physics() const { return physics_; }

    // Setup: {"engine/file.sii": {"torque": 3000, ...}, ..., "physics": {...}}. Throws when a value is not allowed.
    static void validate(const Json& setup);
    // The package with the given setups; physics is one for all vehicles. Empty when there is nothing to change.
    std::string build(const std::map<std::string, Json>& setups, const Json& physics) const;
    // The same package without setups. It changes nothing, but can be turned on and put in its place in the mod manager once and for all.
    static std::string emptyPackage();
    // Which of the parts the game uses now and whether they carry the setup: "setup", "factory", "other", "unknown".
    Json compare(const Fitted& f, const Json& setup) const;

private:
    std::string text(const std::string& file) const;       // with includes put in
    std::map<std::string, Car> cars_;
    std::map<std::string, std::string> texts_;             // expanded definitions of the parts
    std::optional<Part> physics_;
    std::vector<std::string> unreadable_;
};

// Where the zones of the rev counter begin: working range, time to shift, danger. From the torque curve, the limiter
// and the gears: green is where the revs stay when shifting up in time. All zeros when the limit is unknown.
struct RevZones { double green = 0, yellow = 0, red = 0; };
RevZones revZones(const Json& engine, double limit = 0, const std::vector<double>& ratios = {});

// Id used in folders: the game reports "vehicle.bte39" or "bte39".
std::string carId(std::string reported);
}
