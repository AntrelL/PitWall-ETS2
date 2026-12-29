#include <cstdio>
#include <cstring>
#include "demo.h"
#include "saves.h"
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
    const auto cfg = setConfigVars("uset g_console \"0\"\r\nuset r_x \"1\"", {{"g_console", "1"}, {"g_save_format", "2"}});
    CHECK(cfg == "uset g_console \"1\"\r\nuset r_x \"1\"\r\nuset g_save_format \"2\"\r\n");
}

int main() {
    const fs::path dir = fs::temp_directory_path() / ("pitwall-test-" + newId());
    geometry(); flyingSprint(); standingStart(); crookedStart(); missedGate(); wrongWayAndBridge();
    teleportAndEpoch(); circuits(); excursion(); rallyStage(); deltaToReference(); demoAndStore(dir / "a"); roads(dir / "a"); saves(dir / "b");
    std::error_code ec; fs::remove_all(dir, ec);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
