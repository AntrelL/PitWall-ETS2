#include "race_engine.h"
#include <cstdio>

namespace pitwall {

static std::string fmtTime(double t) {
    char b[32];
    const long long ms = std::llround(t * 1000);
    std::snprintf(b, sizeof b, "%lld:%02lld.%03lld", ms / 60000, ms / 1000 % 60, ms % 1000);
    return b;
}

const char* phaseName(Phase p) {
    switch (p) {
    case Phase::NoTrack: return "noTrack";
    case Phase::Idle: return "idle";
    case Phase::Approach: return "approach";
    case Phase::Staged: return "staged";
    case Phase::Lights: return "lights";
    case Phase::Running: return "running";
    }
    return "";
}

void RaceEngine::setPhase(Phase p) {
    if (phase_ == p) return;
    phase_ = p;
    emit("phase", phaseName(p));
}

void RaceEngine::setTrack(std::optional<Track> track) {
    if (phase_ == Phase::Running) finish(false, "Трасса изменена во время заезда");
    together_ = jumped_ = false;
    track_ = std::move(track);
    reference_.reset();
    bestSectors_.clear();
    falseStarts_ = 0;
    if (track_ && !track_->gates.empty()) place_ = track_->slot(slot());
    setPhase(track_ && track_->problem().empty() ? Phase::Idle : Phase::NoTrack);
}

void RaceEngine::setReference(std::optional<Run> run) {
    if (run && run->trace.size() < 2) run.reset();
    reference_ = std::move(run);
    refIndex_ = 0;
}

void RaceEngine::setSlot(int slot) {
    if (phase_ == Phase::Running) return;
    slot_ = std::max(0, slot);
    if (track_ && !track_->gates.empty()) place_ = track_->slot(this->slot());
    if (phase_ == Phase::Staged || phase_ == Phase::Lights) setPhase(Phase::Approach);
}

void RaceEngine::arm() {
    if (phase_ == Phase::Idle) { falseStarts_ = 0; setPhase(Phase::Approach); }
}

bool RaceEngine::armTogether() {
    if (phase_ == Phase::NoTrack || phase_ == Phase::Running || !track_->standingStart) return false;
    falseStarts_ = 0; together_ = true; jumped_ = false;
    setPhase(Phase::Approach);
    return true;
}

bool RaceEngine::startTogether(double light, double go) {
    if (!together_ || !ready()) return false;
    stagedAt_ = last_; lightsAt_ = last_.t + light; goAt_ = last_.t + go;
    setPhase(Phase::Lights);
    return true;
}

void RaceEngine::stop() {
    if (phase_ == Phase::Running) {
        // An open-ended session ends normally here: completed laps count.
        const bool openEnded = track_->circuit && track_->laps == 0 && !run_.laps.empty();
        finish(openEnded, openEnded ? "" : "Остановлен инженером");
    }
    together_ = jumped_ = false;
    if (phase_ != Phase::NoTrack) setPhase(Phase::Idle);
}

bool RaceEngine::hold() {
    if (phase_ == Phase::Running) held_ = true;
    return held_;
}

void RaceEngine::release(const MotionSample& s, PitStop stop) {
    if (!held_) return;
    held_ = false;
    const double shift = s.t - last_.t - stop.seconds;
    stop.lap = lap_; stop.t = last_.t - t0_;
    t0_ += shift; lapStart_ += shift; lastPass_ += shift;
    // What the pits have changed is neither consumption nor damage of the run.
    startFuel_ += s.fuel - last_.fuel;
    startDamage_ += s.damage - last_.damage;
    run_.stops.push_back(std::move(stop));
    last_ = s;
}

double RaceEngine::fuelPerMetre() const {
    return phase_ == Phase::Running && run_.distance > 300 ? std::max(0.0, startFuel_ - last_.fuel) / run_.distance : 0;
}

void RaceEngine::connectionLost() {
    if (held_) return;
    if (phase_ == Phase::Running) finish(false, "Потеряна связь с игрой");
    else if (phase_ == Phase::Staged || phase_ == Phase::Lights) setPhase(Phase::Approach);
    haveLast_ = false;
}

int RaceEngine::crossing(const Gate& g, const MotionSample& a, const MotionSample& b, double& f, double margin, bool* wide) const {
    const Vec2 dir = headingToDir(g.heading), c{g.x, g.z}, pa = Vec2{a.x, a.z} + headingToDir(a.heading) * axle_, pb = Vec2{b.x, b.z} + headingToDir(b.heading) * axle_;
    const double sa = dot(pa - c, dir), sb = dot(pb - c, dir);
    if ((sa < 0) == (sb < 0)) return 0;
    f = sa / (sa - sb);
    const double aside = std::abs(dot(pa + (pb - pa) * f - c, rightOf(dir)));
    if (aside > g.width / 2 + margin) return 0;
    if (wide) *wide = aside > g.width / 2;
    // Bridges and tunnels: a line on another level must not trigger.
    if (g.hasHeight && std::abs(a.y + (b.y - a.y) * f - g.y) > kGateHeight) return 0;
    // The share of the way becomes the share of the time: under braking the first half of the way takes less than half of the time.
    // Only when the speeds agree with the way; otherwise (a crash, a slide) the straight line is the safer guess.
    const double v0 = std::abs(a.speed), v1 = std::abs(b.speed), way = length(pb - pa), told = (v0 + v1) / 2 * (b.t - a.t);
    if (v0 + v1 > 1 && std::abs(told - way) < 0.1 * way) f = (v0 + v1) * f / (v0 + std::sqrt(v0 * v0 + (v1 * v1 - v0 * v0) * f));
    return sa < 0 ? 1 : -1;
}

void RaceEngine::feed(const MotionSample& s) {
    if (held_) return;
    bool continuous = haveLast_ && s.epoch == last_.epoch && s.t >= last_.t;
    if (continuous) {
        const double dt = s.t - last_.t;
        const double jump = length(Vec2{s.x - last_.x, s.z - last_.z});
        // Quick travel, towing, or a loaded save. 120 m/s is far above any modded car.
        if (jump > 15 + 120 * dt) continuous = false;
    }
    if (continuous) timing_.add(last_, s);
    if (!continuous && haveLast_ && phase_ == Phase::Running) finish(false, "Телепортация или перезагрузка игры");
    if (track_ && phase_ != Phase::NoTrack && phase_ != Phase::Running) feedStart(s, continuous);
    else if (phase_ == Phase::Running && continuous) feedRunning(s);
    last_ = s;
    haveLast_ = true;
}

void RaceEngine::feedStart(const MotionSample& s, bool continuous) {
    const Gate& g = track_->gates.front();
    const Vec2 dir = headingToDir(g.heading), rel = Vec2{s.x, s.z} - Vec2{g.x, g.z};
    Staging st;
    st.along = dot(rel, dir);
    if (track_->standingStart) {
        const Vec2 ahead = headingToDir(place_.heading), to = Vec2{s.x, s.z} - place_.at;
        st.forward = -dot(to, ahead);
        st.side = dot(to, rightOf(ahead));
        st.headingError = wrapHalfTurn(s.heading - place_.heading) * 360;
        st.distance = length(to);
    } else {
        st.forward = -st.along; st.side = dot(rel, rightOf(dir));
        st.headingError = wrapHalfTurn(s.heading - g.heading) * 360;
        st.distance = length(rel);
    }
    const double tolerance = track_->grid.tolerance;
    const bool level = !g.hasHeight || std::abs(s.y - g.y) < kGateHeight;
    st.inBox = level && std::abs(st.forward) <= tolerance && std::abs(st.side) <= tolerance;
    st.straight = std::abs(st.headingError) <= kMaxHeadingError;
    st.stopped = std::abs(s.speed) < kStopSpeed;

    char buf[96];
    if (!track_->standingStart) {
        if (st.along >= 0 || st.along < -400) st.hint = "Подъезжайте к линии старта сзади";
        else if (std::abs(st.headingError) > 45) st.hint = "Развернитесь по направлению движения";
        else { std::snprintf(buf, sizeof buf, "До линии %.0f м — старт с хода", -st.along); st.hint = buf; }
    } else if (st.distance > 60) {
        std::snprintf(buf, sizeof buf, "До старта %.0f м", st.distance); st.hint = buf;
    } else if (!st.straight && st.inBox) st.hint = st.headingError > 0 ? "Выровняйте машину правее" : "Выровняйте машину левее";
    else if (st.along >= 0) st.hint = "Сдайте назад за линию";
    else if (std::abs(st.side) > tolerance) st.hint = st.side > 0 ? "Возьмите левее" : "Возьмите правее";
    else if (st.forward > tolerance) { std::snprintf(buf, sizeof buf, "Вперёд ещё %.0f м", st.forward); st.hint = buf; }
    else if (st.forward < -tolerance) { std::snprintf(buf, sizeof buf, "Сдайте назад на %.0f м", -st.forward); st.hint = buf; }
    else if (!st.stopped) st.hint = "Стоп";
    else st.hint = together_ && ready() ? "Ждём остальных" : "Держите машину на месте";
    staging_ = st;

    if (phase_ == Phase::Idle) return;

    if (!track_->standingStart) {
        double f;
        if (continuous && crossing(g, last_, s, f) == 1) {
            MotionSample at = s;
            begin(last_.t + (s.t - last_.t) * f, at);
            feedRunning(s);
        }
        return;
    }

    const bool ready = st.inBox && st.straight && st.stopped;
    switch (phase_) {
    case Phase::Approach:
        if (ready) { stagedSince_ = s.t; stagedAt_ = s; setPhase(Phase::Staged); }
        break;
    case Phase::Staged:
        if (!ready || !continuous) setPhase(Phase::Approach);
        else if (!together_ && s.t - stagedSince_ >= 2) {
            stagedAt_ = s;
            lightsAt_ = s.t;
            goAt_ = s.t + 5 + std::uniform_real_distribution<double>(0.4, 2.5)(rng_);
            setPhase(Phase::Lights);
        }
        break;
    case Phase::Lights: {
        const double moved = length(Vec2{s.x - stagedAt_.x, s.z - stagedAt_.z});
        if (!continuous) setPhase(Phase::Approach);
        else if (together_ && s.t < goAt_) {
            if (moved > kFalseStartMove && !jumped_) { jumped_ = true; falseStarts_ = 1; emit("warning", "Фальстарт, штраф 5 с"); }
        } else if (s.t < goAt_ && moved > kFalseStartMove) {
            ++falseStarts_;
            emit("warning", "Фальстарт! Вернитесь на место старта");
            setPhase(Phase::Approach);
        } else if (s.t >= goAt_) {
            begin(goAt_, s);
            feedRunning(s);
        }
        break;
    }
    default: break;
    }
}

void RaceEngine::begin(double t, const MotionSample& s) {
    run_ = Run{};
    run_.trackId = track_->id;
    run_.trackName = track_->name;
    run_.trackRevision = track_->revision;
    run_.circuit = track_->circuit;
    run_.standingStart = track_->standingStart;
    run_.plannedLaps = track_->circuit ? track_->laps : 1;
    run_.gates = track_->gates;
    run_.path = track_->path;
    run_.vehicle = vehicle_;
    run_.grid = track_->grid;
    run_.slot = track_->standingStart ? slot() : 0;
    run_.falseStarts = falseStarts_;
    falseStarts_ = 0;
    t0_ = lapStart_ = lastPass_ = t;
    lastTrace_ = -1;
    startFuel_ = s.fuel;
    startDamage_ = s.damage;
    lap_ = 0;
    lapValid_ = true;
    moved_ = !track_->standingStart;
    leftBox_ = !track_->standingStart;       // a flying start is already past the line
    nextGate_ = track_->gates.size() > 1 ? 1 : 0;
    refIndex_ = 0;
    delta_.reset();
    route_ = track_->path;
    if (track_->circuit && route_.size() > 2) route_.push_back(route_.front());
    routeLength_ = routeOffset_ = routePos_ = routeEnd_ = 0;
    offRoute_ = false; excursions_ = 0; guide_.reset();
    if (route_.size() < 2) route_.clear();
    else {
        for (size_t i = 0; i + 1 < route_.size(); ++i) routeLength_ += length(route_[i + 1] - route_[i]);
        const Gate &first = track_->gates.front(), &end = track_->circuit ? first : track_->gates.back();
        routePos_ = nearestOnPath(route_, {first.x, first.z}).distance;
        routeEnd_ = nearestOnPath(route_, {end.x, end.z}).distance;
    }
    if (std::exchange(jumped_, false)) { run_.penalty = kJumpPenalty; run_.valid = false; run_.notes.push_back("Фальстарт, штраф 5 с"); }
    setPhase(Phase::Running);
    emit("info", "Старт!");
}

void RaceEngine::feedRunning(const MotionSample& s) {
    const double t = s.t - t0_;
    if (t < 0) return;
    if (!moved_ && length(Vec2{s.x - stagedAt_.x, s.z - stagedAt_.z}) > 0.2) { moved_ = true; run_.reaction = t; }
    run_.distance += length(Vec2{s.x - last_.x, s.z - last_.z});
    run_.topSpeed = std::max(run_.topSpeed, static_cast<double>(s.speed));
    record(s, t);
    updateDelta();

    // Several lines may be crossed between two samples: handle them in time order.
    struct Hit { double f; int gate, dir; bool wide; };
    std::vector<Hit> hits;
    if (s.t > last_.t)
        for (int i = 0; i < static_cast<int>(track_->gates.size()); ++i) {
            double f;
            bool wide = false;
            if (const int d = crossing(track_->gates[i], last_, s, f, i == nextGate_ ? kWideMargin : 0, &wide)) {
                if (wide && d < 0) continue;
                // The flying start itself is the crossing that started the clock.
                if (last_.t + (s.t - last_.t) * f <= t0_ + 1e-9) continue;
                hits.push_back({f, i, d, wide});
            }
        }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.f < b.f; });
    for (const Hit& h : hits) {
        if (phase_ != Phase::Running) return;
        if (h.dir < 0) {
            if (leftBox_) emit("warning", "Линия «" + track_->gates[h.gate].name + "» пройдена в обратную сторону");
            continue;
        }
        if (!leftBox_) { leftBox_ = h.gate == 0; continue; }           // still on the way from the grid to the line
        const double v = last_.speed + (s.speed - last_.speed) * h.f;
        if (h.wide) {                                  // off the road or in the oncoming lane: the clock goes on
            const std::string text = "Линия «" + track_->gates[h.gate].name + "» пройдена в стороне от дороги, время засчитано";
            run_.notes.push_back(text);
            emit("warning", text);
        }
        if (s.t - last_.t > kGap) {                    // the line lies in a hole of the telemetry: say so instead of pretending
            char b[32]; std::snprintf(b, sizeof b, "%.2f", s.t - last_.t);
            const std::string text = "Линия «" + track_->gates[h.gate].name + "»: телеметрия прерывалась на " + b + " с, время приблизительное";
            run_.notes.push_back(text);
            emit("warning", text);
        }
        passGate(h.gate, last_.t + (s.t - last_.t) * h.f, v);
    }
    if (!leftBox_) {                                    // went past the end of the line
        const Gate& g = track_->gates.front();
        const double along = dot(Vec2{s.x - g.x, s.z - g.z}, headingToDir(g.heading));
        leftBox_ = along > 1 && along < 100;
    }
}

