#include "road_graph.h"
#include <limits>
#include <map>
#include <queue>

namespace pitwall {

static Vec2 nearestOn(Vec2 a, Vec2 b, Vec2 p) {
    const Vec2 ab = b - a;
    const double l2 = dot(ab, ab);
    return l2 > 1e-12 ? a + ab * std::clamp(dot(p - a, ab) / l2, 0.0, 1.0) : a;
}
static int64_t cellOf(double v, double size) { return int64_t(std::floor(v / size)); }

RoadGraph::RoadGraph(const std::vector<RoadMap::Point>& roads) {
    const size_t n = roads.size();
    nodes_.reserve(n);
    edges_.resize(n);
    std::vector<uint32_t> line(n);                    // the polyline a node belongs to
    std::vector<double> along(n);                     // m from the beginning of its polyline
    std::vector<uint32_t> ends;
    for (uint32_t i = 0; i < n; ++i) {
        nodes_.push_back({roads[i].x, roads[i].z});
        const bool begins = !i || roads[i].start;
        if (begins) { if (i && ends.back() != i - 1) ends.push_back(i - 1); ends.push_back(i); line[i] = i ? line[i - 1] + 1 : 0; continue; }
        const double d = length(nodes_[i] - nodes_[i - 1]);
        line[i] = line[i - 1]; along[i] = along[i - 1] + d;
        edges_[i].push_back({i - 1, d}); edges_[i - 1].push_back({i, d});
        const Vec2 a = nodes_[i - 1], b = nodes_[i];
        for (int64_t x = cellOf(std::min(a.x, b.x), kCell); x <= cellOf(std::max(a.x, b.x), kCell); ++x)
            for (int64_t z = cellOf(std::min(a.z, b.z), kCell); z <= cellOf(std::max(a.z, b.z), kCell); ++z) cells_[key(x, z)].push_back(i - 1);
    }
    if (n && ends.back() != n - 1) ends.push_back(uint32_t(n - 1));

    // RoadMap stores a place once, so a line stops where it meets a known road and a new one begins behind it.
    // Every end is therefore tied to the roads next to it. The height is unknown: a bridge looks like a crossing.
    for (const uint32_t e : ends) {
        std::map<uint32_t, std::pair<double, uint32_t>> best;                 // of every other line, and of its own far part
        around(nodes_[e], kJoin, [&](uint32_t s, Vec2, double d) {
            if (line[s] == line[e] && std::min(std::abs(along[s] - along[e]), std::abs(along[s + 1] - along[e])) < kSelf) return;
            const auto [it, added] = best.insert({line[s], {d, s}});
            if (!added && d < it->second.first) it->second = {d, s};
        });
        for (const auto& [l, b] : best) for (const uint32_t to : {b.second, b.second + 1}) {
            const double d = length(nodes_[to] - nodes_[e]);
            edges_[e].push_back({to, d}); edges_[to].push_back({e, d});
        }
    }
}

template <class F> void RoadGraph::around(Vec2 p, double r, F f) const {
    for (int64_t x = cellOf(p.x - r, kCell); x <= cellOf(p.x + r, kCell); ++x)
        for (int64_t z = cellOf(p.z - r, kCell); z <= cellOf(p.z + r, kCell); ++z)
            if (const auto it = cells_.find(key(x, z)); it != cells_.end()) for (const uint32_t s : it->second) {
                const Vec2 q = nearestOn(nodes_[s], nodes_[s + 1], p);
                if (const double d = length(q - p); d <= r) f(s, q, d);
            }
}

std::optional<RoadGraph::Place> RoadGraph::snap(Vec2 p) const {
    std::optional<Place> out;
    double best = kSnap;
    around(p, kSnap, [&](uint32_t s, Vec2 q, double d) { if (d <= best) { best = d; out = Place{q, s}; } });
    return out;
}

RouteLeg RoadGraph::leg(Vec2 from, Vec2 to) const {
    const auto a = snap(from), b = snap(to);
    const Vec2 p = a ? a->at : from, q = b ? b->at : to;
    const RouteLeg straight{{p, q}, length(q - p), false};
    if (!a || !b) return straight;
    if (a->segment == b->segment) return {{p, q}, length(q - p), true};

    // A*: the straight distance never exceeds the way that is left.
    constexpr double none = std::numeric_limits<double>::infinity();
    constexpr uint32_t start = 0xFFFFFFFF;
    std::vector<double> cost(nodes_.size(), none);
    std::vector<uint32_t> before(nodes_.size(), start);
    using Item = std::pair<double, uint32_t>;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> open;
    const auto reach = [&](uint32_t n, double c, uint32_t by) { if (c < cost[n]) { cost[n] = c; before[n] = by; open.push({c + length(q - nodes_[n]), n}); } };
    reach(a->segment, length(nodes_[a->segment] - p), start);
    reach(a->segment + 1, length(nodes_[a->segment + 1] - p), start);
    double best = none; uint32_t last = start;
    while (!open.empty() && open.top().first < best) {
        const auto [guess, n] = open.top(); open.pop();
        if (guess > cost[n] + length(q - nodes_[n]) + 1e-9) continue;        // an older, longer way to the same node
        if (n == b->segment || n == b->segment + 1) if (const double c = cost[n] + length(q - nodes_[n]); c < best) { best = c; last = n; }
        for (const Edge& e : edges_[n]) reach(e.to, cost[n] + e.length, n);
    }
    if (last == start) return straight;
    RouteLeg out{{q}, best, true};
    for (uint32_t n = last; n != start; n = before[n]) out.path.push_back(nodes_[n]);
    out.path.push_back(p);
    std::reverse(out.path.begin(), out.path.end());
    return out;
}

std::vector<RouteLeg> RoadGraph::route(const std::vector<Vec2>& points, bool closed) const {
    std::vector<RouteLeg> out;
    for (size_t i = 0; i + 1 < points.size(); ++i) out.push_back(leg(points[i], points[i + 1]));
    if (closed && points.size() > 2) out.push_back(leg(points.back(), points.front()));
    return out;
}

Following follow(const std::vector<Vec2>& path, Vec2 at, double ahead) {
    if (path.size() < 2) { const Vec2 end = path.empty() ? at : path[0]; return {end, length(end - at), length(end - at)}; }
    const PathPoint p = nearestOnPath(path, at);
    Following f; f.offset = p.offset;
    double total = 0;
    for (size_t i = 0; i + 1 < path.size(); ++i) total += length(path[i + 1] - path[i]);
    f.left = total - p.distance;
    double rest = length(path[p.segment + 1] - path[p.segment]) * p.fraction + ahead;
    for (size_t i = p.segment; i + 1 < path.size(); ++i) {
        const double len = length(path[i + 1] - path[i]);
        if (rest <= len && len > 0) { f.aim = path[i] + (path[i + 1] - path[i]) * (rest / len); return f; }
        rest -= len;
    }
    f.aim = path.back();
    return f;
}

} // namespace pitwall
