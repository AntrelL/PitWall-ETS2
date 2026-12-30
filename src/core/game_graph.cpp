#include "game_graph.h"
#include <set>
#include <limits>
#include <queue>

namespace pitwall {

static int64_t cellOf(double v, double size) { return int64_t(std::floor(v / size)); }
static int pieces(const GameRoads::Road& r, double length) { return r.flags & (GameRoads::kJunction | GameRoads::kFerry) ? 1 : std::clamp(int(length / 12), 2, 32); }

GameGraph::GameGraph(GameRoads roads) : r_(std::move(roads)) {
    first_.assign(r_.nodes.size() + 1, 0);
    length_.reserve(r_.roads.size());
    for (const auto& r : r_.roads) { ++first_[r.a + 1]; ++first_[r.b + 1]; }
    for (size_t i = 1; i < first_.size(); ++i) first_[i] += first_[i - 1];
    edges_.resize(r_.roads.size() * 2);
    std::vector<uint32_t> next(first_.begin(), first_.end() - 1);
    for (uint32_t i = 0; i < r_.roads.size(); ++i) {
        const auto& r = r_.roads[i];
        edges_[next[r.a]++] = {r.b, i}; edges_[next[r.b]++] = {r.a, i};
        const double len = r_.length(r);
        length_.push_back(float(len));
        // The box around the curve, from its points.
        if (r.flags & GameRoads::kFerry) continue;                             // nobody can stand on it
        const int n = pieces(r, len);
        Vec2 lo = r_.at(r, 0), hi = lo;
        for (int k = 1; k <= n; ++k) { const Vec2 p = r_.at(r, double(k) / n); lo = {std::min(lo.x, p.x), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.z, p.z)}; }
        for (int64_t x = cellOf(lo.x, kCell); x <= cellOf(hi.x, kCell); ++x) for (int64_t z = cellOf(lo.z, kCell); z <= cellOf(hi.z, kCell); ++z) cells_[key(x, z)].push_back(i);
        for (int64_t x = cellOf(lo.x - 20, kTile); x <= cellOf(hi.x + 20, kTile); ++x) for (int64_t z = cellOf(lo.z - 20, kTile); z <= cellOf(hi.z + 20, kTile); ++z) tiles_[key(x, z)].push_back(i);
    }
}

const std::vector<uint32_t>& GameGraph::tile(int x, int z) const {
    static const std::vector<uint32_t> none;
    const auto it = tiles_.find(key(x, z));
    return it == tiles_.end() ? none : it->second;
}

std::vector<GameGraph::Place> GameGraph::snap(Vec2 p, double beside) const {
    std::unordered_map<uint32_t, Place> found;
    for (int64_t x = cellOf(p.x - kSnap, kCell); x <= cellOf(p.x + kSnap, kCell); ++x) for (int64_t z = cellOf(p.z - kSnap, kCell); z <= cellOf(p.z + kSnap, kCell); ++z)
        if (const auto it = cells_.find(key(x, z)); it != cells_.end()) for (const uint32_t i : it->second) {
            if (found.contains(i)) continue;
            const auto& r = r_.roads[i];
            const int n = pieces(r, length_[i]);
            Place best{i, 0, 1e300};
            Vec2 was = r_.at(r, 0);
            for (int k = 1; k <= n; ++k) {
                const Vec2 q = r_.at(r, double(k) / n);
                if (const PathPoint f = nearestOnPath({was, q}, p); f.offset < best.off) best = {i, (k - 1 + f.fraction) / n, f.offset};
                was = q;
            }
            found[i] = best;
        }
    std::vector<Place> out;
    for (const auto& [i, f] : found) if (f.off <= kSnap) out.push_back(f);
    std::sort(out.begin(), out.end(), [](const Place& a, const Place& b) { return a.off != b.off ? a.off < b.off : a.road < b.road; });
    while (!out.empty() && out.back().off > out.front().off + beside) out.pop_back();
    return out;
}

// Against the traffic is possible, for a closed track for example, but the way avoids it.
// A ferry interrupts the drive: the shortest way takes one only when it saves a lot.
double GameGraph::cost(uint32_t road, bool forward, bool fast) const {
    const auto& r = r_.roads[road];
    if (r.flags & GameRoads::kFerry) return fast ? r.ferry : length_[road] * 3 + r.ferry * 8;
    return length_[road] / (fast ? std::max<double>(r.speed, 5) : 1) * (r_.roads[road].flags & (forward ? GameRoads::kForward : GameRoads::kBack) ? 1 : kWrongWay);
}

void GameGraph::trace(std::vector<Vec2>& path, uint32_t road, double from, double to) const {
    const auto& r = r_.roads[road];
    const int n = std::max(1, int(std::ceil(pieces(r, length_[road]) * std::abs(to - from))));
    for (int k = path.empty() ? 0 : 1; k <= n; ++k) path.push_back(r_.at(r, from + (to - from) * k / n));
}