void RaceEngine::passGate(int gate, double t, double speed) {
    const int n = static_cast<int>(track_->gates.size());
    const auto order = [&](int g) { return track_->circuit && g == 0 ? n : g; };  // start line closes the lap
    if (order(gate) < order(nextGate_)) return;     // an already passed line, e.g. after a spin
    for (int i = order(nextGate_); i < order(gate); ++i) {
        run_.passes.push_back({lap_, i, 0, 0, 0, true});
        violation("Пропущена точка «" + track_->gates[i].name + "»");
        lapValid_ = false;
    }
    run_.passes.push_back({lap_, gate, t - t0_, t - lastPass_, speed, false});
    lastPass_ = t;
    const bool last = order(gate) == (track_->circuit ? n : n - 1);
    if (!last) {
        nextGate_ = track_->circuit && gate + 1 == n ? 0 : gate + 1;
        emit("gate", track_->gates[gate].name + "  " + fmtTime(t - t0_));
        return;
    }
    completeLap(t);
}

void RaceEngine::completeLap(double t) {
    run_.laps.push_back({t - lapStart_, lapValid_});
    if (track_->circuit) emit("lap", "Круг " + std::to_string(lap_ + 1) + "  " + fmtTime(t - lapStart_));
    lapStart_ = t;
    lapValid_ = true;
    ++lap_;
    if (!track_->circuit || (track_->laps > 0 && lap_ >= track_->laps)) {
        run_.total = t - t0_;
        finish(true, "");
    } else {
        nextGate_ = track_->gates.size() > 1 ? 1 : 0;
    }
}

