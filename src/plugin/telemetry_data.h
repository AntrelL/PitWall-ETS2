#pragma once
#include <stdint.h>

// Named shared memory block created by ets2-pitwall.dll, read by PitWall-ETS2.exe.
#define PITWALL_SHM_NAME    "Local\\PitWallETS2Data"
#define PITWALL_SHM_VERSION 2u
#define PITWALL_MAX_WHEELS  16u

// Per-wheel data. Slots with radius < 0.05 are unoccupied.
struct WheelData {
    float   radius;       // m (from config)
    float   susp_defl;    // m  suspension deflection
    float   angular_vel;  // rad/s
    uint8_t on_ground;
    uint8_t powered;
    uint8_t simulated;
    uint8_t _pad;
};

// Flat, pointer-free struct safe to share across process boundaries.
// Must not change layout between DLL and exe — bump PITWALL_SHM_VERSION if changed.
struct TelemetryData {
    // ── Header (always valid) ─────────────────────────────────────────────────
    uint32_t version;        // PITWALL_SHM_VERSION
    uint32_t write_counter;  // incremented every frame; seqlock: odd = write in progress
    uint64_t timestamp_ms;   // GetTickCount64() at last write

    // ── State ─────────────────────────────────────────────────────────────────
    uint8_t  sdk_active;     // 1 = plugin loaded & game running
    uint8_t  paused;         // 1 = menu / paused
    uint8_t  _state_pad[6];

    // ── Drivetrain ────────────────────────────────────────────────────────────
    float    speed;          // m/s
    float    rpm;
    float    rpm_max;        // from config (default 3500)
    int32_t  gear;           // <0=reverse  0=neutral  1+=forward
    int32_t  gear_dash;      // gear shown on dashboard
    float    steer;          // -1..1
    float    throttle;       // 0..1
    float    brake;          // 0..1
    float    clutch;         // 0..1

    // ── Navigation ────────────────────────────────────────────────────────────
    float    spd_limit;      // m/s  (0 = none)
    float    cruise_spd;     // m/s  (0 = off)
    uint8_t  cruise_on;
    uint8_t  _nav_pad[3];
    float    route_dist;     // m remaining to destination
    float    odometer;       // km
    int32_t  rest_stop;      // minutes until mandatory rest
    int32_t  retarder;       // retarder level (0=off)

    // ── Fuel ──────────────────────────────────────────────────────────────────
    float    fuel;           // L current
    float    fuel_cap;       // L capacity (from config, default 400)
    float    fuel_range;     // km estimated range
    float    fuel_avg;       // L/km average consumption

    // ── Engine health ─────────────────────────────────────────────────────────
    float    oil_pres;       // psi
    float    oil_temp;       // C
    float    water_temp;     // C
    float    brake_temp;     // C
    float    air_pres;       // psi
    float    battery;        // V

    // ── Wear (0..1) ───────────────────────────────────────────────────────────
    float    wear_engine;
    float    wear_trans;
    float    wear_cabin;
    float    wear_chassis;
    float    wear_wheels;

    // ── Indicators ────────────────────────────────────────────────────────────
    uint8_t  engine_on;
    uint8_t  electric_on;
    uint8_t  park_brake;
    uint8_t  motor_brake;
    uint8_t  wipers;
    uint8_t  blink_l;
    uint8_t  blink_r;
    uint8_t  hazard;
    uint8_t  lt_park;
    uint8_t  lt_low;
    uint8_t  lt_high;
    uint8_t  lt_beacon;
    uint8_t  lt_brake;
    uint8_t  lt_reverse;
    uint8_t  diff_lock;
    uint8_t  lift_axle;

    // ── Warnings ──────────────────────────────────────────────────────────────
    uint8_t  fuel_warn;
    uint8_t  oil_warn;
    uint8_t  water_warn;
    uint8_t  air_warn;
    uint8_t  air_emerg;
    uint8_t  bat_warn;
    uint8_t  adblue_warn;
    uint8_t  _bool_pad;

    // ── Wheels ────────────────────────────────────────────────────────────────
    uint32_t wheel_count;
    WheelData wheels[PITWALL_MAX_WHEELS];

    // ── Job ───────────────────────────────────────────────────────────────────
    char     cargo[64];
    char     source_city[64];
    char     dest_city[64];
    float    cargo_mass;     // kg
    uint32_t planned_km;
};
