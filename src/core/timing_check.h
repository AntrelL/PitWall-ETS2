#pragma once
// Is the position of the car from the same moment as the clock? At a steady speed the way between two frames divided by the speed must
// be the time between them. The spread of the difference is the real error of a lap time that the game itself causes.
#include <algorithm>
#include <cmath>
#include <vector>
#include "telemetry_protocol.h"

namespace pitwall {
class TimingCheck {
public:
    struct Result { int frames = 0; double frameMs = 0, errorMs = 0, longestGapMs = 0; };       // errorMs: 95 % of the frames are better
    void add(const MotionSample& a, const MotionSample& b) {
        const double dt = b.t - a.t, v = (a.speed + b.speed) / 2;
        if (b.epoch != a.epoch || dt <= 0) return;
        if (v > 3) gap_ = std::max(gap_, dt);
        if (v < 10 || dt > 0.2 || std::abs(b.speed - a.speed) > 1.0 * dt) return;                // braking and pulling away would add their own error
        const double way = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
        if (error_.size() < kKeep) { error_.push_back(way / v - dt); step_.push_back(dt); }
        else { error_[at_] = way / v - dt; step_[at_] = dt; at_ = (at_ + 1) % kKeep; }
    }
    Result result() const {
        Result r; r.frames = int(error_.size()); r.longestGapMs = gap_ * 1000;
        if (error_.empty()) return r;
        std::vector<double> e = error_, s = step_;
        for (double& x : e) x = std::abs(x);
        std::nth_element(e.begin(), e.begin() + std::ptrdiff_t(e.size() * 95 / 100), e.end()); std::nth_element(s.begin(), s.begin() + std::ptrdiff_t(s.size() / 2), s.end());
        r.errorMs = e[e.size() * 95 / 100] * 1000; r.frameMs = s[s.size() / 2] * 1000;
        return r;
    }
private:
    static constexpr size_t kKeep = 1800;
    std::vector<double> error_, step_;
    size_t at_ = 0;
    double gap_ = 0;
};
}