RouteLeg GameGraph::leg(Vec2 from, Vec2 to, bool exactFrom, bool exactTo, bool fast) const {
    const auto a = snap(from, exactFrom ? 0.05 : kSame), b = snap(to, exactTo ? 0.05 : kSame);
    const RouteLeg straight{{from, to}, pitwall::length(to - from), false};
    if (a.empty() || b.empty()) return straight;
    constexpr double none = std::numeric_limits<double>::infinity();
    constexpr uint32_t start = 0xFFFFFFFF;
    const auto finish = [&](std::vector<Vec2> path) {
        RouteLeg out{{}, 0, true};
        for (const Vec2& p : path) if (out.path.empty() || pitwall::length(p - out.path.back()) > 0.01) { if (!out.path.empty()) out.length += pitwall::length(p - out.path.back()); out.path.push_back(p); }
        if (out.path.size() < 2) out.path.push_back(out.path.empty() ? to : out.path.back());
        return out;
    };
    const double least = fast ? 1 / kTop : 1;                                  // cost of a metre on the best road, so the guess is never too high
    // Both points on one road.
    double best = none;
    const Place *sameFrom = nullptr, *sameTo = nullptr;
    for (const Place& p : a) for (const Place& q : b) if (p.road == q.road) if (const double c = cost(p.road, q.t >= p.t, fast) * std::abs(q.t - p.t) + (p.off + q.off) * 2 * least; c < best) { best = c; sameFrom = &p; sameTo = &q; }

    std::vector<float> spent(r_.nodes.size(), std::numeric_limits<float>::infinity());
    std::vector<Edge> before(r_.nodes.size(), Edge{start, start});             // the node and the road one came by
    using Item = std::pair<double, uint32_t>;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> open;
    const double slack = kSnap * 2;                                            // the end may be reached on any of the roads beside the point
    const auto rest = [&](uint32_t n) { return std::max(0.0, pitwall::length(to - Vec2{r_.nodes[n].x, r_.nodes[n].z}) - slack) * least; };
    const auto reach = [&](uint32_t n, double c, Edge by) { if (float(c) < spent[n]) { spent[n] = float(c); before[n] = by; open.push({c + rest(n), n}); } };
    for (uint32_t i = 0; i < a.size(); ++i) {
        const auto& r = r_.roads[a[i].road];
        reach(r.a, cost(a[i].road, false, fast) * a[i].t + a[i].off * 2 * least, {start, i});
        reach(r.b, cost(a[i].road, true, fast) * (1 - a[i].t) + a[i].off * 2 * least, {start, i});
    }
    uint32_t last = start; const Place* end = nullptr;
    while (!open.empty() && open.top().first < best) {
        const auto [guess, n] = open.top(); open.pop();
        if (guess > spent[n] + rest(n) + 0.5 * least) continue;                        // an older, longer way to the same node
        for (const Place& q : b) {
            const auto& r = r_.roads[q.road];
            if (r.a == n) if (const double c = spent[n] + cost(q.road, true, fast) * q.t + q.off * 2 * least; c < best) { best = c; last = n; end = &q; }
            if (r.b == n) if (const double c = spent[n] + cost(q.road, false, fast) * (1 - q.t) + q.off * 2 * least; c < best) { best = c; last = n; end = &q; }
        }
        for (uint32_t e = first_[n]; e < first_[n + 1]; ++e) reach(edges_[e].to, spent[n] + cost(edges_[e].road, r_.roads[edges_[e].road].a == n, fast), {n, edges_[e].road});
    }
    std::vector<Vec2> path;
    if (last == start) {
        if (!sameFrom) return straight;
        trace(path, sameFrom->road, sameFrom->t, sameTo->t);
        return finish(std::move(path));
    }
    std::vector<uint32_t> nodes{last};
    while (before[nodes.back()].to != start) nodes.push_back(before[nodes.back()].to);
    const Place& s = a[before[nodes.back()].road];
    trace(path, s.road, s.t, r_.roads[s.road].a == nodes.back() ? 0 : 1);
    for (size_t i = nodes.size() - 1; i--;) { const uint32_t road = before[nodes[i]].road; const bool forward = r_.roads[road].b == nodes[i]; trace(path, road, forward ? 0 : 1, forward ? 1 : 0); }
    trace(path, end->road, r_.roads[end->road].a == last ? 0 : 1, end->t);
    RouteLeg out = finish(std::move(path));
    for (const uint32_t n : nodes) if (const uint32_t by = before[n].road; before[n].to != start && r_.roads[by].flags & GameRoads::kFerry) out.ferry = true;
    return out;
}

std::vector<Vec2> GameGraph::ferries() const {
    std::vector<Vec2> out;
    for (const auto& r : r_.roads) if (r.flags & GameRoads::kFerry) for (const uint32_t n : {r.a, r.b}) out.push_back({r_.nodes[n].x, r_.nodes[n].z});
    return out;
}

