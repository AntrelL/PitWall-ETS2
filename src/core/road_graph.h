#pragma once
// The way along known roads between points of the map. The roads are the ones the driver has driven (RoadMap);
// a network from the game files can later fill the same class.
#include <cstdint>
#include <unordered_map>
#include "store.h"

namespace pitwall {

struct RouteLeg {
    std::vector<Vec2> path;       // from point to point; begins and ends on the road when there is one
    double length = 0;
    bool   onRoad = false;        // false: no known way, a straight line
    bool   ferry = false;         // a part of the way is on board
};

class RoadGraph {
public:
    explicit RoadGraph(const std::vector<RoadMap::Point>& roads);
    // The shortest way through all points in order; closed: also from the last one back to the first.
    std::vector<RouteLeg> route(const std::vector<Vec2>& points, bool closed) const;
    static constexpr double kSnap = 80;               // m, a point farther from every road is not on a road
private:
    struct Edge { uint32_t to; double length; };
    struct Place { Vec2 at; uint32_t segment; };      // segment i is the piece between the nodes i and i + 1
    static constexpr double kCell = 64, kJoin = 30, kSelf = 80;
    static int64_t key(int64_t x, int64_t z) { return (x << 32) ^ (z & 0xFFFFFFFF); }
    template <class F> void around(Vec2 p, double radius, F f) const;       // f(segment, nearest place, distance)
    std::optional<Place> snap(Vec2 p) const;
    RouteLeg leg(Vec2 a, Vec2 b) const;
    std::vector<Vec2> nodes_;
    std::vector<std::vector<Edge>> edges_;
    std::unordered_map<int64_t, std::vector<uint32_t>> cells_;
};

// Following a way: where to steer and how far it still is.
struct Following { Vec2 aim; double left = 0, offset = 0; };
Following follow(const std::vector<Vec2>& path, Vec2 at, double ahead);

} // namespace pitwall
