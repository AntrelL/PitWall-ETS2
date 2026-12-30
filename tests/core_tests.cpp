#include "game_graph.h"
#include <cstdio>
#include <cstring>
#include <random>
#include "demo.h"
#include "garage.h"
#include "pit_stop.h"
#include "road_graph.h"
#include "setups.h"
#include "team.h"
#include "saves.h"
#include "save_cipher.h"
#include "sii.h"
#include "race_event.h"
#include "sound.h"
#include "standings.h"
#include "store.h"

using namespace pitwall;
static int failures = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, e) do { ++checks; const double a_ = (a), b_ = (b); if (std::abs(a_ - b_) > (e)) { ++failures; std::printf("FAIL %s:%d  %s = %.6f, expected %.6f\n", __FILE__, __LINE__, #a, a_, b_); } } while (0)

static Gate gate(const char* id, double x, double z, double h, double w = 10) { Gate g; g.id = g.name = id; g.x = x; g.z = z; g.heading = h; g.width = w; return g; }

// Straight road to the north (-z).
struct Rig {
    RaceEngine e{1};
    MotionSample s{};
    std::vector<Run> runs;
    std::vector<std::string> warnings;
    explicit Rig(const Track& t) {
        e.onRun = [this](Run&& r) { runs.push_back(std::move(r)); };
        e.onEvent = [this](const EngineEvent& v) { if (v.type == "warning") warnings.push_back(v.text); };
        e.setTrack(t); e.arm();
        s.z = 100; e.feed(s);
    }
    void drive(double vx, double vz, double time, double dt = 0.016) {
        for (double left = time; left > 1e-9; left -= dt) {
            const double d = std::min(dt, left);
            s.t += d; s.x += vx * d; s.z += vz * d; s.speed = float(std::hypot(vx, vz)); e.feed(s);
        }
    }
};
static Track sprint(bool standing) {
    Track t; t.id = "a"; t.circuit = false; t.standingStart = standing;
    t.gates = {gate("S", 0, 0, 0), gate("1", 0, -100, 0), gate("F", 0, -250, 0)};
    return t;
}

static void geometry() {
    NEAR(headingToDir(0).z, -1, 1e-9); NEAR(headingToDir(0.25).x, -1, 1e-9);
    for (double h : {0.0, 0.1, 0.49, 0.75, 0.99}) NEAR(wrapHalfTurn(dirToHeading(headingToDir(h)) - h), 0, 1e-9);
    NEAR(rightOf(headingToDir(0)).x, 1, 1e-9);     // facing north, east is on the right
    const auto p = nearestOnPath({{0, 0}, {10, 0}, {10, 10}}, {12, 5});
    NEAR(p.distance, 15, 1e-9); NEAR(p.offset, 2, 1e-9);
}
static void flyingSprint() {
    Rig r(sprint(false));
    r.drive(0, -37, 12);
    CHECK(r.runs.size() == 1); if (r.runs.empty()) return;
    const Run& run = r.runs[0];
    CHECK(run.finished && run.valid && run.passes.size() == 2);
    NEAR(run.total, 250 / 37.0, 1e-6);             // sub-frame precision
    NEAR(run.passes[0].segment, 100 / 37.0, 1e-6);
    NEAR(run.passes[1].segment, 150 / 37.0, 1e-6);
    CHECK(run.reaction < 0 && r.e.phase() == Phase::Approach);
}
// The time of a crossing against the exact solution: any frame rate, uneven frames, braking and pulling away over a turned line.
static void exactTimes() {
    std::mt19937 g{7};
    const auto random = [&](double a, double b) { return std::uniform_real_distribution<>(a, b)(g); };
    for (const double fps : {20.0, 60.0, 144.0}) for (const double a : {0.0, -12.0, 8.0}) for (const double v0 : {15.0, 60.0}) for (int k = 0; k < 60; ++k) {
        Track t = sprint(false); const double axle = random(0, 2), way = a < 0 ? v0 * v0 / -a * .35 : 150;
        t.gates = {gate("S", 0, 0, 0, 12), gate("F", 0, -way, random(-.08, .08), 12)};
        RaceEngine e{1}; double total = -1; e.onRun = [&](Run&& r) { total = r.finished && r.valid && r.notes.empty() ? r.total : -2; };
        e.setTrack(t); e.setFrontAxle(axle); e.arm();
        const double exact = a == 0 ? way / v0 : (-v0 + std::sqrt(v0 * v0 + 2 * a * way)) / a;
        for (double T = -random(.3, .35); T < exact + .3; T += random(.7, 1.3) / fps) { MotionSample m{}; m.t = T + 10; m.z = axle - v0 * T - a * T * T / 2; m.speed = float(v0 + a * T); e.feed(m); }
        NEAR(total, exact, 1e-5);
    }
    Rig r(sprint(false)); r.drive(0, -20, 9.9); r.drive(0, -20, .4, .4); r.drive(0, -20, 10);            // a hole over line "1"
    CHECK(r.runs.size() == 1 && r.runs[0].valid && r.runs[0].notes.size() == 1); if (!r.runs.empty()) NEAR(r.runs[0].total, 12.5, 1e-6);
    TimingCheck good, bad; MotionSample a{}, b{}; a.speed = b.speed = 50;                                 // positions one step behind the clock now and then
    for (int i = 1; i < 2000; ++i) { a.t = i / 60.0; b.t = (i + 1) / 60.0; a.x = a.t * 50; b.x = b.t * 50; good.add(a, b); if (i % 7 == 0) b.x = a.x; bad.add(a, b); }
    CHECK(good.result().frames == 1800 && good.result().errorMs < .01 && bad.result().errorMs > 15); NEAR(good.result().frameMs, 1000 / 60.0, .01);
}
// Wheels that roll must show no slip, whatever the bend, the tyre and the load; wheels that slide must show how much.
static void wheelSlips() {
    const auto car = [](float v, float yaw, float right, float squash, float spinRear, float lockFront) {
        Snapshot s{}; s.wheelCount = 4; s.motion.speed = v;
        for (int i = 0; i < 4; ++i) {
            WheelState& w = s.wheels[i]; w.radius = .35f; w.onGround = 1; w.steerable = i < 2; w.powered = i > 1; w.ahead = i < 2 ? 1.3f : -1.3f; w.side = i % 2 ? .8f : -.8f;
            const float along = v + yaw * w.side, across = right - yaw * w.ahead, ground = i < 2 ? std::hypot(along, across) : std::abs(along);
            w.angularVelocity = ground * (i < 2 ? 1 - lockFront : 1 / (1 - spinRear)) / (6.2831853f * .35f * squash);
        }
        return s;
    };
    for (const float yaw : {-1.5f, -.3f, 0.f, .3f, 1.5f}) { Snapshot s = car(12, yaw, 0, 1, 0, 0); measureSlip(s, {12, 0, yaw, .016f}); CHECK(std::abs(s.motion.slip) < 1e-4); }
    Snapshot s = car(30, 0, 0, .95f, 0, 0); s.motion.throttle = .8f; measureSlip(s, {30, 0, 0, .016f}); NEAR(s.motion.slip, .05, .003);      // not learned yet
    s.motion.throttle = .1f; for (int i = 0; i < 1200; ++i) measureSlip(s, {30, 0, 0, .016f});
    CHECK(std::abs(s.motion.slip) < 1e-4); NEAR(s.wheels[0].trim, .95, 1e-3);
    Snapshot q = car(20, .4f, .5f, .95f, .3f, 0); for (int i = 0; i < 4; ++i) q.wheels[i].trim = s.wheels[i].trim;
    q.motion.throttle = 1; measureSlip(q, {20, .5f, .4f, .016f}); NEAR(q.motion.slip, .3, 1e-3); CHECK(std::abs(q.wheels[0].slip) < 1e-3 && q.wheels[0].trim == s.wheels[0].trim);
    q = car(20, 0, 0, .95f, 0, 1); for (int i = 0; i < 4; ++i) q.wheels[i].trim = s.wheels[i].trim;
    q.motion.brake = 1; measureSlip(q, {20, 0, 0, .016f}); NEAR(q.motion.slip, -1, 1e-6); CHECK(std::abs(q.wheels[3].slip) < 1e-3);
    q.wheels[1].onGround = 0; measureSlip(q, {20, 0, 0, .016f}); CHECK(q.wheels[1].slip == 0 && q.wheels[0].slip == -1);
}
static void standingStart() {
    Rig r(sprint(true));
    r.drive(0, -10, 9.6);                           // to z = 4
    CHECK(r.e.phase() == Phase::Approach && r.e.staging().inBox && !r.e.staging().stopped);
    r.drive(0, 0, 1); CHECK(r.e.phase() == Phase::Staged);
    r.drive(0, 0, 2); CHECK(r.e.phase() == Phase::Lights);
    r.drive(0, -1, 1);                              // jumps the lights
    CHECK(r.e.phase() == Phase::Approach && r.warnings.size() == 1);
    r.drive(0, 0, 3); CHECK(r.e.phase() == Phase::Lights);
    while (r.e.phase() == Phase::Lights) r.drive(0, 0, 0.016);
    CHECK(r.e.phase() == Phase::Running);
    r.drive(0, 0, 0.3); r.drive(0, -20, 14);
    CHECK(r.runs.size() == 1); if (r.runs.empty()) return;
    CHECK(r.runs[0].falseStarts == 1 && r.runs[0].valid);
    NEAR(r.runs[0].reaction, 0.31, 0.03);
    NEAR(r.runs[0].total, 0.3 + 253 / 20.0, 0.03);
}
static void crookedStart() {
    Rig r(sprint(true));
    r.s.heading = 0.1f; r.drive(0, -10, 9.6); r.drive(0, 0, 4);
    CHECK(r.e.phase() == Phase::Approach && r.e.staging().inBox && !r.e.staging().straight);
    CHECK(r.e.staging().hint == "Выровняйте машину правее");
    r.s.heading = 0.99f; r.drive(0, 0, 3); CHECK(r.e.phase() == Phase::Lights);
}
static void missedGate() {
    Rig r(sprint(false));
    r.drive(0, -20, 6); r.drive(60, 0, 1); r.drive(0, -20, 5); r.drive(-60, 0, 1); r.drive(0, -20, 7);
    CHECK(r.runs.size() == 1); if (r.runs.empty()) return;
    CHECK(r.runs[0].finished && !r.runs[0].valid && r.runs[0].passes[0].missed && !r.runs[0].notes.empty());
}
static void wrongWayAndBridge() {
    Track t = sprint(false); t.gates[1].hasHeight = true; t.gates[1].y = 30;
    Rig r(t); r.drive(0, -20, 11);                  // passes 30 m under gate "1"
    CHECK(r.e.phase() == Phase::Running && r.e.current().passes.empty());
    Rig b(sprint(false)); b.drive(0, -20, 6); b.drive(0, 20, 3);
    CHECK(b.warnings.size() == 1 && b.e.phase() == Phase::Running);
}
static void teleportAndEpoch() {
    Rig r(sprint(false)); r.drive(0, -10, 21); CHECK(r.e.phase() == Phase::Running);
    r.s.x += 5000; r.s.t += 0.016; r.e.feed(r.s);
    CHECK(r.e.phase() == Phase::Approach && r.runs.size() == 1 && !r.runs[0].finished);
    Rig q(sprint(false)); q.drive(0, -10, 21); q.s.epoch++; q.s.t = 0; q.e.feed(q.s);
    CHECK(q.runs.size() == 1 && !q.runs[0].valid);
}
static void circuits() {
    Track t; t.id = "c"; t.laps = 2; t.gates = {gate("S", 0, 0, 0), gate("B", 100, 0, 0.5)};
    for (bool standing : {false, true}) {
        t.standingStart = standing;
        Rig r(t);
        if (standing) { r.drive(0, -10, 9.6); r.drive(0, 0, 3.5); while (r.e.phase() != Phase::Running) r.drive(0, 0, 0.016); r.drive(0, -10, 0.4); }
        else r.drive(0, -10, 10);
        for (int lap = 0; lap < 2; ++lap) { r.drive(0, -25, 2); r.drive(25, 0, 4); r.drive(0, 25, 4); r.drive(-25, 0, 4); r.drive(0, -25, 2); }
        r.drive(0, -25, 0.1);
        CHECK(r.runs.size() == 1); if (r.runs.empty()) continue;
        CHECK(r.runs[0].laps.size() == 2 && r.runs[0].passes.size() == 4 && r.runs[0].valid);
        if (!standing) NEAR(r.runs[0].laps[1].time, 16, 0.02);
    }
    t.laps = 0; t.gates.pop_back();                  // open-ended session, start line only
    Rig r(t); r.e.stop(); r.e.arm(); t.standingStart = false; r.e.setTrack(t); r.e.arm();
    r.drive(0, -10, 10.5);
    for (int lap = 0; lap < 3; ++lap) { r.drive(0, -25, 2); r.drive(25, 0, 4); r.drive(0, 25, 4); r.drive(-25, 0, 4); r.drive(0, -25, 2); }
    r.drive(0, -25, 1); r.e.stop();
    CHECK(r.runs.size() == 1 && r.runs[0].finished && r.runs[0].laps.size() == 3);
    if (r.runs.size() == 1) NEAR(r.runs[0].total, r.runs[0].laps[0].time + r.runs[0].laps[1].time + r.runs[0].laps[2].time, 1e-9);
}
// Leaving the road must not disturb the timing: the route is fixed and never recalculated.
// The game saves, closes and comes back with another clock, a full tank and no damage: the run goes on and pays for the work only.
static void pitStop() {
    const PitRules rules; PitOrder o; o.fuel = "litres"; o.amount = 30;
    PitPlan p = planStop(rules, o, 20, 70, .04, 0);
    NEAR(p.litres, 30, 1e-9); NEAR(p.damage, 4, 1e-9); NEAR(p.seconds, 3 + 15 + 6, 1e-9); CHECK(p.cost() == 48 + 600);
    o.amount = 500; NEAR(planStop(rules, o, 20, 70, 0, 0).litres, 50, 1e-9);
    o.fuel = "laps"; o.amount = 10; NEAR(planStop(rules, o, 20, 70, 0, 4).litres, 20, 1e-9); CHECK(planStop(rules, o, 50, 70, 0, 4).litres == 0 && planStop(rules, o, 20, 70, 0, 0).unknownLap);
    for (const Json& bad : {Json{{"pump", 0}}, Json{{"radius", "a"}}, Json{{"base", -1}}}) { bool threw = false; try { pitRulesFrom(bad); } catch (const std::exception&) { threw = true; } CHECK(threw); }
    CHECK(pitOrderJson(pitOrderFrom(pitOrderJson(o))) == pitOrderJson(o) && pitRulesJson(pitRulesFrom(pitRulesJson(rules))) == pitRulesJson(rules));

    Rig r(sprint(false)); r.s.fuel = 50; CHECK(!r.e.hold());
    r.drive(0, -25, 8);                             // the start at z = 0, then 100 m to line "1"; now z = -100
    r.s.fuel = 40; r.drive(0, -25, 2); r.drive(0, 0, 1);
    const double before = r.e.elapsed(); CHECK(r.e.hold() && r.e.held());
    r.e.connectionLost(); CHECK(r.e.phase() == Phase::Running);
    MotionSample back = r.s; back.epoch = 5; back.t = 3; back.fuel = 70;
    r.e.feed(back); NEAR(r.e.elapsed(), before, 1e-9);           // nothing counts while it is held
    PitStop stop; stop.seconds = 24; stop.litres = 30; r.e.release(back, stop); NEAR(r.e.elapsed(), before + 24, 1e-9);
    r.s = back; r.drive(0, -25, 6);
    CHECK(r.runs.size() == 1); if (r.runs.empty()) return;
    const Run& run = r.runs[0];
    CHECK(run.valid && run.notes.empty() && run.stops.size() == 1); NEAR(run.total, 10 + 1 + 24, .02); NEAR(run.fuelUsed, 10, .01); NEAR(run.stops[0].t, before, 1e-6);
    CHECK(runSummary(runFromJson(runToJson(run))) == runSummary(run));
    Rig q(sprint(false)); q.drive(0, -25, 6); q.e.hold(); q.e.stop(); CHECK(!q.e.held() && q.e.phase() == Phase::Idle);
}
static void excursion() {
    Track t = sprint(false); t.path = {{0, 20}, {0, -400}};
    Rig r(t);
    r.drive(0, -20, 6);                              // z = -20
    CHECK(r.e.phase() == Phase::Running && r.e.guide().has_value());
    if (r.e.guide()) { NEAR(r.e.guide()->x, 0, 1e-6); CHECK(r.e.guide()->z < r.s.z - 25); }
    r.drive(20, 0, 1); r.drive(0, -20, 5);           // over the oncoming lane, past line 1 at x = 20
    CHECK(r.e.nextGate() == 2 && r.warnings.size() == 1 && !r.e.offRoute());
    r.drive(30, 0, 2);                               // far into the field: x = 80
    CHECK(r.e.offRoute() && r.warnings.size() == 2);
    if (r.e.guide()) NEAR(r.e.guide()->x, 0, 1e-6);  // the way back
    r.drive(-40, 0, 2); CHECK(!r.e.offRoute());
    r.drive(0, -20, 8);
    CHECK(r.runs.size() == 1); if (r.runs.empty()) return;
    CHECK(r.runs[0].finished && r.runs[0].valid && r.runs[0].passes.size() == 2 && r.runs[0].notes.size() == 2);
    Rig q(t); q.drive(0, -20, 6); q.drive(60, 0, 1); q.drive(0, -20, 5); q.drive(-60, 0, 1); q.drive(0, -20, 8);
    CHECK(q.runs.size() == 1 && !q.runs[0].valid);   // a real shortcut is still not counted
}
static void rallyStage() {
    RaceEngine e{3}; DemoDriver d{5}; std::vector<Run> runs; bool spin = false, clutch = false;
    e.onRun = [&](Run&& r) { runs.push_back(std::move(r)); };
    Track t = DemoDriver::rallyTrack(); t.id = "r"; CHECK(t.problem().empty() && !t.circuit);
    e.setTrack(t); e.arm();
    for (int i = 0; i < 60 * 400 && runs.size() < 2; ++i) { const auto m = d.step(1 / 60.0, false, true); spin |= m.slip > 0.2f; clutch |= m.clutch > 0.5f; e.feed(m); }
    CHECK(spin && clutch);
    CHECK(runs.size() == 2); if (runs.size() != 2) return;
    for (const Run& r : runs) CHECK(r.finished && r.valid && r.passes.size() == 3 && r.laps.size() == 1 && r.notes.empty());
    const Run back = runFromJson(runToJson(runs[0])); CHECK(back.trace.size() == runs[0].trace.size());
    NEAR(back.trace[5].slip, runs[0].trace[5].slip, 1e-3);
}
static void deltaToReference() {
    Rig a(sprint(false)); a.drive(0, -20, 18);
    CHECK(a.runs.size() == 1); if (a.runs.empty()) return;
    Rig b(sprint(false)); b.e.setReference(a.runs[0]);
    b.drive(0, -25, 4); b.drive(0, -25, 8);          // 200 m after the line at 25 m/s
    CHECK(b.e.delta().has_value());
    if (b.e.delta()) NEAR(*b.e.delta(), 200 / 25.0 - 200 / 20.0, 0.06);
}
// Whenever the engineer presses the button, the demo driver gets to the start, if necessary after another lap.
static void grid() {
    // Two staggered columns behind the line; the car has to stand in its own place.
    Track t = sprint(true); t.gates[0].width = 12; t.grid = {4, 5, 9, 0.5, false};
    NEAR(t.slot(0).at.z, 5, 1e-9); NEAR(t.slot(0).at.x, -3, 1e-9); NEAR(t.slot(3).at.z, 32, 1e-9); NEAR(t.slot(3).at.x, 3, 1e-9);
    Rig r(t); r.e.setSlot(1);
    r.drive(0, -10, 8.6); r.drive(0, 0, 3);          // z = 14, x = 0: the row is right, the column is not
    CHECK(r.e.phase() == Phase::Approach && r.e.staging().hint == "Возьмите правее"); NEAR(r.e.staging().side, -3, 1e-6);
    r.drive(3, 0, 1); r.drive(0, 0, 0.1); CHECK(r.e.phase() == Phase::Staged);
    r.drive(0, -1, 0.8); CHECK(r.e.staging().hint == "Стоп" || r.e.staging().hint == "Сдайте назад на 1 м");
    r.drive(0, 1, 0.8); r.drive(0, 0, 3); CHECK(r.e.phase() == Phase::Lights);
    r.e.setSlot(1); CHECK(r.e.phase() == Phase::Approach);
    r.drive(0, 0, 3); while (r.e.phase() == Phase::Lights) r.drive(0, 0, 0.016);
    r.e.setSlot(3); CHECK(r.e.slot() == 1);           // not during a run
    r.drive(0, -20, 14); CHECK(r.runs.size() == 1 && r.runs[0].valid && r.runs[0].slot == 1 && r.runs[0].passes.size() == 2);
    // The grid follows a bend, and a sector line between the grid and the start is not taken for a missed one.
    Track c = DemoDriver::demoTrack(); c.id = "c"; c.laps = 1; c.grid = {20, 6, 10, 1.5, true};
    c.gates.push_back(c.gates[0]); Gate& near = c.gates.back(); near.id = "near"; near.name = "near";
    const Slot s = c.slot(8), last = c.slot(19); near.x = s.at.x; near.z = s.at.z; near.heading = s.heading; near.width = 30;
    const auto road = nearestOnPath(c.path, last.at); NEAR(road.offset, 4, 0.6); CHECK(std::abs(wrapHalfTurn(last.heading - c.gates[0].heading)) * 360 > 8);
    RaceEngine e{3}; DemoDriver d{5}; std::vector<Run> runs; e.onRun = [&](Run&& q) { runs.push_back(std::move(q)); };
    e.setTrack(c); e.setSlot(19); e.arm();
    for (int i = 0; i < 60 * 400 && runs.empty(); ++i) e.feed(d.step(1 / 60.0, e.phase() != Phase::Running, true, 6 + 19 * 10, -4));
    CHECK(runs.size() == 1 && runs[0].valid && runs[0].notes.empty() && runs[0].passes.size() == 5);
    const Track back = Json(c).get<Track>(); CHECK(back.grid.slots == 20 && back.grid.poleRight && back.sameTiming(c));
    Track moved = c; moved.grid.first = 7; CHECK(!moved.sameTiming(c)); moved = c; moved.grid.tolerance = 1; CHECK(moved.sameTiming(c));
}
static void zones() {
    // Petrol: the power peak is close to the limiter. Diesel: it is far below.
    const Json petrol{{"rpm_limit", 7400}, {"torque_curve", {{800, .55}, {4000, .9}, {6000, 1}, {7000, .95}, {7400, .9}}}}, diesel{{"rpm_limit", 2400}, {"torque_curve", {{800, .8}, {1000, 1}, {1400, 1}, {1900, .62}, {2400, .3}}}};
    const RevZones p = revZones(petrol, 0, {3.15, 2.1, 1.56, 1.24, 1.03, .88}), d = revZones(diesel), none = revZones(Json::object());
    NEAR(p.green, 5480, 20); NEAR(p.yellow, 6810, 1); NEAR(p.red, 7180, 1);
    NEAR(d.green, d.yellow * .8, 10); CHECK(d.yellow >= 1400 && d.yellow < 1700); NEAR(d.red, 2330, 1);
    CHECK(none.red == 0); const RevZones plain = revZones(Json::object(), 8000); CHECK(plain.green < plain.yellow && plain.yellow < plain.red && plain.red < 8000);
}
static void demoStartsAnytime() {
    Track t = DemoDriver::demoTrack(); t.id = "d";
    for (int wait = 0; wait < 60 * 9; wait += 6) {
        RaceEngine e{3}; DemoDriver d{5}; e.setTrack(t);
        for (int i = 0; i < wait; ++i) e.feed(d.step(1 / 60.0, false, true));
        e.arm();
        for (int i = 0; i < 60 * 150 && e.phase() != Phase::Running; ++i) e.feed(d.step(1 / 60.0, true, false));
        if (e.phase() != Phase::Running) std::printf("  armed after %.1f s: no start\n", wait / 60.0);
        CHECK(e.phase() == Phase::Running);
    }
}
static void demoAndStore(const fs::path& dir) {
    Store store(dir);
    Track t = store.saveTrack(DemoDriver::demoTrack());
    CHECK(t.problem().empty() && t.revision == 1);
    RaceEngine e{3}; DemoDriver d{5};
    std::vector<std::string> ids;
    e.onRun = [&](Run&& r) { CHECK(r.valid && r.laps.size() == 2 && r.passes.size() == 8); ids.push_back(store.saveRun(r)); d.retune(); };
    e.setTrack(t); e.arm();
    for (int i = 0; i < 60 * 60 * 12 && ids.size() < 3; ++i) {
        const Phase p = e.phase();
        e.feed(d.step(1 / 60.0, p != Phase::Running, p == Phase::Running));
    }
    CHECK(ids.size() == 3); if (ids.size() != 3) return;
    Store again(dir);
    CHECK(again.runs().size() == 3 && again.tracks().size() == 1);
    const auto best = again.bestRunId(t);
    CHECK(best.has_value());
    const auto run = again.loadRun(*best);
    CHECK(run && run->trace.size() > 500 && run->gates.size() == 4);
    if (run) std::printf("  demo best run: %.3f s, reaction %.3f, trace %zu\n", run->total, run->reaction, run->trace.size());
    for (double s : again.bestSectors(t)) CHECK(s > 1);
    CHECK(again.setComment(ids[0], "дождь") && again.deleteRun(ids[0]) && again.runs().size() == 2);
    CHECK(again.restoreRun(ids[0]) && again.runs().at(ids[0]).at("comment") == "дождь");
    CHECK(!again.deleteRun("../x") && !again.restoreRun("../x"));
    t.name = "x"; CHECK(again.saveTrack(t).revision == 1);
    t.gates[1].x += 5; t = again.saveTrack(t); CHECK(t.revision == 2 && !again.bestRunId(t));
}
static void roads(const fs::path& dir) {
    RoadMap m(dir / "roads.bin");
    for (int i = 0; i <= 1000; ++i) m.add(i, 0);
    const size_t n = m.points().size();
    CHECK(n > 60 && n < 130 && m.points()[0].start);
    size_t lines = 0; for (const auto& p : m.points()) lines += p.start;
    CHECK(lines == 1);                               // one road is one unbroken line
    m.breakLine(); for (int i = 0; i <= 1000; ++i) m.add(i, 0.5);
    CHECK(m.points().size() < n + 60);               // the same road is not stored twice
    m.flush(); m.flush();
    RoadMap r(dir / "roads.bin"); CHECK(r.points().size() == m.points().size());
}
// Roads driven one after another: a square, a road that crosses it, a branch and a road far away.
static void routes(const fs::path& dir) {
    RoadMap m(dir / "graph.bin");
    const auto drive = [&](std::vector<Vec2> way) {
        m.breakLine();
        for (size_t i = 0; i + 1 < way.size(); ++i) for (double d = 0, len = length(way[i + 1] - way[i]); d <= len; d += 2) { const Vec2 p = way[i] + (way[i + 1] - way[i]) * (d / len); m.add(p.x, p.z); }
    };
    drive({{0, 0}, {1000, 0}, {1000, 1000}, {0, 1000}, {0, 0}});
    drive({{500, -400}, {500, 1400}});
    drive({{5000, 0}, {6000, 0}});
    const RoadGraph g(m.points());
    const auto one = [&](Vec2 a, Vec2 b) { return g.route({a, b}, false).at(0); };
    const auto connected = [](const RouteLeg& l) { double sum = 0, longest = 0; for (size_t i = 0; i + 1 < l.path.size(); ++i) { const double d = length(l.path[i + 1] - l.path[i]); sum += d; longest = std::max(longest, d); } return std::abs(sum - l.length) < 1e-6 && longest < 45; };

    RouteLeg l = one({100, 5}, {900, -5});                  // along one side
    CHECK(l.onRoad && connected(l)); NEAR(l.length, 800, 15);
    l = one({0, 300}, {500, 500});                          // round the corner and over the crossing
    CHECK(l.onRoad && connected(l)); NEAR(l.length, 1300, 40);
    l = one({500, -300}, {500, 1300});                      // straight through both crossings
    CHECK(l.onRoad && connected(l)); NEAR(l.length, 1600, 40);
    l = one({0, 100}, {100, 0});                            // the square is closed where the drive ended
    CHECK(l.onRoad && connected(l)); NEAR(l.length, 200, 30);
    l = one({502, 700}, {498, 704}); CHECK(l.onRoad && l.length < 12);
    l = one({0, 0}, {5500, 0}); CHECK(!l.onRoad && l.path.size() == 2); NEAR(l.length, 5500, 20);      // no way there
    l = one({0, 0}, {300, 500}); CHECK(!l.onRoad); NEAR(l.path.back().x, 300, 1e-9);                       // not a road
    const auto lap = g.route({{100, 0}, {1000, 500}, {100, 1000}}, true);
    CHECK(lap.size() == 3); double whole = 0; for (const auto& x : lap) { CHECK(x.onRoad); whole += x.length; }
    CHECK(whole > 3000 && whole < 4040);
    CHECK(length(lap[0].path.back() - lap[1].path.front()) < 1e-9 && length(lap[2].path.back() - lap[0].path.front()) < 1e-9);
    CHECK(!RoadGraph({}).route({{0, 0}, {10, 0}}, false).at(0).onRoad);

    const std::vector<Vec2> way{{0, 0}, {100, 0}, {100, 100}};
    Following f = follow(way, {50, 10}, 30); NEAR(f.aim.x, 80, 1e-9); NEAR(f.left, 150, 1e-9); NEAR(f.offset, 10, 1e-9);
    f = follow(way, {90, 0}, 30); NEAR(f.aim.x, 100, 1e-9); NEAR(f.aim.z, 20, 1e-9);
    f = follow(way, {100, 95}, 30); NEAR(f.aim.z, 100, 1e-9); NEAR(f.left, 5, 1e-9);

    Track t = sprint(false); t.points = {{1, 2}, {3, 4}};
    const Track back = Json(t).get<Track>(); CHECK(back.points.size() == 2 && back.points[1].z == 4 && back.sameTiming(t));
}
static void saves(const fs::path& dir) {
    CHECK(levelToXp(0) == 0 && levelToXp(1) == 200 && levelToXp(3) == 1400);
    for (int l : {0, 1, 7, 30, 31, 100}) { CHECK(xpToLevel(levelToXp(l)) == l); if (l) CHECK(xpToLevel(levelToXp(l) - 1) == l - 1); }
    const std::string text = "SiiNunit\n{\nbank : _nameless.1 {\n money_account: 1500\n coinsurance_fixed: 0\n}\neconomy : _nameless.2 {\n experience_points: 10\n}\n}\n";
    const fs::path save = dir / "profiles" / "D098D0B2D0B0D0BD" / "save" / "1";
    writeFileAtomic(save / "game.sii", text);
    writeFileAtomic(dir / "profiles" / "41" / "save" / "autosave" / "game.sii", "ScsC....");
    const auto list = listProfiles(dir);
    CHECK(list.size() == 2);
    for (const auto& p : list) {
        const auto& s = p.at("saves").at(0);
        if (p.at("name") == "Иван") {
            CHECK(s.at("money") == 1500 && s.at("level") == 0);
            applySave(dir, s.at("path"), 5000000, levelToXp(25));
        } else { bool threw = false; try { applySave(dir, s.at("path"), 1, 1); } catch (const std::exception&) { threw = true; } CHECK(threw); }
    }
    const std::string now = *readFile(save / "game.sii");
    CHECK(saveValue(now, "money_account") == 5000000 && saveValue(now, "experience_points") == levelToXp(25));
    CHECK(now.find("coinsurance_fixed: 0") != std::string::npos);
    int backups = 0; for (const auto& f : fs::directory_iterator(save)) backups += pathUtf8(f.path()).ends_with(".bak");
    CHECK(backups == 1);
    bool threw = false; try { applySave(dir, "../..", 1, 1); } catch (const std::exception&) { threw = true; } CHECK(threw);
    // Pit stop: only the vehicle the player drives, not the used ones for sale.
    std::string pit = "SiiNunit\r\n{\r\nplayer_vehicles : _nameless.1 {\r\n vehicle: _nameless.2\r\n trailer: null\r\n}\r\n\r\nplayer_vehicles : _nameless.4 {\r\n vehicle: null\r\n}\r\n\r\n"
        "vehicle : _nameless.2 {\r\n engine_wear: &3c23d70a\r\n engine_wear_unfixable: 0\r\n wheels_wear: 2\r\n wheels_wear[0]: 0.25\r\n wheels_wear[1]: &3c23d70a\r\n fuel_relative: &3f000000\r\n odometer: 55\r\n}\r\n\r\n"
        "vehicle : _nameless.3 {\r\n engine_wear: 0.5\r\n fuel_relative: 0.5\r\n}\r\n\r\n}\r\n";
    std::string same = pit; CHECK(serviceVehicles(same, false, -1) == 1 && same == pit);
    CHECK(serviceVehicles(pit, true, 1) == 1);
    std::string part = same; CHECK(serviceVehicles(part, false, .75) == 1 && part.find(" wheels_wear[0]: 0.25\r\n") != std::string::npos && part.find(" fuel_relative: &3f400000\r\n odometer: 55") != std::string::npos);
    std::string again = part; CHECK(serviceVehicles(again, false, .75) == 1 && again == part);
    CHECK(pit.find("_nameless.2 {\r\n engine_wear: 0\r\n engine_wear_unfixable: 0\r\n wheels_wear: 2\r\n wheels_wear[0]: 0\r\n wheels_wear[1]: 0\r\n fuel_relative: 1\r\n odometer: 55\r\n}") != std::string::npos);
    CHECK(pit.find("_nameless.3 {\r\n engine_wear: 0.5\r\n fuel_relative: 0.5\r\n}") != std::string::npos);
    // Game 1.62 encrypts text saves too. The sample was made with OpenSSL; the cipher itself is checked with FIPS-197, C.3.
    const auto bytes = [](const std::string& hex) { std::string o; for (size_t i = 0; i < hex.size(); i += 2) o += char(std::stoi(hex.substr(i, 2), nullptr, 16)); return o; };
    CHECK(aesDecryptCbc(bytes("8ea2b7ca516745bfeafc49904b496089"), bytes("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"), std::string(16, '\0')) == bytes("00112233445566778899aabbccddeeff"));
    const std::string wrapped = bytes(
        "5363734300000000000000000000000000000000000000000000000000000000000000000102030405060708090a0b0c0d0e0f106a000000e08d23cf"
        "6fd01db71e0d28c661c8335f1046367e057955451e555a02f09b42016411b798290f383db5beb2901fa82c5a346669eae9176b1e1dfd6c04b9b60286"
        "6ea1329ea9d445cc82be0d931c8c7ea38670fe66815f656b14b41d5d56d3bea281fa82dee5ff7b9deb366a211cb444c7");
    const auto open = unwrapSave(wrapped);
    CHECK(open && isTextSave(*open) && saveValue(*open, "money_account") == 1500);
    for (size_t i = 0; i < wrapped.size(); ++i) { const auto cut = unwrapSave(wrapped.substr(0, i)); CHECK(!cut || (cut == open && i + 16 == wrapped.size())); if (i < 4 || i >= 52) { std::string bad = wrapped; bad[i] = char(bad[i] ^ 0x15); CHECK(unwrapSave(bad) != open); } }
    const fs::path coded = dir / "profiles" / "42" / "save" / "7";
    writeFileAtomic(coded / "game.sii", wrapped); writeFileAtomic(coded / "info.sii", wrapped);
    applySave(dir, "profiles/42/save/7", 777, std::nullopt);
    CHECK(saveValue(*readFile(coded / "game.sii"), "money_account") == 777 && saveValue(*readFile(coded / "game.sii"), "experience_points") == 10);
    int whole = 0; for (const auto& f : fs::directory_iterator(coded)) whole += pathUtf8(f.path()).ends_with(".bak") && readFile(f.path()) == wrapped;
    CHECK(whole == 1);
    for (const auto& p : listProfiles(dir)) if (p.at("name") == "B") CHECK(p.at("saves").at(0).at("money") == 777 && p.at("saves").at(0).at("text") == true);
    const auto cfg = setConfigVars("uset g_console \"0\"\r\nuset r_x \"1\"", {{"g_console", "1"}, {"g_save_format", "2"}});
    CHECK(cfg == "uset g_console \"1\"\r\nuset r_x \"1\"\r\nuset g_save_format \"2\"\r\n");
}

// ---- mods ----
static void archives(const fs::path& dir) {
    CHECK(cityHash64("") == 0x9ae16a3b2f90404fULL);
    // Paths longer than 64 characters take another branch; the number is the one base.scs of the game has for this file.
    CHECK(cityHash64("prefab2/fork_temp/un/un_fork_0-1_merge_0-1_curved_11m_round_50m.ppd") == 0x5946225b46b6943dULL);
    // Fixed deflate block, "hello hello hello hello\n"; and a damaged copy.
    const std::string z("\x78\x9c\xcb\x48\xcd\xc9\xc9\x57\xc8\x40\x27\xb9\x00\x70\xbe\x08\xbb", 17);
    CHECK(inflateZlib(z, 100) == "hello hello hello hello\n");
    CHECK(!inflateZlib(z, 10));                                      // over the limit
    for (size_t i = 0; i < z.size(); ++i) { std::string bad = z; bad[i] = char(bad[i] ^ 0x15); CHECK(!inflateZlib(bad, 100)); CHECK(!inflateZlib(z.substr(0, i), 100)); }
    const std::string zip = makeZip({{"def/a/one.sii", "1"}, {"def/two.sii", ""}, {"top.txt", "text"}});
    fs::create_directories(dir);
    CHECK(writeFileAtomic(dir / "t.scs", zip));
    const auto a = Archive::open(dir / "t.scs"); CHECK(a != nullptr); if (!a) return;
    CHECK(a->read("def/a/one.sii") == "1" && a->read("def/two.sii") == "" && !a->read("nothing"));
    CHECK(a->list("").size() == 2 && a->list("def").size() == 2 && a->list("def/a").size() == 1);
    // Cut or damaged packages must never crash.
    for (size_t n = 0; n < zip.size(); n += 7) {
        writeFileAtomic(dir / "cut.scs", zip.substr(0, n)); if (const auto c = Archive::open(dir / "cut.scs")) c->read("top.txt");
        std::string bad = zip; bad[n] = char(~bad[n]); writeFileAtomic(dir / "bad.scs", bad); if (const auto c = Archive::open(dir / "bad.scs")) { c->list("def"); c->read("def/a/one.sii"); }
    }
}
static void definitions() {
    std::string t = "SiiNunit\n{\naccessory_engine_data : a.b.engine\n{\n\tname: \"The # one\" # comment torque: 5\n\ttorque: 100\tunlock: 0\n\t/* torque: 7 */\n\ttorque_curve[]: (300, 0.5)\n\ttorque_curve[]: (900, 1) # last\n\ttorque: 200\n}\n}\n";
    auto a = sii::parse(t);
    CHECK(sii::value(a, "name") == "The # one" && sii::value(a, "torque") == "200" && sii::value(a, "unlock") == "0");
    CHECK(sii::values(a, "torque_curve").size() == 2);
    sii::set(t, "torque", {"350.0"}, false); sii::set(t, "torque_curve", {"(1, 1)", "(2, 2)", "(3, 3)"}, true); sii::set(t, "rpm_limit", {"9000.0"}, false);
    a = sii::parse(t);
    CHECK(sii::value(a, "torque") == "350.0" && sii::value(a, "rpm_limit") == "9000.0" && sii::value(a, "unlock") == "0");
    CHECK(sii::values(a, "torque_curve") == (std::vector<std::string>{"(1, 1)", "(2, 2)", "(3, 3)"}));
    CHECK(t.find("# comment torque: 5") != std::string::npos && t.find("/* torque: 7 */") != std::string::npos);
    int n = 0; for (const auto& x : a) n += x.name == "torque"; CHECK(n == 1);
}
static void garage(const fs::path& dir) {
    const auto unit = [](const char* type, const char* body) { return std::string("SiiNunit\n{\n") + type + " : x.y.z\n{\n" + body + "\n}\n}\n"; };
    const std::string root = "def/vehicle/truck/gt/";
    const auto manifest = [&](const char* n) { return unit("mod_package", (std::string("display_name: \"") + n + "\"").c_str()); };
    fs::create_directories(dir);
    writeFileAtomic(dir / "car.scs", makeZip({{"manifest.sii", manifest("[orange]Fast[normal] GT")}, {root + "data.sii", "3nK\x01 encoded"}, {root + "engine/v8.sii", "3nK\x01 encoded"},
        {root + "transmission/six.sii", unit("t", "@include \"ratios.sui\"\ndifferential_ratio: 3.5")}, {root + "transmission/ratios.sui", "ratios_forward[0]: 3.0\nratios_forward[1]: 2\n"},
        {root + "chassis/a.sii", unit("c", "powered_axle[0]: true\npowered_axle[1]: false\nkerb_weight[0]: 800\nkerb_weight[1]: 700.5")}}));
    writeFileAtomic(dir / "car_def.scs", makeZip({{"manifest.sii", manifest("GT Def")}, {root + "engine/v8.sii", unit("e", "name: \"V8\"\ntorque: 600\nrpm_limit: 7000\ntorque_curve[]: (1000, 0.5)\ntorque_curve[]: (7000, 1)")}}));
    writeFileAtomic(dir / "helper.scs", makeZip({{"manifest.sii", manifest("Sound fix")}, {"def/vehicle/truck/other/engine/x.sii", unit("e", "torque: 1")}}));
    writeFileAtomic(dir / "physics.zip", makeZip({{"def/vehicle/physics2.sii", unit("physics_data", "brake_balance: 1.1")}}));
    writeFileAtomic(dir / "broken.scs", "not a package");
    {
        const fs::path only = dir / "only";
        writeFileAtomic(only / Garage::kPackage, Garage::emptyPackage());
        const auto a = Archive::open(only / Garage::kPackage); CHECK(a && a->read("manifest.sii") && a->list("def").empty());
        // Tyres are kept outside the folder of the car; what the mod leaves out is added.
        const auto file = [](const char* type) { return std::string("SiiNunit\n{\n") + type + " : .x\n{\n\tname: \"Stock\"\n}\n}\n"; };
        writeFileAtomic(dir / "tyres" / "t.scs", makeZip({{"def/vehicle/truck/t.one/data.sii", file("accessory_truck_data")}, {"def/vehicle/truck/t.one/chassis/c.sii", file("accessory_chassis_data")}, {"def/vehicle/f_tire/w.sii", file("accessory_wheel_data")}}));
        Garage t; t.scan({dir / "tyres"}, {});
        CHECK(t.cars().count("t.one") && t.cars().at("t.one").frontTires.size() == 1 && t.cars().at("t.one").rearTires.empty());
        const Json grip{{"f_tire/w.sii", {{"grip_factor", 1.7}}}, {"chassis/c.sii", {{"cog_height", 0.2}, {"max_steering_angle", 35.0}, {"suspension_damping_factor", {0.5, 0.4}}}}};
        Garage::validate(grip);
        writeFileAtomic(dir / "tyres" / "out.scs", t.build({{"t.one", grip}}, Json::object()));
        const auto made = Archive::open(dir / "tyres" / "out.scs"); CHECK(made != nullptr);
        if (made) { const auto w = made->read("def/vehicle/f_tire/w.sii"), c = made->read("def/vehicle/truck/t.one/chassis/c.sii"); CHECK(w && sii::value(sii::parse(*w), "grip_factor") == "1.7" && c && sii::values(sii::parse(*c), "suspension_damping_factor").size() == 2 && sii::value(sii::parse(*c), "max_steering_angle") == "35"); }
        // Physics starts from the file of the game, not from the copy in a car mod.
        const auto physics = [](const char* v) { return makeZip({{"def/vehicle/physics.sii", std::string("SiiNunit\n{\nphysics_data : .phdata\n{\n\tbrake_balance: ") + v + "\n}\n}\n"}}); };
        writeFileAtomic(only / "car.scs", physics("9.0")); writeFileAtomic(dir / "game" / "def.scs", physics("1.1"));
        Garage own; own.scan({only}, dir / "game");
        CHECK(own.physics() && own.physics()->file == "def/vehicle/physics.sii" && own.physics()->values.at("brake_balance") == 1.1);
    }
    Garage g; g.scan({dir, dir / "missing"}, {});
    CHECK(g.cars().size() == 1 && g.cars().count("gt") && g.unreadable().size() == 1); if (!g.cars().count("gt")) return;
    const Car& c = g.cars().at("gt");
    CHECK(c.name == "Fast GT" && c.package == "car.scs" && c.engines.size() == 1 && c.engines[0].readable && c.engines[0].source == "car_def.scs" && c.engines[0].name == "V8");
    CHECK(c.transmissions[0].values["ratios_forward"] == Json({3.0, 2.0}) && c.chassis[0].values["powered_axle"] == Json({true, false}));
    CHECK(g.physics() && g.physics()->values["brake_balance"] == 1.1);

    const Json setup{{"engine/v8.sii", {{"torque", 750}, {"rpm_limit", 8000}}}, {"transmission/six.sii", {{"ratios_forward", {3.2, 2.1, 1.4}}, {"differential_ratio", 4.1}}}, {"chassis/a.sii", {{"powered_axle", {false, true}}}}};
    Garage::validate(setup);
    const auto refuse = [](const Json& s) { try { Garage::validate(s); } catch (const std::exception&) { return true; } return false; };
    CHECK(refuse({{"engine/v8.sii", {{"torque", -5}}}}) && refuse({{"engine/v8.sii", {{"torque", "9\n}"}}}}) && refuse({{"engine/v8.sii", {{"sounds", 1}}}}));
    CHECK(refuse({{"transmission/six.sii", {{"ratios_forward", {2, 3}}}}}) && refuse({{"chassis/a.sii", {{"powered_axle", {false, false}}}}}));
    const std::string mod = g.build({{"gt", setup}, {"gone", setup}}, {{"brake_balance", 1.3}});
    CHECK(mod == g.build({{"gt", setup}}, {{"brake_balance", 1.3}}));
    CHECK(g.build({{"gt", Json::object()}}, Json()).empty());

    // The written package read back like any other mod gives exactly the setup.
    fs::create_directories(dir / "out"); writeFileAtomic(dir / "out" / "copy.scs", mod);
    const auto a = Archive::open(dir / "out" / "copy.scs"); CHECK(a != nullptr); if (!a) return;
    const auto t = sii::parse(a->read(root + "transmission/six.sii").value_or(""));
    CHECK(sii::values(t, "ratios_forward") == (std::vector<std::string>{"3.2", "2.1", "1.4"}) && sii::value(t, "differential_ratio") == "4.1");
    const auto e = sii::parse(a->read(root + "engine/v8.sii").value_or(""));
    CHECK(sii::value(e, "torque") == "750.0" && sii::values(e, "torque_curve").size() == 2 && a->read("def/vehicle/physics2.sii").value_or("").find("1.3") != std::string::npos);

    CHECK(carId("vehicle.gt") == "gt" && carId("gt") == "gt");
    CHECK(g.compare({"gt", 8000, 4.1, {3.2, 2.1, 1.4}}, setup)["state"] == "setup");
    CHECK(g.compare({"gt", 7000, 3.5, {3, 2}}, setup)["state"] == "factory");
    CHECK(g.compare({"gt", 7000, 5, {3, 2}}, setup)["state"] == "other");
    CHECK(g.compare({"gt", 7000, 3.5, {3, 2}}, Json::object())["state"] == "unknown" && g.compare({"zzz", 1, 1, {}}, setup)["state"] == "unknown");
    CHECK(g.compare({"gt", 7000, 3.5, {3, 2}}, Json::object())["transmission"] == "six.sii");
}
// A download as it comes from a mod site: a zip with the package and a text in it.
static void nested(const fs::path& dir) {
    const auto unit = [](const char* body) { return std::string("SiiNunit\n{\nt : x.y.z\n{\n") + body + "\n}\n}\n"; };
    const std::string root = "def/vehicle/truck/gt/", car = makeZip({{root + "data.sii", unit("")}, {root + "engine/v8.sii", unit("torque: 600\nrpm_limit: 7000")}, {root + "chassis/a.sii", unit("kerb_weight[0]: 800\nkerb_weight[1]: 700")}});
    fs::create_directories(dir / "m");
    const std::string zip = makeZip({{"readme.txt", "x"}, {"mod/Car.SCS", car}, {"broken.scs", "nothing"}});
    writeFileAtomic(dir / "m" / "download.zip", zip);
    Garage g; g.scan({dir / "m"}, {});
    CHECK(g.cars().size() == 1 && g.cars().count("gt")); if (!g.cars().count("gt")) return;
    CHECK(g.cars().at("gt").packed && g.cars().at("gt").package == "download.zip / mod/Car.SCS" && g.cars().at("gt").engines.at(0).values["torque"] == 600);
    CHECK(g.unreadable() == std::vector<std::string>{"download.zip / broken.scs"});
    writeFileAtomic(dir / "m" / "z.scs", car); g.scan({dir / "m"}, {});                  // the unpacked copy wins
    CHECK(g.cars().size() == 1 && !g.cars().at("gt").packed && g.cars().at("gt").package == "z.scs");
    for (size_t n = 0; n < zip.size(); n += 5) { std::string bad = zip; bad[n] = char(~bad[n]); writeFileAtomic(dir / "bad.zip", bad); if (const auto a = Archive::open(dir / "bad.zip")) for (auto& [name, p] : a->packages()) if (p) { p->list("def"); p->read(root + "engine/v8.sii"); } }

    // A preset of another car: what fits is taken over, the rest is named.
    const Json setup{{"engine/big.sii", {{"torque", 900}, {"rpm_range_power", {1000, 2000}}}}, {"chassis/x.sii", {{"kerb_weight", {1, 2, 3}}, {"tank_size", 90}}}, {"physics", {{"brake_balance", 1.2}}}};
    Json missing; const Json preset = presetValues(setup), all = presetFor(preset, g, g.cars().at("gt"), {"engine", "chassis", "physics", "transmission"}, missing);
    CHECK((all == Json{{"engine/v8.sii", {{"torque", 900}}}, {"chassis/a.sii", {{"tank_size", 90}}}}));
    CHECK((missing == Json{"chassis.kerb_weight", "engine.rpm_range_power", "physics.brake_balance"}));
    CHECK(presetFor(preset, g, g.cars().at("gt"), {"chassis"}, missing).size() == 1 && missing.size() == 1);

    const auto entry = [](Json values) { return Json{{"active", "a"}, {"setups", {{{"id", "a"}, {"name", "A"}, {"values", values}}}}}; };
    Json one = entry(Json::object()), two = entry({{"engine/v8.sii", {{"torque", 700}}}}), three = entry({{"engine/v8.sii", {{"torque", 720}}}}), four = entry(Json::object());
    keepHistory(Json(), one, "engineer", "2026-01-01T10:00:00"); CHECK(one["setups"][0]["history"].empty());
    keepHistory(one, two, "engineer", "2026-01-01T10:00:10"); keepHistory(two, three, "engineer", "2026-01-01T10:00:20");
    const Json h = three["setups"][0]["history"]; CHECK(h.size() == 1 && h[0]["was"].is_null() && h[0]["now"] == 720 && h[0]["by"] == "engineer");
    keepHistory(three, four, "driver", "2026-01-01T10:05:00"); CHECK(four["setups"][0]["history"].size() == 2 && four["setups"][0]["history"][1]["was"] == 720 && four["setups"][0]["history"][1]["now"].is_null());
}
static void accounts() {
    const auto e = [](const char* id, const char* driver, const char* car, const char* kind, Json sum) { return Json{{"id", id}, {"at", "2026-01-01T10:00:00"}, {"driver", driver}, {"car", car}, {"kind", kind}, {"sum", sum}}; };
    const Json t = checkedTeam({{"entries", {e("1", "A", "GT", "purchase", -1000), e("2", "A", "GT", "prize", 400.4), e("3", "B", "", "fuel", -50)}}}), sum = teamTotals(t);
    CHECK((sum["all"] == Json{{"income", 400}, {"expense", 1050}, {"balance", -650}}));
    CHECK(sum["drivers"]["A"] == -600 && sum["drivers"]["B"] == -50 && sum["cars"].size() == 1 && sum["kinds"]["fuel"] == -50);
    const auto refuse = [&](Json list) { try { checkedTeam({{"entries", list}}); } catch (const std::exception&) { return true; } return false; };
    CHECK(refuse({e("1", "", "", "fuel", 1), e("1", "", "", "fuel", 1)}) && refuse({e("1", "", "", "x", 1)}) && refuse({e("1", "", "", "fuel", "5")}) && refuse({e("1", "", "", "fuel", 1e13)}));
    CHECK(teamTotals(Json::object())["all"]["balance"] == 0);
}
static void teams() {
    const Json t = checkedTeam({{"teams", {{{"id", "a"}, {"name", "Red"}, {"color", "#ff0000"}}}}, {"people", {{{"id", "1"}, {"name", "A"}, {"role", "driver"}, {"team", "a"}}, {{"id", "2"}, {"name", "B"}, {"role", "engineer"}, {"team", "gone"}}}}, {"self", "1"}});
    CHECK(t["self"] == "1" && t["people"][0]["team"] == "a" && t["people"][1]["team"] == "" && t["entries"].empty() && checkedTeam(t) == t);
    CHECK(checkedTeam({{"people", t["people"]}, {"self", "2"}})["self"] == "");                       // an engineer does not drive
    const auto refuse = [&](const Json& j) { try { checkedTeam(j); } catch (const std::exception&) { return true; } return false; };
    CHECK(refuse({{"teams", {{{"id", "a"}, {"name", ""}}}}}) && refuse({{"teams", {{{"id", "a"}, {"name", "x"}, {"color", "red"}}}}}) && refuse({{"people", {{{"id", "1"}, {"name", "A"}, {"role", "boss"}}}}}));

    const auto car = [](const char* state, Json passes, const char* track = "T") { return checkedPublic({{"name", "n"}, {"live", true}, {"car", {1, 2, 3, .5, 40}}, {"track", {{"id", track}, {"name", "x"}}}, {"run", {{"state", state}, {"circuit", true}, {"gates", 3}, {"passes", passes}}}}); };
    const Json p = standings({car("running", {{0, 1, 10.5}, {0, 2, 21}}), car("running", {{0, 1, 10}, {0, 2, 20}, {0, 0, 30}, {1, 1, 40}, {1, 2, 50}, {1, 0, 60}}), car("waiting", Json::array()), car("dnf", {{0, 1, 9}, {0, 2, 18}, {0, 0, 27}, {1, 1, 36}, {1, 2, 45}, {1, 0, 54}, {2, 1, 63}}),
                             car("running", {{0, 1, 10.25}, {0, 2, 20.5}}), car("running", {{0, 1, 1}}, "other")}, "T");
    CHECK(p[1]["place"] == 1 && p[4]["place"] == 2 && p[0]["place"] == 3 && p[3]["place"] == 4 && p[2]["place"] == 5 && p[5]["place"] == 0);
    CHECK(p[1]["gap"].is_null() && p[4]["gap"] == .5 && p[0]["gap"] == 1 && p[0]["interval"] == .5 && p[0]["laps"] == 1 && p[3]["gap"].is_null());
    // Strangers: nothing but the known fields gets through, whatever is sent.
    const Json odd = checkedPublic({{"name", std::string(300, 'x')}, {"fuel", 5}, {"color", "url(x)"}, {"car", {1, "a", 1e300, nullptr, 2}}, {"run", {{"state", "won"}, {"lap", -5}, {"passes", {1, {1, 2}, {-1, 2, 3}}}}}});
    CHECK(odd["name"].get<std::string>().size() == 80 && !odd.contains("fuel") && odd["color"] == "" && odd["car"] == Json({1.0, 0.0, 1e9, 0.0, 2.0}) && odd["run"]["state"] == "none" && odd["run"]["lap"] == 0 && odd["run"]["passes"].size() == 1);
    CHECK(checkedPublic(Json::object())["live"] == false); bool threw = false; try { checkedPublic(5); } catch (const std::exception&) { threw = true; } CHECK(threw);
    Track a = DemoDriver::demoTrack(), b = a; b.name = "other name"; CHECK(trackPrint(a) == trackPrint(b)); b.gates[1].x += 5; CHECK(trackPrint(a) != trackPrint(b));
}
static void together() {
    // The engine: waits for the order, starts by it, a jump costs time instead of a new start, no second run by itself.
    for (const bool jump : {false, true}) {
        Rig r(sprint(true)); CHECK(!r.e.startTogether(1, 6) && r.e.armTogether());
        r.drive(0, -96 / 4.0, 4); r.drive(0, 0, 10);
        CHECK(r.e.phase() == Phase::Staged && r.e.ready() && !r.e.status().contains("countdown") && r.e.staging().hint == "Ждём остальных");
        CHECK(r.e.startTogether(1, 6.5) && r.e.status()["lights"] == 0);
        r.drive(0, 0, 1.5); CHECK(r.e.status()["lights"] == 1); r.drive(0, 0, 4.5); CHECK(r.e.status()["lights"] == 5 && r.e.phase() == Phase::Lights);
        if (jump) { r.drive(0, -2, .3); r.drive(0, 0, .3); } else r.drive(0, 0, .6);
        CHECK(r.e.phase() == Phase::Running); r.drive(0, -40, 7);
        CHECK(r.runs.size() == 1 && r.runs[0].finished && r.runs[0].penalty == (jump ? 5 : 0) && r.runs[0].valid == !jump && r.e.phase() == Phase::Idle && !r.e.together());
        CHECK(runFromJson(runToJson(r.runs[0])).penalty == r.runs[0].penalty);
    }
    // The race: places, ready, lights, results.
    const auto rec = [](const char* name, const char* state, bool ready, double total, double penalty = 0) {
        Json passes = Json::array(); if (total > 0) { passes.push_back({0, 1, total / 2}); passes.push_back({0, 2, total}); }
        return checkedPublic({{"name", name}, {"live", true}, {"event", "e1"}, {"run", {{"state", state}, {"ready", ready}, {"gates", 3}, {"elapsed", total}, {"total", total}, {"penalty", penalty}, {"passes", passes}}}});
    };
    Track t = sprint(true); t.grid.slots = 2;
    RaceEvent e("e1", t, 1);
    using S = RaceEvent::State;
    e.update(0, {{"host", rec("H", "waiting", true, 0)}}); CHECK(e.state() == S::Gather && e.ready() == 1);                      // nobody races alone by accident
    e.update(1, {{"host", rec("H", "waiting", true, 0)}, {"a", rec("A", "waiting", false, 0)}, {"b", rec("B", "waiting", false, 0)}});
    CHECK(e.message("host")["slot"] == 0 && e.message("a")["slot"] == 1 && e.message("b")["slot"] == -1 && e.message("a")["track"]["gates"].size() == 3 && e.state() == S::Gather);
    e.update(2, {{"host", rec("H", "waiting", true, 0)}, {"a", rec("A", "waiting", true, 0)}, {"b", rec("B", "waiting", false, 0)}}); CHECK(e.state() == S::Start);
    const double go = e.message("a")["go"], light = e.message("host")["light"]; CHECK(light == 3.5 && go > light + 5 && go < light + 8);
    e.update(go + 1, {{"host", rec("H", "running", false, 0)}, {"a", rec("A", "running", false, 0)}}); CHECK(e.state() == S::Race);
    e.update(go + 50, {{"host", rec("H", "finished", false, 40, 5)}, {"a", rec("A", "running", false, 0)}}); CHECK(e.state() == S::Race);
    e.update(go + 51, {{"host", rec("H", "running", false, 1)}, {"a", rec("A", "finished", false, 42)}}); CHECK(e.state() == S::Done);      // a new run of the first one changes nothing
    const Json res = e.message("a")["result"]; CHECK(res["rows"][0]["name"] == "A" && res["own"] == 0 && res["rows"][1]["total"] == 45 && res["rows"][1]["gap"] == 3 && e.message("host")["result"]["own"] == 1 && e.message("b")["result"]["own"] == -1);
    RaceEvent q("e1", t, 1); const auto both = RaceEvent::Records{{"host", rec("H", "waiting", true, 0)}, {"a", rec("A", "waiting", true, 0)}}; q.update(0, both); CHECK(q.state() == S::Start);
    q.update(20, {{"host", rec("H", "running", false, 0)}}); q.update(35, {{"host", rec("H", "finished", false, 30)}}); CHECK(q.state() == S::Race); q.update(60, {}); CHECK(q.state() == S::Done && q.message("host")["result"]["rows"][1]["finished"] == false);
    const auto refuse = [](auto f) { try { f(); } catch (const std::exception&) { return true; } return false; };
    CHECK(refuse([&] { RaceEvent x("e", sprint(false)); }) && refuse([&] { RaceEvent x("e1", t); x.start(0); }));
    CHECK(refuse([] { checkedResult({{"id", "../x"}, {"rows", Json::array()}}); }) && refuse([] { checkedResult({{"id", "x"}}); }) && checkedResult(res) == res);
}
// Hard acceleration at an uneven frame rate, 15 to 60 fps: the time is still right to a fraction of a millisecond.
static void accuracy() {
    Rig r(sprint(false));
    unsigned seed = 1; double t = 0;
    const auto z = [](double t) { return 100 - 5 * t - 4 * t * t; };                    // 8 m/s2
    while (r.runs.empty() && t < 30) { seed = seed * 1103515245 + 12345; t += 1 / (15 + double(seed >> 16 & 1023) / 1023 * 45); r.s.t = t; r.s.z = z(t); r.s.speed = float(5 + 8 * t); r.e.feed(r.s); }
    CHECK(r.runs.size() == 1); if (r.runs.empty()) return;
    const auto at = [](double d) { return (-5 + std::sqrt(25 + 16 * d)) / 8; };
    NEAR(r.runs[0].total, at(350) - at(100), 5e-4); NEAR(r.runs[0].passes[0].t, at(200) - at(100), 5e-4);
}
static int showGarage(const char* folder) {
    Garage g; g.scan({folder}, {});
    for (const auto& [id, c] : g.cars()) {
        std::printf("%s | %s | %s | icon %zu\n", id.c_str(), c.name.c_str(), c.package.c_str(), c.icon.size());
        for (const auto* list : {&c.engines, &c.transmissions, &c.chassis}) for (const Part& p : *list) std::printf("  %s (%s) from %s: %s\n", p.file.c_str(), p.name.c_str(), p.source.c_str(), p.readable ? p.values.dump().substr(0, 400).c_str() : "encoded");
    }
    if (g.physics()) std::printf("physics from %s: %s\n", g.physics()->source.c_str(), g.physics()->values.dump().c_str());
    for (const auto& u : g.unreadable()) std::printf("unreadable: %s\n", u.c_str());
    return 0;
}
// ---- roads of the game ----
static void gameRoads(const fs::path& dir) {
    CHECK(scsToken("a") == 11 && scsToken("1") == 2 && scsToken("ab") == 11 + 12 * 38);
    // A sector with one road between two nodes, as the game writes it.
    std::string d;
    const auto u8 = [&](int v) { d += char(v); };
    const auto u32 = [&](uint32_t v) { d.append(reinterpret_cast<const char*>(&v), 4); };
    const auto u64 = [&](uint64_t v) { d.append(reinterpret_cast<const char*>(&v), 8); };
    const auto f32 = [&](float v) { d.append(reinterpret_cast<const char*>(&v), 4); };
    u32(907); d.append(12, '\0'); u32(1);
    u32(3); d.append(0x30, '\0'); d.append(6, '\0'); u8(2); d.append(2, '\0'); u64(scsToken("look")); d.append(0xB4, '\0'); u64(71); u64(72); u32(0);
    u32(2);
    for (const int i : {0, 1}) { u64(uint64_t(71 + i)); u32(uint32_t(i * 100 * 256)); u32(256); u32(uint32_t(-50 * 256)); f32(1); f32(0); f32(0); f32(0); d.append(20, '\0'); }
    u32(0);
    const auto s = MapSector::parse(d);
    CHECK(s && s->roads.size() == 1 && s->nodes.size() == 2); if (!s) return;
    CHECK(s->roads[0].a == 71 && s->roads[0].b == 72 && s->roads[0].guard == 2 && !s->roads[0].hidden && s->roads[0].look == scsToken("look"));
    NEAR(s->nodes[1].x, 100, 1e-6); NEAR(s->nodes[1].z, -50, 1e-6); NEAR(s->nodes[1].heading, 0, 1e-9);
    for (size_t n = 0; n < d.size(); ++n) CHECK(!MapSector::parse(d.substr(0, n)));                   // cut anywhere
    CHECK(!MapSector::parse(d + "x"));
    for (size_t i = 0; i < d.size(); ++i) { std::string bad = d; bad[i] = char(bad[i] ^ 0xA5); MapSector::parse(bad); PrefabPlan::parse(bad); }      // must not crash

    // A one-way ring 0-1-2-3 of 1 km sides, and a bridge over its first side that is not connected to it.
    GameRoads g;
    g.nodes = {{0, 0, 0}, {1000, 0, 0}, {1000, 0, 1000}, {0, 0, 1000}, {500, 9, -300}, {500, 9, 300}};
    const auto add = [&](uint32_t a, uint32_t b, uint8_t flags) { const float x = g.nodes[b].x - g.nodes[a].x, z = g.nodes[b].z - g.nodes[a].z; g.roads.push_back({a, b, x, z, x, z, 9, flags}); };
    add(0, 1, GameRoads::kForward); add(1, 2, GameRoads::kForward); add(3, 2, GameRoads::kBack); add(3, 0, GameRoads::kForward);
    add(4, 5, GameRoads::kForward | GameRoads::kBack);
    g.cities = {{"Bern", "switzerland", -12800, 20100}};
    const auto packed = unpackRoads(packRoads(g));
    CHECK(packed && packed->cities.size() == 1 && packed->cities[0].name == "Bern" && packed->cities[0].z == 20100);
    CHECK(packed && packed->roads.size() == 5 && packed->nodes.size() == 6 && packed->roads[2].flags == GameRoads::kBack && packRoads(*packed) == packRoads(g));
    CHECK(!unpackRoads("") && !unpackRoads(packRoads(g) + "x") && !unpackRoads(packRoads(g).substr(0, 60)));
    const GameGraph q(g);
    RouteLeg l = q.leg({200, 3}, {800, -3}); CHECK(l.onRoad); NEAR(l.length, 600, 1);
    l = q.leg({0, 200}, {200, 0}); CHECK(l.onRoad); NEAR(l.length, 400, 1);                              // with the traffic
    l = q.leg({900, 0}, {100, 0}); CHECK(l.onRoad); NEAR(l.length, 800, 1);                              // against it: 4 x 800 is less than 3200 + 200 round the ring
    l = q.leg({950, 0}, {0, 50}); CHECK(l.onRoad); NEAR(l.length, 3000, 1);                              // here the ring is better
    CHECK(!q.leg({500, 250}, {800, 0}).onRoad);                                                         // from the bridge nothing leads down
    CHECK(!q.leg({500, -5000}, {800, 0}).onRoad);
    CHECK(q.tile(0, 0).size() == 5 && q.packTile(0, 0).size() == 5 * 18 && q.packTile(9, 9).empty() && !q.packOverview().empty());

    // From far away: short pieces of a crossing stay, a lonely yard does not.
    GameRoads far;
    far.nodes = {{0, 0, 0}, {1000, 0, 0}, {1030, 0, 0}, {5000, 0, 5000}, {5100, 0, 5000}};
    const auto piece = [&](uint32_t a, uint32_t b, uint8_t flags) { const float x = far.nodes[b].x - far.nodes[a].x; far.roads.push_back({a, b, x, 0, x, 0, 9, flags}); };
    piece(0, 1, GameRoads::kForward);
    const size_t road = GameGraph(far).packOverview().size();
    piece(1, 2, GameRoads::kJunction | GameRoads::kForward); piece(3, 4, GameRoads::kForward);
    CHECK(road == 5 * 8 && GameGraph(far).packOverview().size() == road + 8);

    // The fastest way takes the motorway round the corner, the shortest the small road. A ferry only when there is nothing better.
    GameRoads two;
    two.nodes = {{0, 0, 0}, {3000, 0, 0}, {1500, 0, 1500}, {0, 0, 9000}, {3000, 0, 9000}, {3000, 0, 10000}};
    const auto way = [&](uint32_t a, uint32_t b, uint8_t flags, uint8_t speed, uint16_t ferry) { const float x = two.nodes[b].x - two.nodes[a].x, z = two.nodes[b].z - two.nodes[a].z; two.roads.push_back({a, b, x, z, x, z, 9, flags, speed, ferry}); };
    constexpr uint8_t both = GameRoads::kForward | GameRoads::kBack;
    way(0, 1, both, 14, 0); way(0, 2, both, 36, 0); way(2, 1, both, 36, 0); way(0, 3, both | GameRoads::kFerry, 0, 300); way(3, 5, both, 22, 0);
    const GameGraph t(two);
    l = t.leg({0, 0}, {3000, 0}); CHECK(l.onRoad && !l.ferry); NEAR(l.length, 3000, 1);
    l = t.leg({0, 0}, {3000, 0}, false, false, true); CHECK(l.onRoad && !l.ferry); NEAR(l.length, 3000 * std::sqrt(2), 1);
    for (const bool fast : {false, true}) { l = t.leg({3000, 0}, {3000, 10000}, false, false, fast); CHECK(l.onRoad && l.ferry); }
    CHECK(!t.leg({0, 4500}, {3000, 0}).onRoad && t.ferries().size() == 2);                               // nobody stands on the water

    GameWorld w; w.start(dir, {}, dir / "cache.bin"); CHECK(w.status() == GameWorld::Status::None);         // no game there
}

// ---- a small game folder with a ferry, traffic on the left and a map mod ----
static void mapWithMods(const fs::path& dir) {
    const auto raw = [](std::string& d, auto v) { d.append(reinterpret_cast<const char*>(&v), sizeof v); };
    struct N { uint64_t id; double x, z; };
    struct R { uint64_t a, b; bool left; };
    const auto sector = [&](const std::vector<N>& nodes, const std::vector<R>& roads, const std::vector<std::pair<std::string, uint64_t>>& ferries) {
        std::string d; raw(d, uint32_t(907)); d.append(12, '\0'); raw(d, uint32_t(roads.size() + ferries.size()));
        for (const R& r : roads) { raw(d, uint32_t(3)); d.append(0x30, '\0'); d += '\0'; d += char(r.left ? 0x80 : 0); d.append(7, '\0'); raw(d, scsToken("one")); d.append(0xB4, '\0'); raw(d, r.a); raw(d, r.b); raw(d, uint32_t(0)); }
        for (const auto& [port, node] : ferries) { raw(d, uint32_t(19)); d.append(0x35, '\0'); raw(d, scsToken(port)); raw(d, uint64_t(0)); raw(d, node); d.append(12, '\0'); }
        raw(d, uint32_t(nodes.size()));
        for (const N& n : nodes) { raw(d, n.id); raw(d, int32_t(n.x * 256)); raw(d, int32_t(0)); raw(d, int32_t(n.z * 256)); raw(d, 1.f); d.append(12 + 20, '\0'); }
        raw(d, uint32_t(0));
        return d;
    };
    const std::string look = "SiiNunit\n{\nroad_look : road.one {\n\troad_offset: 0\n\tlanes_right[]: traffic_lane.road.motorway\n}\n}\n";
    const fs::path game = dir / "game", mod = dir / "Island.scs", car = dir / "car.scs";
    fs::create_directories(game);
    // Two roads to the north, one of them where people drive on the left, and a ferry between their ends.
    const std::string base = sector({{1, 0, 0}, {2, 0, -1000}, {3, 9000, 0}, {4, 9000, -1000}, {5, 60, -1000}, {6, 8950, -1000}}, {{1, 2, false}, {3, 4, true}}, {{"aport", 5}, {"bport", 6}});
    CHECK(writeFileAtomic(game / "base_map.scs", makeZip({{"map/europe/sec+0000+0000.base", base}, {"map/europe/sec+0001+0000.base", sector({{7, 5000, 5000}, {8, 5000, 4000}}, {{7, 8, false}}, {})}})));
    CHECK(writeFileAtomic(game / "def.scs", makeZip({{"def/world/road_look.sii", look}, {"def/ferry/connection/a_b.sii", "SiiNunit\n{\nferry_connection : conn.aport.bport {\n\ttime: 95\n\tconnection_positions[0]: (1024000, 0, -768000)\n}\n}\n"}})));
    CHECK(writeFileAtomic(mod, makeZip({{"map/europe/sec+0001+0000.base", sector({{9, 5000, 5000}, {10, 5000, 3000}}, {{9, 10, false}}, {})}})));      // the same sector, a longer road
    CHECK(writeFileAtomic(car, makeZip({{"def/vehicle/truck/x.sii", "x"}})));
    const std::atomic<bool> stop{false};
    const auto plain = readGameRoads(game, {}, stop), changed = readGameRoads(game, {car, mod}, stop);
    CHECK(plain && changed && plain->sectors == 2 && changed->sectors == 2); if (!plain || !changed) return;
    CHECK(plain->roads.size() == 3 + 2 + 2 && plain->roads[0].flags == GameRoads::kForward && plain->roads[1].flags == GameRoads::kBack && plain->roads[0].speed == 36);
    double minutes = 0; for (const auto& r : plain->roads) if (r.flags & GameRoads::kFerry && r.ferry != 60) minutes += r.ferry;
    NEAR(minutes, 300, 2);
    CHECK(std::any_of(plain->nodes.begin(), plain->nodes.end(), [](const GameRoads::Node& n) { return n.x == 4000 && n.z == -3000; }));
    const auto longest = [](const GameRoads& g) { double m = 0; for (const auto& r : g.roads) if (!(r.flags & GameRoads::kFerry) && g.nodes[r.a].x == 5000) m = std::max(m, g.length(r)); return m; };
    NEAR(longest(*plain), 1000, 1); NEAR(longest(*changed), 2000, 1);
    const GameGraph g(*plain);
    const RouteLeg l = g.leg({0, 0}, {9000, 0}); CHECK(l.onRoad && l.ferry);
    CHECK(mapMods({car, mod}) == std::vector<fs::path>{mod} && gameRoadsStamp(game, {}) != gameRoadsStamp(game, {mod}));

    // The world keeps its map when only a car is added, and reads it again for a map mod.
    GameWorld w;
    const auto wait = [&] { for (int i = 0; i < 500 && w.status() != GameWorld::Status::Ready; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10)); return w.graph(); };
    w.start(game, {}, dir / "roads.bin"); const auto first = wait(); CHECK(first && w.mods().empty());
    w.start(game, {car}, dir / "roads.bin"); std::this_thread::sleep_for(std::chrono::milliseconds(200)); CHECK(w.graph() == first);
    w.start(game, {car, mod}, dir / "roads.bin"); for (int i = 0; i < 500 && w.mods().empty(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CHECK(w.graph() && w.graph() != first && w.mods() == std::vector<std::string>{"Island"});

    const std::string line = "00:00:48.339 : ", mount = "[fs] device C:/Users/x/mod/";
    CHECK(!modsInLog("") && !modsInLog(line + "[fs] device C:/game/base.scs mounted to scs pool.\n"));
    const std::string log = line + "New profile selected: 'A'\n" + line + "[mods] Active 2 mods (local: 2, workshop: 0)\r\n" + line + mount + "One.scs mounted to mod pool.\r\n" + line + mount + "Two 1.62.scs mounted to mod pool.\r\n" + line + "[ufs] mod pool: 2 packs\n";
    CHECK(modsInLog(log) == std::vector<std::string>({"C:/Users/x/mod/One.scs", "C:/Users/x/mod/Two 1.62.scs"}));
    const auto none = modsInLog(log + line + "New profile selected: 'B'\n"); CHECK(none && none->empty());
}

// ---- sound of the game for the radio ----
static void gameSound() {
    const auto level = [](double hz) {                                   // of a tone behind the filter, 1 = unchanged
        Decimator d; std::vector<int16_t> out; std::vector<float> in(9600);
        for (size_t i = 0; i < in.size(); ++i) in[i] = float(0.5 * std::sin(2 * kPi * hz * double(i) / 48000));
        for (size_t i = 0; i < in.size(); i += 441) d.add(&in[i], std::min<size_t>(441, in.size() - i), out);     // pieces that do not divide by six
        CHECK(out.size() == 1600);
        double sum = 0; for (size_t i = 100; i < out.size(); ++i) sum += std::pow(out[i] / 32767.0, 2);
        return std::sqrt(sum / double(out.size() - 100)) / (0.5 / std::sqrt(2));
    };
    NEAR(level(100), 1, 0.01); NEAR(level(2000), 1, 0.01);
    CHECK(level(5000) < 0.003 && level(7900) < 0.003 && level(15000) < 0.003);              // would fold into the voice
    const std::string list = "Sink Input #41\n\tDriver: PipeWire\n\tProperties:\n\t\tapplication.name = \"Firefox\"\n\nSink Input #57\n\tMute: no\n\tProperties:\n\t\tapplication.name = \"eurotrucks2.exe\"\n\t\tapplication.process.binary = \"wine64-preloader\"\n";
    CHECK(gameStream(list) == 57 && gameStream(list.substr(0, 90)) == -1 && gameStream("") == -1);
}

int main(int argc, char** argv) {
    if (argc == 3 && !std::strcmp(argv[1], "--garage")) return showGarage(argv[2]);
    const fs::path dir = fs::temp_directory_path() / ("pitwall-test-" + newId());
    geometry(); flyingSprint(); exactTimes(); wheelSlips(); standingStart(); crookedStart(); missedGate(); wrongWayAndBridge();
    teleportAndEpoch(); circuits(); pitStop(); excursion(); rallyStage(); deltaToReference(); demoStartsAnytime(); grid(); zones(); demoAndStore(dir / "a"); roads(dir / "a"); routes(dir / "a"); saves(dir / "b");
    archives(dir / "c"); definitions(); garage(dir / "d"); nested(dir / "e"); accounts(); teams(); together(); accuracy(); gameRoads(dir / "a"); mapWithMods(dir / "m"); gameSound();
    std::error_code ec; fs::remove_all(dir, ec);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
