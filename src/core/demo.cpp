#include "demo.h"
#include "archive.h"
#include <cstring>

namespace pitwall {

std::vector<Vec2> DemoDriver::line() {
    std::vector<Vec2> p;
    constexpr int n = 900;
    for (int i = 0; i < n; ++i) {
        const double a = 2 * kPi * i / n;
        const double r = 330 + 95 * std::sin(2 * a + 0.6) + 55 * std::sin(3 * a) + 24 * std::cos(5 * a);
        p.push_back({12000 + r * 1.55 * std::cos(a), -8000 + r * std::sin(a)});
    }
    p.push_back(p.front());
    return p;
}

Vec2 DemoDriver::pitBox() { return line()[800]; }

Track DemoDriver::demoTrack() {
    const auto p = line();
    Track t;
    t.name = "Демо-кольцо";
    t.laps = 2;
    t.notes = "Встроенная трасса демо-режима";
    const char* names[] = {"Старт / финиш", "Сектор 1", "Сектор 2", "Сектор 3"};
    for (int i = 0; i < 4; ++i) {
        const size_t k = 40 + i * 215;
        Gate g;
        g.id = "demo" + std::to_string(i);
        g.name = names[i];
        g.x = p[k].x; g.z = p[k].z;
        g.heading = dirToHeading(p[k + 1] - p[k - 1]);
        g.width = 16;
        t.gates.push_back(g);
    }
    for (size_t i = 0; i < p.size(); i += 6) t.path.push_back(p[i]);
    return t;
}

std::string DemoDriver::demoMod() {
    const std::string root = "def/vehicle/truck/demo.gt/";
    const auto unit = [](const std::string& type, const std::string& body) { return "SiiNunit\n{\n" + type + "\n{\n" + body + "}\n}\n"; };
    return makeZip({
        {"manifest.sii", unit("mod_package : .package_name", "\tpackage_version: \"1.0\"\n\tdisplay_name: \"PitWall Demo GT\"\n\tauthor: \"PitWall\"\n\tcategory[]: \"Car\"\n")},
        {root + "data.sii", unit("accessory_truck_data : vehicle.demo.gt", "\tinfo[]: \"PitWall\"\n\tinfo[]: \"Demo GT\"\n")},
        {root + "engine/flat6.sii", unit("accessory_engine_data : flat6.demo.gt.engine", "\tname: \"4.0 flat-6\"\n\ttorque: 2850\n\ttorque_curve[]: (800, 0.55)\n\ttorque_curve[]: (2000, 0.72)\n\ttorque_curve[]: (3000, 0.83)\n\ttorque_curve[]: (4000, 0.9)\n\ttorque_curve[]: (5000, 0.97)\n\ttorque_curve[]: (6000, 1)\n\ttorque_curve[]: (6500, 0.97)\n\ttorque_curve[]: (8000, 0.74)\n\trpm_idle: 800\n\trpm_limit: 8000\n\trpm_limit_neutral: 7000\n\trpm_range_power: (4600, 6500)\n\tengine_brake: 1.5\n")},
        {root + "transmission/seq6.sii", unit("accessory_transmission_data : seq6.demo.gt.transmission", "\tname: \"6-speed sequential\"\n\tdifferential_ratio: 3.9\n\tratios_reverse[0]: -3.2\n\tratios_forward[0]: 3.15\n\tratios_forward[1]: 2.1\n\tratios_forward[2]: 1.56\n\tratios_forward[3]: 1.24\n\tratios_forward[4]: 1.03\n\tratios_forward[5]: 0.88\n")},
        {root + "chassis/coupe.sii", unit("accessory_chassis_data : coupe.demo.gt.chassis", "\tname: \"Coupe\"\n\ttank_size: 70\n\tpowered_axle[0]: false\n\tpowered_axle[1]: true\n\tkerb_weight[0]: 5300\n\tkerb_weight[1]: 6000\n")},
        {"def/vehicle/physics2.sii", unit("physics_data : .phdata", "\tversion: 2\n\train_braking_difficulty: 0.2\n\tbrake_torque_factor: 2.5\n\tbrake_balance: 1.1\n\tdamping_scaling_front_factor: 2.0\n\tdamping_scaling_rear_factor: 2.0\n\tsway_bar_stiffness_factor: 2.0\n\tair_resistance: 3.0\n\tslip_longitudinal_factor: 0.03\n\tslip_lateral_factor: 0.03\n")},
    });
}

Track DemoDriver::rallyTrack() {
    const auto p = line();
    Track t;
    t.name = "Демо-ралли";
    t.circuit = false; t.standingStart = false;
    t.notes = "Участок из точки А в точку Б, старт с хода";
    const char* names[] = {"Старт", "Отсечка 1", "Отсечка 2", "Финиш"};
    for (int i = 0; i < 4; ++i) {
        const size_t k = 130 + i * 190;
        Gate g;
        g.id = "rally" + std::to_string(i);
        g.name = names[i];
        g.x = p[k].x; g.z = p[k].z;
        g.heading = dirToHeading(p[k + 1] - p[k - 1]);
        g.width = 16;
        t.gates.push_back(g);
    }
    for (size_t i = 110; i <= 720; i += 6) t.path.push_back(p[i]);
    return t;
}

DemoDriver::DemoDriver(uint32_t seed) : path_(line()), rng_(seed) {
    const size_t n = path_.size();
    cum_.assign(n, 0); limit_.assign(n, 60);
    for (size_t i = 1; i < n; ++i) cum_[i] = cum_[i - 1] + length(path_[i] - path_[i - 1]);
    total_ = cum_.back();
    for (size_t i = 0; i + 1 < n; ++i) {
        const Vec2 a = path_[(i + n - 1 - 4) % (n - 1)], b = path_[i], c = path_[(i + 4) % (n - 1)];
        const double turn = std::abs(wrapHalfTurn(dirToHeading(c - b) - dirToHeading(b - a))) * 2 * kPi;
        const double radius = length(c - a) / 2 / std::max(turn, 1e-4);
        limit_[i] = std::min(58.0, std::sqrt(7.5 * radius));
    }
    limit_[n - 1] = limit_[0];
    // Two backward passes make the braking points reachable.
    for (int pass = 0; pass < 2; ++pass)
        for (size_t i = n - 1; i-- > 0;)
            limit_[i] = std::min(limit_[i], std::sqrt(limit_[i + 1] * limit_[i + 1] + 2 * 8 * (cum_[i + 1] - cum_[i]))),
            limit_[n - 1] = limit_[0];
    s_ = cum_[40] - 120;
    retune();
}

void DemoDriver::retune() { pace_ = std::uniform_real_distribution<double>(0.86, 1.0)(rng_); }

Vec2 DemoDriver::at(double s, double& heading) const {
    s = std::fmod(std::fmod(s, total_) + total_, total_);
    const size_t i = std::min<size_t>(std::upper_bound(cum_.begin(), cum_.end(), s) - cum_.begin(), path_.size() - 1);
    const Vec2 d = path_[i] - path_[i - 1];
    // Between the middles of two segments the direction turns evenly, as on a real road.
    const size_t n = path_.size() - 1;
    const double f = (s - cum_[i - 1]) / (cum_[i] - cum_[i - 1]);
    const Vec2 other = f < 0.5 ? path_[i - 1] - path_[(i - 1 + n - 1) % n] : path_[i % n + 1] - path_[i % n];
    const double own = dirToHeading(d);
    heading = wrapTurn(own + wrapHalfTurn(dirToHeading(other) - own) * std::abs(f - 0.5));
    return path_[i - 1] + d * ((s - cum_[i - 1]) / (cum_[i] - cum_[i - 1]));
}

MotionSample DemoDriver::step(double dt, bool wantStart, bool go, double before, double side) {
    t_ += dt;
    const double pos = std::fmod(s_, total_);
    const size_t i = std::min<size_t>(std::upper_bound(cum_.begin(), cum_.end(), pos) - cum_.begin(), path_.size() - 1);
    double target = limit_[i] * pace_;
    if (wantStart) {
        double left = std::fmod(cum_[40] - before - pos + total_, total_);
        if (left > total_ - 1.4) left = 0;                 // a little too far is still in the box; past the line it takes another lap
        target = std::min(target, left < 0.05 ? 0 : std::sqrt(2 * 4.5 * left));
    } else if (!go) target = 0;
    if (box_) {
        double left = std::fmod(nearestOnPath(path_, *box_).distance - pos + total_, total_);
        if (left > total_ - 3) left = 0;
        target = std::min(target, left < 0.2 ? 0 : std::sqrt(2 * 4.5 * left));
    }
    side_ += std::clamp((wantStart ? side : 0) - side_, -0.12 * v_ * dt, 0.12 * v_ * dt);
    const double was = v_;
    v_ += std::clamp(target - v_, -10 * dt, (6.5 - v_ * 0.075) * dt);
    if (v_ < 0.08 && target == 0) v_ = 0;
    const double a = (v_ - was) / dt;
    throttle_ += (std::clamp(a > -0.5 ? 0.25 + a / 6 : 0.0, 0.0, 1.0) - throttle_) * std::min(1.0, dt * 10);
    brake_ += (std::clamp(-a / 10, 0.0, 1.0) - brake_) * std::min(1.0, dt * 10);
    if (v_ == 0) throttle_ = 0;
    s_ += v_ * dt;
    fuel_ = std::max(5.0, fuel_ - v_ * dt * 0.00035 * (0.4 + throttle_));
    damage_ = std::min(1.0, damage_ + v_ * dt * 2.5e-6);
    if (v_ > 1) wobble_ += (std::normal_distribution<double>(0, 1)(rng_) - wobble_ * 0.6) * dt;

    MotionSample m{};
    double h;
    const Vec2 c = at(s_, h);
    const Vec2 p = c + rightOf(headingToDir(h)) * (wobble_ * 1.5 * std::min(1.0, v_ / 10) + side_);
    const double turn = wrapHalfTurn(h - heading_);
    heading_ = h;
    accel_ += (a - accel_) * std::min(1.0, dt * 8);
    // Turning left (counter-clockwise) pushes the acceleration to the left, i.e. to negative x.
    lateral_ += (-turn * 2 * kPi / dt * v_ - lateral_) * std::min(1.0, dt * 3);
    m.t = t_; m.x = p.x; m.y = 20; m.z = p.z;
    m.heading = float(wrapTurn(h - lateral_ / 9.81 * 5 / 360 * std::clamp((v_ - 4) / 8, 0.0, 1.0)));     // the nose points into the corner
    m.speed = float(v_);
    static constexpr double top[] = {0, 13, 22, 32, 43, 54, 70};
    int gear = v_ < 0.05 ? 0 : 1;
    while (gear && gear < 6 && v_ > top[gear]) ++gear;
    m.gear = gear;
    m.rpm = float(gear ? 1100 + 6700 * std::min(1.0, v_ / top[gear]) : 900);
    m.throttle = float(throttle_); m.brake = float(brake_);
    m.steer = float(std::clamp(-lateral_ / std::max(v_ * v_, 25.0) * 40, -1.0, 1.0));
    m.fuel = float(fuel_); m.damage = float(damage_);
    if (gear != gear_) clutch_ = 1;
    gear_ = gear;
    clutch_ = v_ < 0.05 ? 1 : std::max(0.0, clutch_ - dt * 4);
    m.clutch = float(clutch_);
    last_ = m;
    last_.slip = m.slip = snapshot().motion.slip;
    return m;
}

Snapshot DemoDriver::snapshot() const {
    Snapshot s{};
    s.hasPlacement = 1;
    s.motion = last_;
    s.rpmLimit = 8000; s.fuelCapacity = 70;
    s.fuelRange = float(fuel_ / 0.12); s.fuelAverage = 0.12f;
    s.odometer = float(4210 + s_ / 1000);
    s.oilPressure = 62; s.oilTemp = 98; s.waterTemp = 91; s.battery = 14.1f; s.airPressure = 125;
    s.brakeTemp = float(90 + 260 * brake_);
    s.wearEngine = float(damage_ * 0.6); s.wearChassis = float(damage_ * 0.4); s.wearWheels = float(damage_);
    s.accelX = float(lateral_); s.accelZ = float(-accel_);
    s.gameMinutes = 14 * 60 + 20;
    s.engineOn = s.electricOn = s.lowBeam = 1;
    s.brakeLight = brake_ > 0.05;
    // Something for the lamps of the dashboard to show.
    s.parkingBrake = v_ < 0.1; s.highBeam = v_ > 58;
    s.leftBlinker = v_ > 1 && last_.steer > 0.09; s.rightBlinker = v_ > 1 && last_.steer < -0.09;
    s.wheelCount = 4;
    // Rear wheels spin under power at low speed, front ones slide under braking.
    const double spin = v_ > 0.1 ? 0.45 * throttle_ * std::max(0.0, 1 - v_ / 16) : 0, lock = 0.4 * std::max(0.0, brake_ - 0.35);
    for (int i = 0; i < 4; ++i) s.wheels[i] = {0.33f, float(0.02 * brake_), float(v_ * (i > 1 ? 1 / (1 - spin) : 1 - lock) / (2 * kPi * 0.33)), i < 2 ? 1.3f : -1.3f, i % 2 ? 0.8f : -0.8f, 0, 1, 1, uint8_t(i > 1), uint8_t(i < 2), 0};
    measureSlip(s, {float(v_), 0, 0, 0});
    std::strcpy(s.vehicleBrand, "PitWall");
    std::strcpy(s.vehicleName, "Demo GT");
    std::strcpy(s.vehicleId, "demo.gt");
    return s;
}
}
