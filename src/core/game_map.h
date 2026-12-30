#pragma once
// Roads of the game itself, read from its archives: map sectors, road types and junctions ("prefabs").
// The layout of the files is described by ts-map (MIT, (c) 2017 Dario Wouters), see thirdparty/README.md.
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "archive.h"
#include "geometry.h"

namespace pitwall {

struct GameRoads {
    struct Node { float x, y, z; };
    // A curve between two nodes. The ends are tied by the nodes and not by their places, so a bridge is not a crossing.
    struct Road {
        uint32_t a, b;
        float ax, az, bx, bz;           // direction of the curve in a and b times its strength: Hermite tangents, m
        float width;                    // m
        uint8_t flags;                  // of the ones below
        uint8_t speed = 0;              // m/s that suit this kind of road, for the fastest way
        uint16_t ferry = 0;             // s on board or boarding, ferries only
    };
    static constexpr uint8_t kJunction = 1;            // a piece of a junction, straight
    static constexpr uint8_t kForward = 2, kBack = 4;  // lanes from a to b, from b to a; junctions have both
    static constexpr uint8_t kFerry = 8;               // a piece of a ferry or a train under the sea, or the way on board
    std::vector<Node> nodes;
    std::vector<Road> roads;
    struct City { std::string name, country; float x, z; };
    std::vector<City> cities;
    // What was read, for the settings page and the tests.
    int sectors = 0, badSectors = 0, unknownLooks = 0, unknownPrefabs = 0;

    Vec2 at(const Road& r, double t) const;            // 0..1
    double length(const Road& r) const;
};

// Token of the game: up to 12 characters packed into a number.
uint64_t scsToken(const std::string& s);

// One map sector (*.base) of format 907. Pure parsing, nothing is looked up.
struct MapSector {
    struct Node { uint64_t id; float x, y, z; double heading; };
    struct Road { uint64_t look, a, b; uint8_t guard; bool hidden, left; };          // left: traffic drives on the left
    struct Prefab { uint64_t model; std::vector<uint64_t> nodes; uint8_t guard, origin; bool hidden; };
    std::vector<Node> nodes;
    std::vector<Road> roads;
    std::vector<Prefab> prefabs;
    struct City { uint64_t city, node; float width, height; bool hidden; };
    std::vector<City> cities;
    struct Ferry { uint64_t port, node; };
    std::vector<Ferry> ferries;
    static std::optional<MapSector> parse(const std::string& data);       // nothing: damaged or another format
};

// Plan of a junction (*.ppd).
struct PrefabPlan {
    struct Node { float x, z, dx, dz; };
    struct Point { float x, y, z; int lanes; std::vector<int> next; };    // lanes: -1 = corner of an area, -2 = as many as the road has
    std::vector<Node> nodes;
    std::vector<Point> points;
    static std::optional<PrefabPlan> parse(const std::string& data);
};

// All archives of the game folder and the mods over them, the last mod is the strongest. stop ends the work early; nothing: no game there or stopped.
std::optional<GameRoads> readGameRoads(const fs::path& game, const std::vector<fs::path>& mods, const std::atomic<bool>& stop);
// The mods that change the map: cars and sounds are of no interest here.
std::vector<fs::path> mapMods(const std::vector<fs::path>& mods);
// Changes when the game was updated, a DLC added or another map mod is in use.
std::string gameRoadsStamp(const fs::path& game, const std::vector<fs::path>& mods);

// The mods of the last profile in game.log.txt, in the order the game puts them over each other. Nothing: no profile was loaded yet.
// Paths are the ones the game sees, under Proton those of its prefix.
std::optional<std::vector<std::string>> modsInLog(const std::string& log);
std::string packRoads(const GameRoads& r);
std::optional<GameRoads> unpackRoads(const std::string& data);
}