void RaceEngine::violation(const std::string& text) {
    run_.valid = false;
    if (std::find(run_.notes.begin(), run_.notes.end(), text) == run_.notes.end()) run_.notes.push_back(text);
    emit("warning", text);
}

void RaceEngine::finish(bool finished, const std::string& reason) {
    run_.finished = finished;
    held_ = false;
    if (run_.total == 0) {
        // An open-ended session is measured up to its last completed lap.
        run_.total = finished && !run_.laps.empty() ? lapStart_ - t0_ : last_.t - t0_;
    }
    if (excursions_) run_.notes.push_back("Съездов с трассы: " + std::to_string(excursions_));
    if (!finished) { run_.valid = false; if (!reason.empty()) run_.notes.push_back(reason); }
    run_.fuelUsed = std::max(0.0, startFuel_ - last_.fuel);
    run_.damage = std::max(0.0, last_.damage - startDamage_);
    emit("finish", finished ? "Финиш  " + fmtTime(run_.total) : "Заезд прерван: " + reason);
    Run done = run_;
    setPhase(autoRearm && !std::exchange(together_, false) ? Phase::Approach : Phase::Idle);
    // A retirement in the first seconds is noise, not a run.
    if (onRun && (finished || done.total > 10)) onRun(std::move(done));
}

