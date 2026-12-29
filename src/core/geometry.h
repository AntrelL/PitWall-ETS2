#pragma once
// Ground-plane maths. World axes follow the game: x east, y up, z south.
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace pitwall {

constexpr double kPi = 3.14159265358979323846;

struct Vec2 { double x = 0, z = 0; };
inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.z + b.z}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.z - b.z}; }
inline Vec2 operator*(Vec2 a, double k) { return {a.x * k, a.z * k}; }
inline double dot(Vec2 a, Vec2 b) { return a.x * b.x + a.z * b.z; }
inline double length(Vec2 a) { return std::hypot(a.x, a.z); }

// Headings are fractions of a turn, counter-clockwise, 0 = north (SCS convention).
inline Vec2 headingToDir(double h) { return {-std::sin(2 * kPi * h), -std::cos(2 * kPi * h)}; }
inline double wrapTurn(double h) { return h - std::floor(h); }                 // [0, 1)
inline double wrapHalfTurn(double h) { return h - std::floor(h + 0.5); }       // [-0.5, 0.5)
inline double dirToHeading(Vec2 d) { return wrapTurn(std::atan2(-d.x, -d.z) / (2 * kPi)); }
inline Vec2 rightOf(Vec2 dir) { return {-dir.z, dir.x}; }

// Position on a polyline.
struct PathPoint {
    double distance = 0;   // along the line from its beginning
    double offset = 0;     // distance to the line
    size_t segment = 0;
    double fraction = 0;   // 0..1 inside the segment
};

inline PathPoint nearestOnPath(const std::vector<Vec2>& path, Vec2 p) {
    PathPoint best; best.offset = 1e300;
    double run = 0;
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        const Vec2 ab = path[i + 1] - path[i];
        const double len = length(ab);
        const double f = len > 1e-9 ? std::clamp(dot(p - path[i], ab) / (len * len), 0.0, 1.0) : 0.0;
        const double off = length(p - (path[i] + ab * f));
        if (off < best.offset) best = {run + len * f, off, i, f};
        run += len;
    }
    return best;
}

} // namespace pitwall
