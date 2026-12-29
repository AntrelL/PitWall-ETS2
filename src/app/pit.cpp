// The steps of a pit stop on the driver's computer:
//   idle -> called (the engineer wants the car in) -> save (it stands in the box, the driver has to save) -> load (work done, the driver has to load) -> idle
// The game takes changes only from a save, so the clock of the run stands from "save" on and is charged with the calculated time of the work.
#include "app.h"
#include "game.h"
#include "saves.h"

namespace pitwall {

static const char* const kPhases[] = {"idle", "called", "save", "load"};

void App::pitRead() {
    pit_ = {};
    pit_.marks = markers();
    const Json j = Json::parse(readFile(store_->root() / "pit.json").value_or("{}"), nullptr, false);
    if (!j.is_object()) return;
    try { pit_.rules = pitRulesFrom(j.value("rules", Json::object())); } catch (const std::exception&) {}
    try { pit_.order = pitOrderFrom(j.value("order", Json::object())); } catch (const std::exception&) {}
}

Json App::pitSettings() const { return {{"rules", pitRulesJson(pit_.rules)}, {"order", pitOrderJson(pit_.order)}}; }

// The box of the own team, otherwise the marker "Pits" closest to the car.
std::optional<App::PitBox> App::pitBox() const {
    std::optional<PitBox> best;
    const std::string own = ownTeam().value("pit", "");
    const bool mine = !own.empty() && std::any_of(pit_.marks.begin(), pit_.marks.end(), [&](const Json& m) { return m.value("id", "") == own && m.value("kind", "") == "pit"; });
    for (const Json& m : pit_.marks) if (m.value("kind", "") == "pit" && (!mine || m.value("id", "") == own)) {
        const Vec2 at{m.value("x", 0.0), m.value("z", 0.0)};
        const double d = length(at - Vec2{car_.x, car_.z});
        if (!best || d < best->distance) best = PitBox{m.value("name", ""), at, d};
    }
    return best;
}

double App::fuelPerLap() const {
    if (!engine_.track()) return 0;
    const Track& t = *engine_.track();
    if (const double now = engine_.fuelPerMetre(); now > 0 && t.path.size() > 1) {
        double lap = t.circuit ? length(t.path.front() - t.path.back()) : 0;
        for (size_t i = 1; i < t.path.size(); ++i) lap += length(t.path[i] - t.path[i - 1]);
        return now * lap;
    }
    std::string newest; double used = 0;                                     // otherwise the last finished run on this track
    for (const auto& [id, r] : store_->runs()) {
        const size_t laps = r.value("laps", Json::array()).size();
        if (r.value("trackId", "") != t.id || !laps || !r.value("finished", false) || r.value("startedAt", "") < newest) continue;
        newest = r.value("startedAt", ""); used = r.value("fuelUsed", 0.0) / double(laps);
    }
    return used;
}

PitPlan App::pitPlan() const { return planStop(pit_.rules, pit_.order, car_.fuel, snapshot_.fuelCapacity, car_.damage, pit_.perLap); }

Json App::pitState() const {
    const PitPlan p = pit_.phase >= PitPhase::Save ? pit_.plan : pitPlan();
    Json j{{"phase", kPhases[int(pit_.phase)]}, {"error", pit_.error}, {"save", pit_.save}, {"inBox", pit_.inBox}, {"stopped", std::abs(car_.speed) < 0.3}, {"perLap", pit_.perLap},
           {"plan", {{"litres", p.litres}, {"damage", p.damage}, {"seconds", p.seconds}, {"cost", p.cost()}, {"unknownLap", p.unknownLap}}}};
    if (pit_.box) j["box"] = {{"name", pit_.box->name}, {"distance", pit_.box->distance}};
    return j;
}

void App::pitSay(const std::string& text) {
    send("race", {{"type", "pit"}, {"text", text}, {"say", text}});
    if (hud_.enabled()) hud_.message(text, 8);
}

void App::pitCall(bool on) {
    if (pit_.phase >= PitPhase::Save) throw std::runtime_error("Пит-стоп уже идёт");
    pit_.phase = on ? PitPhase::Called : PitPhase::Idle;
    pit_.standing = 0;
    if (driver_) driver_->callIn(on && pit_.box ? std::optional(pit_.box->at) : std::nullopt);
    pitSay(on ? "Бокс, бокс" : "Пит-стоп отменён");
}

void App::pitBegin() {
    if (pit_.phase >= PitPhase::Save) throw std::runtime_error("Пит-стоп уже идёт");
    if (connection_ == Connection::Live && std::abs(car_.speed) >= 0.3) throw std::runtime_error("Машина ещё едет");
    if (car_.t > 0 && pit_.box && !pit_.inBox) throw std::runtime_error("Машина стоит не в боксе");
    if (pit_.order.fuel == "none" && !pit_.order.repair && !pit_.order.install) throw std::runtime_error("Отметьте, что сделать");
    if (pit_.order.install && pit_.order.car.empty()) throw std::runtime_error("Выберите машину для настройки");
    pit_.plan = pitPlan();
    if (pit_.plan.unknownLap) throw std::runtime_error("Расход на круг ещё не измерен, укажите литры");
    pit_.doing = pit_.order;
    // The tank as a share is absolute, so the same work on a second save changes nothing.
    pit_.tank = pit_.order.fuel == "none" ? -1 : pit_.order.fuel == "full" || snapshot_.fuelCapacity <= 0 ? 1 : (car_.fuel + pit_.plan.litres) / snapshot_.fuelCapacity;
    if (pit_.order.fuel != "none" && pit_.order.fuel != "full" && snapshot_.fuelCapacity <= 0) throw std::runtime_error("Объём бака неизвестен, выберите полный бак");
    pit_.from = car_; pit_.away = connection_ != Connection::Live && connection_ != Connection::Paused; pit_.back.reset(); pit_.any = false; pit_.error.clear(); pit_.save.clear();
    pit_.since = fs::file_time_type::clock::now(); pit_.seen = pit_.written = {};
    pit_.fitted = !pit_.order.install; pit_.saved = pit_.tank < 0 && !pit_.order.repair;
    engine_.hold();
    pit_.phase = PitPhase::Save;
    pitSay(demo_ ? "Работы начались" : "Стоп в боксе. Сохранитесь и выйдите в главное меню");
}

void App::pitCancel() {
    if (pit_.phase < PitPhase::Save) { if (pit_.phase == PitPhase::Called) pitCall(false); return; }
    pitEnd(false, connection_ == Connection::Live ? car_ : pit_.from, std::max(0.0, car_.epoch == pit_.from.epoch ? car_.t - pit_.from.t : 0));
    pitSay("Пит-стоп отменён");
}

// Setups first: the game holds the file while the profile is loaded, and that shows whether the driver has left it.
void App::pitWork() {
    if (!pit_.fitted) {
        remoteCall_ = true;                                                   // in the history of the setup this is the engineer
        Json e = setups_.value("cars", Json::object()).value(pit_.doing.car, Json{{"active", ""}, {"setups", Json::array()}});
        e["active"] = pit_.doing.setup; e["car"] = pit_.doing.car;
        call("garage.save", e);
        call("garage.install", {{"car", pit_.doing.car}});
        pit_.fitted = true;
        send("sync", {{"from", 0}, {"garage", garageState()}});
    }
    if (pit_.tank < 0 && !pit_.doing.repair) return;
    const SaveFile s = latestSave(game::documents());
    if (s.file.empty() || s.time == pit_.written || (!pit_.any && s.time <= pit_.since)) return;
    if (s.time != pit_.seen) { pit_.seen = s.time; return; }                  // the game may still be writing it
    pit_.save = serviceSave(s.file, pit_.doing.repair, pit_.tank);
    std::error_code ec;
    pit_.written = fs::last_write_time(s.file, ec);
    pit_.saved = true;
}

void App::pitStep(double seconds) {
    if ((pit_.tick += seconds) < (pit_.phase >= PitPhase::Save ? 1 : 0.2)) return;
    const double passed = std::exchange(pit_.tick, 0);
    pit_.box = pitBox();
    pit_.inBox = pit_.box && pit_.box->distance <= pit_.rules.radius;
    pit_.perLap = fuelPerLap();
    if (pit_.phase == PitPhase::Called) {
        pit_.standing = pit_.inBox && connection_ == Connection::Live && std::abs(car_.speed) < 0.3 ? pit_.standing + passed : 0;
        if (pit_.standing >= 0.6) try { pitBegin(); } catch (const std::exception& e) { pit_.error = e.what(); }
        return;
    }
    if (pit_.phase < PitPhase::Save || demo_) return;
    if (connection_ == Connection::Offline || connection_ == Connection::Waiting) pit_.away = true;
    // While the driver is still to load, a newer save gets the same work: the game may have written another one on leaving.
    try { pitWork(); pit_.error.clear(); } catch (const std::exception& e) { pit_.error = e.what(); pit_.tick = -2; }
    if (pit_.phase == PitPhase::Save && pit_.saved && pit_.fitted) { pit_.phase = PitPhase::Load; pitSay("Работы выполнены. Загрузите последнее сохранение"); }
}

// Every frame while the clock is held: has the driver loaded the game, or left without waiting?
void App::pitFeed(const MotionSample& s) {
    const double moved = length(Vec2{s.x - pit_.from.x, s.z - pit_.from.z});
    if (demo_) {
        if (s.t - pit_.from.t < pit_.plan.seconds) return;
        driver_->service(pit_.doing.repair, pit_.plan.litres);
        if (!pit_.fitted) try { pitWork(); } catch (const std::exception& e) { pit_.error = e.what(); }
        MotionSample after = s;                                             // the next frame already has the new values
        after.fuel = float(s.fuel + pit_.plan.litres); if (pit_.doing.repair) after.damage = 0;
        pitEnd(true, after, pit_.plan.seconds);
        return;
    }
    if (!pit_.away && s.epoch == pit_.from.epoch && s.t >= pit_.from.t) {
        if (moved <= 5) return;
        pitEnd(false, s, s.t - pit_.from.t);
        send("race", {{"type", "warning"}, {"text", "Пилот уехал из бокса до конца работ"}});
        return;
    }
    if (!pit_.back) { pit_.back = s; return; }                              // loaded; the first frames may still have an old place
    if (s.epoch != pit_.back->epoch || s.t < pit_.back->t) { pit_.back = s; return; }
    if (moved > 60 && engine_.held()) {
        if (s.t - pit_.back->t < 5) return;
        pitEnd(false, s, 0);
        engine_.stop();
        if (engine_.autoRearm) engine_.arm();
        send("race", {{"type", "warning"}, {"text", "Загружено сохранение из другого места, заезд прерван"}});
        return;
    }
    const bool done = pit_.phase == PitPhase::Load;
    pitEnd(done, s, done ? pit_.plan.seconds : 0);
    if (!done) send("race", {{"type", "warning"}, {"text", "Игра загружена до конца работ, пит-стоп без работ"}});
}

void App::pitEnd(bool done, const MotionSample& s, double seconds) {
    const PitPlan& p = pit_.plan;
    PitStop stop; stop.seconds = seconds;
    if (done) {
        stop.litres = p.litres; stop.damage = p.damage; stop.cost = p.cost();
        if (pit_.doing.install) {
            stop.setup = "Заводская";
            for (const Json& x : setups_.value("cars", Json::object()).value(pit_.doing.car, Json::object()).value("setups", Json::array())) if (x.value("id", "") == pit_.doing.setup) stop.setup = x.value("name", "");
        }
    }
    engine_.release(s, stop);
    if (driver_) driver_->callIn(std::nullopt);
    pit_.phase = PitPhase::Idle; pit_.back.reset(); pit_.error.clear();
    if (!done) return;

    // The journal: one entry for each kind of work.
    Json all{{"entries", team_.at("entries")}};
    const Json drivers = config_.value("ui", Json::object()).value("drivers", Json::array());
    const std::string name = selfPerson().value("name", drivers.empty() ? "" : drivers[0].value("name", ""));
    const auto entry = [&](const char* kind, int64_t cost, const std::string& note) {
        if (cost > 0) all["entries"].push_back({{"id", newId()}, {"at", nowIso()}, {"driver", name}, {"car", vehicleName_}, {"kind", kind}, {"sum", -cost}, {"note", note}});
    };
    char text[96];
    std::snprintf(text, sizeof text, "Пит-стоп: %.0f л", p.litres); entry("fuel", p.fuelCost, text);
    std::snprintf(text, sizeof text, "Пит-стоп: ремонт %.1f %%", p.damage); entry("repair", p.repairCost, text);
    entry("tuning", p.setupCost, "Пит-стоп: " + stop.setup);
    try { saveTeam(all); } catch (const std::exception&) {}
    send("sync", {{"from", 0}, {"team", team()}});
    std::snprintf(text, sizeof text, "Пит-стоп выполнен за %.1f с. Поехали", seconds);
    pitSay(text);
}

} // namespace pitwall
