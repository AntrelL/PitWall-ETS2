#pragma once
// Simulated driver on a closed circuit: lets the whole program run without the game
// and feeds the tests. It obeys race control: stops in the box, waits for the lights.
#include <random>
#include "race_engine.h"

namespace pitwall {

class DemoDriver {
public:
    explicit DemoDriver(uint32_t seed = 1);
    static std::string demoMod();                     // package with the demo car, like a downloaded one
    static Track demoTrack();
    static Track rallyTrack();                        // a stage from A to B on the same road
    // Advances the simulation. wantStart: the engine waits for a start; go: driving is allowed.
    // before, side: the place on the grid, metres back from the line and right of the road.
    MotionSample step(double dt, bool wantStart, bool go, double before = 4, double side = 0);
    Snapshot snapshot() const;
    void callIn(std::optional<Vec2> box) { box_ = box; }   // drives to this place on the circuit and waits there
    void service(bool repair, double litres) { if (repair) damage_ = 0; fuel_ = std::min(70.0, fuel_ + litres); }
    static Vec2 pitBox();
    void retune();                                    // new pace, called between runs
private:
    Vec2 at(double s, double& heading) const;
    static std::vector<Vec2> line();
    std::vector<Vec2> path_;
    std::vector<double> cum_, limit_;                 // distance and corner speed per vertex
    double total_ = 0, s_ = 0, v_ = 0, t_ = 0, pace_ = 1, wobble_ = 0, fuel_ = 60, damage_ = 0;
    double throttle_ = 0, brake_ = 0, heading_ = 0, accel_ = 0, lateral_ = 0;
    std::mt19937 rng_;
    int gear_ = 0;
    double clutch_ = 0, side_ = 0;
    std::optional<Vec2> box_;
    MotionSample last_{};
};
}