void RaceEngine::record(const MotionSample& s, double t) {
    if (lastTrace_ >= 0 && t - lastTrace_ < kTraceStep - 1e-6) return;
    lastTrace_ = t;
    updateRoute(s);
    run_.trace.push_back({float(t), float(s.x), float(s.y), float(s.z), s.heading, s.speed, s.rpm,
                          s.throttle, s.brake, s.steer, s.fuel, float(run_.distance), s.gear, s.clutch, s.slip});
}

Vec2 RaceEngine::routeAt(double d) const {
    d = track_->circuit ? std::fmod(std::fmod(d, routeLength_) + routeLength_, routeLength_) : std::clamp(d, 0.0, routeLength_);
    for (size_t i = 0; i + 1 < route_.size(); ++i) {
        const double len = length(route_[i + 1] - route_[i]);
        if (d <= len && len > 0) return route_[i] + (route_[i + 1] - route_[i]) * (d / len);
        d -= len;
    }
    return route_.back();
}

// Keeps track of the place on the saved route. It never changes the route or the timing.
void RaceEngine::updateRoute(const MotionSample& s) {
    if (route_.empty()) return;
    double run = 0, best = 1e300, offset = 0, pos = 0;
    for (size_t i = 0; i + 1 < route_.size(); ++i) {
        const Vec2 ab = route_[i + 1] - route_[i], p = Vec2{s.x, s.z} - route_[i];
        const double len = length(ab), f = len > 1e-9 ? std::clamp(dot(p, ab) / (len * len), 0.0, 1.0) : 0.0;
        const double off = length(p - ab * f), d = run + len * f;
        double jump = std::abs(d - routePos_);
        if (track_->circuit) jump = std::min(jump, routeLength_ - jump);
        // Where the road crosses itself or runs side by side, stay on the part being driven.
        if (const double cost = off + jump * 0.02; cost < best) { best = cost; offset = off; pos = d; }
        run += len;
    }
    routePos_ = pos;
    routeOffset_ = offset;
    if (!offRoute_ && offset > kOffRoute) { offRoute_ = true; ++excursions_; emit("warning", "Съезд с трассы"); }
    else if (offRoute_ && offset < kBackOnRoute) { offRoute_ = false; emit("info", "Пилот вернулся на трассу"); }
    guide_ = routeAt(offRoute_ ? pos : pos + std::max(30.0, s.speed * 1.5));
}

