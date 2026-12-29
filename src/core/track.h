#pragma once
#include <string>
#include <vector>
#include "geometry.h"
#include "json.hpp"

namespace pitwall {

using Json = nlohmann::json;

// A timing line across the road. It triggers only when crossed along its heading.
struct Gate {
    std::string id, name;
    double x = 0, y = 0, z = 0;
    double heading = 0;       // driving direction, SCS turn fraction
    double width = 14;        // m, full width of the line
    bool   hasHeight = false; // y is known (gate was placed from the vehicle, not by mouse)
};

// Places of a standing start. The place is where the reference point of the car has to stop.
struct Grid {
    int    slots = 1;             // one place stands in the middle, more of them in two staggered columns
    double first = 4;             // m from the line back to the first place
    double spacing = 8;           // m between neighbouring places along the road
    double tolerance = 1.5;       // m, allowed offset in any direction
    bool   poleRight = false;     // side of the first place
};
struct Slot { Vec2 at; double heading = 0; };

// Gate order is driving order: gates[0] is the start. On a sprint the last gate is the
// finish; on a circuit the start line closes the lap.
struct Track {
    std::string id, name, notes;
    bool circuit = true;
    bool standingStart = true;    // lights and a stop in the box, otherwise flying start
    Grid grid;                    // standing start only
    int  laps = 3;                // circuit only, 0 = until stopped by the engineer
    int  revision = 1;            // grows when timing geometry changes; runs compare inside one revision
    std::vector<Gate> gates;
    std::vector<Vec2> path;       // optional racing route shown on the map and HUD
    std::vector<Vec2> points;     // the route was found through these points, only for editing it further
    std::string createdAt, updatedAt;

    size_t gatesPerLap() const { return gates.size(); }
    size_t sectorCount() const { return circuit ? gates.size() : (gates.empty() ? 0 : gates.size() - 1); }
    // Place number i, counted from 0. Several places follow the bends of the route. Mirrored by gridSlot() in map.js.
    Slot slot(int i) const;
    // Empty string when the track can be raced, otherwise the reason in Russian.
    std::string problem() const;
    bool sameTiming(const Track& other) const;
};

void to_json(Json& j, const Gate& g);
void from_json(const Json& j, Gate& g);
void to_json(Json& j, const Grid& g);
void from_json(const Json& j, Grid& g);
void to_json(Json& j, const Track& t);
void from_json(const Json& j, Track& t);

} // namespace pitwall