static void put(std::string& s, double v) { const int16_t n = int16_t(std::clamp(std::round(v), -32767.0, 32767.0)); s.append(reinterpret_cast<const char*>(&n), 2); }

std::string GameGraph::packTile(int x, int z) const {
    std::string s;
    const double ox = double(x) * kTile, oz = double(z) * kTile;
    for (const uint32_t i : tile(x, z)) {
        const auto& r = r_.roads[i];
        const auto &a = r_.nodes[r.a], &b = r_.nodes[r.b];
        put(s, r.width * 4 * (r.flags & GameRoads::kJunction ? -1 : 1));
        for (const double v : {a.x - ox, a.z - oz, b.x - ox, b.z - oz, double(r.ax), double(r.az), double(r.bx), double(r.bz)}) put(s, v * 4);
    }
    return s;
}
std::string GameGraph::packOverview() const {
    std::string s;
    std::set<std::pair<std::pair<int, int>, std::pair<int, int>>> small;
    // Yards and scenery that hang together with nothing look like dirt from far away: parts shorter than 600 m are left out.
    std::vector<uint32_t> group(r_.nodes.size());
    for (uint32_t i = 0; i < group.size(); ++i) group[i] = i;
    const auto root = [&](uint32_t n) { while (group[n] != n) n = group[n] = group[group[n]]; return n; };
    for (const auto& r : r_.roads) if (!(r.flags & GameRoads::kFerry)) group[root(r.a)] = root(r.b);
    std::vector<double> total(group.size());
    for (size_t i = 0; i < r_.roads.size(); ++i) total[root(r_.roads[i].a)] += length_[i];
    for (size_t i = 0; i < r_.roads.size(); ++i) {
        const auto& r = r_.roads[i];
        if (r.flags & GameRoads::kFerry || total[root(r.a)] < 600) continue;
        if (r.flags & GameRoads::kJunction && length_[i] < 40) {
            // Town streets are chains of such pieces, so they cannot be left out. On a grid of 16 m, a pixel or two here, most of them coincide.
            const auto snap = [&](uint32_t n) { return std::pair(int(std::lround(r_.nodes[n].x / 16)), int(std::lround(r_.nodes[n].z / 16))); };
            auto a = snap(r.a), b = snap(r.b);
            if (b < a) std::swap(a, b);
            if (a != b && small.insert({a, b}).second) for (const int v : {a.first, a.second, b.first, b.second}) put(s, v * 4.0);
            continue;
        }
        const int n = r.flags & GameRoads::kJunction ? 1 : std::clamp(int(length_[i] / 200), 1, 8);
        for (int k = 0; k < n; ++k) { const Vec2 a = r_.at(r, double(k) / n), b = r_.at(r, double(k + 1) / n); for (const double v : {a.x, a.z, b.x, b.z}) put(s, v / 4); }
    }
    return s;
}

void GameWorld::halt() {
    stop_ = true;
    if (worker_.joinable()) worker_.join();
    stop_ = false;
}
void GameWorld::stop() {
    halt();
    game_.clear(); mods_.clear(); stamp_.clear();
    set(Status::None, nullptr);
}
void GameWorld::start(const fs::path& game, const std::vector<fs::path>& mods, const fs::path& cache) {
    if (!game_.empty() && game == game_ && mods == mods_ && status() != Status::Failed) return;
    if (game != game_) stop(); else halt();
    std::error_code ec;
    if (game.empty() || !fs::is_regular_file(game / "base_map.scs", ec)) return;
    game_ = game; mods_ = mods;
    if (!graph()) set(Status::Reading, nullptr);
    worker_ = std::thread([this, game, mods, cache] {
        try {
            const std::vector<fs::path> used = mapMods(mods);
            const std::string stamp = gameRoadsStamp(game, used) + "\n";
            if (graph() && stamp == stamp_) return;                            // only cars or the like were changed: the map stays
            set(Status::Reading, nullptr); stamp_.clear();
            std::optional<GameRoads> roads;
            if (const auto saved = readFile(cache); saved && saved->starts_with(stamp)) roads = unpackRoads(saved->substr(stamp.size()));
            if (!roads) if ((roads = readGameRoads(game, used, stop_)) && !roads->roads.empty()) writeFileAtomic(cache, stamp + packRoads(*roads));
            if (stop_) return;
            if (!roads || roads->roads.empty()) { set(Status::Failed, nullptr); return; }
            auto g = std::make_shared<const GameGraph>(std::move(*roads));
            stamp_ = stamp;
            std::vector<std::string> names;
            for (const fs::path& p : used) names.push_back(pathUtf8(p.stem()));
            set(Status::Ready, std::move(g), std::move(names));
        } catch (const std::exception&) { set(Status::Failed, nullptr); }            // a damaged file or no memory: the map stays without them
    });
}
}