void RaceEngine::updateDelta() {
    if (!reference_ || run_.trace.empty()) return;
    const auto& ref = reference_->trace;
    const TracePoint& me = run_.trace.back();
    // Search around the last match: a lap may cross or repeat itself.
    const size_t from = refIndex_ > 40 ? refIndex_ - 40 : 0, to = std::min(ref.size() - 1, refIndex_ + 400);
    double best = 1e300, bestT = 0; size_t bestI = refIndex_;
    for (size_t i = from; i < to; ++i) {
        const Vec2 a{ref[i].x, ref[i].z}, ab = Vec2{ref[i + 1].x, ref[i + 1].z} - a;
        const double len2 = dot(ab, ab);
        const double f = len2 > 1e-6 ? std::clamp(dot(Vec2{me.x, me.z} - a, ab) / len2, 0.0, 1.0) : 1.0;
        const double off = length(Vec2{me.x, me.z} - (a + ab * f));
        // The window is long; prefer the match closest in travelled distance.
        const double cost = off + std::abs(ref[i].dist - me.dist) * 0.05;
        if (cost < best) { best = cost; bestI = i; bestT = ref[i].t + (ref[i + 1].t - ref[i].t) * f; }
    }
    refIndex_ = bestI;
    if (me.dist < 5 || best > 60) delta_.reset(); else delta_ = me.t - bestT;
}

