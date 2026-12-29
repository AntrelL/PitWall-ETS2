#pragma once
// Race control: guides the driver into the start box, runs the lights, times the
// gates and records the run. Pure logic: fed with motion samples, no clocks, no I/O.
#include <functional>
#include <random>
#include "run.h"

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

// Where the vehicle stands relative to the start line.
struct Staging {
    double distance = 0;      // straight-line distance to the box, m
    double along = 0;         // m along the driving direction, negative = before the line
    double lateral = 0;       // m, positive = right of the centre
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
    // The box is behind the line: from 1 cm to kBoxLength.
    static constexpr double kBoxLength = 8, kMaxHeadingError = 10, kStopSpeed = 0.3;
    static constexpr double kFalseStartMove = 0.3, kGateHeight = 7, kTraceStep = 0.05;

    std::function<void(const EngineEvent&)> onEvent;
    std::function<void(Run&&)>              onRun;
    bool autoRearm = true;                    // go back to Approach after every run

    explicit RaceEngine(uint32_t seed = std::random_device{}()) : rng_(seed) {}

    void setTrack(std::optional<Track> track);
    void setReference(std::optional<Run> run);         // run to compute deltas against
    void setBestSectors(std::vector<double> s) { bestSectors_ = std::move(s); }
    void setVehicle(std::string v) { vehicle_ = std::move(v); }
    void arm();
    void stop();                                       // abort the run or disarm
    void connectionLost();
    void feed(const MotionSample& s);

    Phase phase() const { return phase_; }
    const std::optional<Track>& track() const { return track_; }
    const std::optional<Run>& reference() const { return reference_; }
    const Run& current() const { return run_; }
    const Staging& staging() const { return staging_; }
    double elapsed() const { return phase_ == Phase::Running ? last_.t - t0_ : 0; }
    std::optional<double> delta() const { return delta_; }
    int nextGate() const { return nextGate_; }
    int lap() const { return lap_; }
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
    // Interpolated crossing 0..1 between previous and current sample; +1 forward, -1 backward.
    int crossing(const Gate& g, const MotionSample& a, const MotionSample& b, double& f) const;

    std::optional<Track> track_;
    std::optional<Run> reference_;
    std::vector<double> bestSectors_;
    std::string vehicle_;
    std::mt19937 rng_;

    Phase phase_ = Phase::NoTrack;
    bool haveLast_ = false;
    MotionSample last_{};
    Staging staging_;

    double stagedSince_ = 0, lightsAt_ = 0, goAt_ = 0;
    MotionSample stagedAt_{};
    int falseStarts_ = 0;

    Run run_;
    double t0_ = 0, lapStart_ = 0, lastPass_ = 0, lastTrace_ = -1;
    double startFuel_ = 0, startDamage_ = 0;
    bool lapValid_ = true, leftBox_ = false, moved_ = false;
    int lap_ = 0, nextGate_ = 0;
    size_t refIndex_ = 0;
    std::optional<double> delta_;
};

} // namespace pitwall
