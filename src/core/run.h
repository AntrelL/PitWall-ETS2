#pragma once
#include <optional>
#include <string>
#include <vector>
#include "telemetry_protocol.h"
#include "track.h"

namespace pitwall {

// One crossing of a timing line. t is seconds from the start of the run.
struct GatePass {
    int    lap = 0;               // 0-based
    int    gate = 0;              // index in Track::gates
    double t = 0;
    double segment = 0;           // time since the previous line
    double speed = 0;             // m/s
    bool   missed = false;        // driven past: t and segment are meaningless
};

struct Lap { double time = 0; bool valid = true; };

// A pit stop inside a run. The clock counts the time of the work, not the time the game needs to save and load.
struct PitStop {
    int    lap = 0;               // 0-based
    double t = 0, seconds = 0;    // when the car has stopped, how long it was held
    double litres = 0, damage = 0;  // filled in, per cent repaired
    std::string setup;            // name of the setup fitted, empty = not changed
    int64_t cost = 0;
};

struct TracePoint {
    float t, x, y, z, heading, speed, rpm, throttle, brake, steer, fuel, dist;
    int   gear;
    float clutch = 0, slip = 0;
};

struct Run {
    std::string id, trackId, trackName, startedAt, vehicle, comment;
    int    trackRevision = 0;
    int    plannedLaps = 0;
    Grid   grid;
    int    slot = 0;                   // place on the grid, from 0
    bool   circuit = true, standingStart = true;
    bool   finished = false;      // reached the finish; otherwise DNF
    bool   valid = true;          // finished without violations
    std::vector<std::string> notes;
    double total = 0;             // s, finish time or time until retirement
    double reaction = -1;         // s after lights out, -1 = flying start
    int    falseStarts = 0;
    double penalty = 0;           // s, not part of the total; counts in the result of a race
    double distance = 0, topSpeed = 0, fuelUsed = 0, damage = 0;
    std::vector<GatePass> passes;
    std::vector<Lap> laps;
    std::vector<PitStop> stops;
    std::vector<Gate> gates;      // track geometry at the time of the run
    std::vector<Vec2> path;
    std::vector<TracePoint> trace;

    double bestLap() const {
        double best = 0;
        for (const Lap& l : laps) if (l.valid && (best == 0 || l.time < best)) best = l.time;
        return best;
    }
};

Json runSummary(const Run& r);            // everything except gates, path and trace
Json runToJson(const Run& r);
Run  runFromJson(const Json& j);

} // namespace pitwall
