// The common start: this program as the host of a race and as one of its drivers. The rules are in race_event.cpp.
#include "app.h"
#include "standings.h"

namespace pitwall {
static double steady() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// A track with the same lines and the same grid, otherwise the received one is added. Own tracks are never overwritten.
std::string App::eventTrack(const Json& given) {
    Track t = given.get<Track>();
    if (t.gates.size() > 200 || t.path.size() > 50000 || t.points.size() > 5000 || t.name.size() > 240) throw std::runtime_error("Трасса гонки повреждена");
    if (const std::string p = t.problem(); !p.empty()) throw std::runtime_error(p);
    const auto same = [&](const Track& o) { return trackPrint(o) == trackPrint(t) && o.standingStart == t.standingStart && Json(o.grid) == Json(t.grid); };
    if (engine_.track() && same(*engine_.track())) return engine_.track()->id;
    for (const auto& [id, o] : store_->tracks()) if (same(o)) return id;
    t.id.clear(); t.notes.clear();
    return store_->saveTrack(t).id;
}

void App::eventStep() {
    if (!room_.on()) { event_.reset(); told_ = Json(); joined_.clear(); if (engine_.together() && engine_.phase() != Phase::Running) engine_.stop(); return; }
    if (event_) {
        RaceEvent::Records all{{"host", publicRecord()}};
        for (const auto& [id, s] : room_.others()) all.push_back({id, s.pub});
        event_->update(steady(), all);
        if (event_->version() != eventVersion_) {
            eventVersion_ = event_->version(); told_ = event_->message("host");
            room_.announce([this](const std::string& id) { return event_->message(id); });
        }
    } else if (auto news = room_.takeNews()) told_ = std::move(*news);

    const std::string id = told_.is_object() ? told_.value("id", "") : "", state = id.empty() ? "" : told_.value("state", "");
    if (id != eventSeen_) { eventSeen_ = id; eventProblem_.clear(); }
    const bool free = engine_.phase() != Phase::Running && !recording_ && pit_.phase == PitPhase::Idle;
    try {
        const int slot = id.empty() ? -1 : told_.value("slot", -1);
        if (state == "gather" && slot >= 0 && (joined_ != id || eventSlot_ != slot) && free && eventProblem_.empty()) {
            const std::string track = eventTrack(told_.at("track"));
            selectTrack(track); engine_.setSlot(slot); refreshReference();
            if (!engine_.armTogether()) throw std::runtime_error("Трасса гонки повреждена");
            joined_ = id; eventSlot_ = slot; eventTrack_ = track; started_ = false;
            send("sync", {{"from", 0}, {"tracks", trackList()}, {"selectedTrack", track}, {"pinnedReference", ""}});
            send("race", {{"type", "info"}, {"text", "Гонка собирается, займите место на решётке: " + std::to_string(slot + 1)}});
        }
        if (state == "start" && joined_ == id && !started_) {
            started_ = true;
            const double now = steady() + room_.hostAhead(), light = told_.at("light").get<double>() - now, go = told_.at("go").get<double>() - now;
            if (!(go > 0.5 && go < 30 && light < go) || !engine_.startTogether(light, go)) send("race", {{"type", "warning"}, {"text", "Старт дан без вас"}});
        }
        if (state == "done" && resultSeen_ != id) { resultSeen_ = id; saveResult(told_.at("result")); }
    } catch (const std::exception& e) {
        if (eventProblem_.empty()) send("notice", {{"text", e.what()}});
        eventProblem_ = e.what();
    }
    // Cancelled, or gone without this driver: the engine must not wait for a signal that will not come.
    if (engine_.together() && (engine_.phase() == Phase::Approach || engine_.phase() == Phase::Staged) && !(state == "gather" && joined_ == id) && !(state == "start" && !started_)) engine_.stop();
}

Json App::eventState() const {
    if (!told_.is_object() || told_.value("id", "").empty()) return Json();
    return {{"id", told_["id"]}, {"state", told_.value("state", "")}, {"slot", told_.value("slot", -1)}, {"track", told_.value("name", "")}, {"joined", joined_ == told_["id"].get<std::string>()}, {"host", bool(event_)}, {"problem", eventProblem_}};
}

// ---- results, races/<id>.json
Json App::races() const {
    Json out = Json::array();
    std::error_code ec;
    for (const auto& f : fs::directory_iterator(store_->root() / "races", ec)) if (f.path().extension() == ".json")
        try { Json r = checkedResult(Json::parse(readFile(f.path()).value_or(""))); out.push_back(std::move(r)); } catch (const std::exception&) {}
    std::sort(out.begin(), out.end(), [](const Json& a, const Json& b) { return a["at"] > b["at"]; });
    return out;
}
void App::saveResult(const Json& given) {
    Json r = checkedResult(given);
    if (joined_ == r["id"].get<std::string>() && r["own"] >= 0 && lastRun_) r["run"] = lastRun_->id;
    const fs::path file = store_->root() / "races" / (r["id"].get<std::string>() + ".json");
    if (std::error_code ec; fs::exists(file, ec)) return;
    if (!writeFileAtomic(file, r.dump(1, ' ', false, Json::error_handler_t::replace))) throw std::runtime_error("Не удалось сохранить итог гонки");
    send("races", {{"races", races()}, {"added", r["id"]}});
}

Json App::eventCall(const std::string& method, const Json& p) {
    if (method == "room.races") return races();
    if (method == "room.forget") {
        const Json r = races();
        const std::string id = p.at("id");
        for (const Json& x : r) if (x["id"] == id) { std::error_code ec; fs::remove(store_->root() / "races" / (id + ".json"), ec); }
        send("races", {{"races", races()}});
        return true;
    }
    if (!room_.hosting()) throw std::runtime_error("Старт даёт тот, кто открыл гонку");
    if (method == "room.gather") {
        if (event_ && (event_->state() == RaceEvent::State::Start || event_->state() == RaceEvent::State::Race)) throw std::runtime_error("Гонка уже идёт");
        if (!engine_.track()) throw std::runtime_error("Сначала выберите трассу");
        if (engine_.phase() == Phase::Running || recording_) throw std::runtime_error("Сначала закончите заезд или запись маршрута");
        int drivers = connection_ == Connection::Live || connection_ == Connection::Paused;
        for (const auto& [id, s] : room_.others()) drivers += s.pub.value("live", false);
        if (drivers > engine_.track()->grid.slots) throw std::runtime_error("На решётке мест меньше, чем пилотов. Добавьте места в разделе «Трассы»");
        event_ = std::make_unique<RaceEvent>(newId(), *engine_.track());
        eventVersion_ = 0;
    } else if (method == "room.start") { if (event_) event_->start(steady()); }
    else if (method == "room.finish" && event_) {
        if (event_->state() == RaceEvent::State::Gather || event_->state() == RaceEvent::State::Done) { event_.reset(); told_ = Json(); room_.announce(nullptr); }
        else event_->end();
    }
    return true;
}
}
