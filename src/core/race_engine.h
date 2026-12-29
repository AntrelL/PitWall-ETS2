#pragma once
// Race control: guides the driver into the start box, runs the lights, times the
// gates and records the run. Pure logic: fed with motion samples, no clocks, no I/O.
#include <functional>
#include <random>
#include "run.h"
#include "timing_check.h"

namespace pitwall {

enum class Phase {
    NoTrack,   // nothing selected, or the track cannot be raced
    Idle,      // track selected, timing is off
    Approach,  // armed, the driver has to reach the start
    Staged,    // standing in the box correctly, lights are about to start
    Lights,    // red lights are coming on
    Running
};
const char* phaseName(Phase p);

// Where the vehicle stands relative to its place on the grid.
struct Staging {
    double distance = 0;      // straight-line distance to the place, m
    double along = 0;         // m along the driving direction, negative = before the line
    double forward = 0;       // m to go forward to the place, negative = too far
    double side = 0;          // m, positive = the car is right of the place
    double headingError = 0;  // degrees, positive = nose points left of where it should
    bool inBox = false, straight = false, stopped = false;
    std::string hint;         // instruction for the driver
};

struct EngineEvent {
    std::string type;         // "phase", "gate", "lap", "finish", "warning", "info"
    std::string text;
};

class RaceEngine {
public:
    static constexpr double kMaxHeadingError = 10, kStopSpeed = 0.3;
    static constexpr double kFalseStartMove = 0.3, kGateHeight = 7, kTraceStep = 0.05;
    // The next line also counts when it is passed beside the road, up to this far from its end.
    static constexpr double kWideMargin = 30;
    static constexpr double kGap = 0.25;               // s, a longer pause between two frames makes a crossing inexact
    // Farther from the route than the first number is an excursion, closer than the second ends it.
    static constexpr double kOffRoute = 40, kBackOnRoute = 20;

    std::function<void(const EngineEvent&)> onEvent;
    std::function<void(Run&&)>              onRun;
    bool autoRearm = true;                    // go back to Approach after every run

    explicit RaceEngine(uint32_t seed = std::random_device{}()) : rng_(seed) {}

    void setTrack(std::optional<Track> track);
    void setReference(std::optional<Run> run);         // run to compute deltas against
    void setBestSectors(std::vector<double> s) { bestSectors_ = std::move(s); }
    void setVehicle(std::string v) { vehicle_ = std::move(v); }
    // Metres from the reference point of the car to its front axle, which is what crosses the lines. Fixed during a run.
    void setFrontAxle(double ahead) { if (phase_ != Phase::Running) axle_ = ahead; }
    const TimingCheck& timing() const { return timing_; }
    void setSlot(int slot);                            // place on the grid, from 0; not during a run
    void arm();
    // A race with a common start: stands on the place until somebody else gives the time of the lights. No new start is awaited after the run.
    bool armTogether();                                // false during a run or without a track
    bool together() const { return together_; }
    bool ready() const { return phase_ == Phase::Staged && last_.t - stagedSince_ >= 2; }
    bool startTogether(double light, double go);       // seconds from now; false when the car is not ready
    static constexpr double kJumpPenalty = 5;          // s for leaving before the lights go out: nobody waits for a second try
    void stop();                                       // abort the run or disarm
    void connectionLost();
    // Pit stop: the clock of the run stands while the game saves and loads, whatever happens to its own clock.
    bool hold();                                       // false when no run is on
    bool held() const { return held_; }
    void release(const MotionSample& s, PitStop stop); // goes on from this sample; stop.seconds is what the clock is charged with
    double fuelPerMetre() const;                       // measured in this run, 0 = not known yet
    void feed(const MotionSample& s);

    Phase phase() const { return phase_; }
    const std::optional<Track>& track() const { return track_; }
    const std::optional<Run>& reference() const { return reference_; }
    const Run& current() const { return run_; }
    int slot() const { return track_ ? std::min(slot_, track_->grid.slots - 1) : 0; }
    Vec2 place() const { return place_.at; }
    const Staging& staging() const { return staging_; }
    double elapsed() const { return phase_ == Phase::Running ? last_.t - t0_ : 0; }
    std::optional<double> delta() const { return delta_; }
    int nextGate() const { return nextGate_; }
    int lap() const { return lap_; }
    // Where the driver should steer: the route ahead, or the way back to it. Empty without a route.
    std::optional<Vec2> guide() const { return phase_ == Phase::Running ? guide_ : std::nullopt; }
    bool offRoute() const { return offRoute_; }
    double routeOffset() const { return routeOffset_; }
    Json status() const;

private:
    void setPhase(Phase p);
    void emit(const char* type, std::string text) { if (onEvent) onEvent({type, std::move(text)}); }
    void begin(double t, const MotionSample& s);
    void feedStart(const MotionSample& s, bool continuous);
    void feedRunning(const MotionSample& s);
    void passGate(int gate, double t, double speed);
    void completeLap(double t);
    void finish(bool finished, const std::string& reason);
    void violation(const std::string& text);
    void record(const MotionSample& s, double t);
    void updateDelta();
    void updateRoute(const MotionSample& s);
    Vec2 routeAt(double distance) const;
    // Crossing of the front axle, 0..1 of the time between previous and current sample; +1 forward, -1 backward.
    int crossing(const Gate& g, const MotionSample& a, const MotionSample& b, double& f, double margin = 0, bool* wide = nullptr) const;

    std::optional<Track> track_;
    std::optional<Run> reference_;
    std::vector<double> bestSectors_;
    std::string vehicle_;
    double axle_ = 0;
    TimingCheck timing_;
    std::mt19937 rng_;

    Phase phase_ = Phase::NoTrack;
    bool haveLast_ = false, held_ = false;
    MotionSample last_{};
    Staging staging_;
    int slot_ = 0;
    Slot place_;                                       // of the current slot

    double stagedSince_ = 0, lightsAt_ = 0, goAt_ = 0;
    MotionSample stagedAt_{};
    int falseStarts_ = 0;
    bool together_ = false, jumped_ = false;

    Run run_;
    double t0_ = 0, lapStart_ = 0, lastPass_ = 0, lastTrace_ = -1;
    double startFuel_ = 0, startDamage_ = 0;
    bool lapValid_ = true, leftBox_ = false, moved_ = false;
    int lap_ = 0, nextGate_ = 0;
    size_t refIndex_ = 0;
    std::optional<double> delta_;

    std::vector<Vec2> route_;                 // closed on a circuit
    double routeLength_ = 0, routePos_ = 0, routeOffset_ = 0, routeEnd_ = 0;
    bool offRoute_ = false;
    int excursions_ = 0;
    std::optional<Vec2> guide_;
};

} // namespace pitwall
