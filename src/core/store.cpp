#include "store.h"
#include <fstream>

namespace pitwall {

Store::Store(fs::path root) : root_(std::move(root)) {
    std::error_code ec;
    for (const char* d : {"tracks", "runs", "trash"}) fs::create_directories(root_ / d, ec);
    const auto age = std::chrono::hours(24 * 30);
    std::vector<fs::path> expired;
    for (const auto& e : fs::directory_iterator(root_ / "trash", ec))
        if (fs::file_time_type::clock::now() - e.last_write_time(ec) > age) expired.push_back(e.path());
    for (const auto& p : expired) fs::remove(p, ec);

    // A damaged file must not stop the program: skip it and leave it on disk.
    for (const auto& e : fs::directory_iterator(root_ / "tracks", ec)) {
        if (e.path().extension() != ".json") continue;
        try { Track t = Json::parse(readFile(e.path()).value_or("")).get<Track>(); if (safeId(t.id)) tracks_[t.id] = t; }
        catch (const std::exception&) {}
    }
    for (const auto& e : fs::directory_iterator(root_ / "runs", ec)) {
        if (e.path().extension() != ".json" || e.path().stem().extension() == ".full") continue;
        try { Json j = Json::parse(readFile(e.path()).value_or("")); const std::string id = j.at("id"); if (safeId(id)) runs_[id] = std::move(j); }
        catch (const std::exception&) {}
    }
}

Track Store::saveTrack(Track t) {
    if (!safeId(t.id)) { t.id = newId(); t.createdAt = nowIso(); t.revision = 1; }
    else if (auto it = tracks_.find(t.id); it != tracks_.end()) {
        t.createdAt = it->second.createdAt;
        t.revision = it->second.revision + (t.sameTiming(it->second) ? 0 : 1);
    }
    t.updatedAt = nowIso();
    if (!writeFileAtomic(root_ / "tracks" / (t.id + ".json"), Json(t).dump(1))) throw std::runtime_error("Не удалось записать файл трассы");
    return tracks_[t.id] = t;
}

bool Store::putTrack(const Track& t) {
    if (!safeId(t.id) || !writeFileAtomic(root_ / "tracks" / (t.id + ".json"), Json(t).dump(1))) return false;
    tracks_[t.id] = t;
    return true;
}

bool Store::deleteTrack(const std::string& id) {
    if (!tracks_.erase(id)) return false;
    std::error_code ec;
    return fs::remove(root_ / "tracks" / (id + ".json"), ec);
}

fs::path Store::runFile(const std::string& id, bool trash) const { return root_ / (trash ? "trash" : "runs") / (id + ".json"); }
fs::path Store::fullFile(const std::string& id, bool trash) const { return root_ / (trash ? "trash" : "runs") / (id + ".full.json"); }

std::string Store::saveRun(Run& r) {
    r.id = newId();
    r.startedAt = r.startedAt.empty() ? nowIso() : r.startedAt;
    Json summary = runSummary(r);
    if (!writeFileAtomic(fullFile(r.id), runToJson(r).dump()) || !writeFileAtomic(runFile(r.id), summary.dump())) return {};
    runs_[r.id] = std::move(summary);
    return r.id;
}

std::optional<std::string> Store::loadRunText(const std::string& id) const {
    return runs_.count(id) ? readFile(fullFile(id)) : std::nullopt;
}
std::optional<Run> Store::loadRun(const std::string& id) const {
    const auto text = loadRunText(id);
    if (!text) return std::nullopt;
    try { return runFromJson(Json::parse(*text)); } catch (const std::exception&) { return std::nullopt; }
}

bool Store::setComment(const std::string& id, const std::string& comment) {
    const auto it = runs_.find(id);
    if (it == runs_.end()) return false;
    it->second["comment"] = comment;             // the summary file is authoritative for comments
    return writeFileAtomic(runFile(id), it->second.dump());
}

bool Store::deleteRun(const std::string& id) {
    if (!runs_.count(id)) return false;
    std::error_code ec, ignored;
    fs::rename(runFile(id), runFile(id, true), ec);
    if (ec) return false;
    fs::rename(fullFile(id), fullFile(id, true), ignored);
    fs::last_write_time(runFile(id, true), fs::file_time_type::clock::now(), ignored);
    fs::last_write_time(fullFile(id, true), fs::file_time_type::clock::now(), ignored);
    runs_.erase(id);
    return true;
}

bool Store::restoreRun(const std::string& id) {
    if (!safeId(id) || runs_.count(id)) return false;
    std::error_code ec, ignored;
    fs::rename(runFile(id, true), runFile(id), ec);
    if (ec) return false;
    fs::rename(fullFile(id, true), fullFile(id), ignored);
    try { runs_[id] = Json::parse(readFile(runFile(id)).value_or("")); } catch (const std::exception&) { return false; }
    return true;
}

bool Store::inTrash(const std::string& id) const { std::error_code ec; return safeId(id) && fs::exists(runFile(id, true), ec); }

bool Store::putRun(const std::string& id, const std::string& text, const Json& summary) {
    if (!safeId(id) || !summary.is_object() || summary.value("id", "") != id || (text.empty() && !runs_.count(id))) return false;
    if (!text.empty() && !writeFileAtomic(fullFile(id), text)) return false;
    if (!writeFileAtomic(runFile(id), summary.dump())) return false;
    runs_[id] = summary;
    return true;
}

static bool comparable(const Json& r, const Track& t) {
    return r.value("trackId", "") == t.id && r.value("trackRevision", 0) == t.revision;
}

std::optional<std::string> Store::bestRunId(const Track& t, int slot) const {
    std::optional<std::string> best;
    double time = 0;
    const int laps = t.circuit ? t.laps : 1;
    for (const auto& [id, r] : runs_) {
        if (!comparable(r, t) || !r.value("valid", false) || r.value("plannedLaps", 0) != laps || r.value("slot", 0) != slot) continue;
        // Open-ended sessions have no common length: the best lap decides.
        const double v = t.circuit && laps == 0 ? r.value("bestLap", 0.0) : r.value("total", 0.0);
        if (v > 0 && (!best || v < time)) { best = id; time = v; }
    }
    return best;
}

std::vector<double> Store::bestSectors(const Track& t) const {
    std::vector<double> best(t.sectorCount(), 0.0);
    const int n = static_cast<int>(t.gates.size());
    for (const auto& [id, r] : runs_) {
        if (!comparable(r, t)) continue;
        bool afterMiss = false;
        for (const Json& p : r.value("passes", Json::array())) {
            if (p.value("missed", false)) { afterMiss = true; continue; }
            const int g = p.value("gate", 0), sector = (g == 0 ? n : g) - 1;
            const double s = p.value("segment", 0.0);
            // After a missed line the segment covers several sectors.
            if (!afterMiss && sector >= 0 && sector < static_cast<int>(best.size()) && s > 0 && (best[sector] == 0 || s < best[sector])) best[sector] = s;
            afterMiss = false;
        }
    }
    return best;
}

// ---- RoadMap: file is a flat array of {float x, float z, uint32 start} --------

int64_t RoadMap::cell(double x, double z) {
    return (static_cast<int64_t>(std::floor(x / kCell)) << 32) ^ (static_cast<int64_t>(std::floor(z / kCell)) & 0xFFFFFFFF);
}

RoadMap::RoadMap(fs::path file) : file_(std::move(file)) {
    const std::string data = readFile(file_).value_or("");
    for (size_t i = 0; i + 12 <= data.size(); i += 12) {
        float x, z; uint32_t start;
        std::memcpy(&x, &data[i], 4); std::memcpy(&z, &data[i + 4], 4); std::memcpy(&start, &data[i + 8], 4);
        if (!std::isfinite(x) || !std::isfinite(z)) continue;
        points_.push_back({x, z, start != 0});
        visited_.insert(cell(x, z));
    }
    saved_ = points_.size();
}

std::vector<RoadMap::Point> RoadMap::add(double x, double z) {
    std::vector<Point> added;
    const double gap = have_ ? std::hypot(x - lastX_, z - lastZ_) : 1e9;
    if (gap < kStep) return added;
    const int64_t here = cell(x, z);
    if (have_ && here == lastCell_ && gap <= kMaxGap) return added;   // still inside the same cell
    lastCell_ = here;
    const bool isNew = visited_.insert(here).second;
    if (gap > kMaxGap) onKnown_ = true;
    if (isNew) {
        // Leaving a known road: connect the new line to the place where it branches off.
        if (onKnown_ && gap <= kMaxGap) added.push_back({float(lastX_), float(lastZ_), true});
        added.push_back({float(x), float(z), onKnown_ && added.empty()});
        points_.insert(points_.end(), added.begin(), added.end());
    }
    onKnown_ = !isNew;
    lastX_ = x; lastZ_ = z; have_ = true;
    return added;
}

void RoadMap::flush() {
    if (saved_ == points_.size()) return;
    std::ofstream f(file_, std::ios::binary | std::ios::app);
    for (size_t i = saved_; i < points_.size(); ++i) {
        const uint32_t start = points_[i].start;
        f.write(reinterpret_cast<const char*>(&points_[i].x), 4);
        f.write(reinterpret_cast<const char*>(&points_[i].z), 4);
        f.write(reinterpret_cast<const char*>(&start), 4);
    }
    f.flush();
    if (f) saved_ = points_.size();
}

void RoadMap::clear() {
    points_.clear(); visited_.clear(); saved_ = 0; have_ = false;
    std::error_code ec;
    fs::remove(file_, ec);
}

} // namespace pitwall