Json RaceEngine::status() const {
    Json j{{"phase", phaseName(phase_)}, {"trackId", track_ ? Json(track_->id) : Json()},
           {"problem", track_ ? track_->problem() : ""}, {"autoRearm", autoRearm}, {"falseStarts", falseStarts_}, {"slot", slot()}};
    if (track_ && phase_ != Phase::NoTrack && phase_ != Phase::Running)
        j["staging"] = {{"distance", staging_.distance}, {"along", staging_.along}, {"forward", staging_.forward}, {"side", staging_.side}, {"x", place_.at.x}, {"z", place_.at.z},
                        {"headingError", staging_.headingError}, {"inBox", staging_.inBox},
                        {"straight", staging_.straight}, {"stopped", staging_.stopped}, {"hint", staging_.hint}};
    // Seconds to the first light and to the start by the clock of the game: sounds are prepared ahead, so they come in time.
    if (phase_ == Phase::Staged && !together_) j["countdown"] = {{"light", stagedSince_ + 2 - last_.t}};
    if (phase_ == Phase::Lights) j["countdown"] = {{"light", lightsAt_ - last_.t}, {"go", goAt_ - last_.t}};
    if (phase_ == Phase::Lights) j["lights"] = std::clamp(static_cast<int>(std::floor(last_.t - lightsAt_)) + 1, 0, 5);
    if (phase_ == Phase::Running) {
        Json passes = Json::array(), laps = Json::array();
        for (const GatePass& p : run_.passes)
            passes.push_back({{"lap", p.lap}, {"gate", p.gate}, {"t", p.t}, {"segment", p.segment}, {"speed", p.speed}, {"missed", p.missed}});
        for (const Lap& l : run_.laps) laps.push_back({{"time", l.time}, {"valid", l.valid}});
        j["held"] = held_;
        j["run"] = {{"elapsed", elapsed()}, {"lap", lap_}, {"plannedLaps", run_.plannedLaps}, {"nextGate", nextGate_},
                    {"lapTime", last_.t - lapStart_}, {"passes", std::move(passes)}, {"laps", std::move(laps)},
                    {"valid", run_.valid}, {"distance", run_.distance}, {"topSpeed", run_.topSpeed}, {"reaction", run_.reaction}};
        if (!route_.empty()) {
            double left = routeEnd_ - routePos_;
            if (track_->circuit && left < 0) left += routeLength_;
            j["run"]["left"] = std::max(0.0, left);          // to the finish of the stage or the end of the lap
            j["run"]["offRoute"] = offRoute_;
            j["run"]["routeOffset"] = routeOffset_;
        }
        j["delta"] = delta_ ? Json(*delta_) : Json();
    }
    if (reference_) {
        Json passes = Json::array();
        for (const GatePass& p : reference_->passes)
            passes.push_back({{"lap", p.lap}, {"gate", p.gate}, {"t", p.t}, {"segment", p.segment}, {"missed", p.missed}});
        j["reference"] = {{"id", reference_->id}, {"total", reference_->total}, {"passes", std::move(passes)}};
    }
    j["bestSectors"] = bestSectors_;
    return j;
}

} // namespace pitwall
