#pragma once
// On-disk library of tracks and runs, plus the map of driven roads.
#include <map>
#include <unordered_set>
#include "files.h"
#include "run.h"

namespace pitwall {

class Store {
public:
    explicit Store(fs::path root);
    const fs::path& root() const { return root_; }

    const std::map<std::string, Track>& tracks() const { return tracks_; }
    // Assigns an id to a new track; bumps the revision when timing geometry changed.
    Track saveTrack(Track t);
    bool putTrack(const Track& t);                        // as is, a copy from another computer
    bool deleteTrack(const std::string& id);              // runs stay in the archive

    // Summaries by id; the id begins with the date, so the order is chronological.
    const std::map<std::string, Json>& runs() const { return runs_; }
    std::string saveRun(Run& r);                          // fills id; empty = write failed
    std::optional<Run> loadRun(const std::string& id) const;
    std::optional<std::string> loadRunText(const std::string& id) const;
    bool setComment(const std::string& id, const std::string& comment);
    bool deleteRun(const std::string& id);                // to the trash, kept for 30 days
    bool restoreRun(const std::string& id);
    bool inTrash(const std::string& id) const;
    // A copy from another computer; an empty text updates only the summary.
    bool putRun(const std::string& id, const std::string& text, const Json& summary);

    std::optional<std::string> bestRunId(const Track& t, int slot = 0) const;   // among runs from the same place on the grid
    std::vector<double> bestSectors(const Track& t) const;   // 0 = no data yet

private:
    fs::path runFile(const std::string& id, bool trash = false) const;
    fs::path fullFile(const std::string& id, bool trash = false) const;
    fs::path root_;
    std::map<std::string, Track> tracks_;
    std::map<std::string, Json> runs_;
};

// Roads learned by driving. Works with any map mod because it needs no map files.
class RoadMap {
public:
    explicit RoadMap(fs::path file);
    struct Point { float x, z; bool start; };             // start = begins a new polyline
    // Returns the points added by this position (0..2).
    std::vector<Point> add(double x, double z);
    void breakLine() { have_ = false; }
    void flush();
    void clear();
    const std::vector<Point>& points() const { return points_; }
private:
    static constexpr double kStep = 8, kCell = 12, kMaxGap = 60;
    static int64_t cell(double x, double z);
    fs::path file_;
    std::vector<Point> points_;
    std::unordered_set<int64_t> visited_;
    size_t saved_ = 0;
    bool have_ = false, onKnown_ = false;
    int64_t lastCell_ = 0;
    double lastX_ = 0, lastZ_ = 0;
};

} // namespace pitwall
