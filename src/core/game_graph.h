#pragma once
// The way along the roads of the game (GameRoads). RoadGraph does the same for roads that were only driven.
#include <mutex>
#include <thread>
#include "game_map.h"
#include "road_graph.h"

namespace pitwall {

class GameGraph {
public:
    explicit GameGraph(GameRoads roads);
    const GameRoads& roads() const { return r_; }
    // onRoad is false when a point is off the roads or there is no way. An exact point is the end of another leg:
    // only the road it lies on counts, so that the legs of a route meet.
    // "fast" looks for the least time instead of the least distance.
    RouteLeg leg(Vec2 from, Vec2 to, bool exactFrom = false, bool exactTo = false, bool fast = false) const;
    // For the interface, 16-bit numbers. A tile: records of width x 4 (below zero: a junction), a, b and both tangents, in quarters
    // of a metre from the corner of the tile. The overview: straight pieces ax, az, bx, bz in units of 4 m.
    std::string packTile(int x, int z) const;
    std::string packOverview() const;
    std::vector<Vec2> ferries() const;                // pairs of points
    // Roads that touch a square of the map; a road longer than a square belongs to several of them.
    const std::vector<uint32_t>& tile(int x, int z) const;
    static constexpr int kTile = 2048;                // m
private:
    struct Edge { uint32_t to, road; };
    struct Place { uint32_t road; double t, off; };
    static constexpr double kCell = 128, kSnap = 80, kSame = 12, kWrongWay = 4, kTop = 36;      // kTop: the highest speed of a road
    static int64_t key(int64_t x, int64_t z) { return (x << 32) ^ (z & 0xFFFFFFFF); }
    std::vector<Place> snap(Vec2 p, double beside) const;            // the nearest road and the ones right beside it, the nearest first
    double cost(uint32_t road, bool forward, bool fast) const;    // m or s
    void trace(std::vector<Vec2>& path, uint32_t road, double from, double to) const;
    GameRoads r_;
    std::vector<float> length_;
    std::vector<uint32_t> first_;                     // edges of the node i: first_[i] .. first_[i + 1]
    std::vector<Edge> edges_;
    std::unordered_map<int64_t, std::vector<uint32_t>> cells_, tiles_;
};

// Reads the roads in a thread and keeps them in a file, because reading the archives takes several seconds.
class GameWorld {
public:
    enum class Status { None, Reading, Ready, Failed };
    ~GameWorld() { stop(); }
    // Nothing happens when this folder with these mods is read or being read.
    void start(const fs::path& game, const std::vector<fs::path>& mods, const fs::path& cache);
    void stop();
    Status status() const { std::lock_guard l(mutex_); return status_; }
    std::shared_ptr<const GameGraph> graph() const { std::lock_guard l(mutex_); return graph_; }
    std::vector<std::string> mods() const { std::lock_guard l(mutex_); return names_; }      // map mods in use
    bool takeChange() { std::lock_guard l(mutex_); const bool c = changed_; changed_ = false; return c; }
private:
    void set(Status s, std::shared_ptr<const GameGraph> g, std::vector<std::string> names = {}) { std::lock_guard l(mutex_); status_ = s; graph_ = std::move(g); names_ = std::move(names); changed_ = true; }
    mutable std::mutex mutex_;
    std::thread worker_;
    std::atomic<bool> stop_{false};
    void halt();
    fs::path game_;
    std::vector<fs::path> mods_;
    std::string stamp_;                               // of the roads that are loaded; belongs to the thread while it runs
    Status status_ = Status::None;
    std::shared_ptr<const GameGraph> graph_;
    std::vector<std::string> names_;
    bool changed_ = false;
};
}
